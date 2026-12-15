// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      input_private.h
//      Purpose :   Input : between its shared parts and its board or PC parts
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "input.h"

// The board or PC side calls these as things happen.
void _INPKeyChange(uint8_t key,bool down);                                          // A key has gone down or up
void _INPKeyboardReport(const uint8_t *report);                                     // A USB boot keyboard report (8 bytes)
void _INPKeyboardReset(void);                                                       // Every key up
void _INPHIDInitialise(void);                                                       // (The board : links hid.c)

int _INPGamepadAttach(void);                                                        // A free gamepad number, now in use (-1 : none)
void _INPGamepadDetach(int n);                                                      // It has gone
INPGAMEPAD *_INPGamepadState(int n);                                                // Its state, to be written
