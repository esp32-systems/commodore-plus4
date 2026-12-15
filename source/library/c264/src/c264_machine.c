// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c264_machine.c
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
// *******************************************************************************************
// *******************************************************************************************

#include "platform.h"
#include "ted.h"
#include "cpu7501.h"
#include "drive.h"
#include "tape.h"
#include "c264_private.h"

static MCHROMS roms;
static MCHCONFIG config;
static int breakpoint[2] = { -1,-1 };

/**
 * @brief      Set up the machine, and power it on.
 */
void MCHInitialise(const MCHROMS *r,const MCHCONFIG *c) {
    roms = *r;config = *c;
    MCHReset();
}

const MCHCONFIG *MCHConfig(void) {
    return &config;
}

void MCHConfigure(const MCHCONFIG *c) {
    config = *c;
    MCHReset();
}

/**
 * @brief      What power on and the reset button both do.
 */
static void _Reset(void) {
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
    while ((tick = TEDTo((int)(cycles - _mchLineStart))) < 0) {
        _mchLineTime += TED_CYCLES_LINE;
        _mchLineStart += ted.lineCycles;                                            // (First : the next line may interrupt.)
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
    int cycle = (int)(cpu.cycles - _mchLineStart);
    int run = TEDNextEvent(cycle) - cycle;
    CPUExecute(run < most ? run : most);
    _MCHSync(cpu.cycles);
}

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
        _MCHStartFrame();
        _MCHKeyboardScan();
        ted.frameDone = false;
        started = true;
    }
    if (breakpoint[0] < 0 && breakpoint[1] < 0) {
        while (!ted.frameDone) _Run(TED_CYCLES_LINE);
    } else {
        while (!ted.frameDone) {
            _Run(1);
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
 * @brief      Frames a second, times 100.
 */
int MCHFrameRate100(void) {
    int hz = config.pal ? TED_HZ_PAL : TED_HZ_NTSC;
    int lines = config.pal ? TED_LINES_PAL : TED_LINES_NTSC;
    return (int)((int64_t)hz * 100 / (lines * TED_CYCLES_LINE));
}
