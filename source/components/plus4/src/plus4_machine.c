// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      plus4_machine.c
//      Purpose :   Running the machine a raster line at a time
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Each line : the TED says how many cycles the CPU has in it, the CPU runs them (an
//      instruction that runs past the end is paid for out of the next line), then the TED
//      ends the line. A frame is done when the TED has drawn the last line shown.
//
//      TURBO. The CPU can run a number of times faster than its own speed (MCHSetTurbo()),
//      with everything else as it was : in each line it has that many times the cycles. All
//      that is needed is for its count of cycles to be divided by that number wherever it is
//      turned into a place in the line, so the TED, the timers, the sound, the tape and the
//      serial bus never know. It is only changed between frames. A tape, or a fast loader,
//      is timed by the CPU counting cycles, so they have it at its own speed.
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdlib.h>
#include <string.h>
#include "common_module.h"
#include "ted.h"
#include "cpu7501.h"
#include "drive.h"
#include "tape.h"
#include "plus4_module_local.h"

// What it was set up with, kept for the next power on.
static MCHROMS roms;
static MCHCONFIG config;
// Where the CPU is to stop, or -1.
static int breakpoint[2] = { -1,-1 };
static int turboAsked = 1;                                                          // The CPU's speed, as MCHSetTurbo() said,
static int turbo = 1;                                                               // and for this frame

/**
 * @brief      Set up the machine, and power it on.
 */
void MCHInitialise(const MCHROMS *r,const MCHCONFIG *c) {
    roms = *r;config = *c;
    MCHReset();
}

/**
 * @brief      The machine's switches : PAL or NTSC, and the memory fitted.
 *
 * @return     What it was last set up with
 */
const MCHCONFIG *MCHConfig(void) {
    return &config;
}

/**
 * @brief      Change the switches. The machine is powered off and on, as it would have to be.
 *
 * @param[in]  c  What to change them to
 */
void MCHConfigure(const MCHCONFIG *c) {
    config = *c;
    MCHReset();
}

/**
 * @brief      What power on and the reset button both do.
 */
static void _Reset(void) {
    // The TED isn't reset by the button, but its IRQ is let go.
    CPUSetIRQ(false);
    CPUReset();
    DRVReset();
    _MCHStartCancel();
}

/**
 * @brief      Power on.
 */
void MCHReset(void) {
    TEDReset(config.pal);
    // The time starts again, so it must before anything that looks at it.
    cpu.cycles = 0;_mchLineStart = 0;_mchLineTime = 0;
    TAPReset();
    _MCHMemoryPowerOn(&roms,&config);
    _Reset();
}

/**
 * @brief      The reset button : the CPU and the I/O, with the RAM kept.
 */
void MCHResetButton(void) {
    _MCHMemoryReset();
    _Reset();
}

/**
 * @brief      The TED's IRQ output has changed.
 */
void MCHUpdateIRQ(void) {
    // The TED's flag was set at flagTick in this line. The CPU sees it 2 cycles later.
    _mchIRQTime = _mchLineTime + ted.flagTick;
    CPUSetIRQ(TEDIRQ());
}

/**
 * @brief      Bring the TED up to the CPU, ending raster lines as they are done.
 *
 * @param[in]  cycles  The CPU's count
 *
 * @return     The fast cycle in the line now
 */
int _MCHSync(uint64_t cycles) {
    int tick;
    // TEDTo() gives -1 when the place asked for is past the end of the line.
    while ((tick = TEDTo((int)((uint32_t)(cycles - _mchLineStart) / (uint32_t)turbo))) < 0) {
        _mchLineTime += TED_CYCLES_LINE;
        _mchLineStart += ted.lineCycles * turbo;                                    // (First : the next line may interrupt.)
        TEDEndLine();
    }
    return tick;
}

/**
 * @brief      Run the CPU until the TED has something to do.
 *
 * @param[in]  most  The most cycles to run (an instruction is always finished)
 */
static inline void _Run(int most) {
    int gone = (int)(cpu.cycles - _mchLineStart);                                   // The CPU's own cycles in the line
    // TEDNextEvent() is the next place something could happen that the CPU would see : an interrupt,
    // a change of speed, or the line's end.
    int run = TEDNextEvent(gone / turbo) * turbo - gone;
    // (It stops there, or at most cycles if that is sooner.)
    CPUExecute(run < most ? run : most);
    _MCHSync(cpu.cycles);
}

static uint64_t frameStart = 0;                                                     // cpu.cycles when this frame began
uint32_t MCHFrameCycles(void) { return (uint32_t)(cpu.cycles < frameStart ? cpu.cycles : cpu.cycles - frameStart); }

/**
 * @brief      Run until a frame has been drawn, or the CPU is at a breakpoint. With one set
 *             the CPU runs an instruction at a time, checking for it : this needs nothing in
 *             memory, so it can be anywhere, ROM or RAM.
 *
 * @return     true if the frame is done ; false if it stopped, when the next call goes on
 *             with the frame.
 */
bool MCHFrame(void) {
    static bool started = false;                                                    // Part way through a frame
    if (!started) {
        // The speed for this frame. Changing it part way would move the line's start.
        turbo = (TAPTurning() || DRVFastLoading()) ? 1 : turboAsked;
        _MCHStartFrame();
        _MCHKeyboardScan();
        ted.frameDone = false;
        frameStart = cpu.cycles;
        started = true;
    }
    if (breakpoint[0] < 0 && breakpoint[1] < 0) {
        while (!ted.frameDone) _Run(TED_CYCLES_LINE);
    } else {
        while (!ted.frameDone) {
            _Run(1);
            // The CPU has finished an instruction, so pc is the next one's.
            if (cpu.pc == breakpoint[0] || cpu.pc == breakpoint[1]) return false;
        }
    }
    started = false;
    return true;
}

/**
 * @brief      Run one instruction (or take an interrupt).
 */
void MCHStep(void) {
    uint64_t was = cpu.cycles;
    for (int i = 0;i < 4 && cpu.cycles == was;i++) _Run(1);                     // (A line may have no cycles left.)
}

/**
 * @brief      Set or clear a breakpoint.
 *
 * @param[in]  n        0 or 1
 * @param[in]  address  Where, or -1 for none
 */
void MCHSetBreakpoint(int n,int address) {
    if (n == 0 || n == 1) breakpoint[n] = address;
}

/**
 * @brief      Fast clock cycles since power on, as the raster line started.
 */
uint64_t MCHTime(void) {
    return _mchLineTime;
}

/**
 * @brief      Set how many times faster than its own speed the CPU runs, from the next frame.
 *
 * @param[in]  times  1 for its own speed
 */
void MCHSetTurbo(int times) {
    turboAsked = (times < 1) ? 1 : times;
}

/**
 * @return     How many times faster it is running.
 */
int MCHTurbo(void) {
    return turbo;
}

/**
 * @brief      Frames a second, times 100.
 */
int MCHFrameRate100(void) {
    int hz = config.pal ? TED_HZ_PAL : TED_HZ_NTSC;
    int lines = config.pal ? TED_LINES_PAL : TED_LINES_NTSC;
    return (int)((int64_t)hz * 100 / (lines * TED_CYCLES_LINE));
}
