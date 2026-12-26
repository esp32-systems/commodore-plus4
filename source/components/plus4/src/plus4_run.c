// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      plus4_run.c
//      Purpose :   Runs the machine in real time, or faster, and the turbo CPU
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The next frame is due when it should be from the first, so it doesn't drift. If it is very late it starts again
//      from now. While a program is being started, or a tape turns, it runs as fast as it can, silently.
//
//      The turbo CPU has as many times its own speed as there is time for. How long a frame takes is looked at every
//      few frames, and the speed changed in proportion. As some of that time isn't the CPU's that is never quite
//      enough, so it gets there in a few steps, without going past.
//

#include <stdio.h>
#include <string.h>
#include "common_module.h"
#include "sound_module.h"
#include "storage_module.h"
#include "ted.h"
#include "tape.h"
#include "cpu7501.h"
#include "plus4_module_local.h"
#include "commit.h"                                                                 // BUILD_COMMIT (made by the build)

#define VERY_LATE       (200000)                                                    // Microseconds
#define TURBO_FRAMES    (5)                                                         // Frames between looks at the speed
#define TURBO_PERCENT   (90)                                                        // How much of a frame's time to use
#define TURBO_MOST      (64)                                                        // The most times its own speed
#define TURBO_FLAT_OUT  (8)                                                         // What it is flat out, always the same

static int speed = 1;
static bool turboCPU = false;
static bool paused = false,atBreakpoint = false;
static uint32_t framesLeft = 0;                                                     // Paused, but run these first
static uint64_t nextTime = 0;                                                       // When the next is due
static MCHSTATISTICS statistics;
static FILE *recording = NULL;
static uint32_t recorded = 0;                                                       // Samples

static bool _FlatOut(void) { return speed == 0 || MCHStarting() || (TAPIsWanted() && TAPGetFast()); }

void MCHStartClock(void) {
    SNDMute((paused && framesLeft == 0) || _FlatOut());
    nextTime = COMClockMicroseconds();
}

void MCHSetSpeed(int times) {
    speed = (times < 0) ? 0 : (times > MCH_MAX_SPEED) ? MCH_MAX_SPEED : times;
    MCHStartClock();
}

int MCHSpeed(void) { return speed; }
void MCHSetTurboCPU(bool on) { turboCPU = on; }
bool MCHTurboCPU(void) { return turboCPU; }
void MCHPause(bool on) { paused = on;framesLeft = 0;MCHStartClock(); }
bool MCHPaused(void) { return paused; }
void MCHRunFrames(uint32_t frames) { paused = true;framesLeft = frames;MCHStartClock(); }
uint32_t MCHFramesLeft(void) { return framesLeft; }
bool MCHAtBreakpoint(void) { return atBreakpoint; }
const MCHSTATISTICS *MCHStatistics(void) { statistics.cycles = cpu.cycles;return &statistics; }
const char *MCHBuildCommit(void) { return BUILD_COMMIT; }

/**
 * @brief      Set the CPU's speed for the next frame.
 *
 * @param[in]  took       Microseconds this frame took
 * @param[in]  frameTime  and how long there is for one
 */
static void _Turbo(int took,int frameTime) {
    static int times = 1,total = 0,count = 0;
    if (turboCPU && speed == 0) { MCHSetTurbo(TURBO_FLAT_OUT);return; }
    if (!turboCPU || _FlatOut()) {                                                  // Not wanted, or not now : work up from
        times = 1;total = count = 0;                                                // normal speed the next time.
        MCHSetTurbo(1);
        return;
    }
    if (MCHTurbo() != times) {                                                      // The machine is at its own speed for a tape :
        total = count = 0;                                                          // this frame says nothing.
        MCHSetTurbo(times);
        return;
    }
    total += took;count++;
    if (count < TURBO_FRAMES && took < frameTime) return;                           // (At once if it is too slow.)
    const int target = frameTime * TURBO_PERCENT / 100,average = (total / count < 1) ? 1 : total / count;
    int next = (int)((int64_t)times * target / average);
    if (next == times && average < target * 9 / 10) next++;                         // (Rounded down to what it was.)
    times = (next > TURBO_MOST) ? TURBO_MOST : (next < 1) ? 1 : next;
    total = count = 0;
    MCHSetTurbo(times);
}

// *******************************************************************************************
//
//                                    Recording the sound
//
// *******************************************************************************************

static void _Put32(uint8_t *p,uint32_t v) { p[0] = v;p[1] = v >> 8;p[2] = v >> 16;p[3] = v >> 24; }

/**
 * @brief      A .wav's header : 16 bit, mono. It is written at the start, to leave room, and again at the end,
 *             when the sizes are known.
 */
static void _Header(uint32_t samples) {
    uint8_t h[44] = "RIFF";
    const uint32_t rate = SNDGetSampleFrequency();
    memcpy(h + 8,"WAVEfmt ",8);memcpy(h + 36,"data",4);
    _Put32(h + 4,36 + samples * 2);_Put32(h + 16,16);
    h[20] = h[22] = 1;h[32] = 2;h[34] = 16;
    _Put32(h + 24,rate);_Put32(h + 28,rate * 2);_Put32(h + 40,samples * 2);
    fseek(recording,0,SEEK_SET);
    fwrite(h,1,sizeof(h),recording);
}

bool MCHRecordSound(const char *name) {
    recording = fopen(name,"wb");
    if (recording == NULL) return false;
    _Header(0);
    return true;
}

void MCHStopRecording(void) {
    if (recording == NULL) return;
    _Header(recorded);
    fclose(recording);recording = NULL;
}

/**
 * @brief      Record a frame's sound. A frame isn't a whole number of samples, so what is over goes to the next.
 */
static void _Record(void) {
    static int16_t stereo[2 * 2048];
    static uint32_t owed = 0;                                                       // Samples x 100
    owed += SNDGetSampleFrequency() * 10000 / MCHFrameRate100();
    int n = owed / 100;
    owed %= 100;
    if (n > 2048) n = 2048;
    TEDSoundSource(stereo,n);
    for (int i = 0;i < n;i++) fwrite(&stereo[i * 2],2,1,recording);                 // (Both sides are the same.)
    recorded += n;
}

/**
 * @brief      Run a frame if it is time for one. Call it all the time.
 *
 * @return     true if it did. If it got to a breakpoint, MCHAtBreakpoint() is true, and the frame isn't finished.
 */
bool MCHUpdate(void) {
    static bool wasFlatOut = false;
    atBreakpoint = false;
    if (paused && framesLeft == 0) return false;
    const uint64_t now = COMClockMicroseconds();
    const bool flatOut = _FlatOut();
    const int frameTime = 100000000 / MCHFrameRate100() / (speed > 0 ? speed : 1);
    if (flatOut != wasFlatOut) MCHStartClock();
    wasFlatOut = flatOut;
    if (!flatOut) {
        if (now < nextTime) return false;
        if (now - nextTime > VERY_LATE) MCHStartClock();
        nextTime += frameTime;
    }
    if (!MCHFrame()) { atBreakpoint = true;return false; }
    TAPFrame();
    if (TAPIsWanted()) STGLoading();                                                // (A disk or a file says so itself.)
    if (recording != NULL) _Record();
    const int took = (int)(COMClockMicroseconds() - now);
    statistics.busy += took;statistics.frames++;
    _Turbo(took,frameTime);
    if (framesLeft != 0 && --framesLeft == 0) MCHStartClock();
    return true;
}
