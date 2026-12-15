// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      menu.h
//      Purpose :   The menu (F12) : files, the machine's settings, and reset
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      MNUUpdate() is called once a frame. While the menu is open it returns true, and the
//      machine should be left stopped, and silent.
//
//          F12                             Open it, or close it
//          F11, Shift and F11              (When it is closed) the next disk, or the last, of
//                                          unit 8's swap list
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "settings.h"

void MNUInitialise(const uint8_t *font,SPEED speed,bool keep);                    // The kernal's lower case characters ; the
                                                                                    // speed ; keep settings on the storage ?
bool MNUUpdate(void);                                                               // Once a frame : true if it is open
SPEED MNUSpeed(void);                                                               // The speed chosen
const char *MNULine(int row);                                                       // Its text, for tests ; NULL after the last,
                                                                                    // or if it is closed
