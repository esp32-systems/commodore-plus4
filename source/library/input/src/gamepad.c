// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      gamepad.c
//      Purpose :   The gamepads : their numbers, and their state
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "platform.h"
#include "input_private.h"

// Each one's state, written by the board or PC side and read by the application.
static INPGAMEPAD pads[INP_MAX_GAMEPADS];
// What INPGamepad() gives for one that doesn't exist.
static const INPGAMEPAD none = { 0 };

/**
 * @return     The first free gamepad number, now in use and centred, or -1 if all four
 *             are in use.
 */
int _INPGamepadAttach(void) {
    for (int n = 0;n < INP_MAX_GAMEPADS;n++) {
        if (!pads[n].connected) {
            memset(&pads[n],0,sizeof(INPGAMEPAD));
            pads[n].connected = true;
            return n;
        }
    }
    return -1;
}

/**
 * @brief      A gamepad has gone : its number is free.
 */
void _INPGamepadDetach(int n) {
    if (n >= 0 && n < INP_MAX_GAMEPADS) memset(&pads[n],0,sizeof(INPGAMEPAD));
}

/**
 * @return     A gamepad's state, for the board or PC side to write.
 */
INPGAMEPAD *_INPGamepadState(int n) {
    return &pads[n];
}

/**
 * @return     A gamepad's state : never NULL ; connected is false if there isn't one.
 */
const INPGAMEPAD *INPGamepad(int n) {
    return (n >= 0 && n < INP_MAX_GAMEPADS) ? &pads[n] : &none;
}
