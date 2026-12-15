// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      fastload.c
//      Purpose :   The fast loaders the drives know, as an SD2IEC does : their drive code is
//                  recognised, not run, and their protocol done here on the serial bus
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A program sends its code with M-W and starts it with M-E. The code is kept, and at the
//      M-E compared (by a checksum) with the loaders known :
//
//          ULoad Model 3       What the IEC editions of games use. Code $0500-$06A6.
//          Synergy             The Synergy demos' : Dream World, Future World, Xentrix's
//                              First. Code $0600-$0686, started at $0607.
//
//      The lines here are true when low.
//
//      ULOAD. The computer drives CLOCK, and
//      each change of it is a bit on DATA, lowest first : on receiving, a low DATA is a 1 ;
//      on sending, a high one is.
//
//          Idle        The drive holds CLOCK low until the computer pulls DATA low.
//          Command     3 bytes to the drive : one it ignores, and the first two letters of
//                      the file's name. Then CLOCK is held low while it is found.
//          Data        The file, a block (254 bytes) at a time. $AC is an escape : AC AC is
//                      an $AC, AC C3 the end of a block (CLOCK is held low until the next),
//                      AC FF the end of the file, and AC F7 an error.
//
//      SYNERGY. It replaces the kernal's LOAD : the file is opened as usual and its first two
//      bytes read, then the code is sent, and the drive sends the whole of it (the file last
//      opened) again, a sector at a time :
//
//          A status byte (1 good, 2 or more an error, which is the end of it), then the
//          sector's 256 : the next one's track (0 : this is the last) and sector (then, the
//          last byte used), and 254 bytes of the file.
//
//          Each byte : the computer pulls ATN low, and waits for DATA to go high : the drive is
//          ready. It lets ATN go, and reads the port four times : two bits each, the highest
//          first, CLOCK the higher, low for a 1. The 1541 times those by its clock ; here each
//          read gets the next two, as the computer makes just those four (after an SEI).
//
//      Nothing happens by itself : the state is brought up to date when the computer reads or
//      changes the bus.
//
// *******************************************************************************************
// *******************************************************************************************

#include "platform.h"
#include "drive.h"
#include "drive_private.h"

// ULoad's blocks, and the byte it uses to say something other than data.
#define ULOAD_BLOCK     (254)
#define ESCAPE          (0xAC)
#define FIND_TIME       (20000)                                                     // Fast cycles to find a file,
#define BLOCK_TIME      (4000)                                                      // and between blocks

#define SECTOR_DATA     (254)                                                       // Bytes of a file in a sector

enum { ULOAD,SYNERGY };
//
//      The loaders known : what the log calls each, where M-E starts it, where its code is and how
//      big, and the code's FNV-1a checksum.
//
static const struct { const char *name;uint16_t execute,start,size;uint32_t sum; } loaders[] = {
    { "ULoad Model 3",0x0500,0x0500,0x01A7,0x5C25EA64u },
    { "Synergy's loader",0x0607,0x0600,0x0087,0x64AA4C43u },
};

// How far the loader has got. ULoad's states are before Synergy's, which DRVBusWrite() uses.
enum { FAST_OFF,FAST_INIT,FAST_IDLE,FAST_COMMAND,FAST_BUSY,FAST_SEND,                // ULoad's
       SYN_WAIT,SYN_READY,SYN_SEND };                                               // Synergy's

// Where a program's code goes, so it can be recognised. Nothing here is ever run.
static uint8_t ram[0x800];                                                          // The drive's, for M-W
static int state = FAST_OFF;
static int unit;                                                                    // 0-3
static bool hostATN,hostClock,hostData;                                             // What the computer pulls low,
static bool driveClock,driveData;                                                   // and this does
static uint64_t busyUntil;
// ULoad's command, as it comes in, a bit at a time.
static uint8_t command[3];
static int bits;                                                                    // Received, or sent of the queue
// What is being sent : a block, which can be twice the size if it is all escapes.
static uint8_t queue[ULOAD_BLOCK * 2 + 8];static int queued;                        // To send
static bool fileEnd;                                                                // That is the last of it

/**
 * @brief      Forget any loader, and let go of the bus.
 */
void _DRVFastReset(void) {
    state = FAST_OFF;
    driveClock = driveData = false;
    hostATN = hostClock = hostData = false;
}

/**
 * @brief      M-W : keep what is sent to the drive's memory.
 *
 * @param[in]  address  Where it goes ; past the 2K there is, it is ignored
 * @param[in]  data     The bytes
 * @param[in]  count    How many
 */
void _DRVFastMemory(uint16_t address,const uint8_t *data,int count) {
    for (int i = 0;i < count;i++) if (address + i < (int)sizeof(ram)) ram[address + i] = data[i];
}

/**
 * @brief      Is a fast loader running ? They count the CPU's cycles, so it must be at its own
 *             speed.
 */
bool DRVFastLoading(void) {
    return state != FAST_OFF;
}

/**
 * @brief      Queue the next sector of the file, for Synergy's loader.
 */
static void _QueueSector(void) {
    int count = 0;
    bool last = false;
    memset(queue,0,3 + SECTOR_DATA);
    // The file's bytes. What is left of the sector stays 0.
    while (count < SECTOR_DATA && !last) {
        int b = _DRVFastByte(unit,&last);
        if (b >= 0) queue[3 + count++] = b;
    }
    // Then what goes before them : the status, and the link, as they would be on a disk.
    queue[0] = 1;
    queue[1] = last ? 0 : 1;                                                        // (Any track but 0.)
    queue[2] = last ? count + 1 : 0;
    queued = 3 + SECTOR_DATA;bits = 0;fileEnd = last;
}

/**
 * @brief      M-E : is it a loader that is known ? Then it is running from here on.
 *
 * @param[in]  drive    0-3
 * @param[in]  address  Where it starts
 */
/**
 * @brief      M-E : is it a loader that is known ? Then it is running from here on.
 *
 * @param[in]  drive    0-3
 * @param[in]  address  Where it starts
 *
 * @return     false if it isn't known : the log has its checksum, to add it by
 */
bool _DRVFastExecute(int drive,uint16_t address) {
    uint32_t sum = 0;
    for (unsigned l = 0;l < sizeof(loaders) / sizeof(loaders[0]);l++) {
        sum = 0x811C9DC5u;                                                          // (FNV-1a.)
        // The checksum of what would be this loader's code, if it is there.
        for (int i = 0;i < loaders[l].size;i++) sum = (sum ^ ram[loaders[l].start + i]) * 0x01000193u;
        if (address != loaders[l].execute || sum != loaders[l].sum) continue;
        LOG("Unit %d : %s",drive + 8,loaders[l].name);
        unit = drive;
        driveClock = driveData = false;
        // Synergy's sends the file that was opened last. If there isn't one it sends an error.
        if (l == SYNERGY) {
            fileEnd = false;bits = 0;queued = 1;
            queue[0] = 2;                                                           // (Header not found.)
            if (_DRVFastReopen(drive)) _QueueSector(); else fileEnd = true;
            state = SYN_WAIT;busyUntil = 0;
        } else {
            // ULoad waits for a command.
            state = FAST_INIT;
        }
        return true;
    }
    LOG("Unit %d : drive code at $%04X (%08X) isn't a fast loader an SD2IEC knows",drive + 8,address,(unsigned)sum);
    return false;
}

/**
 * @brief      Queue the next block of the file, with its escapes.
 */
static void _QueueBlock(void) {
    queued = bits = 0;
    bool last = false;
    // The bytes, with $AC sent twice so it isn't taken as an escape.
    for (int i = 0;i < ULOAD_BLOCK && !last;i++) {
        int b = _DRVFastByte(unit,&last);
        if (b < 0) { last = true;break; }
        queue[queued++] = b;
        if (b == ESCAPE) queue[queued++] = b;
    }
    // Then the escape that ends it.
    queue[queued++] = ESCAPE;
    queue[queued++] = last ? 0xFF : 0xC3;
    fileEnd = last;
}

/**
 * @brief      The command has come : find its file.
 */
/**
 * @brief      The command has come : find its file. It only gives two letters of the name, so
 *             the rest is a wildcard. If it isn't there an error is sent.
 */
static void _Find(void) {
    uint8_t name[3] = { command[1],command[2],'*' };
    if (_DRVFastOpen(unit,name,3)) { _QueueBlock();return; }
    static const uint8_t error[4] = { 0xFE,0xFE,ESCAPE,0xF7 };
    memcpy(queue,error,4);
    queued = 4;bits = 0;fileEnd = true;
}

/**
 * @brief      Do whatever can be done with the lines as they are.
 */
/**
 * @brief      Do whatever can be done with the lines as they are. Each state goes on to the
 *             next as soon as it can, so this goes round until one has to wait.
 *
 * @param[in]  now  The time, in fast clock cycles
 */
static void _Step(uint64_t now) {
    for (;;) {
        switch (state) {
            case FAST_OFF:
                return;
            case FAST_INIT:                                                         // The bus let go first
                if (hostClock || hostData) return;
                state = FAST_IDLE;driveClock = true;
                break;
            case FAST_IDLE:
                // The computer pulls DATA low to say it has something to send.
                if (!hostData) return;
                driveClock = false;
                state = FAST_COMMAND;bits = 0;
                break;
            case FAST_COMMAND:
                if (hostClock != ((bits & 1) == 0)) return;                         // Low for bits 0, 2, 4, 6
                // A bit comes in at the top, and the byte moves down : lowest first.
                command[bits >> 3] = (command[bits >> 3] >> 1) | (hostData ? 0x80 : 0);
                // 3 bytes is all of it.
                if (++bits < 24) break;
                driveClock = true;
                _Find();
                state = FAST_BUSY;busyUntil = now + FIND_TIME;
                break;
            // As if a disk were being read : the computer must see CLOCK low for a time.
            case FAST_BUSY:
                if (now < busyUntil) return;
                driveClock = driveData = false;
                state = FAST_SEND;
                break;
            case FAST_SEND:
                if (bits == queued * 8) {                                           // The block has gone
                    driveClock = true;
                    if (fileEnd) { state = FAST_IDLE;return; }
                    _QueueBlock();
                    state = FAST_BUSY;busyUntil = now + BLOCK_TIME;
                    return;
                }
                if (hostClock != ((bits & 1) != 0)) return;                         // High for bits 0, 2, 4, 6
                driveData = ((queue[bits >> 3] >> (bits & 7)) & 1) == 0;
                bits++;
                return;
            case SYN_WAIT:                                                          // ATN is answered once there is a
                driveClock = false;                                                 // byte : until then DATA is low
                driveData = hostATN;
                if (!hostATN || now < busyUntil) return;
                driveData = false;
                state = SYN_READY;
                return;
            case SYN_READY:
                if (hostATN) return;
                state = SYN_SEND;
                break;
            case SYN_SEND:                                                          // (_SynergyRead().)
                return;
        }
    }
}

/**
 * @brief      The port is read while Synergy's loader sends : the next two bits.
 */
/**
 * @brief      The port is read while Synergy's loader sends : put the next two bits on the
 *             lines.
 *
 * @param[in]  now  The time, in fast clock cycles
 */
static void _SynergyRead(uint64_t now) {
    // The highest pair first, CLOCK the higher of the two. A 1 is sent as a low line, which is
    // true here.
    int pair = queue[bits >> 3] >> (6 - (bits & 7));
    driveClock = (pair & 2) != 0;driveData = (pair & 1) != 0;
    bits += 2;
    // Not the end of a byte yet.
    if ((bits & 7) != 0) return;
    state = SYN_WAIT;
    // Not the end of the sector yet.
    if (bits < queued * 8) return;
    if (fileEnd) { state = FAST_OFF;return; }
    _QueueSector();
    busyUntil = now + BLOCK_TIME;
}

/**
 * @brief      The computer has changed what it pulls low. ATN is the end of ULoad ; Synergy's
 *             loader uses it.
 */
/**
 * @brief      The computer has changed what it pulls low.
 *
 * @param[in]  atn    ATN : true is low
 * @param[in]  clock  CLOCK
 * @param[in]  data   DATA
 * @param[in]  now    The time, in fast clock cycles
 */
void DRVBusWrite(bool atn,bool clock,bool data,uint64_t now) {
    // ATN is the end of ULoad, as the computer is starting an ordinary transfer. Synergy's loader
    // uses it for itself.
    if (atn && !hostATN && state != FAST_OFF && state < SYN_WAIT) {
        state = FAST_OFF;
        driveClock = driveData = false;
    }
    hostATN = atn;hostClock = clock;hostData = data;
    if (state != FAST_OFF) _Step(now);
}

/**
 * @brief      What the drive pulls low.
 */
/**
 * @brief      What the drive pulls low.
 *
 * @param      clock  Set to CLOCK : true is low
 * @param      data   and DATA
 * @param[in]  now    The time, in fast clock cycles
 */
void DRVBusRead(bool *clock,bool *data,uint64_t now) {
    if (state != FAST_OFF) _Step(now);
    if (state == SYN_SEND) {
        _SynergyRead(now);
        *clock = driveClock;*data = driveData;
        if (state == FAST_OFF) driveClock = driveData = false;                      // (That was the last of it.)
        return;
    }
    *clock = driveClock;*data = driveData;
}
