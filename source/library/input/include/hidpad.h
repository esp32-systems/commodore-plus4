// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      hidpad.h
//      Purpose :   USB HID gamepads : where their D-pad and buttons are in their reports
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "input.h"

#define HIDPAD_MAX_FIELDS   (32)

// What a value in a report can be : an axis, the hat switch, one way of a D-pad, or a button.
enum { HIDPAD_X,HIDPAD_Y,HIDPAD_HAT,HIDPAD_UP,HIDPAD_DOWN,HIDPAD_RIGHT,HIDPAD_LEFT,HIDPAD_BUTTON };

typedef struct _hidfield {                                                          // A value in a report
    uint8_t     report;                                                             // Its report ID (0 : none)
    uint8_t     kind;                                                               // HIDPAD_xxx
    uint8_t     button;                                                             // Button 1-16
    uint8_t     bits;                                                               // Its size
    uint16_t    offset;                                                             // Its first bit, after the ID
    int32_t     minimum,maximum;
} HIDFIELD;

typedef void (*HIDPADDRIVER)(const uint8_t *report,int length,INPGAMEPAD *pad);    // For a pad that needs its own

typedef struct _hidpad {                                                            // A gamepad's layout
    bool        hasIds;                                                             // Reports start with an ID
    uint8_t     buttonA,buttonB,buttonX,buttonY;                                    // Its button numbers for A B X Y
    HIDPADDRIVER driver;                                                            // or NULL
    int         count;
    HIDFIELD    field[HIDPAD_MAX_FIELDS];
} HIDPAD;

// Find the layout when it is plugged in, then use it for each report.
bool HIDPadLayout(uint16_t vid,uint16_t pid,const uint8_t *descriptor,int length,HIDPAD *pad);
void HIDPadDecode(HIDPAD *layout,const uint8_t *report,int length,INPGAMEPAD *pad);
