// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      tape.c
//      Purpose :   The datasette (a 1531), playing .tap files
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A .tap has a 20 byte header ("C16-TAPE-RAW", or "C64-TAPE-RAW" ; the version at 12,
//      the machine at 13 and PAL or NTSC at 14), then a byte for each pulse : its length in
//      eights of the machine's slow clock. A zero is a long one : in version 0 of no length
//      given, after that with its length in clocks in the next three bytes, low first.
//
//          Versions 0 and 1    A byte is a whole wave : low for half of it, then high
//          Version 2           A byte is half a wave
//
//      The Plus/4's slow clock is half its fast one, which the times here are in : so a
//      version 1 byte is two halves of 8 fast cycles a unit, and a version 2 byte one half of
//      16. C64 tapes are scaled from that machine's clock. (As VICE's datasette.c.)
//
//      The line is worked out when the CPU reads it : the halves that have gone by since the
//      last read are stepped over. The file is read as it plays.
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdlib.h>
#include <string.h>
#include "storage_module.h"
#include "files_module.h"
#include "ted.h"
#include "tape.h"
#include "cbmtape.h"

// A .tap has 20 bytes before its pulses : what it is, the version, the machine and the video.
#define HEADER          (20)
#define ZERO_GAP        (20000)                                                     // Version 0's zero, in units of slow clocks
#define MOTOR_START     (TED_HZ_PAL / 30)                                           // The motor getting up to speed

// The file, kept open while the tape is in.
static STGFILE *tape = NULL;
static char tapeName[STG_MAX_PATH] = "";
static long size,position;                                                          // Of the pulses ; the next one
static int version;
static uint32_t clockHz;                                                            // The clock its lengths are in
static bool playing = false,motor = false;
static bool level = true;                                                           // The read line
static uint64_t flipAt = 0;                                                         // When it next changes
static uint32_t secondHalf = 0;                                                     // Version 1 : the half still to come
static uint32_t halves[2] = { 0,0 };                                                // The last low half, and the last high one
static uint64_t stoppedWith = 0;                                                    // What was left of a half when stopped

/**
 * @brief      The next half wave's length, in fast clock cycles.
 *
 * @return     0 at the end of the tape
 */
static uint32_t _NextHalf(void) {
    if (secondHalf != 0) {
        uint32_t half = secondHalf;
        secondHalf = 0;
        return half;
    }
    // A byte is a pulse : its length, in eighths of the clock.
    int c = (position < size) ? STGGetByte(tape) : -1;
    if (c == -1) return 0;
    position++;
    uint32_t clocks = c * 8;
    // 0 is one too long for a byte. Version 0 doesn't say how long, and the others have it in 3
    // bytes.
    if (c == 0) {
        clocks = ZERO_GAP;
        if (version > 0) {
            int a = STGGetByte(tape),b = STGGetByte(tape),d = STGGetByte(tape);
            if (d == -1) return 0;
            position += 3;
            clocks = a | (b << 8) | (d << 16);
        }
    }
    // A C64's tape was timed by the C64's clock, so change it to this one's.
    if (clockHz != 0) clocks = (uint32_t)((uint64_t)clocks * (TED_HZ_PAL / 2) / clockHz);
    // (A pulse of nothing would never end.)
    if (clocks < 8) clocks = 8;
    // Version 2 has each half wave, and the others a whole one. The answer is in fast cycles, two to
    // a clock.
    if (version == 2) return clocks * 2;
    secondHalf = clocks;                                                            // (A whole wave : half of twice it.)
    return clocks;
}

/**
 * @brief      Start or stop the tape moving, keeping its place in the wave.
 */
static void _Moving(bool was,bool now,uint64_t time) {
    if (was == now) return;
    if (now) {
        // It starts again from where it was in the wave, once the motor is up to speed.
        flipAt = time + MOTOR_START + stoppedWith;
    } else {
        stoppedWith = flipAt > time ? flipAt - time : 0;
        // (Nonsense, so start afresh.)
        if (stoppedWith > (1 << 26)) stoppedWith = 0;
    }
}

/**
 * @brief      Is the tape moving ?
 *
 * @return     true if PLAY is pressed, the motor is on, and there is a tape in
 */
bool TAPTurning(void) {
    return playing && motor && tape != NULL;
}

static bool fast = true;
void TAPSetFast(int on) { fast = on != 0; }
int TAPGetFast(void) { return fast; }

//
//      The kernal turns the motor on when PLAY is pressed, though nothing is loading. If it all
//      went flat out then, the tape would be over in seconds. So it only does if the line is
//      being read.
//
#define ENOUGH_READS    (50)                                                        // In a frame. The kernal's own interrupt has a few
static int reads = 0;
static bool wanted = false;
void TAPFrame(void) { wanted = reads >= ENOUGH_READS;reads = 0; }
bool TAPIsWanted(void) { return wanted && TAPTurning(); }

/**
 * @brief      The read line.
 */
bool TAPRead(uint64_t now) {
    reads++;
    // A tape that isn't moving has a high line.
    if (!TAPTurning()) return true;
    // Flip the line for each half wave that has ended since last time.
    while (flipAt <= now) {
        uint32_t half = _NextHalf();
        if (half == 0) {                                                            // The end : the buttons pop up
            LOG("The tape has ended");
            playing = false;
            return true;
        }
        level = !level;
        halves[level] = half;
        flipAt += half;
    }
    return level;
}

/**
 * @brief      Go on to the start of the next wave at once : for a loader that times each from
 *             one fall of the line to the next.
 *
 * @param[in]  now  The time, in fast clock cycles. The line has just fallen, at this time
 *
 * @return     The length of the wave that it was in, in fast clock cycles, or 0 at the end of
 *             the tape, or if it isn't moving
 */
uint32_t TAPToNextFall(uint64_t now) {
    TAPRead(now);                                                                   // (This may be the end.)
    if (!TAPTurning()) return 0;
    if (!level) {
        const uint32_t high = _NextHalf();
        if (high == 0) return 0;
        halves[1] = high;level = true;
    }
    const uint32_t length = halves[0] + halves[1],low = _NextHalf();
    // The last wave : the line stays high, and the next look at it finds the end.
    flipAt = now + low;
    if (low != 0) { halves[0] = low;level = false; }
    return length;
}

/**
 * @brief      The computer turns the motor on or off.
 *
 * @param[in]  on   On
 * @param[in]  now  The time, in fast clock cycles
 */
void TAPMotor(bool on,uint64_t now) {
    if (on == motor) return;
    bool was = TAPTurning();
    // Bring it up to now first. That can get to the end of the tape, so see again if it is still
    // turning.
    if (was) TAPRead(now);
    was = TAPTurning();
    motor = on;
    _Moving(was,TAPTurning(),now);
}

/**
 * @brief      Press PLAY, or STOP.
 *
 * @param[in]  pressed  PLAY (or STOP). It does nothing with no tape in.
 */
void TAPPlay(bool pressed) {
    bool was = TAPTurning();
    playing = pressed && tape != NULL;
    _Moving(was,TAPTurning(),MCHTime());
}

/**
 * @brief      Is PLAY pressed ? The computer can see this.
 *
 * @return     true if it is
 */
bool TAPPlayPressed(void) {
    return playing;
}

static int32_t _NextWave(void) {
    const uint32_t a = _NextHalf(),b = (a == 0) ? 0 : _NextHalf();
    return (b == 0) ? 0 : a + b;
}
int TAPShortWave(void) { return CBTShortWave(); }
static long _Tell(void) { return position; }
static void _Seek(long at) { STGSeek(tape,HEADER + at);position = at;secondHalf = 0; }

/**
 * @brief      Read the kernal's next block of this size at once, passing over any others.
 *
 * @param[out] to      Where to
 * @param[in]  most    How much room there is
 * @param[in]  wanted  How many bytes it has
 *
 * @return     How many bytes, or 0 if there isn't one, and the tape is where it was
 */
int TAPReadBlock(uint8_t *to,int most,int wanted) {
    static const CBMTAPE waves = { _NextWave,_Tell,_Seek,145,290,550 };             // They are 1 : 2 : 4.
    if (tape == NULL || !playing) return 0;
    STGLoading();
    const long was = position;
    int count;
    secondHalf = 0;
    do count = CBTReadBlock(&waves,to,most); while (count != 0 && count != wanted);
    if (count == 0) { _Seek(was);return 0; }
    // Whole waves have gone, and each starts by going low : so the line is high now, as a loader that times
    // from one fall to the next needs (Novaload).
    level = true;
    stoppedWith = 0;flipAt = MCHTime() + MOTOR_START;
    return count;
}

/**
 * @brief      Rewind to the start, and stop.
 */
void TAPRewind(void) {
    if (tape == NULL) return;
    TAPPlay(false);
    STGSeek(tape,HEADER);
    position = 0;secondHalf = 0;stoppedWith = 0;level = true;
}

/**
 * @brief      How far through the tape it is.
 *
 * @return     0 to 100
 */
int TAPPosition(void) {
    return (tape == NULL || size == 0) ? 0 : (int)((int64_t)position * 100 / size);
}

/**
 * @brief      The tape that is in.
 *
 * @return     Its file's name ; "" for none
 */
const char *TAPName(void) {
    return tapeName;
}

/**
 * @brief      The machine has been powered on : time starts again. The tape stays where it
 *             is, stopped.
 */
void TAPReset(void) {
    playing = motor = false;
    flipAt = 0;stoppedWith = 0;
}

/**
 * @brief      Put a tape in, or take it out.
 *
 * @param[in]  name  The .tap ; NULL or "" for none
 *
 * @return     false if it isn't one (then there is no tape in).
 */
bool TAPInsert(const char *name) {
    static const uint32_t hz[4] = { 985248,1022730,1022730,1023440 };               // The C64's : PAL NTSC NTSC PAL-N
    TAPPlay(false);
    if (tape != NULL) STGClose(tape);
    tape = NULL;tapeName[0] = '\0';
    if (name == NULL || name[0] == '\0') return true;
    uint8_t header[HEADER];
    tape = STGOpen(name,"r");
    if (tape == NULL) { LOG("Can't read %s",name);return false; }
    // Both names are used, for either machine's tapes.
    if (STGRead(tape,header,HEADER) != HEADER || header[12] > 2 ||
            (memcmp(header,"C16-TAPE-RAW",12) != 0 && memcmp(header,"C64-TAPE-RAW",12) != 0)) {
        LOG("%s isn't a .tap",name);
        STGClose(tape);
        tape = NULL;
        return false;
    }
    version = header[12];
    // Byte 13 is the machine (2 is a C16 or Plus/4, whose clock this is), and byte 14 its video.
    clockHz = (header[13] == 2) ? 0 : hz[header[14] & 3];
    // The size is taken from the file, as the header's is often wrong.
    size = STGSize(tape) - HEADER;
    snprintf(tapeName,sizeof(tapeName),"%s",name);
    TAPRewind();
    LOG("Tape %s : version %d, %ld bytes",name,version,size);
    return true;
}
