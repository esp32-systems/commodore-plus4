// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      input.h
//      Purpose :   Input : the keyboard, by key position, and up to four gamepads
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Keys are known by their USB HID usage codes (keycodes.h), which name a position on
//      the keyboard, not what is printed on it. The modifiers are the codes $E0-$E7. On the
//      board they come from USB keyboards ; on the PC from SDL, whose scan codes are the
//      same numbers.
//
//      INPKeyDown() is for an emulated keyboard matrix ; INPReadKey() is for menus and
//      typing, with auto repeat.
//
//      Gamepads are USB HID gamepads on the board, SDL gamepads on the PC, given the
//      first free number (0-3) when plugged in.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "keycodes.h"

void INPInitialise(void);                                                           // Start the keyboard and gamepads
bool INPDevicesSettled(void);                                                       // The devices plugged in have been found

bool INPKeyDown(uint8_t key);                                                       // Is the key down now ?
uint8_t INPModifiers(void);                                                         // KEY_MOD_xxx bits, now

//
//      Keys pressed, in order : the key's code in the low 8 bits, the modifiers when it was
//      pressed in the next 8 (KEY_MOD_xxx << 8). A key held down repeats.
//
int INPReadKey(void);                                                               // The next one, or 0 if none
char INPKeyCharacter(int key);                                                      // As ASCII (US layout), or 0
void INPSimulateKey(uint8_t key,bool down);                                         // As if a key went down or up

//
//      Gamepads.
//
#define INP_MAX_GAMEPADS    (4)

#define INP_BUTTON_A        (0x01)                                                  // The four buttons, as on a SNES pad :
#define INP_BUTTON_B        (0x02)                                                  // A right, B bottom, X top, Y left.
#define INP_BUTTON_X        (0x04)
#define INP_BUTTON_Y        (0x08)

typedef struct _gamepad {
    bool        connected;
    int8_t      dx,dy;                                                              // -1, 0 or 1 : +1 right, down
    uint8_t     buttons;                                                            // INP_BUTTON_xxx
} INPGAMEPAD;

const INPGAMEPAD *INPGamepad(int n);                                                // Never NULL : connected false if none
