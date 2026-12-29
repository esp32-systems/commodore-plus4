// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      plus4_memory.c
//      Purpose :   The memory map, the banking, the I/O, and the CPU (included here)
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Checked against VICE's plus4mem.c, plus4memrom.c and plus4memhannes256k.c :
//
//      -   64K of RAM. Writes always go to RAM, even under ROM.
//      -   $FF3E selects ROM at $8000-$FFFF, $FF3F RAM. A write to $FDD0-$FDDF picks the
//          ROMs : address bits 0-1 the low one ($8000-$BFFF), bits 2-3 the high one
//          ($C000-$FFFF), from the slots BASIC / kernal, 3-plus-1, cartridge 1,
//          cartridge 2. $FC00-$FCFF is always the kernal when
//          ROM is selected.
//      -   $FD00-$FEFF is I/O whichever is selected ; $FF00-$FF1F is the TED, and
//          $FF3E/$FF3F the switches ; the rest of $FFxx is RAM or the high ROM.
//      -   I/O : the ACIA at $FD00, the user port's 6529 at $FD10 (bit 2 is also the
//          datasette's PLAY), the keyboard's 6529 at $FD30, the ROM latch at $FDD0, a Magic
//          Cart's bank at $FDFE. Anything else reads as what was last on the bus, which for
//          an absolute read is the address's high byte.
//      -   The Hannes 256K : $FD16 picks the 64K bank the CPU sees above $1000 (bit 7
//          set : above $4000). Bank 3 is the stock 64K, as at power on and reset ; the TED
//          always sees it.
//      -   The 7501's port at $00/$01 : bit 0 serial DATA out, 1 CLK out, 2 ATN out,
//          3 the cassette motor, 4 cassette read, 6 CLK in, 7 DATA in ; there is no bit 5.
//          With nothing on the serial bus each line reads back as the CPU drives it.
//      -   The serial bus's fast way : the kernal's serial routines each start with an SEI.
//          When the CPU runs one of those, in the kernal's ROM, for a drive that is emulated
//          that way (drive.h), the whole routine is done at once, and the CPU goes on at its
//          end ($E1E7 : CLI, RTS). As VICE's traps, but with nothing changed in the ROM.
//
//      Memory is reached through tables of 256 byte pages, rebuilt when the banking
//      changes. A page that isn't plain memory (zero page, for the port, and the I/O at
//      $FDxx-$FFxx) has no table entry, and goes through _IORead / _IOWrite.
//
//      There are two tables for reading, with the ROM selected and without, as BASIC goes
//      from one to the other for every byte of a program : $FF3E and $FF3F only change which
//      is used. The CPU keeps that one in a local, and looks again after any write to I/O.
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdlib.h>
#include <string.h>
#include <stdlib.h>
#include <string.h>
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif
#include "common_module.h"
#include "ted.h"
#include "drive.h"
#include "tape.h"
#include "plus4_module_local.h"
#include "cpu7501.h"

// The computer's own 64K, which is all the TED can see.
static uint8_t ram[0x10000 + 0x800];                                                // (+2K : the TED may fetch past the end.)
static uint8_t *hannesRAM = NULL;                                                   // Banks 0-2, if fitted
static bool hannesFitted;
// $FD16, the Hannes register : the bank (3 is the stock RAM), and whether the bank starts at $4000
// or at $1000.
static uint8_t hannesBank = 3,hannesRegister;
static bool hannesFrom4000;
// A pointer for each of the 256 pages, so most reads and writes are just an array access. NULL is a
// page that needs looking at : the port, or the I/O. There is a table for RAM and one for ROM, as
// BASIC goes between them for every byte it reads.
static const uint8_t *readPages[2][256];                                            // RAM, and ROM where there is some
static const uint8_t **readPage = readPages[1];                                     // The one in use
static uint8_t *writePage[256];
static uint8_t emptyROM[0x4000];                                                    // An empty slot reads $FF

// Slot 0 is BASIC and the kernal, 1 the function ROMs, and 2 and 3 the cartridge's. Each has 16K at
// $8000 (low) and 16K at $C000 (high).
static const uint8_t *lowROM[4],*highROM[4];                                        // The slots' halves
static const uint8_t *kernalROM;
MCHCARTRIDGE _mchCartridge;
static uint8_t cartridgeBank;                                                       // $FDFE
static bool romSelected;
static uint8_t romLatch;                                                            // $FDD0-$FDDF's address bits
static uint8_t portDirection,portData;                                              // The 7501's port
static uint8_t userPort;                                                            // $FD10's 6529
uint8_t _mchKeyboardLatch;                                                          // $FD30's 6529
static uint8_t acia[4];                                                             // (A place holder : no serial yet.)
// The time : the CPU's count of cycles when the line started, the fast clock's then, and the fast
// clock's when the IRQ line last changed.
uint64_t _mchLineStart,_mchLineTime,_mchIRQTime;

/**
 * @brief      The RAM the CPU sees at a page : the Hannes bank, or the stock 64K.
 */
static uint8_t *_RAMPage(int page) {
    // Below where the bank starts is always the stock RAM, so the stack and zero page stay put.
    if (hannesFitted && hannesBank != 3 && page >= (hannesFrom4000 ? 0x40 : 0x10)) {
        return hannesRAM + hannesBank * 0x10000 + page * 0x100;
    }
    return ram + page * 0x100;
}

/**
 * @brief      Rebuild the page tables, after the banking has changed.
 */
static void _Remap(void) {
    for (int page = 0;page < 256;page++) {
        uint8_t *r = _RAMPage(page);
        // Writes always go to RAM, whatever is being read.
        writePage[page] = r;
        readPages[0][page] = readPages[1][page] = r;
        if (page >= 0x80) {
            // $FC00-$FCFF is always the kernal's, as it has the code that changes the ROMs.
            if (page < 0xC0) readPages[1][page] = lowROM[romLatch & 3] + (page - 0x80) * 0x100;
            else if (page == 0xFC) readPages[1][page] = kernalROM + 0x3C00;
            else readPages[1][page] = highROM[(romLatch >> 2) & 3] + (page - 0xC0) * 0x100;
        }
    }
    // These pages need _IORead() and _IOWrite() : the port at 0 and 1, and the I/O. ($FExx is for a
    // disk drive's, not fitted.)
    for (int t = 0;t < 2;t++) readPages[t][0x00] = readPages[t][0xFD] = readPages[t][0xFE] = readPages[t][0xFF] = NULL;
    writePage[0x00] = writePage[0xFD] = writePage[0xFE] = writePage[0xFF] = NULL;
    readPage = readPages[romSelected ? 1 : 0];
}

/**
 * @brief      The cartridge slots' ROMs, from what is plugged in and a Magic Cart's bank.
 */
static void _MapCartridge(void) {
    #define ROM(p)  ((p) != NULL ? (p) : emptyROM)
    lowROM[2] = ROM(_mchCartridge.rom[0]);highROM[2] = ROM(_mchCartridge.rom[1]);
    lowROM[3] = ROM(_mchCartridge.rom[2]);highROM[3] = ROM(_mchCartridge.rom[3]);
    // A Magic Cart has many 16K banks, and the count is a power of 2.
    if (_mchCartridge.banks != NULL) lowROM[2] = _mchCartridge.banks + (cartridgeBank & (_mchCartridge.bankCount - 1)) * 0x4000;
}

/**
 * @brief      Reset : the banking and the I/O. The RAM is as it was.
 */
void _MCHMemoryReset(void) {
    // ROM is seen, and slot 0 of it, so the kernal's reset routine is.
    romSelected = true;romLatch = 0;cartridgeBank = 0;
    // The stock RAM, until a program asks for another bank.
    hannesBank = 3;hannesFrom4000 = true;hannesRegister = 0xFF;
    portDirection = portData = 0;
    userPort = 0xFF;_mchKeyboardLatch = 0xFF;
    memset(acia,0,sizeof(acia));
    _MapCartridge();
    _Remap();
    TAPMotor(false,_mchLineTime);
}

/**
 * @brief      Power on : the memory, its ROMs and its switches.
 */
void _MCHMemoryPowerOn(const MCHROMS *roms,const MCHCONFIG *config) {
    memset(emptyROM,0xFF,sizeof(emptyROM));
    kernalROM = config->pal ? roms->kernalPAL : roms->kernalNTSC;
    lowROM[0] = ROM(roms->basic);lowROM[1] = ROM(roms->functionLow);
    highROM[0] = kernalROM;highROM[1] = ROM(roms->functionHigh);

    for (int i = 0;i < 0x10000;i++) ram[i] = (i & 0x40) ? 0xFF : 0x00;               // (The RAM's power on pattern.)
    hannesFitted = config->hannes;
    // It is only taken once, and kept, as the board hasn't much to spare.
    if (hannesFitted && hannesRAM == NULL) {
        hannesRAM = malloc(3 * 0x10000);
        if (hannesRAM == NULL) ERROR("No memory for the 256K");
    }
    if (hannesFitted) memset(hannesRAM,0,3 * 0x10000);
    _MCHMemoryReset();
}

/**
 * @brief      What the TED fetches : RAM (the stock 64K), or the ROM banked in.
 */
const uint8_t *MCHVideoMemory(uint16_t address,bool rom) {
    // Below $8000 is always RAM.
    if (rom && address >= 0x8000) {
        if (address < 0xC000) return lowROM[romLatch & 3] + (address & 0x3FFF);
        if ((address & 0xFF00) == 0xFC00) return kernalROM + (address & 0x3FFF);
        return highROM[(romLatch >> 2) & 3] + (address & 0x3FFF);
    }
    return ram + address;
}

/**
 * @brief      Fast cycles into the raster line, from the CPU's count. (The TED is brought up
 *             to it.)
 */
static int _Tick(uint64_t cycles) {
    return _MCHSync(cycles);
}

/**
 * @brief      Was the IRQ line pulled 2 fast cycles ago, so the CPU sees it now ?
 */
static bool _IRQReady(uint64_t cycles) {
    int tick = _MCHSync(cycles);
    return _mchLineTime + tick >= _mchIRQTime + 2;
}

/**
 * @brief      The 7501's port : a line that isn't driven reads high. The serial bus's lines
 *             are low if the CPU or a drive pulls them low.
 */
static uint8_t _PortRead(uint16_t address,uint64_t cycles) {
    // 0 is the port's direction register : 1 is an output.
    if (address == 0) return portDirection;
    int tick = _Tick(cycles);                                                       // (First : it may start a line.)
    uint64_t now = _mchLineTime + tick;
    // Only the bits that are outputs drive their line.
    uint8_t output = portData & portDirection;
    bool clock,data;
    DRVBusRead(&clock,&data,now);                                                   // (True : a drive pulls it low.)
    // Start with nothing on the lines, and bits 0-3 high.
    uint8_t input = 0x0F;
    // Bit 7 is DATA in, bit 6 CLOCK in : each is high if neither end pulls it low.
    if (!(output & 0x01) && !data) input |= 0x80;
    if (!(output & 0x02) && !clock) input |= 0x40;
    // Bit 4 is the tape's signal.
    if (TAPRead(now)) input |= 0x10;
    // Inputs are what is on the lines, and outputs what was written. Bit 5 isn't there.
    return ((input & ~portDirection) | output) & 0xDF;
}

/**
 * @brief      Write the 7501's port. The serial bus and the tape's motor are told, with the
 *             time.
 *
 * @param[in]  address  0 for the directions, 1 for the data
 * @param[in]  value    What is written
 * @param[in]  cycles   The CPU's count
 */
static void _PortWrite(uint16_t address,uint8_t value,uint64_t cycles) {
    if (address == 0) portDirection = value & 0xDF;
    else portData = value;
    int tick = _Tick(cycles);                                                       // (First : it may start a line.)
    uint64_t now = _mchLineTime + tick;
    uint8_t output = portData & portDirection;
    // Bits 2, 1 and 0 are ATN, CLOCK and DATA out. They go through an inverter, so a 1 pulls the
    // line low.
    DRVBusWrite((output & 0x04) != 0,(output & 0x02) != 0,(output & 0x01) != 0,now);
    // Bit 3 low turns the motor.
    TAPMotor((portDirection & 0x08) && !(portData & 0x08),now);
}

/**
 * @brief      A read that isn't plain memory.
 */
static uint8_t _IORead(uint16_t address,uint64_t cycles) {
    switch (address >> 8) {
        case 0x00:
            return address < 2 ? _PortRead(address,cycles) : ram[address];
        case 0xFD:
            switch (address & 0xF0) {
                case 0x00:                                                          // ACIA : transmitter empty
                    return (address & 3) == 1 ? 0x10 : acia[address & 3];
                case 0x10:
                    // The user port's 6529, unless the Hannes register is there instead.
                    if (hannesFitted && (address & 0x0F) == 6) return hannesRegister;
                    // The tape's PLAY button is on bit 2, low if it is pressed.
                    return TAPPlayPressed() ? (userPort & ~0x04) : userPort;
                case 0x30:
                    return _mchKeyboardLatch;
            }
            // Nothing is there : what is left on the bus is the high byte of the address.
            return address >> 8;
        case 0xFE:
            return address >> 8;
        default:                                                                    // $FFxx
            // The TED has to be brought up to now first, as its registers change as it goes.
            if (address < 0xFF20) return TEDRead(address & 0x1F,_Tick(cycles));
            // $FF20-$FFFF is ROM or RAM, as the pages below are.
            if (romSelected) return highROM[(romLatch >> 2) & 3][address & 0x3FFF];
            return _RAMPage(0xFF)[address & 0xFF];
    }
}

/**
 * @brief      A write that isn't plain memory.
 */
static void _IOWrite(uint16_t address,uint8_t value,uint64_t cycles) {
    switch (address >> 8) {
        case 0x00:
            // The rest of page 0 is plain RAM, and only gets here from an absolute address.
            if (address < 2) _PortWrite(address,value,cycles);
            else ram[address] = value;
            break;
        case 0xFD:
            switch (address & 0xF0) {
                case 0x00:
                    acia[address & 3] = value;
                    break;
                case 0x10:
                    if (hannesFitted && (address & 0x0F) == 6) {                     // The Hannes 256K
                        // Bits 0-1 the bank, bit 7 where it starts. The others read as 1.
                        hannesBank = value & 3;
                        hannesFrom4000 = (value & 0x80) != 0;
                        hannesRegister = value | 0x7C;
                        _Remap();
                    } else {
                        userPort = value;
                    }
                    break;
                case 0x30:
                    // What is written here chooses the rows that the TED's keyboard latch reads.
                    _mchKeyboardLatch = value;
                    break;
                case 0xD0:                                                          // The ROM latch
                    // It is the address that matters, not what is written : bits 0-1 the low slot,
                    // and 2-3 the high.
                    romLatch = address & 0x0F;
                    _Remap();
                    break;
                case 0xF0:                                                          // A Magic Cart's bank
                    if (address == 0xFDFE && _mchCartridge.banks != NULL) {
                        cartridgeBank = value;
                        _MapCartridge();
                        _Remap();
                    }
                    break;
            }
            break;
        case 0xFE:
            break;
        default:                                                                    // $FFxx
            if (address < 0xFF20) {
                TEDWrite(address & 0x1F,value,_Tick(cycles));
            } else if (address == 0xFF3E || address == 0xFF3F) {
                // Writing anything to $FF3E shows the ROM, and to $FF3F the RAM.
                romSelected = (address == 0xFF3E);
                TEDSetROM(romSelected);
                // (Nothing is rebuilt : just the other table.)
                readPage = readPages[romSelected ? 1 : 0];
            } else {
                _RAMPage(0xFF)[address & 0xFF] = value;
            }
            break;
    }
}

/**
 * @brief      What the CPU would read, without the read changing anything. For the debugger,
 *             and the tests.
 *
 * @param[in]  address  The address
 *
 * @return     What is there. $FF for I/O that can't be looked at.
 */
uint8_t MCHPeek(uint16_t address) {
    if (readPage[address >> 8] != NULL) return readPage[address >> 8][address & 0xFF];
    if (address < 0x100) return address == 0 ? portDirection : (address == 1 ? (portData & portDirection) : ram[address]);
    if (address >= 0xFF00 && address < 0xFF20) return TEDRead(address & 0x1F,ted.timerTick); // (Where it is in the line.)
    if (address >= 0xFF20) return romSelected ? highROM[(romLatch >> 2) & 3][address & 0x3FFF] : _RAMPage(0xFF)[address & 0xFF];
    return 0xFF;
}

/**
 * @brief      Put a byte in the RAM the CPU sees, even if ROM is in front of it or it is the
 *             I/O's.
 *
 * @param[in]  address  The address
 * @param[in]  value    The byte
 */
void MCHPoke(uint16_t address,uint8_t value) {
    _RAMPage(address >> 8)[address & 0xFF] = value;
}

/**
 * @brief      Write as the CPU would : to RAM, or to the I/O. Only while the CPU isn't
 *             running an instruction.
 *
 * @param[in]  address  The address
 * @param[in]  value    The byte
 */
void MCHWrite(uint16_t address,uint8_t value) {
    if (writePage[address >> 8] != NULL) writePage[address >> 8][address & 0xFF] = value;
    else _IOWrite(address,value,cpu.cycles);
}

/**
 * @brief      The banking, for the debugger.
 */
void MCHBanking(bool *rom,int *low,int *high) {
    *rom = romSelected;*low = romLatch & 3;*high = (romLatch >> 2) & 3;
}

/**
 * @brief      An SEI has run : if it starts one of the kernal's serial routines, for a drive
 *             done this way, do the routine.
 *
 * @param[in]  address  The SEI's
 * @param      a        A : the byte received, for $E252
 *
 * @return     true if it has been done : go on at $E1E7 with C clear, and N and Z from A.
 */
static bool _SerialTrap(uint16_t address,uint8_t *a) {
    // It must be the kernal's ROM at $E100, or this SEI is someone else's.
    if (readPage[0xE1] != kernalROM + 0x2100) return false;                         // (Not the kernal's ROM.)
    uint8_t status = 0;
    bool done = false;
    switch (address) {
        case 0xE16A:                                                                // LISTEN, TALK, and their ends :
        case 0xE177:                                                                // and secondary addresses. The
            done = DRVAttention(ram[0x95],&status);                                // byte is in BSOUR
            break;
        case 0xE181:                                                                // A byte sent
            done = DRVSend(ram[0x95],&status);
            break;
        case 0xE20C:                                                                // TKSA's wait for the drive to talk
            done = DRVTrapping();
            break;
        case 0xE252:                                                                // A byte received
            done = DRVReceive(a,&status);
            if (done) ram[0xA8] = *a;
            break;
    }
    // The kernal collects what went wrong in ST.
    if (done) ram[0x90] |= status;
    return done;
}

//
//      Quick tapes : the kernal reads a header or a file's data at $E74B, which turns on the
//      motor and calls $E364 to blank the screen. The SEI there is caught, and the block is
//      taken straight from the .tap. It goes on at $E8A9, where a block has been read. Programs
//      with loaders of their own don't come here.
//
#define TAPE_CALLER     (0xE75B)                                                    // The return address is this
#define TAPE_DONE       (0xE8A9)
#define MOST_BLOCK      (0x10001)

/**
 * @return     true if a block has been read : go on at TAPE_DONE, without the return address
 */
static bool _TapeTrap(uint8_t s) {
    const int back = ram[0x100 + (uint8_t)(s + 1)] | (ram[0x100 + (uint8_t)(s + 2)] << 8);
    if (readPage[0xE1] != kernalROM + 0x2100 || back != TAPE_CALLER || !TAPGetFast()) return false;
    const bool hasType = (ram[0x7B0] & 0x80) != 0;                                  // Its first byte isn't kept with the rest.
    const int start = ram[0x7C0] | (ram[0x7C1] << 8),size = 0x10000 - (ram[0x7C2] | (ram[0x7C3] << 8));
    #ifdef RUNTIME
    uint8_t *data = malloc(MOST_BLOCK);
    #else
    uint8_t *data = heap_caps_malloc(MOST_BLOCK,MALLOC_CAP_SPIRAM);
    #endif
    if (data == NULL) return false;
    const bool ok = TAPReadBlock(data,MOST_BLOCK,size + hasType) != 0;
    if (ok) {
        const uint8_t *from = data + hasType;
        const bool verify = (ram[0x93] & 0x80) != 0;
        bool same = true;
        for (int i = 0;i < size;i++) {
            const uint16_t at = start + i;
            uint8_t *page = writePage[at >> 8];
            if (page == NULL) continue;                                             // (The chips : a file that long isn't a program.)
            if (verify) same = same && page[at & 0xFF] == from[i]; else page[at & 0xFF] = from[i];
        }
        ram[0xB6] = start + size;ram[0xB7] = (start + size) >> 8;
        ram[0x3F5] = ram[0x3F6] = 0;
        ram[0xF8] = hasType ? data[0] : 0;
        ram[0xB1] = same ? 0 : 1;                                                   // How many were wrong
        // How long the kernal found the short waves to be : three quarters of one, and twice that for the
        // others. Some loaders work out their own time from it (Moon Buggy, Tom Thumb). The kernal counts
        // turns of a loop of 10 cycles for 16 waves, and divides by 4 ; with the screen off the CPU has 109
        // of each 114 cycles.
        const int count = TAPShortWave() * 4 / 10 * 109 / TED_CYCLES_LINE;
        ram[0x7B8] = count;ram[0x7B9] = count >> 8;
        ram[0x7BA] = ram[0x7BC] = count * 2;ram[0x7BB] = ram[0x7BD] = (count * 2) >> 8;
        ted.irqStatus |= TED_IRQ_RASTER;                                            // After a real load a frame's is always waiting,
                                                                                    // and some tapes start from it (UWOL)
        MCHUpdateIRQ();
    }
    free(data);
    return ok;
}

//
//      Quick Novaload : its loader reads a byte with a routine that waits for each fall of the
//      line, and has timer 2 say whether the wave was longer than the time in X and Y. When it
//      gets to the first wait it is given the whole byte, straight from the .tap, and goes on
//      where it would after the last. All the rest is still done by the loader itself : looking
//      for its files, their names and addresses, its checksums, and the count on the screen. So
//      a variant needs nothing more, and a wrong tape fails as it always did.
//
//      It is known by its code, all but the times and the colour it flashes, which are taken
//      from there. The bits come lowest first, and a 0 falling out of A says that it has 8.
//
#define NOVA_BEFORE     (17)                                                        // Its bytes before the first BIT
#define NOVA_FLASH      (NOVA_BEFORE - 10)                                          // What the border is EOR'd with,
#define NOVA_TIME_X     (NOVA_BEFORE - 5)                                           // and the time : these can be anything.
#define NOVA_TIME_Y     (NOVA_BEFORE - 3)
#define NOVA_DONE       (24)                                                        // After the BIT : where it keeps the byte

static bool _IsNovaload(uint16_t at) {
    static const uint8_t code[] = {
        0x48,0x98,0x48,0xAD,0x19,0xFF,0x49,0x7F,0x8D,0x19,0xFF,0xA2,0x8F,0xA0,0x01,0xA9,0x10, // PHA TYA PHA, flash, and the time
        0x24,0x01,0xF0,0xFC,0x24,0x01,0xD0,0xFC,                                    // Wait for high, then low
        0xAD,0x03,0xFF,0x8E,0x02,0xFF,0x8C,0x03,0xFF,                               // How long was that ? Start again
        0x0A,0x68,0xA8,0x68,0x6A,0xB0,0xD7,0x85                                     // The bit, and round again, or keep the byte
    };
    if (at < 0x200 + NOVA_BEFORE || at >= 0x8000 || ram[at + 2] != 0xF0) return false; // (Nearly always this)
    const uint8_t *from = ram + at - NOVA_BEFORE;
    for (int i = 0;i < (int)sizeof(code);i++)
        if (from[i] != code[i] && i != NOVA_FLASH && i != NOVA_TIME_X && i != NOVA_TIME_Y) return false;
    return true;
}

/**
 * @brief      BIT $01 has run : if it is Novaload's, do the rest of the byte.
 *
 * @param[in]  at      Its address
 * @param[in]  s       The stack pointer : Y is on the stack, and under it A, with the bits so far
 * @param[in]  time    The time in X and Y, in slow clocks
 * @param[out] a       A : the byte
 * @param[in]  cycles  The CPU's count
 *
 * @return     true if it has been done
 */
static bool _NovaloadTrap(uint16_t at,uint8_t s,int time,uint8_t *a,uint64_t cycles) {
    if (!TAPTurning() || !TAPGetFast() || !_IsNovaload(at)) return false;
    const uint64_t now = _mchLineTime + _Tick(cycles);
    uint8_t *kept = &ram[0x100 + (uint8_t)(s + 2)],flash = 0;
    while (true) {
        const uint32_t wave = TAPToNextFall(now);
        if (wave == 0) return false;                                                // The end : it waits for ever, as it would
        const bool isLast = (*kept & 1) == 0;
        const uint8_t value = (*kept >> 1) | (((time - (int)(wave / 2)) >> 8) & 0x80); // The timer's top bit, which is set once it is past 0
        if (isLast) { *a = value;break; }
        *kept = value;flash ^= ram[at - 10];
    }
    if (flash != 0) _IOWrite(0xFF19,_IORead(0xFF19,cycles) ^ flash,cycles);
    _IOWrite(0xFF02,time,cycles);_IOWrite(0xFF03,time >> 8,cycles);                 // It starts it again at each fall.
    return true;
}

//
//      The CPU, with memory reached through the tables.
//
#define CPU_LOCALS          const uint8_t **pages = readPage;
#define CPU_READ(a)         (pages[(a) >> 8] != NULL ? pages[(a) >> 8][(a) & 0xFF] : _IORead(a,CPU_CYCLES))
#define CPU_WRITE(a,d)      { uint8_t *_w = writePage[(a) >> 8];if (_w != NULL) _w[(a) & 0xFF] = (d); else { _IOWrite(a,d,CPU_CYCLES);pages = readPage; } }
#define CPU_READ_ZP(a)      ((a) < 2 ? _PortRead(a,CPU_CYCLES) : ram[a])
#define CPU_WRITE_ZP(a,d)   { if ((a) < 2) _PortWrite(a,d,CPU_CYCLES); else ram[a] = (d); }
#define CPU_READ_STACK(a)   (ram[a])
#define CPU_WRITE_STACK(a,d) { ram[a] = (d); }
#define CPU_WRITE_RMW(a,o,d) { uint8_t *_w = writePage[(a) >> 8];if (_w != NULL) _w[(a) & 0xFF] = (d);   \
                              else if ((a) >= 0x100) { _IOWrite(a,o,CPU_CYCLES);_IOWrite(a,d,CPU_CYCLES);pages = readPage; } else CPU_WRITE_ZP(a,d) }
#define CPU_IRQ_READY()     (_IRQReady(CPU_CYCLES))
#define CPU_SEI(address)    { if ((address) >= 0xE16A && (address) <= 0xE252 && _SerialTrap(address,&a)) { \
                                  pc = 0xE1E7;flagC = 0;flagN = flagZ = a; } \
                              else if ((address) == 0xE364 && _TapeTrap(s)) { pc = TAPE_DONE;s += 2; } }

#define CPU_BIT_PORT(address) { if (_NovaloadTrap(address,s,x | (y << 8),&a,CPU_CYCLES)) { \
                                  y = ram[0x100 + (uint8_t)(s + 1)];s += 2; \
                                  flagC = 0;flagN = flagZ = a;pc = (address) + NOVA_DONE; } }

#include "cpu7501_execute.h"
