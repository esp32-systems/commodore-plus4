// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c264_memory.c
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
// *******************************************************************************************
// *******************************************************************************************

#include <stdlib.h>
#include <string.h>
#include "platform.h"
#include "ted.h"
#include "drive.h"
#include "tape.h"
#include "c264_private.h"

static uint8_t ram[0x10000 + 0x800];                                                // (+2K : the TED may fetch past the end.)
static uint8_t *hannesRAM = NULL;                                                   // Banks 0-2, if fitted
static bool hannesFitted;
static uint8_t hannesBank = 3,hannesRegister;
static bool hannesFrom4000;
static const uint8_t *readPage[256];
static uint8_t *writePage[256];
static uint8_t emptyROM[0x4000];                                                    // An empty slot reads $FF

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
uint64_t _mchLineStart,_mchLineTime,_mchIRQTime;

/**
 * @brief      The RAM the CPU sees at a page : the Hannes bank, or the stock 64K.
 */
static uint8_t *_RAMPage(int page) {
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
        readPage[page] = r;writePage[page] = r;
        if (romSelected && page >= 0x80) {
            if (page < 0xC0) readPage[page] = lowROM[romLatch & 3] + (page - 0x80) * 0x100;
            else if (page == 0xFC) readPage[page] = kernalROM + 0x3C00;
            else readPage[page] = highROM[(romLatch >> 2) & 3] + (page - 0xC0) * 0x100;
        }
    }
    readPage[0x00] = readPage[0xFD] = readPage[0xFE] = readPage[0xFF] = NULL;
    writePage[0x00] = writePage[0xFD] = writePage[0xFE] = writePage[0xFF] = NULL;
}

/**
 * @brief      The cartridge slots' ROMs, from what is plugged in and a Magic Cart's bank.
 */
static void _MapCartridge(void) {
    #define ROM(p)  ((p) != NULL ? (p) : emptyROM)
    lowROM[2] = ROM(_mchCartridge.rom[0]);highROM[2] = ROM(_mchCartridge.rom[1]);
    lowROM[3] = ROM(_mchCartridge.rom[2]);highROM[3] = ROM(_mchCartridge.rom[3]);
    if (_mchCartridge.banks != NULL) lowROM[2] = _mchCartridge.banks + (cartridgeBank & (_mchCartridge.bankCount - 1)) * 0x4000;
}

/**
 * @brief      Reset : the banking and the I/O. The RAM is as it was.
 */
void _MCHMemoryReset(void) {
    romSelected = true;romLatch = 0;cartridgeBank = 0;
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
    if (address == 0) return portDirection;
    int tick = _Tick(cycles);                                                       // (First : it may start a line.)
    uint64_t now = _mchLineTime + tick;
    uint8_t output = portData & portDirection;
    bool clock,data;
    DRVBusRead(&clock,&data,now);                                                   // (True : a drive pulls it low.)
    uint8_t input = 0x0F;
    if (!(output & 0x01) && !data) input |= 0x80;
    if (!(output & 0x02) && !clock) input |= 0x40;
    if (TAPRead(now)) input |= 0x10;
    return ((input & ~portDirection) | output) & 0xDF;
}

static void _PortWrite(uint16_t address,uint8_t value,uint64_t cycles) {
    if (address == 0) portDirection = value & 0xDF;
    else portData = value;
    int tick = _Tick(cycles);                                                       // (First : it may start a line.)
    uint64_t now = _mchLineTime + tick;
    uint8_t output = portData & portDirection;
    DRVBusWrite((output & 0x04) != 0,(output & 0x02) != 0,(output & 0x01) != 0,now);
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
                    if (hannesFitted && (address & 0x0F) == 6) return hannesRegister;
                    return TAPPlayPressed() ? (userPort & ~0x04) : userPort;
                case 0x30:
                    return _mchKeyboardLatch;
            }
            return address >> 8;
        case 0xFE:
            return address >> 8;
        default:                                                                    // $FFxx
            if (address < 0xFF20) return TEDRead(address & 0x1F,_Tick(cycles));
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
                        hannesBank = value & 3;
                        hannesFrom4000 = (value & 0x80) != 0;
                        hannesRegister = value | 0x7C;
                        _Remap();
                    } else {
                        userPort = value;
                    }
                    break;
                case 0x30:
                    _mchKeyboardLatch = value;
                    break;
                case 0xD0:                                                          // The ROM latch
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
                romSelected = (address == 0xFF3E);
                TEDSetROM(romSelected);
                _Remap();
            } else {
                _RAMPage(0xFF)[address & 0xFF] = value;
            }
            break;
    }
}

uint8_t MCHPeek(uint16_t address) {
    if (readPage[address >> 8] != NULL) return readPage[address >> 8][address & 0xFF];
    if (address < 0x100) return address == 0 ? portDirection : (address == 1 ? (portData & portDirection) : ram[address]);
    if (address >= 0xFF00 && address < 0xFF20) return ted.reg[address & 0x1F];
    if (address >= 0xFF20) return romSelected ? highROM[(romLatch >> 2) & 3][address & 0x3FFF] : _RAMPage(0xFF)[address & 0xFF];
    return 0xFF;
}

void MCHPoke(uint16_t address,uint8_t value) {
    _RAMPage(address >> 8)[address & 0xFF] = value;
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
    if (done) ram[0x90] |= status;
    return done;
}

//
//      The CPU, with memory reached through the tables.
//
#define CPU_READ(a)         (readPage[(a) >> 8] != NULL ? readPage[(a) >> 8][(a) & 0xFF] : _IORead(a,CPU_CYCLES))
#define CPU_WRITE(a,d)      { uint8_t *_w = writePage[(a) >> 8];if (_w != NULL) _w[(a) & 0xFF] = (d); else _IOWrite(a,d,CPU_CYCLES); }
#define CPU_READ_ZP(a)      ((a) < 2 ? _PortRead(a,CPU_CYCLES) : ram[a])
#define CPU_WRITE_ZP(a,d)   { if ((a) < 2) _PortWrite(a,d,CPU_CYCLES); else ram[a] = (d); }
#define CPU_READ_STACK(a)   (ram[a])
#define CPU_WRITE_STACK(a,d) { ram[a] = (d); }
#define CPU_WRITE_RMW(a,o,d) { uint8_t *_w = writePage[(a) >> 8];if (_w != NULL) _w[(a) & 0xFF] = (d);   \
                              else if ((a) >= 0x100) { _IOWrite(a,o,CPU_CYCLES);_IOWrite(a,d,CPU_CYCLES); } else CPU_WRITE_ZP(a,d) }
#define CPU_IRQ_READY()     (_IRQReady(CPU_CYCLES))
#define CPU_SEI(address)    { if ((address) >= 0xE16A && (address) <= 0xE252 && _SerialTrap(address,&a)) { \
                                  pc = 0xE1E7;flagC = 0;flagN = flagZ = a; } }

#include "cpu7501_execute.h"
