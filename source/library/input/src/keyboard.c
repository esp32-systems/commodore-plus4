// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      keyboard.c
//      Purpose :   The keyboard : which keys are down, and the keys pressed, with repeat
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The board's USB task, or the PC's event loop, calls _INPKeyChange() as keys go down
//      and up. Keys pressed go in a queue, which only that side adds to and only the
//      application takes from, so it needs no lock. Repeat is done as the application
//      reads : the last key read repeats while it is still down.
//
// *******************************************************************************************
// *******************************************************************************************

#include "platform.h"
#include "input_private.h"

#define QUEUE_SIZE      (64)                                                        // Keys pressed, not yet read
#define REPEAT_DELAY    (500)                                                       // ms before a held key repeats
#define REPEAT_RATE     (70)                                                        // ms between repeats

// down is for INPKeyDown(), and the queue for INPReadKey().
static volatile bool down[256];
static volatile uint16_t queue[QUEUE_SIZE];
static volatile int queueIn = 0,queueOut = 0;
static uint16_t repeatKey = 0;                                                      // The key that repeats, 0 : none
static uint32_t repeatTime;                                                         // When it next does

/**
 * @brief      A key has gone down or up.
 *
 * @param[in]  key   Its USB code
 * @param[in]  isDown  true if down
 */
void _INPKeyChange(uint8_t key,bool isDown) {
    // Nothing has changed (a keyboard says what is down again and again).
    if (key == 0 || down[key] == isDown) return;
    down[key] = isDown;
    if (isDown && key < KEY_LEFTCTRL) {                                             // Pressed, not a modifier : queued.
        int next = (queueIn + 1) % QUEUE_SIZE;
        if (next != queueOut) {                                                     // (Lost if the queue is full.)
            queue[queueIn] = key | (INPModifiers() << 8);
            // The key must be seen in the queue before the count is.
            __atomic_thread_fence(__ATOMIC_RELEASE);
            queueIn = next;
        }
    }
}

/**
 * @brief      A USB keyboard's boot report : the modifiers in byte 0, then (from byte 2)
 *             up to six keys that are down. Keys that have changed since the last one go
 *             down or up.
 *
 * @param[in]  report  The 8 bytes
 */
void _INPKeyboardReport(const uint8_t *report) {
    static uint8_t last[8];
    // The modifiers are a bit each, in the order of their codes.
    for (int m = 0;m < 8;m++) _INPKeyChange(KEY_LEFTCTRL + m,(report[0] >> m) & 1);
    for (int i = 2;i < 8;i++) {                                                     // Up : in the last, not in this.
        if (last[i] < KEY_A) continue;
        if (memchr(report + 2,last[i],6) == NULL) _INPKeyChange(last[i],false);
    }
    for (int i = 2;i < 8;i++) {                                                     // Down : in this (not "rollover", 1).
        if (report[i] >= KEY_A) _INPKeyChange(report[i],true);
    }
    memcpy(last,report,8);
}

/**
 * @brief      Every key up : the keyboard has gone.
 */
void _INPKeyboardReset(void) {
    static const uint8_t none[8] = { 0 };
    _INPKeyboardReport(none);
}

/**
 * @brief      Is a key down now ?
 *
 * @param[in]  key  Its USB code
 *
 * @return     true if it is
 */
bool INPKeyDown(uint8_t key) {
    return down[key];
}

/**
 * @return     The modifiers down now, as the bits of a USB report (KEY_MOD_xxx).
 */
uint8_t INPModifiers(void) {
    uint8_t modifiers = 0;
    for (int m = 0;m < 8;m++) if (down[KEY_LEFTCTRL + m]) modifiers |= 1 << m;
    return modifiers;
}

/**
 * @brief      As if a key had gone down or up (for tests, and for a program on the PC
 *             driving the keyboard).
 */
void INPSimulateKey(uint8_t key,bool isDown) {
    _INPKeyChange(key,isDown);
}

/**
 * @return     The next key pressed : its code, and the modifiers << 8. A key still held
 *             repeats. 0 if there is none.
 */
int INPReadKey(void) {
    // Pressed since last time : it is the one that repeats from now on.
    if (queueOut != queueIn) {
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        uint16_t key = queue[queueOut];
        queueOut = (queueOut + 1) % QUEUE_SIZE;
        repeatKey = key;repeatTime = SYSClock() + REPEAT_DELAY;
        return key;
    }
    if (repeatKey != 0 && !down[repeatKey & 0xFF]) repeatKey = 0;                   // Let go.
    if (repeatKey != 0 && (int32_t)(SYSClock() - repeatTime) >= 0) {
        repeatTime += REPEAT_RATE;
        return (repeatKey & 0xFF) | (INPModifiers() << 8);
    }
    return 0;
}

/**
 * @brief      What a key gives on a US keyboard, with the modifiers it was pressed with.
 *
 * @param[in]  key   From INPReadKey()
 *
 * @return     The ASCII character, or 0 if it gives none. CTRL with a letter is 1-26.
 */
char INPKeyCharacter(int key) {
    // In the order of the USB codes, from A.
    static const char plain[]   = "abcdefghijklmnopqrstuvwxyz1234567890\r\x1b\x08\t -=[]\\#;'`,./";
    static const char shifted[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()\r\x1b\x08\t _+{}|~:\"~<>?";
    uint8_t code = key & 0xFF,modifiers = key >> 8;
    if (code == KEY_102ND) code = KEY_BACKSLASH;
    // The keypad's are in another place.
    if (code >= KEY_KP_1 && code <= KEY_KP_0) return "1234567890"[code - KEY_KP_1];
    if (code == KEY_KP_ENTER) return '\r';
    if (code < KEY_A || code > KEY_SLASH) return 0;
    char c = ((modifiers & KEY_MOD_SHIFT) ? shifted : plain)[code - KEY_A];
    // CTRL and a letter.
    if ((modifiers & KEY_MOD_CTRL) && code <= KEY_Z) c &= 0x1F;
    return c;
}
