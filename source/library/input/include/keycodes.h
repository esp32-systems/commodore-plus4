// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      keycodes.h
//      Purpose :   USB HID keyboard usage codes (the HID Usage Tables, page 7)
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Each names a key by its position : the names are what a US keyboard has there.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#define KEY_A               (0x04)                                                  // A to Z are $04 to $1D
#define KEY_Z               (0x1D)
#define KEY_1               (0x1E)                                                  // 1 to 9 are $1E to $26
#define KEY_9               (0x26)
#define KEY_0               (0x27)
#define KEY_ENTER           (0x28)
#define KEY_ESCAPE          (0x29)
#define KEY_BACKSPACE       (0x2A)
#define KEY_TAB             (0x2B)
#define KEY_SPACE           (0x2C)
#define KEY_MINUS           (0x2D)
#define KEY_EQUAL           (0x2E)
#define KEY_LEFTBRACKET     (0x2F)
#define KEY_RIGHTBRACKET    (0x30)
#define KEY_BACKSLASH       (0x31)
#define KEY_HASH            (0x32)                                                  // Non-US # and ~ (ISO, next to Enter)
#define KEY_SEMICOLON       (0x33)
#define KEY_APOSTROPHE      (0x34)
#define KEY_GRAVE           (0x35)
#define KEY_COMMA           (0x36)
#define KEY_DOT             (0x37)
#define KEY_SLASH           (0x38)
#define KEY_CAPSLOCK        (0x39)
#define KEY_F1              (0x3A)                                                  // F1 to F12 are $3A to $45
#define KEY_F12             (0x45)
#define KEY_PRINTSCREEN     (0x46)
#define KEY_SCROLLLOCK      (0x47)
#define KEY_PAUSE           (0x48)
#define KEY_INSERT          (0x49)
#define KEY_HOME            (0x4A)
#define KEY_PAGEUP          (0x4B)
#define KEY_DELETE          (0x4C)
#define KEY_END             (0x4D)
#define KEY_PAGEDOWN        (0x4E)
#define KEY_RIGHT           (0x4F)
#define KEY_LEFT            (0x50)
#define KEY_DOWN            (0x51)
#define KEY_UP              (0x52)
#define KEY_NUMLOCK         (0x53)
#define KEY_KP_SLASH        (0x54)
#define KEY_KP_ASTERISK     (0x55)
#define KEY_KP_MINUS        (0x56)
#define KEY_KP_PLUS         (0x57)
#define KEY_KP_ENTER        (0x58)
#define KEY_KP_1            (0x59)                                                  // Keypad 1 to 9 are $59 to $61
#define KEY_KP_9            (0x61)
#define KEY_KP_0            (0x62)
#define KEY_KP_DOT          (0x63)
#define KEY_102ND           (0x64)                                                  // Non-US \ and | (ISO, next to left shift)
#define KEY_APPLICATION     (0x65)

#define KEY_LEFTCTRL        (0xE0)                                                  // The modifiers, as keys
#define KEY_LEFTSHIFT       (0xE1)
#define KEY_LEFTALT         (0xE2)
#define KEY_LEFTGUI         (0xE3)
#define KEY_RIGHTCTRL       (0xE4)
#define KEY_RIGHTSHIFT      (0xE5)
#define KEY_RIGHTALT        (0xE6)
#define KEY_RIGHTGUI        (0xE7)

#define KEY_MOD_LEFTCTRL    (0x01)                                                  // The modifiers, as bits (the first
#define KEY_MOD_LEFTSHIFT   (0x02)                                                  // byte of a keyboard report) : bit n
#define KEY_MOD_LEFTALT     (0x04)                                                  // is key $E0+n.
#define KEY_MOD_LEFTGUI     (0x08)
#define KEY_MOD_RIGHTCTRL   (0x10)
#define KEY_MOD_RIGHTSHIFT  (0x20)
#define KEY_MOD_RIGHTALT    (0x40)
#define KEY_MOD_RIGHTGUI    (0x80)

#define KEY_MOD_CTRL        (KEY_MOD_LEFTCTRL | KEY_MOD_RIGHTCTRL)
#define KEY_MOD_SHIFT       (KEY_MOD_LEFTSHIFT | KEY_MOD_RIGHTSHIFT)
#define KEY_MOD_ALT         (KEY_MOD_LEFTALT | KEY_MOD_RIGHTALT)
