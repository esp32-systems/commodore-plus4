// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      plus4_keyboard.c
//      Purpose :   The keyboard matrix and the joysticks, from the PC's keys and gamepads
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The matrix is the kernal's (mode1 in ed7.src) : key n is on row n / 8 (the bit
//      written to $FD30) and column n % 8 (the bit read from $FF08). Writing $FF08 latches
//      the columns of the rows whose $FD30 bit is 0, and joystick 1 or 2 when bit 2 or
//      bit 1 of the value written is 0 (directions in bits 0-3, fire in bit 6 or 7).
//
//      PC keys go to the Plus/4 key in the same place where there is one. The PC's numeric
//      keypad types the same characters, or is a joystick (MCHSetKeyJoystick()) : 8 2 4 6
//      and the diagonals, with 0, 5 or Enter to fire.
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdlib.h>
#include <string.h>
#include "keyboard_module.h"
#include "hid_module.h"
#include "usb_keycodes.h"
#include "plus4_module_local.h"

#define K(row,column)   ((row) * 8 + (column))                                       // A matrix point
#define L(c)            (KEY_A + ((c) - 'A'))                                       // PC keys
#define D(n)            ((n) == 0 ? KEY_0 : KEY_1 + (n) - 1)
#define F(n)            (KEY_F1 + (n) - 1)
#define KP(n)           ((n) == 0 ? KEY_KP0 : KEY_KP1 + (n) - 1)
#define KEY_KP_EQUAL    (0x67)

// Each PC key, and the Plus/4 key it is. Two PC keys can be the same one.
static const struct { uint8_t pc,key; } keyMap[] = {
    { KEY_BACKSPACE,K(0,0) },   { KEY_ENTER,K(0,1) },       { KEY_BACKSLASH,K(0,2) },   // DEL, RETURN, pound
    { F(4),K(0,3) },            { F(1),K(0,4) },            { F(2),K(0,5) },            // HELP, F1, F2
    { F(3),K(0,6) },            { KEY_LEFTBRACE,K(0,7) },                             // F3, @
    { D(3),K(1,0) },            { L('W'),K(1,1) },          { L('A'),K(1,2) },
    { D(4),K(1,3) },            { L('Z'),K(1,4) },          { L('S'),K(1,5) },
    { L('E'),K(1,6) },          { KEY_LEFTSHIFT,K(1,7) },   { KEY_RIGHTSHIFT,K(1,7) },
    { D(5),K(2,0) },            { L('R'),K(2,1) },          { L('D'),K(2,2) },
    { D(6),K(2,3) },            { L('C'),K(2,4) },          { L('F'),K(2,5) },
    { L('T'),K(2,6) },          { L('X'),K(2,7) },
    { D(7),K(3,0) },            { L('Y'),K(3,1) },          { L('G'),K(3,2) },
    { D(8),K(3,3) },            { L('B'),K(3,4) },          { L('H'),K(3,5) },
    { L('U'),K(3,6) },          { L('V'),K(3,7) },
    { D(9),K(4,0) },            { L('I'),K(4,1) },          { L('J'),K(4,2) },
    { D(0),K(4,3) },            { L('M'),K(4,4) },          { L('K'),K(4,5) },
    { L('O'),K(4,6) },          { L('N'),K(4,7) },
    { KEY_DOWN,K(5,0) },        { L('P'),K(5,1) },          { L('L'),K(5,2) },          // CRSR down
    { KEY_UP,K(5,3) },          { KEY_DOT,K(5,4) },         { KEY_SEMICOLON,K(5,5) },   // CRSR up, ., :
    { KEY_MINUS,K(5,6) },       { KEY_COMMA,K(5,7) },
    { KEY_LEFT,K(6,0) },        { KEY_RIGHTBRACE,K(6,1) },{ KEY_APOSTROPHE,K(6,2) },  // CRSR left, *, ;
    { KEY_RIGHT,K(6,3) },       { KEY_GRAVE,K(6,4) },       { KEY_EQUAL,K(6,5) },       // CRSR right, ESC, =
    { KEY_SLASH,K(6,7) },                                                               // (+ is on the keypad)
    { D(1),K(7,0) },            { KEY_HOME,K(7,1) },        { KEY_LEFTCTRL,K(7,2) },    // 1, CLEAR/HOME, CTRL
    { KEY_RIGHTCTRL,K(7,2) },   { KEY_TAB,K(7,2) },
    { D(2),K(7,3) },            { KEY_SPACE,K(7,4) },       { KEY_LEFTALT,K(7,5) },     // 2, space, C=
    { KEY_LEFTMETA,K(7,5) },     { L('Q'),K(7,6) },          { KEY_ESC,K(7,7) },      // C=, Q, RUN/STOP
    { KEY_END,K(7,7) },
    //
    //      The numeric keypad : the main keys' characters. (From here on, not when it is a
    //      joystick.)
    //
    { KP(0),K(4,3) },           { KP(1),K(7,0) },           { KP(2),K(7,3) },
    { KP(3),K(1,0) },           { KP(4),K(1,3) },           { KP(5),K(2,0) },
    { KP(6),K(2,3) },           { KP(7),K(3,0) },           { KP(8),K(3,3) },
    { KP(9),K(4,0) },           { KEY_KPDOT,K(5,4) },      { KEY_KPPLUS,K(6,6) },
    { KEY_KPMINUS,K(5,6) },    { KEY_KPASTERISK,K(6,1) }, { KEY_KPSLASH,K(6,7) },
    { KEY_KP_EQUAL,K(6,5) },    { KEY_KPENTER,K(0,1) },
};

// The last 17 entries are the numeric keypad's.
#define KEYPAD_FIRST    (sizeof(keyMap) / sizeof(keyMap[0]) - 17)                   // Where the keypad's start in it

static const struct { uint8_t pc,bits; } padMap[] = {                               // The keypad as a joystick
    { KP(8),1 },{ KP(2),2 },{ KP(4),4 },{ KP(6),8 },{ KP(7),5 },{ KP(9),9 },{ KP(1),6 },{ KP(3),10 },
    { KP(0),16 },{ KP(5),16 },{ KEY_KPENTER,16 },
};
static int keyJoystick = 0;                                                         // Which one it is (0 : it's a keypad)

#define BOTH_PORTS      (3)
static int firstPort = 1;                                                           // The first gamepad's, or BOTH_PORTS : then it has both, if there is no second
static bool ignoring = false;                                                       // The keys, until all are up
static uint8_t rows[8];                                                             // Each row's keys down, a bit a column
static uint8_t held[8];                                                             // Keys held by MCHSetKey()
static uint8_t heldJoystick[2];                                                     // Held by MCHSetJoystick()
static uint8_t joystick[2];                                                         // Bits 0-3 directions, 4 fire

/**
 * @brief      Read the PC's keys and gamepads into the matrix : once a frame.
 */
void _MCHKeyboardScan(void) {
    // Start with those held by a test or the debugger.
    for (int r = 0;r < 8;r++) rows[r] = held[r];
    // (Without the numeric keypad, if it is a joystick.)
    unsigned keys = (keyJoystick != 0) ? KEYPAD_FIRST : sizeof(keyMap) / sizeof(keyMap[0]);
    if (ignoring) {                                                                 // Those down were for the menu, or the debugger.
        bool any = false;
        for (int code = 1;code < 256;code++) any = any || KBDIsUSBKeyDown(code);
        ignoring = any;
        if (any) keys = 0;
    }
    for (unsigned i = 0;i < keys;i++) {
        if (KBDIsUSBKeyDown(keyMap[i].pc)) rows[keyMap[i].key >> 3] |= 1 << (keyMap[i].key & 7);
    }
    // Both joysticks : a gamepad each, then the keypad, then those held.
    for (int n = 0;n < 2;n++) {
        const HIDGAMEPAD *pad = HIDReadGamepad(1);
        const bool isAlone = pad == NULL || !pad->connected;
        if (firstPort == BOTH_PORTS ? (n == 0 || isAlone) : (n == firstPort - 1)) pad = HIDReadGamepad(0);
        uint8_t j = 0;
        if (pad != NULL && pad->connected) {
            if (pad->dy < 0) j |= 1;
            if (pad->dy > 0) j |= 2;
            if (pad->dx < 0) j |= 4;
            if (pad->dx > 0) j |= 8;
            if (pad->a || pad->b || pad->x || pad->y) j |= 16;                      // Any button is fire.
        }
        for (unsigned i = 0;keyJoystick == n + 1 && i < sizeof(padMap) / sizeof(padMap[0]);i++) {
            if (KBDIsUSBKeyDown(padMap[i].pc)) j |= padMap[i].bits;
        }
        joystick[n] = j | heldJoystick[n];
    }
}

/**
 * @brief      $FF08 written : the keys of the rows selected by $FD30, and the joysticks
 *             selected by the value written.
 */
uint8_t MCHKeyboard(uint8_t written) {
    uint8_t value = 0xFF;
    for (int r = 0;r < 8;r++) {
        // A row is picked by a 0 in the latch. More than one can be, and a key down in any of them
        // reads as a 0.
        if (!(_mchKeyboardLatch & (1 << r))) value &= ~rows[r];
    }
    if (!(written & 4)) {                                                           // Joystick 1
        // The joysticks are on the same 8 lines as the keys.
        value &= ~(joystick[0] & 15);
        if (joystick[0] & 16) value &= ~0x40;
    }
    if (!(written & 2)) {                                                           // Joystick 2
        value &= ~(joystick[1] & 15);
        if (joystick[1] & 16) value &= ~0x80;
    }
    return value;
}

/**
 * @brief      Hold a key down, or let it go, as well as the PC's keys : for typing in
 *             tests, and the debugger. Takes effect at the next frame.
 *
 * @param[in]  key   Its matrix point, row * 8 + column (0-63)
 * @param[in]  down  Down (or up)
 */
void MCHSetKey(int key,bool down) {
    if (key < 0 || key > 63) return;
    if (down) held[key >> 3] |= 1 << (key & 7);
    else held[key >> 3] &= ~(1 << (key & 7));
}

/**
 * @brief      The matrix point (and shift) for a character typed.
 *
 * @param[in]  c     ASCII ; 13 is RETURN
 *
 * @return     row * 8 + column, plus MCH_SHIFTED if shift is needed ; -1 if there's none
 */
int MCHCharacterKey(char c) {
    // The characters on the keys, in the order of the matrix.
    static const char *unshifted[8] = {                                             // A row at a time ; '~' none
        "~\r~~~~~@",       "3wa4zse~",   "5rd6cftx",    "7yg8bhuv",
        "9ij0mkon",       "~pl~.:-,",   "~*;~~=+/",    "1~~2 ~q~" };
    static const char *shifted[8] = {
        "~~~~~~~~",       "#WA$ZSE~",   "%RD&CFTX",    "'YG(BHUV",
        ")IJ~MKON",       "~PL~>[~<",   "~~]~~~~?",    "!~~\" ~Q~" };
    // RETURN can come either way.
    if (c == 13) c = '\r';
    for (int r = 0;r < 8;r++) {
        for (int col = 0;col < 8;col++) {
            if (unshifted[r][col] == c && c != '~') return r * 8 + col;
            if (shifted[r][col] == c && c != '~') return (r * 8 + col) | MCH_SHIFTED;
        }
    }
    return -1;
}

/**
 * @brief      Hold a joystick's directions and fire, as well as the gamepads : for tests
 *             and the debugger. Takes effect at the next frame.
 *
 * @param[in]  port  1 or 2
 * @param[in]  bits  1 up, 2 down, 4 left, 8 right, 16 fire ; 0 lets go
 */
void MCHSetJoystick(int port,uint8_t bits) {
    if (port >= 1 && port <= 2) heldJoystick[port - 1] = bits & 0x1F;
}

/**
 * @brief      Make the PC's numeric keypad a joystick.
 *
 * @param[in]  port  1 or 2 ; 0 for a keypad again
 */
void MCHSetKeyJoystick(int port) {
    keyJoystick = (port >= 0 && port <= 2) ? port : 0;
}

/**
 * @brief      Which joystick the numeric keypad is.
 *
 * @return     1 or 2 ; 0 if it's a keypad
 */
int MCHKeyJoystick(void) {
    return keyJoystick;
}

void MCHSetFirstPort(int port) { firstPort = (port >= 1 && port <= BOTH_PORTS) ? port : 1; }
int MCHFirstPort(void) { return firstPort; }

/**
 * @brief      Don't see any of the PC's keys until they are all up : those down now were for something else.
 */
void MCHIgnoreKeys(void) { ignoring = true; }
