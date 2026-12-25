// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      input.c
//      Purpose :   Keys that aren't the Plus/4's
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Print Screen    The menu (and F12)
//      Scroll Lock     The debugger
//      F11             The next disk of drive 8's swap list (with Shift, the last)
//      Ctrl-Escape     Restart
//      Ctrl-F12        The turbo CPU, on or off
//
//      The keyboard's handler only says what is wanted : it is done here, between frames.
//

#include "plus4.h"
#include "drive.h"
#include "debugger.h"
#include "usb_keycodes.h"
#include "input.h"
#include "menu.h"

#define CTRLS   (0x11)                                                              // Either of them, in the modifiers
#define SHIFTS  (0x22)

static volatile bool resetWanted = false,turboWanted = false;
static volatile int swapWanted = 0;

/**
 * @brief      A key has gone down or up. (This is in the keyboard's task.)
 */
static void _KeyChanged(uint8_t code,uint8_t modifiers,bool isDown) {
    if (!isDown) return;
    const bool ctrl = (modifiers & CTRLS) != 0;
    if (!(code == KEY_F12 && ctrl) && MENKey(code,modifiers)) return;
    if (MENIsOpen() || DBGKey(code,modifiers)) return;
    if (code == KEY_ESC && ctrl) resetWanted = true;
    if (code == KEY_F12 && ctrl) turboWanted = true;
    if (code == KEY_F11) swapWanted = (modifiers & SHIFTS) ? -1 : 1;
}

void INPInitialise(void) { KBDSetKeyHandler(_KeyChanged); }

void INPUpdate(void) {
    if (turboWanted) { turboWanted = false;MCHSetTurboCPU(!MCHTurboCPU()); }
    if (resetWanted) { resetWanted = false;MCHIgnoreKeys();MCHReset(); }
    if (swapWanted != 0) {
        if (DRVSwap(0,swapWanted)) LOG("Drive 8 : %s",DRVDisk(0));
        swapWanted = 0;
    }
}
