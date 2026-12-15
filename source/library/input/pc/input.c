// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      input.c
//      Purpose :   Input on the PC : SDL's keyboard and gamepad events
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      SDL's scan codes are the USB codes, so keys go straight to the shared code. Each
//      SDL gamepad takes the first free gamepad number ; its D-pad or left stick, and its
//      four face buttons (by position : east A, south B, north X, west Y), are read.
//
// *******************************************************************************************
// *******************************************************************************************

#include "platform.h"
#include "platform_pc.h"
#include "input_private.h"

#define STICK_DEAD_ZONE     (16000)                                                 // Of 32767

// SDL's side of each gamepad number.
static struct {
    SDL_Gamepad *gamepad;
    SDL_JoystickID id;
} pads[INP_MAX_GAMEPADS];

/**
 * @brief      Start the gamepads (the keyboard needs nothing).
 */
void INPInitialise(void) {
    static bool started = false;
    if (started || pcHeadless) return;
    started = true;
    SDL_InitSubSystem(SDL_INIT_GAMEPAD);
}

/**
 * @brief      Have the devices plugged in at the start been found ?
 *
 * @return     true : SDL finds them by itself
 */
bool INPDevicesSettled(void) {
    return true;
}

/**
 * @return     The gamepad number of an SDL gamepad, or -1.
 */
static int _Pad(SDL_JoystickID id) {
    for (int n = 0;n < INP_MAX_GAMEPADS;n++) if (pads[n].gamepad != NULL && pads[n].id == id) return n;
    return -1;
}

/**
 * @brief      Read an SDL gamepad into its state.
 */
static void _Read(int n) {
    SDL_Gamepad *g = pads[n].gamepad;
    INPGAMEPAD *pad = _INPGamepadState(n);
    // The stick first, then the D-pad, which wins if it is pressed.
    int x = SDL_GetGamepadAxis(g,SDL_GAMEPAD_AXIS_LEFTX),y = SDL_GetGamepadAxis(g,SDL_GAMEPAD_AXIS_LEFTY);
    pad->dx = (x < -STICK_DEAD_ZONE) ? -1 : (x > STICK_DEAD_ZONE) ? 1 : 0;
    pad->dy = (y < -STICK_DEAD_ZONE) ? -1 : (y > STICK_DEAD_ZONE) ? 1 : 0;
    if (SDL_GetGamepadButton(g,SDL_GAMEPAD_BUTTON_DPAD_LEFT)) pad->dx = -1;
    if (SDL_GetGamepadButton(g,SDL_GAMEPAD_BUTTON_DPAD_RIGHT)) pad->dx = 1;
    if (SDL_GetGamepadButton(g,SDL_GAMEPAD_BUTTON_DPAD_UP)) pad->dy = -1;
    if (SDL_GetGamepadButton(g,SDL_GAMEPAD_BUTTON_DPAD_DOWN)) pad->dy = 1;
    pad->buttons = (SDL_GetGamepadButton(g,SDL_GAMEPAD_BUTTON_EAST) ? INP_BUTTON_A : 0) |
                   (SDL_GetGamepadButton(g,SDL_GAMEPAD_BUTTON_SOUTH) ? INP_BUTTON_B : 0) |
                   (SDL_GetGamepadButton(g,SDL_GAMEPAD_BUTTON_NORTH) ? INP_BUTTON_X : 0) |
                   (SDL_GetGamepadButton(g,SDL_GAMEPAD_BUTTON_WEST) ? INP_BUTTON_Y : 0);
}

/**
 * @brief      An SDL event : keys, and gamepads coming, going and changing.
 */
void _PCInputEvent(SDL_Event *event) {
    switch (event->type) {
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP:
            // (The numbers past 255 are SDL's own, not USB's.)
            if (event->key.scancode < 256) _INPKeyChange(event->key.scancode,event->type == SDL_EVENT_KEY_DOWN);
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:                                           // Keys let go elsewhere aren't seen.
            for (int k = 1;k < 256;k++) _INPKeyChange(k,false);
            break;
        case SDL_EVENT_GAMEPAD_ADDED: {
            // Give it a number, if there is one left.
            int n = _INPGamepadAttach();
            if (n >= 0) {
                pads[n].gamepad = SDL_OpenGamepad(event->gdevice.which);
                pads[n].id = event->gdevice.which;
                if (pads[n].gamepad == NULL) _INPGamepadDetach(n);
                else LOG("Gamepad %s is pad %d",SDL_GetGamepadName(pads[n].gamepad),n);
            }
            break;
        }
        case SDL_EVENT_GAMEPAD_REMOVED: {
            int n = _Pad(event->gdevice.which);
            if (n >= 0) {
                SDL_CloseGamepad(pads[n].gamepad);
                pads[n].gamepad = NULL;
                _INPGamepadDetach(n);
            }
            break;
        }
        case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        case SDL_EVENT_GAMEPAD_BUTTON_UP: {
            int n = _Pad(event->gdevice.which);
            if (n >= 0) _Read(n);
            break;
        }
    }
}
