// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      settings.h
//      Purpose :   The settings kept on the storage, in C264.CFG
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      What was chosen in the menu, for the next time. The command line's options are used
//      instead of these where they are given, and aren't kept.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "storage.h"
#include "drive.h"

typedef enum { SPEED_NORMAL,SPEED_TURBO,SPEED_UNLIMITED,SPEEDS } SPEED;              // Real ; the CPU as fast as there is
                                                                                    // time for ; everything, flat out

typedef struct _settings {
    bool pal;                                                                       // PAL (or NTSC)
    bool hannes;                                                                    // The Hannes 256K
    SPEED speed;
    int keyJoystick;                                                                // The keypad : 0, or joystick 1 or 2
    char disk[DRV_UNITS][STG_MAX_PATH];                                             // Where units 8 to 11 are ; "" the top
    char folder[STG_MAX_PATH];                                                      // Where the menu last chose a file
} SETTINGS;

extern SETTINGS settings;                                                           // At first, the defaults

void CFGLoad(void);                                                                 // From C264.CFG, if it is there
bool CFGSave(void);                                                                 // false if it can't be written
