// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      plus4_module_local.h
//      Purpose :   Between the machine's own files
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "plus4_module.h"

typedef struct _mchcartridge {                                                      // What is plugged in
    const uint8_t *rom[4];                                                          // 16K each : cartridge 1 low and high,
                                                                                    // cartridge 2 low and high ; or NULL
    const uint8_t *banks;                                                           // A Magic Cart's ROM : cartridge 1 low
    int bankCount;                                                                  // is the 16K picked by $FDFE
} MCHCARTRIDGE;

extern MCHCARTRIDGE _mchCartridge;
int _MCHSync(uint64_t cycles);                                                      // The TED up to the CPU ; where in the line
extern uint64_t _mchLineStart;                                                      // cpu.cycles when the line started
extern uint64_t _mchIRQTime;                                                        // and when the IRQ line last changed
extern uint64_t _mchLineTime;                                                       // Fast clock cycles when it did
extern uint8_t _mchKeyboardLatch;                                                   // $FD30, as written

// Each is in the file it is named after.
void _MCHMemoryPowerOn(const MCHROMS *roms,const MCHCONFIG *config);
void _MCHMemoryReset(void);                                                         // The banking and I/O, not the RAM
void _MCHKeyboardScan(void);                                                        // Read the PC's keys, once a frame
void _MCHStartFrame(void);                                                          // Typing, and starting a program
void _MCHStartCancel(void);
