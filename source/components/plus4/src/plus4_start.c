// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      plus4_start.c
//      Purpose :   Typing for the user, and starting programs, tapes, disks and cartridges
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Text goes into the kernal's keyboard buffer ($0527, 8 characters, the count at $EF)
//      a line at a time. The first waits until BASIC is ready (READY. is on the screen with
//      the cursor below it), the others until the kernal is waiting for a key, so they can
//      answer a program's questions too.
//
//      Starting a program is a power on, then, by the file's extension :
//
//          .prg .p00                   Put in memory at its load address as LOAD would, then
//                                      RUN (or SYS, if it isn't a BASIC program)
//          .d64 .d71 .d81              In unit 8, then LOAD"*",8,1 and RUN
//          .tap                        In the datasette, PLAY pressed, then LOAD"",1,1 and
//                                      RUN, or SYS for machine code
//          .crt .bin .rom              Plugged in
//
//      While it is getting going MCHStarting() is true, and the machine is run flat out.
//
// *******************************************************************************************
// *******************************************************************************************

#include <strings.h>
#include <stdlib.h>
#include <string.h>
#include "files_module.h"
#include "cpu7501.h"
#include "drive.h"
#include "tape.h"
#include "plus4_module_local.h"

#define KEY_BUFFER      (0x0527)                                                    // The kernal's and the screen's places
#define KEY_COUNT       (0x00EF)
#define KEY_MAX         (8)
#define SCREEN          (0x0C00)
#define CURSOR_ROW      (0x00CD)
#define VARIABLES       (0x002D)                                                    // BASIC's program ends : $2D to $32
#define WAIT_KEY        (0xD90A)                                                    // The kernal waits for a key here,
#define WAIT_KEY_END    (0xD90F)                                                    // in both its versions
#define KEY_SETTLE      (2)                                                         // Frames of that to typing
#define BASIC           (0x1001)                                                    // Where its programs start
#define TAPE_HEADER     (0x0333)                                                    // Start, end and name, from the tape
#define SETTLE          (10)                                                        // Frames from READY. to typing

static char typing[512] = "";                                                       // Still to type
static int typed = 0;                                                               // Where in it
static char program[STG_MAX_PATH] = "";                                             // To load when BASIC is ready
static bool starting = false;                                                       // Flat out until it has been typed
static int readyFrames = 0;                                                         // How long it has been ready for more
static bool first = true;                                                           // Nothing has been typed yet

/**
 * @brief      Is BASIC waiting for a line, with READY. above the cursor ?
 */
static bool _Ready(void) {
    // (Screen codes have A as 1.)
    static const uint8_t ready[6] = { 18,5,1,4,25,46 };                             // READY. in screen codes
    // READY. is on the line above the cursor.
    int row = MCHPeek(CURSOR_ROW);
    if (row < 1 || row > 24 || MCHPeek(KEY_COUNT) != 0) return false;
    for (int i = 0;i < 6;i++) {
        if (MCHPeek(SCREEN + (row - 1) * 40 + i) != ready[i]) return false;
    }
    return true;
}

/**
 * @brief      Is the kernal waiting for a key ?
 */
// This is in the kernal's own loop for a key, so a program using INPUT or GET is seen too.
static bool _Waiting(void) {
    return cpu.pc >= WAIT_KEY && cpu.pc <= WAIT_KEY_END && MCHPeek(KEY_COUNT) == 0;
}

/**
 * @brief      Two bytes in memory, low first.
 *
 * @param[in]  address  The first
 *
 * @return     The number
 */
static int _Word(int address) {
    return MCHPeek(address) | (MCHPeek(address + 1) << 8);
}

/**
 * @brief      Run what LOAD"",1,1 has read from a tape, to where it was saved from : a BASIC
 *             program, or machine code if the tape's header says so. A header that makes no
 *             sense is a loader's code, put in the tape's buffer, or a program saved from
 *             elsewhere : those start again from power on, with LOAD alone.
 */
static void _RunTape(void) {
    // The header stays in the tape buffer : where the program starts and ends.
    int start = _Word(TAPE_HEADER),end = _Word(TAPE_HEADER + 2);
    char run[24] = "RUN\n";
    // It isn't BASIC's, but makes sense : machine code, which starts where it loaded.
    if (start > BASIC && end > start && (start & 0xFF) != (BASIC & 0xFF)) {
        snprintf(run,sizeof(run),"SYS%d\n",start);
    } else if (start != BASIC) {
        TAPRewind();
        MCHReset();
        TAPPlay(true);
        // LOAD alone puts it at BASIC's start, wherever it came from.
        snprintf(run,sizeof(run),"LOAD\nRUN\n");
        starting = true;
    }
    MCHType(run);
}

/**
 * @brief      Type text. \n is RETURN ; letters are typed unshifted.
 */
void MCHType(const char *text) {
    // What was still to be typed moves to the front, and this goes after it.
    size_t left = strlen(typing + typed);
    memmove(typing,typing + typed,left + 1);
    typed = 0;
    snprintf(typing + left,sizeof(typing) - left,"%s",text);
}

/**
 * @brief      Is there anything still to type, or a program to load ?
 *
 * @return     true if there is
 */
bool MCHTyping(void) {
    return typing[typed] != '\0' || program[0] != '\0';
}

/**
 * @brief      Is a program being started ? The machine runs flat out until it has been.
 *
 * @return     true from MCHStart() until everything is typed
 */
bool MCHStarting(void) {
    return starting;
}

/**
 * @brief      Put a .prg (or .p00) in memory, as LOAD"name",8,1 would : at the address in its
 *             first two bytes, with BASIC's program ended after it.
 *
 * @param[in]  name  The file
 *
 * @return     false if it can't be read.
 */
bool MCHLoadProgram(const char *name) {
    STGFILE *f = STGOpen(name,"r");
    if (f == NULL) { LOG("Can't read %s",name);return false; }
    uint8_t header[26];
    // "C64File" and a name, before the program itself.
    if (STGRead(f,header,26) != 26 || memcmp(header,"C64File",7) != 0) STGSeek(f,0);   // (A .p00's header.)
    int low = STGGetByte(f),high = STGGetByte(f),c;
    if (high == -1) { STGClose(f);return false; }
    uint32_t address = low | (high << 8),start = address;
    // (Stopping before the I/O.)
    while (address < 0xFD00 && (c = STGGetByte(f)) != -1) MCHPoke(address++,c);
    STGClose(f);
    LOG("%s : $%04X-$%04X",name,(int)start,(int)address - 1);
    // BASIC's program ends here, and so its variables and arrays start : three pointers.
    for (int p = VARIABLES;p <= VARIABLES + 4;p += 2) {
        MCHPoke(p,address & 0xFF);MCHPoke(p + 1,address >> 8);
    }
    MCHPoke(0x9D,address & 0xFF);MCHPoke(0x9E,address >> 8);                        // (Where LOAD leaves the end.)
    char run[24];
    // A program at (or over) BASIC's start is run, and anything else is called.
    if (start <= 0x1001 && address > 0x1001) snprintf(run,sizeof(run),"RUN\n");
    else snprintf(run,sizeof(run),"SYS%d\n",(int)start);
    MCHType(run);
    return true;
}

/**
 * @brief      Power on, and start a program, tape, disk or cartridge.
 *
 * @param[in]  name  The file : its extension says what it is
 *
 * @return     false if it can't be used.
 */
bool MCHStart(const char *name) {
    // The extension says what it is.
    const char *dot = strrchr(name,'.');
    #define IS(e)   (dot != NULL && strcasecmp(dot,e) == 0)
    if (!STGExists(name,NULL)) { LOG("Can't read %s",name);return false; }
    // A cartridge starts itself.
    if (IS(".crt") || IS(".bin") || IS(".rom")) return MCHInsertCartridge(name);
    if (IS(".prg") || IS(".p00")) {
        MCHReset();
        // It goes in memory when BASIC is ready, as powering on clears it.
        snprintf(program,sizeof(program),"%s",name);
    } else if (IS(".d64") || IS(".d71") || IS(".d81")) {
        if (!DRVInsert(0,name)) return false;
        MCHReset();
        // The first program on the disk.
        MCHType("LOAD\"*\",8,1\nRUN\n");
    } else if (IS(".tap")) {
        if (!TAPInsert(name)) return false;
        MCHReset();
        // PLAY is pressed already, so the kernal doesn't ask for it.
        TAPPlay(true);
        MCHType("LOAD\"\",1,1\n\001");                                              // (\001 : run what loaded.)
    } else {
        LOG("Don't know how to start %s",name);
        return false;
    }
    starting = true;
    return true;
}

/**
 * @brief      A reset : forget what was being typed.
 */
void _MCHStartCancel(void) {
    typing[0] = program[0] = '\0';
    typed = 0;starting = false;readyFrames = 0;first = true;
}

/**
 * @brief      At the start of each frame : type some more, if BASIC is ready for it.
 */
void _MCHStartFrame(void) {
    if (!MCHTyping()) { starting = false;return; }
    // The first time, wait for READY. After that, for the kernal to want a key.
    bool ready = first ? _Ready() : _Waiting();
    readyFrames = ready ? readyFrames + 1 : 0;
    // It must stay ready for a few frames, as it may just be passing.
    if (readyFrames < (first ? SETTLE : KEY_SETTLE)) return;
    readyFrames = 0;first = false;
    if (program[0] != '\0') {
        MCHLoadProgram(program);
        program[0] = '\0';
        return;
    }
    if (typing[typed] == '\001') {                                                  // A tape's program has loaded
        typed++;
        _RunTape();
        if (first) return;                                                          // (It has powered on again.)
    }
    // Up to 8 characters at a time, straight into the kernal's keyboard buffer.
    int n = 0;
    while (n < KEY_MAX && typing[typed] != '\0') {
        char c = typing[typed++];
        // PETSCII's unshifted letters are ASCII's capitals.
        if (c >= 'a' && c <= 'z') c -= 32;
        MCHPoke(KEY_BUFFER + n++,c == '\n' ? 13 : (uint8_t)c);
        if (c == '\n') break;                                                       // (The next line waits.)
    }
    MCHPoke(KEY_COUNT,n);
}
