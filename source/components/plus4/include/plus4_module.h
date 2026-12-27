// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      plus4_module.h
//      Purpose :   The Plus/4 : memory, banking, I/O, keyboard, cartridges, loading
//                  programs, and running it
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>

typedef struct _mchroms {                                                           // 16K each
    const uint8_t *kernalPAL,*kernalNTSC;
    const uint8_t *basic;                                                           // BASIC 3.5
    const uint8_t *functionLow,*functionHigh;                                       // 3-plus-1
} MCHROMS;

typedef struct _mchconfig {
    bool pal;                                                                       // PAL (or NTSC)
    bool hannes;                                                                    // The Hannes 256K, at $FD16
} MCHCONFIG;

// Setting it up, and running it a frame or an instruction at a time.
void MCHInitialise(const MCHROMS *roms,const MCHCONFIG *config);
const MCHCONFIG *MCHConfig(void);
void MCHConfigure(const MCHCONFIG *config);                                         // Change it : powers on again
void MCHReset(void);                                                                // Power on
void MCHResetButton(void);                                                          // The reset button : memory is kept
bool MCHFrame(void);                                                                // Run until a frame has been drawn ;
                                                                                    // false : stopped at the breakpoint
void MCHStep(void);                                                                 // Run one instruction
void MCHSetBreakpoint(int n,int address);                                           // Breakpoint 0 or 1 ; -1 for none
uint8_t MCHPeek(uint16_t address);                                                  // What the CPU sees, without side effects
void MCHPoke(uint16_t address,uint8_t value);                                       // RAM
void MCHWrite(uint16_t address,uint8_t value);                                      // As the CPU would : I/O too
void MCHSetTurbo(int times);                                                        // The CPU's speed : 1 its own, or more
int MCHTurbo(void);                                                                 // What it is now (1 for a tape)
int MCHFrameRate100(void);                                                          // Frames a second, x 100
uint32_t MCHFrameCycles(void);                                                      // CPU cycles since this frame began
uint64_t MCHTime(void);                                                             // Fast clock cycles since power on
void MCHBanking(bool *rom,int *low,int *high);                                      // ROM selected ; the slots (0-3)

//
//      The keyboard and joysticks.
//
#define MCH_SHIFTED     (0x100)                                                     // MCHCharacterKey() : with shift
#define MCH_KEY_SHIFT   (15)                                                        // Shift's matrix point

void MCHSetKey(int key,bool down);                                                  // Hold a matrix key (row * 8 + column)
int MCHCharacterKey(char c);                                                        // ASCII's matrix key ; -1 none
void MCHSetJoystick(int port,uint8_t bits);                                         // Hold joystick 1 or 2 : 1 up 2 down
                                                                                    // 4 left 8 right 16 fire
void MCHSetKeyJoystick(int port);                                                   // The numeric keypad is joystick 1, 2
int MCHKeyJoystick(void);                                                           // or neither (0)

void MCHSetFirstPort(int port);                                                     // Which joystick the first gamepad is, 1, 2 or 3 for both
int MCHFirstPort(void);
void MCHIgnoreKeys(void);                                                           // Until every key is up, as they were for something else

//
//      Real time, or otherwise (plus4_run.c).
//
#define MCH_MAX_SPEED   (16)

typedef struct _mchstatistics {
    uint32_t frames;                                                                // Run, ever
    uint64_t busy;                                                                  // Microseconds it took to
    uint64_t cycles;                                                                // The CPU's
} MCHSTATISTICS;

bool MCHUpdate(void);                                                               // Run a frame if it is time for one : true if it did
bool MCHAtBreakpoint(void);                                                         // It has just stopped at one
const MCHSTATISTICS *MCHStatistics(void);
void MCHStartClock(void);                                                           // Real time starts from now
void MCHSetSpeed(int times);                                                        // 1 a real one's, 0 as fast as it will go
int MCHSpeed(void);
void MCHSetTurboCPU(bool on);                                                       // The CPU as fast as there is time for, and
bool MCHTurboCPU(void);                                                             // the rest as it was
void MCHPause(bool on);
bool MCHPaused(void);
void MCHRunFrames(uint32_t frames);                                                 // Run these, then pause
uint32_t MCHFramesLeft(void);
bool MCHRecordSound(const char *name);                                              // To a .wav, instead of playing it
void MCHStopRecording(void);
const char *MCHBuildCommit(void);

//
//      Cartridges (plus4_cartridge.c).
//
bool MCHInsertCartridge(const char *name);                                          // A .crt, or a raw ROM ; powers on again
void MCHRemoveCartridge(void);
const char *MCHCartridge(void);                                                     // "" if there is none

//
//      Typing and starting programs (plus4_start.c).
//
void MCHType(const char *text);                                                     // Into the keyboard buffer, once BASIC is
bool MCHTyping(void);                                                               // ready ; \n is RETURN. Any left ?
bool MCHStart(const char *name);                                                    // Reset, then load and run a .prg .tap
                                                                                    // .crt .d64 ... by its extension
bool MCHLoadProgram(const char *name);                                              // A .prg into memory, now
bool MCHStarting(void);                                                             // Still getting it going : run flat out
