// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c264.h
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

//
//      Cartridges (c264_cartridge.c).
//
bool MCHInsertCartridge(const char *name);                                          // A .crt, or a raw ROM ; powers on again
void MCHRemoveCartridge(void);
const char *MCHCartridge(void);                                                     // "" if there is none

//
//      Typing and starting programs (c264_start.c).
//
void MCHType(const char *text);                                                     // Into the keyboard buffer, once BASIC is
bool MCHTyping(void);                                                               // ready ; \n is RETURN. Any left ?
bool MCHStart(const char *name);                                                    // Reset, then load and run a .prg .tap
                                                                                    // .crt .d64 ... by its extension
bool MCHLoadProgram(const char *name);                                              // A .prg into memory, now
bool MCHStarting(void);                                                             // Still getting it going : run flat out
