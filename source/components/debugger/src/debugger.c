// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      debugger.c
//      Purpose :   The debugger (F10) : stop the machine, look at it, and step through it
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Scroll Lock                     Stop ; and when stopped, run
//      F5, Escape                      Run
//      F6                              Run to the line chosen
//      F7                              Step : one instruction
//      F8                              Step over : the same, but a JSR's routine is run whole
//      F9                              The breakpoint on the line chosen, or off it
//      Up, Down, Page Up, Page Down    Choose a line of the code
//      Home                            Back to the program counter
//      0-9 A-F                         The code's address, a digit at a time
//      Shift and 0-9 A-F               The memory's address
//      Left, Right                     The memory, 16 bytes back or on (with Shift, 160)
//      R                               The memory as the CPU sees it, or the RAM (stock 64K)
//      Tab, held                       The picture
//
//      The breakpoints are the machine's (MCHSetBreakpoint()) : nothing is put in memory. 0 is
//      the one set here, and 1 is for F6 and F8, gone when it next stops.
//
//      The debugger's page is on the display, so while stopped the TED draws in a copy of the
//      picture, which goes back on the display when the machine runs.
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdlib.h>
#include <string.h>
#include "display_module.h"
#include "keyboard_module.h"
#include "sound_module.h"
#include "usb_keycodes.h"
#include "plus4_module.h"
#include "ted.h"
#include "cpu7501.h"
#include "textpage.h"
#include "debugger.h"
#include "cpu_debugger.h"

#define CODE_TOP        (7)                                                         // The disassembly's first row
#define CODE_ROWS       (22)
#define CODE_WIDTH      (36)
#define TED_LEFT        (42)                                                        // The TED's column
#define TED_WIDTH       (TXT_COLUMNS - TED_LEFT - 2)
#define STACK_ROW       (30)
#define MEMORY_TOP      (32)
#define MEMORY_ROWS     (10)
#define LEFT            (2)
#define WIDTH           (TXT_COLUMNS - 4)
#define PICTURE_SIZE    (DSP_STRIDE * DSP_HEIGHT)

#define KEYS            (16)                                                        // In the queue, a power of 2
#define SHIFTS          (0x22)                                                      // Either of them, in the modifiers
#define REPEAT_DELAY    (500)                                                       // ms before a held key repeats
#define REPEAT_RATE     (70)                                                        // and between repeats

static uint16_t keyQueue[KEYS];                                                     // From the keyboard's handler
static uint32_t keysIn = 0,keysOut = 0;
static bool startStopped = false;
void DBGStartStopped(void) { startStopped = true; }
static bool stopped = false;
static bool showing;                                                                // The page is (not the picture)
static char reason[48] = "";
static int breakpoint = -1;
static uint16_t code,codeTop;                                                       // The line chosen, and the first shown
static uint16_t memory = 0x0C00;                                                    // The first byte shown
static bool ramOnly = false;                                                        // The memory's is the RAM
static uint8_t *picture = NULL;                                                     // The copy of the display

// *******************************************************************************************
//
//                                  Stopping and running
//
// *******************************************************************************************

/**
 * @brief      Put the picture back on the display.
 */
static void _ShowPicture(void) {
    if (picture == NULL) return;
    memcpy(DSPGetFrameBuffer(),picture,PICTURE_SIZE);
    DSPFlush(0,DSP_HEIGHT);
}

/**
 * @brief      Put the debugger's page on the display.
 */
static void _ShowPage(void) {
    showing = true;
    TXTOpen(TXT_COLUMNS,TXT_ROWS,2);
}

/**
 * @brief      Stop the machine, where it is, and show the debugger.
 *
 * @param[in]  why  What to say at the top
 */
void DBGStop(const char *why) {
    snprintf(reason,sizeof(reason),"%s",why);
    code = cpu.pc;
    MCHSetBreakpoint(1,-1);                                                         // (F6's and F8's has done its job.)
    if (stopped) return;
    stopped = true;
    SNDMute(true);
    // The memory for the copy is taken the first time, and kept. (Without it the picture is just
    // drawn again when the machine runs.)
    if (picture == NULL) picture = malloc(PICTURE_SIZE);
    if (picture != NULL) memcpy(picture,DSPGetFrameBuffer(),PICTURE_SIZE);
    TEDDrawTo(picture);
    _ShowPage();
}

/**
 * @brief      Let the machine run.
 */
void DBGRun(void) {
    if (!stopped) return;
    stopped = false;
    _ShowPicture();
    TEDDrawTo(NULL);
    if (picture == NULL) TEDRedraw();
    MCHIgnoreKeys();MCHStartClock();
}

/**
 * @brief      Run one instruction, or take an interrupt. Nothing happens if it isn't stopped.
 */
void DBGStep(void) {
    if (!stopped) return;
    MCHStep();
    code = cpu.pc;
    strcpy(reason,"stepped");
}

/**
 * @return     true if the machine is stopped.
 */
bool DBGStopped(void) {
    return stopped;
}

/**
 * @brief      Set the breakpoint.
 *
 * @param[in]  address  Where the CPU is to stop, before running what is there ; -1 for none
 */
void DBGSetBreakpoint(int address) {
    breakpoint = address;
    MCHSetBreakpoint(0,address);
}

/**
 * @return     Where the breakpoint is, or -1
 */
int DBGBreakpoint(void) {
    return breakpoint;
}

// *******************************************************************************************
//
//                                      The page
//
// *******************************************************************************************

/**
 * @brief      An instruction in memory.
 *
 * @param[in]  address  Where
 * @param      bytes    Set to its 3 bytes
 * @param      text     Its text, or NULL
 *
 * @return     Its length
 */
static int _Instruction(uint16_t address,uint8_t *bytes,char *text) {
    for (int i = 0;i < 3;i++) bytes[i] = MCHPeek(address + i);
    return CPUDisassemble(address,bytes,text);
}

/**
 * @brief      Find a place a little before an instruction that, read from there, arrives at
 *             it. Code can't be read backwards, so this tries each place in turn : starting
 *             wrong nearly always comes right in a few instructions.
 *
 * @param[in]  address  The instruction
 * @param      before   Set to the one just before it, on the way ; or NULL
 *
 * @return     The place
 */
static uint16_t _Start(uint16_t address,uint16_t *before) {
    uint8_t bytes[3];
    for (int back = 16;back > 0;back--) {
        int at = -back,last = at;
        while (at < 0) { last = at;at += _Instruction(address + at,bytes,NULL); }
        if (at == 0) {
            if (before != NULL) *before = address + last;
            return address - back;
        }
    }
    if (before != NULL) *before = address - 1;                                      // (None does : what is there is data.)
    return address;
}

/**
 * @brief      The instruction before one : as the page has it, if it is there.
 *
 * @param[in]  address  Where it is
 *
 * @return     Where the one before is
 */
static uint16_t _Before(uint16_t address) {
    uint8_t bytes[3];
    uint16_t at = codeTop,before;
    for (int i = 0;i < CODE_ROWS;i++) {
        uint16_t next = at + _Instruction(at,bytes,NULL);
        if (next == address) return at;
        at = next;
    }
    _Start(address,&before);
    return before;
}

/**
 * @brief      The disassembly, with the line chosen on it.
 */
static void _DrawCode(void) {
    uint8_t bytes[3];
    char text[CPU_DISASSEMBLY];
    // Is the line chosen on the page as it is ? If not, start the page a few lines before it.
    uint16_t at = codeTop;
    bool there = false;
    for (int i = 0;i < CODE_ROWS && !there;i++) {
        there = (at == code);
        at += _Instruction(at,bytes,NULL);
    }
    if (!there) codeTop = _Start(code,NULL);
    at = codeTop;
    for (int i = 0;i < CODE_ROWS;i++) {
        char hex[10] = "";
        int length = _Instruction(at,bytes,text);
        for (int b = 0;b < length;b++) snprintf(hex + b * 3,4,"%02x ",bytes[b]);
        // > is where the CPU is, and * the breakpoint.
        const char here = at == cpu.pc ? '>' : ' ',stop = at == breakpoint ? '*' : ' ';
        if (at == code) TXTPrint(CODE_TOP + i,LEFT,CODE_WIDTH,TXT_CHOSEN,"%c%c %04x  %-9s  %s",here,stop,at,hex,text);
        else if (at == cpu.pc) TXTPrint(CODE_TOP + i,LEFT,CODE_WIDTH,TXT_HERE,"%c%c %04x  %-9s  %s",here,stop,at,hex,text);
        else TXTFields(CODE_TOP + i,LEFT,CODE_WIDTH,"%c%c %04x  \t%-9s  %s",here,stop,at,hex,text);
        if (at == breakpoint) TXTPrint(CODE_TOP + i,LEFT + 3,4,TXT_BREAK,"%04x",at);
        at += length;
    }
}

/**
 * @brief      The CPU's registers, and what it sees at $8000 and $C000.
 */
static void _DrawRegisters(void) {
    static const char *slot[4] = { "basic","3-plus-1","cart 1","cart 2" },*high[4] = { "kernal","3-plus-1","cart 1","cart 2" };
    char flags[9];
    bool rom;
    int lo,hi;
    // A letter for each flag that is set.
    for (int i = 0;i < 8;i++) flags[i] = (cpu.p & (0x80 >> i)) ? "nv-bdizc"[i] : '.';
    flags[8] = '\0';
    MCHBanking(&rom,&lo,&hi);
    TXTPut(3,LEFT,WIDTH,TXT_NAME,"pc    a   x   y   sp  flags     irq   cycles       8000      c000");
    TXTPrint(4,LEFT,WIDTH,TXT_VALUE,"%04x  %02x  %02x  %02x  %02x  %s  %s  %-11u  %-8s  %s",cpu.pc,cpu.a,cpu.x,cpu.y,cpu.s,flags,
             cpu.irq ? "low " : "high",(unsigned)MCHFrameCycles(),rom ? slot[lo] : "ram",rom ? high[hi] : "ram");
}

/**
 * @brief      The TED : what it is doing, then its registers.
 */
static void _DrawTED(void) {
    static const char *modes[8] = { "text","multicolour text","bitmap","multicolour bitmap",
                                    "extended colour text","invalid (black)","invalid (black)","invalid (black)" };
    const uint8_t *r = ted.reg;
    int row = CODE_TOP;
    #define LINE(...)       TXTFields(row++,TED_LEFT,TED_WIDTH,__VA_ARGS__)
    #define IRQS(v)         (v) & 2 ? "raster " : "",(v) & 8 ? "1 " : "",(v) & 16 ? "2 " : "",(v) & 64 ? "3" : ""
    char text[32];                                                                  // Two columns of names, 17 apart
    snprintf(text,sizeof(text),"%d of %d",ted.raster,ted.lines);
    LINE("line    \t%-12s\tcycle   \t%d of %d",text,ted.cycle,ted.lineCycles);
    LINE("mode    \t%s",modes[((r[0x06] >> 4) & 6) | ((r[0x07] >> 4) & 1)]);
    snprintf(text,sizeof(text),"%d x %d",r[0x07] & 8 ? 40 : 38,r[0x06] & 8 ? 25 : 24);
    LINE("size    \t%-12s\tpicture \t%s",text,r[0x06] & 16 ? "on" : "off");
    snprintf(text,sizeof(text),"%d,%d",r[0x07] & 7,r[0x06] & 7);
    LINE("scroll  \t%-12s\tspeed   \t%s",text,r[0x13] & 2 ? "single" : "double");
    LINE("colours \t%04x        \tcodes   \t%04x",(r[0x14] & 0xF8) << 8,((r[0x14] & 0xF8) << 8) + 0x400);
    // The characters are on a 1K boundary, or with 256 of them or extended colour, a 2K.
    LINE("shapes  \t%04x        \tbitmap  \t%04x %s",(r[0x13] & ((r[0x06] & 0x40) || (r[0x07] & 0x80) ? 0xF8 : 0xFC)) << 8,
         (r[0x12] & 0x38) << 10,r[0x12] & 4 ? "rom" : "ram");
    LINE("cursor  \t%d",((r[0x0C] & 3) << 8) | r[0x0D]);
    row++;
    for (int t = 0;t < 3;t++) LINE("timer %d \t%04x %s",t + 1,(ted.timer[t] >> 1) & 0xFFFF,ted.timerRunning[t] ? "" : "stopped");
    LINE("irqs on \t%s%s%s%s",IRQS(r[0x0A]));
    LINE("flagged \t%s%s%s%s",IRQS(ted.irqStatus));
    LINE("irq at  \t%-12d\tvolume  \t%d",((r[0x0A] & 1) << 8) | r[0x0B],(r[0x11] & 15) > 8 ? 8 : r[0x11] & 15);
    LINE("voice 1 \t%03x %-8s\tvoice 2 \t%03x %s",r[0x0E] | ((r[0x12] & 3) << 8),r[0x11] & 16 ? "on" : "",
         r[0x0F] | ((r[0x10] & 3) << 8),r[0x11] & 32 ? "on" : (r[0x11] & 64 ? "noise" : ""));
    row++;
    // As they would be read.
    for (int i = 0;i < 32;i += 8) {
        char hex[28] = "";
        for (int b = 0;b < 8;b++) snprintf(hex + b * 3,4,"%02x ",MCHPeek(0xFF00 + i + b));
        LINE("ff%02x  \t%s",i,hex);
    }
}

/**
 * @brief      A byte of the memory shown.
 */
static uint8_t _Byte(uint16_t address) {
    return ramOnly ? *MCHVideoMemory(address,false) : MCHPeek(address);
}

/**
 * @brief      The stack, then the memory, in hex and as characters.
 */
static void _DrawMemory(void) {
    char hex[52] = "",characters[17];
    // The last byte pushed is first.
    for (int i = 0;i < 16 && cpu.s + 1 + i < 0x100;i++) snprintf(hex + i * 3,4,"%02x ",MCHPeek(0x101 + cpu.s + i));
    TXTFields(STACK_ROW,LEFT,WIDTH,"stack \t%s",hex);
    for (int row = 0;row < MEMORY_ROWS;row++) {
        uint16_t at = memory + row * 16;
        for (int i = 0;i < 16;i++) {
            uint8_t b = _Byte(at + i);
            snprintf(hex + i * 3,4,"%02x ",b);
            // ASCII and PETSCII, and the screen's codes 1 to 26 as small letters.
            characters[i] = (b >= 32 && b < 91) ? b : (b >= 1 && b <= 26) ? 'a' + b - 1 : '.';
        }
        characters[16] = '\0';
        TXTFields(MEMORY_TOP + row,LEFT,WIDTH,"%04x  \t%s  %s%s",at,hex,characters,row == 0 && ramOnly ? "  ram" : "");
    }
}

/**
 * @brief      Make the page, and draw what has changed.
 */
static void _Draw(void) {
    TXTClear();
    TXTPrint(1,LEFT,WIDTH,TXT_HERE,"Debugger : %s",reason);
    _DrawRegisters();
    _DrawCode();
    _DrawTED();
    _DrawMemory();
    TXTPut(TXT_ROWS - 2,LEFT,WIDTH,TXT_NAME,"F1 reset  F2 pc  F5 run  F6 to here  F7 step  F8 over  F9 break  Tab picture");
    TXTPut(TXT_ROWS - 1,LEFT,WIDTH,TXT_NAME,"0-F code address  Shift 0-F memory  Left/Right memory  R ram");
    TXTShow();
}

// *******************************************************************************************
//
//                                        The keys
//
// *******************************************************************************************

/**
 * @brief      Run until the CPU gets to an address (or to the breakpoint).
 *
 * @param[in]  address  Where
 */
static void _RunTo(uint16_t address) {
    MCHSetBreakpoint(1,address);
    DBGRun();
}

/**
 * @brief      A hex digit's value.
 *
 * @param[in]  key  A key's USB code
 *
 * @return     0 to 15, or -1 if it isn't one
 */
static int _Digit(int key) {
    if (key == KEY_0) return 0;
    if (key >= KEY_1 && key <= KEY_9) return key - KEY_1 + 1;
    if (key >= KEY_A && key < KEY_A + 6) return key - KEY_A + 10;
    return -1;
}

/**
 * @brief      A key, with the machine stopped.
 *
 * @param[in]  key  Its USB code, and the modifiers in the next 8 bits
 */
static void _Key(int key) {
    uint8_t bytes[3];
    int codeKey = key & 0xFF,digit = _Digit(codeKey);
    bool shift = ((key >> 8) & SHIFTS) != 0;
    int lines = 0;
    if (digit >= 0) {
        // The digits go in at the right, so any four are an address.
        uint16_t *address = shift ? &memory : &code;
        *address = (*address << 4) | digit;
        return;
    }
    switch (codeKey) {
        case KEY_F1:        MCHReset();code = cpu.pc;break;                         // F1
        case KEY_F1 + 1:                                                            // F2, as Home
        case KEY_HOME:      code = cpu.pc;break;
        case KEY_F1 + 4:    case KEY_ESC:   case KEY_SCROLLLOCK:
            DBGRun();
            break;                                         // F5
        case KEY_F1 + 5:    _RunTo(code);break;                                     // F6
        case KEY_F1 + 6:    DBGStep();break;                                        // F7
        case KEY_F1 + 7:                                                            // F8 : only a JSR is different
            if (MCHPeek(cpu.pc) == 0x20) _RunTo(cpu.pc + 3); else DBGStep();
            break;
        case KEY_F1 + 8:    DBGSetBreakpoint(breakpoint == code ? -1 : code);break; // F9
        case KEY_UP:        lines = -1;break;
        case KEY_DOWN:      lines = 1;break;
        case KEY_PAGEUP:    lines = -CODE_ROWS;break;
        case KEY_PAGEDOWN:  lines = CODE_ROWS;break;
        case KEY_LEFT:      memory -= shift ? 16 * MEMORY_ROWS : 16;break;
        case KEY_RIGHT:     memory += shift ? 16 * MEMORY_ROWS : 16;break;
        case KEY_A + 'R' - 'A': ramOnly = !ramOnly;break;
    }
    for (;lines < 0;lines++) code = _Before(code);
    for (;lines > 0;lines--) code += _Instruction(code,bytes,NULL);
}

/**
 * @brief      A key has gone down (in the keyboard's handler). It is put in a queue, for DBGUpdate().
 *
 * @param[in]  code       Its USB code
 * @param[in]  modifiers  Those down with it
 *
 * @return     true if it is the debugger's
 */
bool DBGKey(uint8_t code,uint8_t modifiers) {
    if (!stopped && code != KEY_SCROLLLOCK) return false;
    keyQueue[keysIn % KEYS] = code | (modifiers << 8);
    __atomic_store_n(&keysIn,keysIn + 1,__ATOMIC_RELEASE);
    return true;
}

/**
 * @brief      Call it all the time : do what the keys say.
 *
 * @return     true if the machine is stopped, so shouldn't run
 */
bool DBGUpdate(void) {
    static int held = 0;                                                            // The last pressed, which repeats
    static uint32_t repeatAt = 0;
    if (startStopped) { startStopped = false;DBGStop("power on"); }
    while (keysOut != __atomic_load_n(&keysIn,__ATOMIC_ACQUIRE)) {
        const int key = keyQueue[keysOut++ % KEYS];
        held = key;repeatAt = COMClock() + REPEAT_DELAY;
        if (stopped) _Key(key); else if (key == KEY_SCROLLLOCK) DBGStop("stopped");
    }
    if (!stopped) { held = 0;return false; }
    if (held != 0 && !KBDIsUSBKeyDown(held & 0xFF)) held = 0;
    if (held != 0 && (held & 0xFF) != KEY_SCROLLLOCK && (int32_t)(COMClock() - repeatAt) >= 0) {
        repeatAt = COMClock() + REPEAT_RATE;
        _Key(held);
        if (!stopped) return false;
    }
    bool tab = KBDIsUSBKeyDown(KEY_TAB);                                            // Tab shows the picture for as long as it's down.
    if (tab && showing) { showing = false;_ShowPicture(); }
    if (!tab && !showing) _ShowPage();
    if (showing) _Draw();
    return true;
}

/**
 * @brief      A row of the page as text, for the tests.
 *
 * @param[in]  row  From 0
 *
 * @return     It, or NULL after the last, or if the machine isn't stopped
 */
const char *DBGLine(int row) {
    return stopped ? TXTLine(row) : NULL;
}
