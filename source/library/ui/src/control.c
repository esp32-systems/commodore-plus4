// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      control.c
//      Purpose :   Control of the emulator from the PC, over the serial link
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A program on the PC (source/scripts/control.py) sends commands over the serial link : the
//      board's USB-C port, which the log uses, or the PC version's TCP port (-control).
//
//      A command is a line : a word, then its arguments, with spaces between. Numbers are in hex,
//      and so are names and data (two digits a byte), so nothing needs quoting. The reply is a
//      line : "OK", and perhaps a space and the answer, or "ERR" and what is wrong.
//
//      HELLO                         Start : the log is turned off. OK C264CONTROL <version>
//      BYE                           End : the log is back on (as it is after 10s of silence)
//      STATUS                        OK <stopped> <typing> <starting>, each 0 or 1
//
//      DIR <dir>                     OK <entries> : <D or F>:<size>:<name>, with commas between
//      READ <file> <offset> <n>      OK <data> : up to n bytes, n up to 1000
//      WRITE <file> <offset> <data>  Write in a file that is there, or on its end
//      CREATE <file>                 A new empty file, instead of any there
//      DELETE <file>                 A file, or an empty directory
//      RENAME <old> <new>
//      MKDIR <dir>
//      NEWDISK <file> <name> <id>    A new, formatted, D64, D71 or D81 (by its extension)
//
//      MOUNT <drive> <file>          Drive 0-3 (unit 8-11) : an image, or a directory
//      UNMOUNT <drive>               It is in the top directory
//      DISK <drive>                  OK <file> : the image, or the directory (with a / after)
//      START <file>                  As the menu's Start : power on, and run it
//      TAPE <file>                   Put a tape in. No file : take it out
//      PLAY <0 or 1>                 The datasette's STOP or PLAY
//      CART <file>                   Plug in a cartridge, and power on. No file : unplug it
//
//      TYPE <text>                   Type it (wait until STATUS says it has been)
//      JOY <port> <bits>             Hold joystick 1 or 2 : 1 up 2 down 4 left 8 right 10 fire
//      SCREEN                        OK <40 x 25 screen codes>, from where the TED is showing
//      SHOT                          OK <width> <height> : keep a copy of the display, for
//      ROWS <y>                      OK <n> <rows> : n rows of it from y, ; between. Each is = if
//                                    it is as the one above, or runs : a count, blue, green, red
//
//      REGS                          OK <pc> <a> <x> <y> <sp> <p> <cycles>
//      SETREG <name> <value>         PC A X Y SP P
//      PEEK <address> <n>            OK <data> : as the CPU sees it
//      PEEKRAM <address> <n>         OK <data> : the stock 64K, whatever is in front of it
//      POKE <address> <data>         As the CPU would : the I/O too
//      POKERAM <address> <data>      Into RAM, even under the ROM or the I/O
//      STOP, RUN, STEP               The debugger's
//      BREAK <address>               Its breakpoint. No address : none
//      RESET                         The reset button
//      POWER                         Power on
//
// *******************************************************************************************
// *******************************************************************************************

#include <ctype.h>
#include <stdarg.h>
#include <strings.h>
#include "platform.h"
#include "c264.h"
#include "ted.h"
#include "tape.h"
#include "drive.h"
#include "image.h"
#include "cpu7501.h"
#include "debugger.h"
#include "control.h"

#define VERSION         (1)
#define MAX_DATA        (4096)                                                      // Bytes a command or reply carries
#define LINE_SIZE       (MAX_DATA * 2 + STG_MAX_PATH * 2 + 64)
#define TIMEOUT         (10000)                                                     // ms of silence before the log is back
#define TIME_SLICE      (10)                                                        // The most ms to spend at once
#define MAX_ARGUMENTS   (4)                                                         // With the command's word

static char command[LINE_SIZE];                                                     // The line coming in
static int commandLength = 0;
static char reply[LINE_SIZE];                                                       // and the one going out
static int replyLength;
static uint8_t data[MAX_DATA];
static bool connected = false;
static uint32_t lastCommand;                                                        // When it was
static uint8_t *shot = NULL;                                                        // SHOT's copy
static char *arguments[MAX_ARGUMENTS];                                              // The words of the command
static int argumentCount;

// *******************************************************************************************
//
//                                      Arguments
//
// *******************************************************************************************

/**
 * @brief      A hex digit's value.
 *
 * @return     0 to 15, or -1 if it isn't one
 */
static int _Digit(char c) {
    c = toupper((unsigned char)c);
    return (c >= '0' && c <= '9') ? c - '0' : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
}

/**
 * @brief      An argument as a number.
 *
 * @param[in]  n      Which, from 1
 * @param      value  Set to it
 * @param[in]  most   The most it can be
 *
 * @return     false if it isn't there, isn't a number, or is too big
 */
static bool _Number(int n,uint32_t *value,uint32_t most) {
    if (n >= argumentCount || strlen(arguments[n]) > 8) return false;
    *value = 0;
    for (char *p = arguments[n];*p != '\0';p++) {
        int d = _Digit(*p);
        if (d < 0) return false;
        *value = (*value << 4) | d;
    }
    return *value <= most;
}

/**
 * @brief      An argument as bytes.
 *
 * @param[in]  n       Which, from 1
 * @param      buffer  Where to put them
 * @param[in]  size    The most there can be
 *
 * @return     How many, or -1 if it isn't there or is wrong
 */
static int _Bytes(int n,uint8_t *buffer,int size) {
    if (n >= argumentCount) return -1;
    int count = 0;
    for (char *p = arguments[n];*p != '\0';p += 2) {
        int high = _Digit(p[0]),low = _Digit(p[1]);                                 // (The 0 at the end isn't a digit.)
        if (high < 0 || low < 0 || count >= size) return -1;
        buffer[count++] = (high << 4) | low;
    }
    return count;
}

/**
 * @brief      An argument as a name.
 *
 * @param[in]  n     Which, from 1
 * @param      name  Where to put it : STG_MAX_PATH bytes
 *
 * @return     false if it isn't there or is wrong
 */
static bool _Name(int n,char *name) {
    int count = _Bytes(n,(uint8_t *)name,STG_MAX_PATH - 1);
    if (count < 0) return false;
    name[count] = '\0';
    return true;
}

// *******************************************************************************************
//
//                                      Replies
//
// *******************************************************************************************

/**
 * @brief      Add text to the reply, as printf() makes it.
 */
static void _Add(const char *format,...) {
    va_list values;
    va_start(values,format);
    int n = vsnprintf(reply + replyLength,LINE_SIZE - replyLength,format,values);
    va_end(values);
    replyLength += n;
    if (replyLength > LINE_SIZE - 2) replyLength = LINE_SIZE - 2;                   // (Room for the line's end.)
}

/**
 * @brief      Add bytes to the reply, in hex.
 */
static void _AddBytes(const uint8_t *bytes,int count) {
    static const char hex[] = "0123456789ABCDEF";
    for (int i = 0;i < count && replyLength < LINE_SIZE - 4;i++) {
        reply[replyLength++] = hex[bytes[i] >> 4];
        reply[replyLength++] = hex[bytes[i] & 15];
    }
    reply[replyLength] = '\0';
}

/**
 * @brief      The reply is that something is wrong.
 */
static void _Error(const char *what) {
    replyLength = 0;
    _Add("ERR %s",what);
}

/**
 * @brief      The reply is OK, or that something is wrong.
 *
 * @param[in]  ok    Which
 * @param[in]  what  What is wrong, if it is
 */
static void _Result(bool ok,const char *what) {
    if (ok) _Add("OK"); else _Error(what);
}

// *******************************************************************************************
//
//                                  Files on the storage
//
// *******************************************************************************************

static void _Dir(void) {
    char name[STG_MAX_PATH];
    STGENTRY entry;
    STGDIRECTORY *d = _Name(1,name) ? STGOpenDirectory(name) : NULL;
    if (d == NULL) { _Error("no such directory");return; }
    _Add("OK ");
    // (One too big for a line stops at the last that fits.)
    for (bool first = true;replyLength < LINE_SIZE - STG_MAX_NAME * 2 - 16 && STGReadDirectory(d,&entry);first = false) {
        _Add("%s%c:%X:",first ? "" : ",",entry.isDirectory ? 'D' : 'F',(unsigned)entry.size);
        _AddBytes((uint8_t *)entry.name,strlen(entry.name));
    }
    STGCloseDirectory(d);
}

static void _Read(void) {
    char name[STG_MAX_PATH];
    uint32_t offset,count;
    if (!_Name(1,name) || !_Number(2,&offset,0x7FFFFFFF) || !_Number(3,&count,MAX_DATA)) { _Error("arguments");return; }
    FILE *f = STGOpen(name,"rb");
    if (f == NULL) { _Error("can't read that");return; }
    int got = (fseek(f,offset,SEEK_SET) == 0) ? (int)fread(data,1,count,f) : 0;
    fclose(f);
    _Add("OK ");
    _AddBytes(data,got);
}

static void _Write(void) {
    char name[STG_MAX_PATH];
    uint32_t offset;
    int count = _Bytes(3,data,MAX_DATA);
    if (!_Name(1,name) || !_Number(2,&offset,0x7FFFFFFF) || count < 0) { _Error("arguments");return; }
    FILE *f = STGOpen(name,"r+b");
    if (f == NULL) { _Error("can't write that");return; }
    bool ok = fseek(f,offset,SEEK_SET) == 0 && (int)fwrite(data,1,count,f) == count;
    if (fclose(f) != 0) ok = false;
    _Result(ok,"it couldn't all be written");
}

static void _Create(void) {
    char name[STG_MAX_PATH];
    FILE *f = _Name(1,name) ? STGOpen(name,"wb") : NULL;
    _Result(f != NULL && fclose(f) == 0,"can't make that");
}

static void _Delete(void) {
    char name[STG_MAX_PATH];
    STGENTRY entry;
    if (!_Name(1,name) || !STGExists(name,&entry)) { _Error("it isn't there");return; }
    _Result(entry.isDirectory ? STGRemoveDirectory(name) : STGDelete(name),"it can't be deleted");
}

static void _Rename(void) {
    char from[STG_MAX_PATH],to[STG_MAX_PATH];
    _Result(_Name(1,from) && _Name(2,to) && STGRename(from,to),"it can't be renamed");
}

static void _MakeDirectory(void) {
    char name[STG_MAX_PATH];
    _Result(_Name(1,name) && STGMakeDirectory(name),"can't make that");
}

/**
 * @brief      NEWDISK : a file of zeros the right size, then formatted as the DOS would.
 */
static void _NewDisk(void) {
    static const struct { const char *extension;int32_t size; } kinds[] = { { ".d64",174848 },{ ".d71",349696 },{ ".d81",819200 } };
    static IMAGE image;
    char name[STG_MAX_PATH];
    uint8_t title[16],id[2];
    int32_t left = 0;
    int length = _Bytes(2,title,16);
    if (!_Name(1,name) || length < 0 || _Bytes(3,id,2) != 2) { _Error("arguments");return; }
    for (int i = 0;i < 3;i++) {
        int n = strlen(name);
        if (n > 4 && strcasecmp(name + n - 4,kinds[i].extension) == 0) left = kinds[i].size;
    }
    if (left == 0) { _Error("a disk is a .d64, .d71 or .d81");return; }
    FILE *f = STGOpen(name,"wb");
    if (f == NULL) { _Error("can't make that");return; }
    memset(data,0,sizeof(data));
    bool ok = true;
    for (;left > 0 && ok;left -= MAX_DATA) {
        int n = left < MAX_DATA ? left : MAX_DATA;
        ok = (int)fwrite(data,1,n,f) == n;
    }
    if (fclose(f) != 0) ok = false;
    ok = ok && IMGOpen(&image,name) && IMGFormat(&image,title,length,id);
    IMGRelease();
    _Result(ok,"it couldn't all be written");
}

// *******************************************************************************************
//
//                              Disks, tapes and cartridges
//
// *******************************************************************************************

static void _Mount(bool in) {
    uint32_t drive;
    char name[STG_MAX_PATH];
    if (!_Number(1,&drive,DRV_UNITS - 1) || (in && !_Name(2,name))) { _Error("arguments");return; }
    _Result(DRVInsert(drive,in ? name : NULL),"not a disk image or directory");
}

static void _Disk(void) {
    uint32_t drive;
    if (!_Number(1,&drive,DRV_UNITS - 1)) { _Error("drive");return; }
    const char *name = DRVDisk(drive);
    _Add("OK ");
    _AddBytes((const uint8_t *)name,strlen(name));
}

static void _Start(void) {
    char name[STG_MAX_PATH];
    if (!_Name(1,name) || !STGExists(name,NULL)) { _Error("it isn't there");return; }
    MCHRemoveCartridge();                                                           // (It would start instead.)
    _Result(MCHStart(name),"it can't be started");
}

static void _Tape(void) {
    char name[STG_MAX_PATH];
    if (argumentCount < 2) { TAPInsert(NULL);_Add("OK"); }
    else _Result(_Name(1,name) && TAPInsert(name),"not a .tap");
}

static void _Play(void) {
    uint32_t on;
    if (!_Number(1,&on,1)) { _Error("arguments");return; }
    TAPPlay(on != 0);
    _Result(TAPPlayPressed() == (on != 0),"there's no tape in");
}

static void _Cartridge(void) {
    char name[STG_MAX_PATH];
    if (argumentCount < 2) { MCHRemoveCartridge();_Add("OK"); }
    else _Result(_Name(1,name) && MCHInsertCartridge(name),"not a cartridge");
}

// *******************************************************************************************
//
//                              The keyboard and the picture
//
// *******************************************************************************************

static void _Type(void) {
    char text[256];
    int count = _Bytes(1,(uint8_t *)text,255);
    // (A 1 would be taken for the end of a tape's loading, and a 0 for the end.)
    if (count < 0 || memchr(text,0,count) != NULL || memchr(text,1,count) != NULL) { _Error("text");return; }
    text[count] = '\0';
    MCHType(text);
    _Add("OK");
}

static void _Joystick(void) {
    uint32_t port,bits;
    if (!_Number(1,&port,2) || port == 0 || !_Number(2,&bits,0x1F)) { _Error("arguments");return; }
    MCHSetJoystick(port,bits);
    _Add("OK");
}

static void _Screen(void) {
    // The characters are 1K after the attributes, wherever those are.
    const uint8_t *codes = MCHVideoMemory(((ted.reg[0x14] & 0xF8) << 8) + 0x400,false);
    _Add("OK ");
    _AddBytes(codes,1000);
}

static void _Shot(void) {
    if (shot == NULL) shot = malloc(DSP_STRIDE * DSP_HEIGHT);
    if (shot == NULL) { _Error("no memory");return; }
    memcpy(shot,DSPFrameBuffer(),DSP_STRIDE * DSP_HEIGHT);
    _Add("OK %X %X",DSP_WIDTH,DSP_HEIGHT);
}

/**
 * @brief      ROWS : as many rows of the copy as fit in a reply.
 */
static void _Rows(void) {
    uint32_t y;
    int count = 0;
    if (shot == NULL || !_Number(1,&y,DSP_HEIGHT - 1)) { _Error("arguments");return; }
    // How many there are goes at the front, so leave room for it.
    _Add("OK %03X ",0);
    for (;y < DSP_HEIGHT;y++,count++) {
        const uint8_t *row = shot + y * DSP_STRIDE;
        int start = replyLength;
        if (count > 0) _Add(";");
        if (y > 0 && memcmp(row,row - DSP_STRIDE,DSP_STRIDE) == 0) { _Add("=");continue; }
        bool fits = true;
        for (int x = 0;x < DSP_WIDTH && fits;) {
            const uint8_t *p = row + x * DSP_BYTES;
            uint8_t run[4] = { 1,p[0],p[1],p[2] };
            while (run[0] < 255 && x + run[0] < DSP_WIDTH && memcmp(p,p + run[0] * DSP_BYTES,DSP_BYTES) == 0) run[0]++;
            x += run[0];
            fits = replyLength < LINE_SIZE - 16;
            if (fits) _AddBytes(run,4);
        }
        // It didn't all go in : take it off again, and stop. (One always fits, if it is only the
        // picture, whose pixels are 3 wide.)
        if (!fits) { replyLength = start;reply[start] = '\0';break; }
    }
    if (count == 0) { _Error("too much in that row");return; }
    char number[12];
    snprintf(number,sizeof(number),"%03X",(unsigned)count);
    memcpy(reply + 3,number,3);
}

// *******************************************************************************************
//
//                                  The CPU and memory
//
// *******************************************************************************************

static void _Registers(void) {
    _Add("OK %04X %02X %02X %02X %02X %02X %llX",cpu.pc,cpu.a,cpu.x,cpu.y,cpu.s,cpu.p,(unsigned long long)cpu.cycles);
}

static void _SetRegister(void) {
    uint32_t value;
    if (!_Number(2,&value,0xFFFF)) { _Error("arguments");return; }
    const char *r = arguments[1];
    if (strcasecmp(r,"PC") == 0) { cpu.pc = value;cpu.jammed = false; }
    else if (value > 0xFF) { _Error("that register is 8 bits");return; }
    else if (strcasecmp(r,"A") == 0) cpu.a = value;
    else if (strcasecmp(r,"X") == 0) cpu.x = value;
    else if (strcasecmp(r,"Y") == 0) cpu.y = value;
    else if (strcasecmp(r,"SP") == 0) cpu.s = value;
    else if (strcasecmp(r,"P") == 0) {
        cpu.p = value | CPU_FLAG_U;
        cpu.irqMask = (value & CPU_FLAG_I) ? 1 : 0;                                 // (From the next instruction.)
    } else { _Error("registers are PC A X Y SP P");return; }
    _Add("OK");
}

static void _Peek(bool ram) {
    uint32_t address,count;
    if (!_Number(1,&address,0xFFFF) || !_Number(2,&count,MAX_DATA)) { _Error("arguments");return; }
    for (uint32_t i = 0;i < count;i++) {
        uint16_t a = address + i;
        data[i] = ram ? *MCHVideoMemory(a,false) : MCHPeek(a);
    }
    _Add("OK ");
    _AddBytes(data,count);
}

static void _Poke(bool ram) {
    uint32_t address;
    int count = _Bytes(2,data,MAX_DATA);
    if (!_Number(1,&address,0xFFFF) || count < 0) { _Error("arguments");return; }
    for (int i = 0;i < count;i++) {
        if (ram) MCHPoke(address + i,data[i]); else MCHWrite(address + i,data[i]);
    }
    _Add("OK");
}

static void _Stop(void) { if (!DBGStopped()) DBGStop("stopped from the PC");_Add("OK"); }
static void _Run(void) { DBGRun();_Add("OK"); }
static void _Step(void) { bool stopped = DBGStopped();DBGStep();_Result(stopped,"it isn't stopped"); }
static void _Reset(void) { MCHResetButton();_Add("OK"); }
static void _Power(void) { MCHReset();_Add("OK"); }

static void _Break(void) {
    uint32_t address;
    if (argumentCount < 2) DBGSetBreakpoint(-1);
    else if (_Number(1,&address,0xFFFF)) DBGSetBreakpoint(address);
    else { _Error("arguments");return; }
    _Add("OK");
}

// *******************************************************************************************
//
//                                      Commands
//
// *******************************************************************************************

static void _Status(void) { _Add("OK %d %d %d",DBGStopped(),MCHTyping(),MCHStarting()); }
static void _Bye(void) { _Add("OK"); }
static void _MountIn(void) { _Mount(true); }
static void _MountOut(void) { _Mount(false); }
static void _PeekCPU(void) { _Peek(false); }
static void _PeekRAM(void) { _Peek(true); }
static void _PokeCPU(void) { _Poke(false); }
static void _PokeRAM(void) { _Poke(true); }

static const struct { const char *word;void (*function)(void); } commands[] = {
    { "STATUS",_Status },{ "BYE",_Bye },
    { "DIR",_Dir },{ "READ",_Read },{ "WRITE",_Write },{ "CREATE",_Create },{ "DELETE",_Delete },
    { "RENAME",_Rename },{ "MKDIR",_MakeDirectory },{ "NEWDISK",_NewDisk },
    { "MOUNT",_MountIn },{ "UNMOUNT",_MountOut },{ "DISK",_Disk },{ "START",_Start },
    { "TAPE",_Tape },{ "PLAY",_Play },{ "CART",_Cartridge },
    { "TYPE",_Type },{ "JOY",_Joystick },{ "SCREEN",_Screen },{ "SHOT",_Shot },{ "ROWS",_Rows },
    { "REGS",_Registers },{ "SETREG",_SetRegister },{ "PEEK",_PeekCPU },{ "PEEKRAM",_PeekRAM },
    { "POKE",_PokeCPU },{ "POKERAM",_PokeRAM },{ "STOP",_Stop },{ "RUN",_Run },{ "STEP",_Step },
    { "BREAK",_Break },{ "RESET",_Reset },{ "POWER",_Power }
};

/**
 * @brief      The link is in use, or not. The log is off while it is, as they share a port.
 */
static void _Connect(bool on) {
    connected = on;
    SYSLogging(!on);
    // SHOT's copy is big, so isn't kept for the next time.
    if (!on) { free(shot);shot = NULL; }
}

/**
 * @brief      Do the command that has come in, and reply.
 */
static void _Execute(void) {
    // Split it into words, where it is.
    argumentCount = 0;
    for (char *p = strtok(command," ");p != NULL && argumentCount < MAX_ARGUMENTS;p = strtok(NULL," ")) arguments[argumentCount++] = p;
    if (argumentCount == 0) return;
    replyLength = 0;reply[0] = '\0';
    if (strcasecmp(arguments[0],"HELLO") == 0) {
        _Connect(true);
        _Add("OK C264CONTROL %d",VERSION);
    } else if (!connected) {
        return;                                                                     // (Not from control.py : no reply.)
    } else {
        void (*function)(void) = NULL;
        for (unsigned i = 0;i < sizeof(commands) / sizeof(commands[0]);i++) {
            if (strcasecmp(arguments[0],commands[i].word) == 0) function = commands[i].function;
        }
        // (An image may be open in a drive : its file is closed first, and opened again when wanted.)
        IMGRelease();
        if (function != NULL) function(); else _Error("unknown command");
    }
    reply[replyLength++] = '\n';
    SYSSerialWrite((const uint8_t *)reply,replyLength);
    if (strcasecmp(arguments[0],"BYE") == 0) _Connect(false);
}

/**
 * @brief      Do the commands that have come in, for a few milliseconds at most.
 */
void CTLUpdate(void) {
    uint32_t start = SYSClock();
    int c;
    while (SYSClock() - start < TIME_SLICE && (c = SYSSerialRead()) >= 0) {
        if (c == '\n' || c == '\r') {
            command[commandLength] = '\0';
            if (commandLength > 0) { lastCommand = SYSClock();_Execute(); }
            commandLength = 0;
        } else if (commandLength < LINE_SIZE - 1) {
            command[commandLength++] = c;
        }
    }
    if (connected && SYSClock() - lastCommand > TIMEOUT) _Connect(false);
}
