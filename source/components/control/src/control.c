// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      control.c
//      Purpose :   Control of the Mindset from the PC, over the serial link.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A program on the PC (source/scripts/control.py) sends commands over the serial
//      link : on the board the USB-C port the log uses, in the runtime a TCP port (-control).
//      They are done by CTLUpdate(), between the Plus/4's frames.
//
//      A command is a line of text : a word, then its arguments, separated by spaces. Every
//      number, and every name or data, is in hex (names and data as two digits a byte), so
//      nothing needs quoting. The reply is a line : "OK", perhaps followed by a space and
//      the answer, or "ERR" and a message.
//
//      HELLO                       Start : the log is turned off. OK PLUS4CONTROL <version>
//      BYE                         End : the log is turned on again (also after 10s silence).
//      STATUS                      OK <paused> <frames to run> <frames run> <typing> <stopped in the debugger> <starting>
//      DIR <dir>                   OK <entries> : each <D or F>:<size>:<name>, comma separated
//      READ <file> <offset> <n>    OK <data> : up to n bytes (n up to 4096) from offset
//      WRITE <file> <offset> <data>   Write into an existing file (extending it at its end)
//      CREATE <file>               A new empty file (replacing any)
//      DELETE <file>               Delete a file, or an empty directory
//      RENAME <old> <new>
//      MKDIR <dir>
//      NEWDISK <file> <name> <id>  A new, formatted, D64, D71 or D81 (by its extension)
//      MOUNT <drive> <file>        Drive 0-3 (8 to 11) : a disk image, or a directory
//      UNMOUNT <drive>             It is in the top directory
//      DISK <drive>                OK <file> : the image, or the directory (with a / after)
//      START <file>                As the menu's : power on, and run it
//      TAPE [file]                 Put a tape in. No file : take it out
//      PLAY <0 or 1>               The datasette's STOP or PLAY
//      CART [file]                 Plug in a cartridge, and power on. No file : unplug it
//      REGS                        OK PC A X Y SP P
//      SETREG <reg> <value>        Any of those
//      PEEK <address> <n>          OK <data> : up to 4096 bytes, as the CPU sees them
//      POKE <address> <data>       As the CPU would : the I/O too
//      PEEKRAM, POKERAM            The same, in the RAM, whatever is in front of it
//      TYPE <text>                 Type it (wait until STATUS says it has been)
//      SCREEN                      OK <40 x 25 screen codes>, from where the TED is showing
//      JOY <port> <bits>           Hold joystick 1 or 2 : 1 up 2 down 4 left 8 right 10 fire
//      STOP, GO, STEP              The debugger's
//      BREAK [address]             Its breakpoint. No address : none
//      POWER                       Power it on again
//      RUN <frames>                Run that many frames, then pause
//      RESET                       Its reset button
//      PAUSE, RESUME               Stop and start it
//      KEYS <modifiers> [codes]    Hold these USB keys (hex pairs, 6 at most), until the next KEYS
//      MENU                        OK, and if the menu is open the row chosen and its text, 40 x 20
//      SOUND                       OK <data> : the last 10ms played, 16 bit samples, left, right
//      LINE <y>                    OK <count><colour>... : a line of the display (720), count 3
//                                  digits, colour 6 (red, green, blue) ; or = as the one above
//      SPEED [n]                   Speed : 1-16 times, 0 flat out. OK <speed>
//      STATS                       OK <us> <the CPU's cycles> <us busy> <frames> <free memory>
//      TURBO [0 or 1]              The turbo CPU. OK <it>
//      TASKS                       OK <name>:<core>:<us>, ... since the last TASKS (the board)
//

#include <string.h>
#include <strings.h>
#include <ctype.h>
#include "control_module.h"
#include "plus4_module.h"
#include "cpu7501.h"
#include "ted.h"
#include "tape.h"
#include "drive.h"
#include "image.h"
#include "debugger.h"
#include "keyboard_module.h"
#include "sound_module.h"
#include "files_module.h"
#include "display_module.h"

#define VERSION         (1)
#define MAX_DATA        (4096)                                                      // Bytes a command or reply carries
#define LINE_SIZE       (DSP_WIDTH * 9 + 64)                                        // (A LINE, with every pixel different)
#define TIMEOUT_MS      (10000)                                                     // Silence : the log comes back.
#define TIME_SLICE_MS   (20)                                                        // Longest CTLUpdate() runs for

static char command[LINE_SIZE];                                                     // The line coming in
static int commandLength = 0;
static char reply[LINE_SIZE];                                                       // The line going out
static uint8_t data[MAX_DATA];
static bool connected = false;
static uint32_t lastCommand;

// *******************************************************************************************
//
//                                      Arguments
//
// *******************************************************************************************

static char *arguments[4];
static int argumentCount;

static int _Digit(char c) {
    c = toupper(c);
    return (c >= '0' && c <= '9') ? c - '0' : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
}

//
//      An argument as a number.
//
static bool _Number(int n,uint32_t *value) {
    if (n >= argumentCount || *arguments[n] == '\0') return false;
    *value = 0;
    for (char *p = arguments[n];*p != '\0';p++) {
        int d = _Digit(*p);
        if (d < 0) return false;
        *value = (*value << 4) | d;
    }
    return true;
}

//
//      An argument as bytes (two digits each), into a buffer : returns the count, -1 if bad.
//
static int _Bytes(int n,uint8_t *buffer,int size) {
    if (n >= argumentCount) return -1;
    char *p = arguments[n];
    int count = 0;
    while (p[0] != '\0') {
        int h = _Digit(p[0]),l = (p[1] != '\0') ? _Digit(p[1]) : -1;
        if (h < 0 || l < 0 || count >= size) return -1;
        buffer[count++] = (h << 4) | l;
        p += 2;
    }
    return count;
}

//
//      An argument as a name (bytes, ended with a zero).
//
static bool _Name(int n,char *name) {
    int count = _Bytes(n,(uint8_t *)name,FS_MAXFILENAMESIZE);
    if (count < 0) return false;
    name[count] = '\0';
    return true;
}

// *******************************************************************************************
//
//                                      Replies
//
// *******************************************************************************************

static void _Reply(const char *text) {
    strcpy(reply,text);
}

static void _AddHex(const uint8_t *bytes,int count) {
    static const char hex[] = "0123456789ABCDEF";
    char *p = reply + strlen(reply);
    for (int i = 0;i < count && p - reply < LINE_SIZE - 4;i++) {
        *p++ = hex[bytes[i] >> 4];*p++ = hex[bytes[i] & 15];
    }
    *p = '\0';
}

static void _AddText(const char *format,uint32_t value) {
    int n = strlen(reply);
    snprintf(reply + n,LINE_SIZE - n,format,(unsigned)value);
}

static void _Error(const char *message,int32_t code) {
    snprintf(reply,LINE_SIZE,"ERR %s (%d)",message,(int)code);
}

// *******************************************************************************************
//
//                                      File commands
//
// *******************************************************************************************

static void _Dir(void) {
    char name[FS_MAXFILENAMESIZE+1];
    if (!_Name(1,name)) { _Error("name",0);return; }
    int32_t h = FSOpenDirectory(name[0] == '\0' ? "/" : name);
    if (h < 0) { _Error("directory",h);return; }
    _Reply("OK ");
    FSOBJECTINFO info;
    bool first = true;
    int32_t e;
    while ((e = FSReadDirectory(h,&info)) == 0 || e == FSERR_BADNAME) {
        if (e != 0) continue;                                                       // (Too long a name.)
        if (strlen(reply) + strlen(info.name) * 2 + 16 >= LINE_SIZE) break;
        if (!first) strcat(reply,",");
        first = false;
        _AddText(info.isDirectory ? "D:%X:" : "F:%X:",info.size);
        _AddHex((uint8_t *)info.name,strlen(info.name));
    }
    FSCloseDirectory(h);
}

static void _Read(void) {
    char name[FS_MAXFILENAMESIZE+1];
    uint32_t offset,count;
    if (!_Name(1,name) || !_Number(2,&offset) || !_Number(3,&count) || count > MAX_DATA) { _Error("arguments",0);return; }
    int32_t h = FSOpen(name);
    if (h < 0) { _Error("open",h);return; }
    int32_t got = FSSeek(h,offset);
    if (got >= 0) got = FSRead(h,data,count);
    FSClose(h);
    if (got < 0 && got != FSERR_EOF) { _Error("read",got);return; }
    _Reply("OK ");
    _AddHex(data,got < 0 ? 0 : got);
}

static void _Write(void) {
    char name[FS_MAXFILENAMESIZE+1];
    uint32_t offset;
    int count = _Bytes(3,data,MAX_DATA);
    if (!_Name(1,name) || !_Number(2,&offset) || count < 0) { _Error("arguments",0);return; }
    int32_t h = FSOpen(name);
    if (h < 0) { _Error("open",h);return; }
    int32_t done = FSSeek(h,offset);
    if (done >= 0) done = FSWrite(h,data,count);
    int32_t closed = FSClose(h);
    if (done != count) { _Error("write",done);return; }
    if (closed < 0) { _Error("close",closed);return; }
    _Reply("OK");
}

static void _NameCommand(int32_t (*action)(char *),const char *what) {
    char name[FS_MAXFILENAMESIZE+1];
    if (!_Name(1,name)) { _Error("name",0);return; }
    int32_t e = action(name);
    if (e < 0) _Error(what,e); else _Reply("OK");
}

static int32_t _DeleteAny(char *name) {                                             // A file, or an empty directory
    int32_t h = FSOpenDirectory(name);
    if (h >= 0) {                                                                   // It is a directory.
        FSCloseDirectory(h);
        return FSDeleteDirectory(name);
    }
    return FSDelete(name);
}

static void _Rename(void) {
    char from[FS_MAXFILENAMESIZE+1],to[FS_MAXFILENAMESIZE+1];
    if (!_Name(1,from) || !_Name(2,to)) { _Error("names",0);return; }
    int32_t e = FSRename(from,to);
    if (e < 0) _Error("rename",e); else _Reply("OK");
}

// *******************************************************************************************
//
//                                      The Plus/4's commands
//
// *******************************************************************************************

/**
 * @brief      Reply that it worked, or why it didn't.
 */
static void _Result(bool ok,const char *why) { if (ok) _Reply("OK"); else _Error(why,0); }

/**
 * @brief      NEWDISK : a blank image, then formatted.
 */
static void _NewDisk(void) {
    static const struct { const char *extension;int32_t size; } kinds[] = { { ".d64",174848 },{ ".d71",349696 },{ ".d81",819200 } };
    static IMAGE image;
    char name[FS_MAXFILENAMESIZE+1];
    uint8_t title[16],id[2];
    int32_t left = 0;
    const int length = _Bytes(2,title,16);
    if (!_Name(1,name) || length < 0 || _Bytes(3,id,2) != 2) { _Error("arguments",0);return; }
    const int n = strlen(name);
    for (int i = 0;i < 3;i++) if (n > 4 && strcasecmp(name + n - 4,kinds[i].extension) == 0) left = kinds[i].size;
    if (left == 0) { _Error("a disk is a .d64, .d71 or .d81",0);return; }
    STGFILE *f = STGOpen(name,"w");
    if (f == NULL) { _Error("create",0);return; }
    memset(data,0,sizeof(data));
    for (;left > 0;left -= MAX_DATA) STGWrite(f,data,left < MAX_DATA ? left : MAX_DATA);
    const bool ok = STGClose(f) && IMGOpen(&image,name) && IMGFormat(&image,title,length,id);
    IMGRelease();
    _Result(ok,"it couldn't all be written");
}

/**
 * @brief      MOUNT (a disk in) and UNMOUNT (out).
 */
static void _Mount(bool in) {
    uint32_t drive;
    char name[FS_MAXFILENAMESIZE+1];
    if (!_Number(1,&drive) || drive >= DRV_UNITS || (in && !_Name(2,name))) { _Error("arguments",0);return; }
    _Result(DRVInsert(drive,in ? name : NULL),"not a disk image or directory");
}

static void _Disk(void) {
    uint32_t drive;
    if (!_Number(1,&drive) || drive >= DRV_UNITS) { _Error("drive",0);return; }
    _Reply("OK ");
    _AddHex((const uint8_t *)DRVDisk(drive),strlen(DRVDisk(drive)));
}

static void _Start(void) {
    char name[FS_MAXFILENAMESIZE+1];
    if (!_Name(1,name) || !STGExists(name,NULL)) { _Error("it isn't there",0);return; }
    MCHRemoveCartridge();                                                           // (It would start instead.)
    _Result(MCHStart(name),"it can't be started");
}

static void _Tape(void) {
    char name[FS_MAXFILENAMESIZE+1];
    if (argumentCount < 2) { TAPInsert(NULL);_Reply("OK"); }
    else _Result(_Name(1,name) && TAPInsert(name),"not a .tap");
}

static void _Play(void) {
    uint32_t on;
    if (!_Number(1,&on) || on > 1) { _Error("arguments",0);return; }
    TAPPlay(on != 0);
    _Result(TAPPlayPressed() == (on != 0),"there's no tape in");
}

static void _Cartridge(void) {
    char name[FS_MAXFILENAMESIZE+1];
    if (argumentCount < 2) { MCHRemoveCartridge();_Reply("OK"); }
    else _Result(_Name(1,name) && MCHInsertCartridge(name),"not a cartridge");
}

static void _Status(void) {
    _Reply("OK");
    _AddText(" %d",MCHPaused());_AddText(" %X",MCHFramesLeft());_AddText(" %X",MCHStatistics()->frames);
    _AddText(" %d",MCHTyping());_AddText(" %d",DBGStopped());_AddText(" %d",MCHStarting());
}

static void _Registers(void) {
    _Reply("OK");
    _AddText(" %04X",cpu.pc);_AddText(" %02X",cpu.a);_AddText(" %02X",cpu.x);
    _AddText(" %02X",cpu.y);_AddText(" %02X",cpu.s);_AddText(" %02X",cpu.p);
}

static void _SetRegister(void) {
    uint32_t value;
    if (!_Number(2,&value) || value > 0xFFFF) { _Error("arguments",0);return; }
    const char *r = arguments[1];
    if (strcasecmp(r,"PC") == 0) { cpu.pc = value;cpu.jammed = false; }
    else if (value > 0xFF) { _Error("that register is 8 bits",0);return; }
    else if (strcasecmp(r,"A") == 0) cpu.a = value;
    else if (strcasecmp(r,"X") == 0) cpu.x = value;
    else if (strcasecmp(r,"Y") == 0) cpu.y = value;
    else if (strcasecmp(r,"SP") == 0) cpu.s = value;
    else if (strcasecmp(r,"P") == 0) {
        cpu.p = value | CPU_FLAG_U;
        cpu.irqMask = (value & CPU_FLAG_I) ? 1 : 0;                                 // (From the next instruction.)
    } else { _Error("registers are PC A X Y SP P",0);return; }
    _Reply("OK");
}

static void _Peek(bool ram) {
    uint32_t address,count;
    if (!_Number(1,&address) || !_Number(2,&count) || count > MAX_DATA) { _Error("arguments",0);return; }
    for (uint32_t i = 0;i < count;i++) {
        const uint16_t a = address + i;
        data[i] = ram ? *MCHVideoMemory(a,false) : MCHPeek(a);
    }
    _Reply("OK ");
    _AddHex(data,count);
}

static void _Poke(bool ram) {
    uint32_t address;
    const int count = _Bytes(2,data,MAX_DATA);
    if (!_Number(1,&address) || count < 0) { _Error("arguments",0);return; }
    for (int i = 0;i < count;i++) if (ram) MCHPoke(address + i,data[i]); else MCHWrite(address + i,data[i]);
    _Reply("OK");
}

static void _Type(void) {
    char text[256];
    const int count = _Bytes(1,(uint8_t *)text,sizeof(text) - 1);
    // (A 1 would be taken for the end of a tape's loading, and a 0 for the end.)
    if (count < 0 || memchr(text,0,count) != NULL || memchr(text,1,count) != NULL) { _Error("text",0);return; }
    text[count] = '\0';
    MCHType(text);
    _Reply("OK");
}

static void _Joystick(void) {
    uint32_t port,bits;
    if (!_Number(1,&port) || port < 1 || port > 2 || !_Number(2,&bits) || bits > 0x1F) { _Error("arguments",0);return; }
    MCHSetJoystick(port,bits);
    _Reply("OK");
}

static void _Screen(void) {                                                         // The characters are 1K after the attributes, wherever those are.
    _Reply("OK ");
    _AddHex(MCHVideoMemory(((ted.reg[0x14] & 0xF8) << 8) + 0x400,false),1000);
}

static void _Break(void) {
    uint32_t address;
    if (argumentCount < 2) DBGSetBreakpoint(-1);
    else if (_Number(1,&address) && address <= 0xFFFF) DBGSetBreakpoint(address);
    else { _Error("arguments",0);return; }
    _Reply("OK");
}

static void _TurboCPU(void) {
    uint32_t on;
    if (argumentCount > 1) {
        if (!_Number(1,&on) || on > 1) { _Error("arguments",0);return; }
        MCHSetTurboCPU(on != 0);
    }
    _Reply("OK");_AddText(" %X",MCHTurboCPU());
}

static void _Speed(void) {
    uint32_t n;
    if (argumentCount > 1) {
        if (!_Number(1,&n) || n > MCH_MAX_SPEED) { _Error("arguments",0);return; }
        MCHSetSpeed(n);
    }
    _Reply("OK");_AddText(" %X",MCHSpeed());
}

static void _AddHex64(int64_t v) {                                                  // " <hex>", or " -1"
    int n = strlen(reply);
    if (v < 0) snprintf(reply + n,LINE_SIZE - n," -1");
    else snprintf(reply + n,LINE_SIZE - n," %llX",(unsigned long long)v);
}

static void _Statistics(void) {
    _Reply("OK");
    _AddHex64(COMClockMicroseconds());_AddHex64(MCHStatistics()->cycles);_AddHex64(MCHStatistics()->busy);
    _AddText(" %X",MCHStatistics()->frames);_AddText(" %X",COMGetFreeSystemMemory());
}

static void _Tasks(void) {
    static COMTASKTIME tasks[24];
    int count = COMGetTaskTimes(tasks,24);
    _Reply("OK ");
    for (int i = 0;i < count;i++) {
        for (char *p = tasks[i].name;*p != '\0';p++) if (*p == ' ' || *p == ',' || *p == ':') *p = '_';
        int n = strlen(reply);
        snprintf(reply + n,LINE_SIZE - n,"%s%s:%d:%X",i ? "," : "",tasks[i].name,tasks[i].core,(unsigned)tasks[i].us);
    }
}

//
//      A line of the display, as runs of a colour : most are the same as the one above, or have
//      few, so a picture is quick to send.
//
static void _Line(void) {
    uint32_t y;
    if (!_Number(1,&y) || y >= DSP_HEIGHT) { _Error("line",0);return; }
    static const uint8_t *fb = NULL;
    if (y == 0 || fb == NULL) fb = DSPGetFrameBuffer();                             // (It waits for lines being drawn.)
    if (fb == NULL) { _Error("no display",0);return; }
    const uint8_t *p = fb + y * DSP_STRIDE;
    if (y > 0 && memcmp(p,p - DSP_STRIDE,DSP_STRIDE) == 0) { _Reply("OK =");return; }
    _Reply("OK ");
    char *out = reply + 3;
    for (int x = 0;x < DSP_WIDTH && out - reply < LINE_SIZE - 16;) {
        int start = x;
        const uint8_t *c = p + x * 3;
        while (x < DSP_WIDTH && memcmp(p + x * 3,c,3) == 0) x++;
        out += sprintf(out,"%03X%02X%02X%02X",x - start,c[2],c[1],c[0]);
    }
}

static void _Sound(void) {
    static int16_t samples[SOUND_RECENT * 2];
    SNDGetRecent(samples);
    _Reply("OK ");
    _AddHex((const uint8_t *)samples,sizeof(samples));
}

static void _Keys(void) {
    uint32_t modifiers;
    int count = (argumentCount > 2) ? _Bytes(2,data,6) : 0;
    if (!_Number(1,&modifiers) || count < 0) { _Error("arguments",0);return; }
    KBDHoldKeys(modifiers,data,count);
    _Reply("OK");
}

static const CTLMENU *menu = NULL;
void CTLSetMenu(const CTLMENU *m) { menu = m; }

static void _Menu(void) {
    _Reply("OK");
    if (menu == NULL || !menu->isOpen()) return;
    _AddText(" %X ",menu->selected());
    for (int row = 0;row < menu->rows;row++) _AddHex((const uint8_t *)menu->text(row),menu->columns);
}

static void _Run(void) {
    uint32_t frames;
    if (!_Number(1,&frames)) { _Error("arguments",0);return; }
    MCHRunFrames(frames);
    _Reply("OK");
}

// *******************************************************************************************
//
//                                      Commands
//
// *******************************************************************************************

static bool waiting = false;                                                        // For the ROMs : there is no machine
void CTLSetWaiting(bool on) { waiting = on; }

static bool _IsForFiles(const char *word) {
    static const char *words[] = { "HELLO","BYE","DIR","READ","WRITE","ZERO","CREATE","DELETE","MKDIR","RENAME","LINE" };
    for (unsigned i = 0;i < sizeof(words) / sizeof(words[0]);i++) if (strcmp(word,words[i]) == 0) return true;
    return false;
}

static void _Execute(void) {
    argumentCount = 0;                                                              // Split into words.
    char *p = command;
    while (*p != '\0' && argumentCount < 4) {
        while (*p == ' ') p++;
        if (*p == '\0') break;
        arguments[argumentCount++] = p;
        while (*p != ' ' && *p != '\0') p++;
        if (*p == ' ') *p++ = '\0';
    }
    if (argumentCount == 0) return;                                                 // (Blank : no reply.)
    IMGRelease();                                                                   // (One may be open in a drive.)
    char *word = arguments[0];
    for (char *q = word;*q != '\0';q++) *q = toupper(*q);
    if (strcmp(word,"HELLO") == 0) {
        connected = true;COMSetLogging(false);
        snprintf(reply,LINE_SIZE,"OK PLUS4CONTROL %d",VERSION);
    } else if (!connected) {                                                        // Anything else first : ignored.
        return;
    } else if (waiting && strcmp(word,"STATUS") == 0) { _Reply("OK 1 0 0 0 0 0");         // Paused
    } else if (waiting && !_IsForFiles(word)) { _Error("it isn't ready",0);
    } else if (strcmp(word,"BYE") == 0) { _Reply("OK"); }
    else if (strcmp(word,"STATUS") == 0) _Status();
    else if (strcmp(word,"DIR") == 0) _Dir();
    else if (strcmp(word,"READ") == 0) _Read();
    else if (strcmp(word,"WRITE") == 0) _Write();
    else if (strcmp(word,"CREATE") == 0) _NameCommand(FSCreate,"create");
    else if (strcmp(word,"DELETE") == 0) _NameCommand(_DeleteAny,"delete");
    else if (strcmp(word,"MKDIR") == 0) _NameCommand(FSCreateDirectory,"mkdir");
    else if (strcmp(word,"RENAME") == 0) _Rename();
    else if (strcmp(word,"MOUNT") == 0) _Mount(true);
    else if (strcmp(word,"UNMOUNT") == 0) _Mount(false);
    else if (strcmp(word,"DISK") == 0) _Disk();
    else if (strcmp(word,"NEWDISK") == 0) _NewDisk();
    else if (strcmp(word,"START") == 0) _Start();
    else if (strcmp(word,"TAPE") == 0) _Tape();
    else if (strcmp(word,"PLAY") == 0) _Play();
    else if (strcmp(word,"CART") == 0) _Cartridge();
    else if (strcmp(word,"JOY") == 0) _Joystick();
    else if (strcmp(word,"SCREEN") == 0) _Screen();
    else if (strcmp(word,"LINE") == 0) _Line();
    else if (strcmp(word,"KEYS") == 0) _Keys();
    else if (strcmp(word,"MENU") == 0) _Menu();
    else if (strcmp(word,"SOUND") == 0) _Sound();
    else if (strcmp(word,"REGS") == 0) _Registers();
    else if (strcmp(word,"SETREG") == 0) _SetRegister();
    else if (strcmp(word,"PEEK") == 0) _Peek(false);
    else if (strcmp(word,"POKE") == 0) _Poke(false);
    else if (strcmp(word,"PEEKRAM") == 0) _Peek(true);
    else if (strcmp(word,"POKERAM") == 0) _Poke(true);
    else if (strcmp(word,"STOP") == 0) { if (!DBGStopped()) DBGStop("stopped from the PC");_Reply("OK"); }
    else if (strcmp(word,"GO") == 0) { DBGRun();_Reply("OK"); }
    else if (strcmp(word,"STEP") == 0) { const bool was = DBGStopped();DBGStep();_Result(was,"it isn't stopped"); }
    else if (strcmp(word,"BREAK") == 0) _Break();
    else if (strcmp(word,"TURBO") == 0) _TurboCPU();
    else if (strcmp(word,"TYPE") == 0) _Type();
    else if (strcmp(word,"RUN") == 0) _Run();
    else if (strcmp(word,"SPEED") == 0) _Speed();
    else if (strcmp(word,"STATS") == 0) _Statistics();
    else if (strcmp(word,"TASKS") == 0) _Tasks();
    else if (strcmp(word,"RESET") == 0) { MCHResetButton();_Reply("OK"); }
    else if (strcmp(word,"POWER") == 0) { MCHReset();_Reply("OK"); }
    else if (strcmp(word,"PAUSE") == 0) { MCHPause(true);_Reply("OK"); }
    else if (strcmp(word,"RESUME") == 0) { MCHPause(false);_Reply("OK"); }
    else _Error("unknown command",0);
    strcat(reply,"\n");
    COMSerialWriteBlock((const uint8_t *)reply,strlen(reply));
    if (strcmp(word,"BYE") == 0) { connected = false;COMSetLogging(true); }
}

/**
 * @brief      Do any commands that have come in, for up to 20ms.
 */
void CTLUpdate(void) {
    uint32_t start = COMClock();
    int c;
    while (COMClock() - start < TIME_SLICE_MS && (c = COMSerialRead()) >= 0) {
        if (c == '\n' || c == '\r') {
            command[commandLength] = '\0';
            if (commandLength > 0) {
                _Execute();
                lastCommand = COMClock();                                           // (Afterwards, as some take a while.)
            }
            commandLength = 0;
        } else if (commandLength < LINE_SIZE - 1) {
            command[commandLength++] = c;
        }
    }
    if (connected && COMClock() - lastCommand > TIMEOUT_MS) {                       // Gone quiet : the log back.
        connected = false;COMSetLogging(true);
    }
}
