// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   The C264 emulator : its options and its main loop
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Options (the PC) : the table below, which -help prints. Anything else is a file to
//      start : a program, tape, disk or cartridge.
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "platform.h"
#include "c264.h"
#include "drive.h"
#include "tape.h"
#include "ted.h"
#include "cpu7501.h"
#include "settings.h"
#include "menu.h"
#include "debugger.h"
#include "control.h"
#include "roms.h"

#define TURBO_FRAMES    (5)                                                         // Frames between looks at the speed
#define TURBO_PERCENT   (90)                                                        // How much of a frame's time to use
#define TURBO_MOST      (64)                                                        // The most times its own speed
#define TURBO_FAST      (8)                                                         // What it is with -fast
#define MENU_FONT       (0x1400)                                                    // The kernal's lower case characters, $D400

static int pal = -1,hannes = -1;                                                    // -1 : not given, so as C264.CFG says
static int speed = -1;                                                              // SPEED_xxx ; -1 as that
static bool fast = false,dump = false,keepSettings = true,debug = false;
static int frames = 0;                                                              // -frames : 0 runs for ever
static const char *screenshot = NULL;                                               // -screenshot's file
static const char *ramName = NULL;                                                  // -ram's file
static const char *startName = NULL;                                                // The file to start
static const char *tapeName = NULL,*cartridgeName = NULL;                           // -tape, -cart
static const char *diskName[DRV_UNITS];                                             // -disk, -disk9 ...
static int keyJoystick = -1;                                                        // -keyjoy
static const char *wavName = NULL;                                                  // -wav's file
static FILE *wav = NULL;
static uint32_t wavSamples = 0;
static const char *typeText = NULL;                                                 // -type's text
static const char *keying = NULL;                                                   // -keys's text still to go
static const char *pcTyping = NULL;                                                 // -pctype's text still to go
static int joyPort = 0,joyBits = 0,joyFrame = 0;                                    // -joy

//
//      The options : the name, what follows it (NULL : nothing), and what it does.
//
static const struct { const char *name,*value,*help; } options[] = {
    { "-pal",NULL,"PAL (the default, unless the menu's settings say NTSC)" },
    { "-ntsc",NULL,"NTSC" },
    { "-hannes",NULL,"with the Hannes 256K (the default, as above)" },
    { "-nohannes",NULL,"without it" },
    { "-nosettings",NULL,"don't read or write the menu's settings, C264.CFG" },
    { "-disk","<file>","unit 8 : a .d64 .d71 .d81 or a directory (-disk9 -disk10 -disk11 too)" },
    { "-tape","<file>","a .tap in the datasette, PLAY pressed" },
    { "-cart","<file>","a .crt or raw ROM plugged in" },
    { "-keyjoy","<1 or 2>","the numeric keypad is that joystick (0 or 5 fires) ; 0 : it isn't" },
    { "-frames","<n>","stop after n frames" },
    { "-fast",NULL,"don't keep to the real speed" },
    { "-turbo",NULL,"the CPU as fast as there is time for, the rest at its real speed\n"
                         "                      (with -fast, 8 times)" },
    { "-noturbo",NULL,"the CPU at its real speed" },
    { "-debug",NULL,"start stopped, in the debugger (F10)" },
    { "-break","<address>","stop in the debugger when the CPU gets there (hex)" },
    { "-dump",NULL,"when it stops, print the screen's text" },
    { "-type","<text>","type, into the keyboard buffer once BASIC is ready (\\n is RETURN)" },
    { "-keys","<text>","type through the keyboard matrix (\\n is RETURN, \\1-\\3 f1-f3)" },
    { "-pctype","<text>","press PC keys through the key mapping (US layout ; \\n is Enter ;\n"
                         "                      {KP0}-{KP9} {KP+} {KP-} {KP*} {KP/} {KP.} {KP=} {KPENTER}\n"
                         "                      {F1}-{F12} {TAB} {UP} {DOWN} {LEFT} {RIGHT} {HOME} {ESC}\n"
                         "                      {BACKSPACE} {GRAVE} ; {+KEY} with shift)" },
    { "-joy","<p>:<bits>[@f]","hold joystick p (1 or 2) from frame f : bits 1 up 2 down\n"
                         "                      4 left 8 right 16 fire" },
    { "-screenshot","<file>","when it stops, write the display as a .ppm" },
    { "-ram","<file>","when it stops, write the 64K the CPU sees" },
    { "-wav","<file>","write the sound as a .wav (mono, 16 bit) instead of playing it" },
    { "-help",NULL,"this (also --help, -h)" },
};

/**
 * @brief      The options, for -help or after a mistake.
 */
static void _Usage(void) {
    printf("c264 [options] [file] : the Commodore 264\n");
    // The option and its value on the left, and what it does on the right.
    for (unsigned i = 0;i < sizeof(options) / sizeof(options[0]);i++) {
        char left[40];
        snprintf(left,sizeof(left),"%s %s",options[i].name,options[i].value != NULL ? options[i].value : "");
        printf("  %-20s%s\n",left,options[i].help);
    }
}

/**
 * @brief      A mistake in the command line : say so, show the options, and stop.
 *
 * @return     false
 */
static bool _OptionError(const char *format,const char *item) {
    printf("c264 : ");
    printf(format,item);
    printf("\n\n");
    _Usage();
    SYSExit(1);
    return false;
}

/**
 * @brief      A whole number, all of it.
 */
static bool _Number(const char *text,int *value) {
    char *end;
    long n = strtol(text,&end,10);
    // (Anything after the number makes it not one.)
    if (*text == '\0' || *end != '\0') return false;
    *value = (int)n;
    return true;
}

/**
 * @brief      A file or directory named on the command line, as the storage library wants it :
 *             the host's own path, after a !.
 *
 * @return     It (kept), or NULL if it isn't there
 */
static const char *_HostName(const char *name) {
    char *full = NULL;
    #ifdef PLATFORM_PC
    // The whole path, so it doesn't matter what -storage is.
    char *path = realpath(name,NULL);
    if (path != NULL && (full = malloc(strlen(path) + 2)) != NULL) {
        full[0] = '!';
        strcpy(full + 1,path);
    }
    free(path);
    #endif
    return full;
}

/**
 * @brief      The PC's command line.
 *
 * @return     true to run ; false to stop (-help, or a mistake, which has been reported)
 */
static bool _Options(void) {
    for (int i = 0;i < SYSArgumentCount();i++) {
        const char *a = SYSArgument(i);
        int n = -1;                                                                 // Which option
        // Look it up in the table.
        for (unsigned o = 0;o < sizeof(options) / sizeof(options[0]) && n < 0;o++) {
            if (strcmp(a,options[o].name) == 0) n = o;
        }
        if (strcmp(a,"--help") == 0 || strcmp(a,"-h") == 0) n = 0,a = "-help";
        int unit = (strncmp(a,"-disk",5) == 0 && a[5] != '\0') ? atoi(a + 5) : 0;     // -disk9 to -disk11
        if (unit >= 8 && unit <= 11 && i + 1 < SYSArgumentCount()) {
            diskName[unit - 8] = _HostName(SYSArgument(++i));
            if (diskName[unit - 8] == NULL) return _OptionError("can't read '%s'",SYSArgument(i));
            continue;
        }
        if (n < 0 && a[0] != '-') {                                                 // A file to start
            startName = _HostName(a);
            if (startName == NULL) return _OptionError("can't read '%s'",a);
            continue;
        }
        if (n < 0) return _OptionError("unknown option '%s'",a);
        const char *v = NULL;
        // Options with a value take the next word too.
        if (options[n].value != NULL) {
            if (i + 1 >= SYSArgumentCount()) return _OptionError("%s needs a value",a);
            v = SYSArgument(++i);
        }
        if (strcmp(a,"-help") == 0) { _Usage();SYSExit(0);return false; }
        else if (strcmp(a,"-pal") == 0) pal = true;
        else if (strcmp(a,"-ntsc") == 0) pal = false;
        else if (strcmp(a,"-hannes") == 0) hannes = true;
        else if (strcmp(a,"-nohannes") == 0) hannes = false;
        else if (strcmp(a,"-nosettings") == 0) keepSettings = false;
        else if (strcmp(a,"-disk") == 0 || strcmp(a,"-tape") == 0 || strcmp(a,"-cart") == 0) {
            // These three are files, so they go through _HostName() in the same way.
            const char **name = (a[1] == 'd') ? &diskName[0] : (a[1] == 't' ? &tapeName : &cartridgeName);
            *name = _HostName(v);
            if (*name == NULL) return _OptionError("can't read '%s'",v);
        }
        else if (strcmp(a,"-keyjoy") == 0) {
            if (!_Number(v,&keyJoystick) || keyJoystick < 0 || keyJoystick > 2) return _OptionError("-keyjoy needs 0, 1 or 2, not '%s'",v);
        }
        else if (strcmp(a,"-fast") == 0) fast = true;
        else if (strcmp(a,"-turbo") == 0) speed = SPEED_TURBO;
        else if (strcmp(a,"-noturbo") == 0) speed = SPEED_NORMAL;
        else if (strcmp(a,"-dump") == 0) dump = true;
        else if (strcmp(a,"-debug") == 0) debug = true;
        else if (strcmp(a,"-break") == 0) {
            char *end;
            long address = strtol(v,&end,16);
            if (*v == '\0' || *end != '\0' || address < 0 || address > 0xFFFF) return _OptionError("-break needs a hex address, not '%s'",v);
            DBGSetBreakpoint(address);
        }
        else if (strcmp(a,"-frames") == 0) {
            if (!_Number(v,&frames) || frames < 1) return _OptionError("-frames needs a number of frames, not '%s'",v);
        }
        else if (strcmp(a,"-type") == 0) typeText = v;
        else if (strcmp(a,"-keys") == 0) keying = v;
        else if (strcmp(a,"-pctype") == 0) pcTyping = v;
        else if (strcmp(a,"-joy") == 0) {
            // The port, the bits, and perhaps @ and the frame. Take it apart at the : and the @.
            char port[16],bits[16],frame[16] = "0";
            const char *colon = strchr(v,':'),*at = strchr(v,'@');
            if (colon == NULL || colon - v >= 15) return _OptionError("-joy needs <port>:<bits>[@frame], not '%s'",v);
            snprintf(port,sizeof(port),"%.*s",(int)(colon - v),v);
            snprintf(bits,sizeof(bits),"%.*s",(int)(at != NULL ? at - colon - 1 : (int)strlen(colon + 1)),colon + 1);
            if (at != NULL) snprintf(frame,sizeof(frame),"%s",at + 1);
            if (!_Number(port,&joyPort) || !_Number(bits,&joyBits) || !_Number(frame,&joyFrame) ||
                joyPort < 1 || joyPort > 2 || joyBits < 0 || joyBits > 31 || joyFrame < 0) {
                return _OptionError("-joy needs <port 1-2>:<bits 0-31>[@frame], not '%s'",v);
            }
        }
        else if (strcmp(a,"-screenshot") == 0) screenshot = v;
        else if (strcmp(a,"-ram") == 0) ramName = v;
        else if (strcmp(a,"-wav") == 0) wavName = v;
    }
    return true;
}

/**
 * @brief      -type : its text, with \\n as RETURN.
 */
static void _TypeText(const char *text) {
    char line[512];
    int n = 0;
    while (*text != '\0' && n < (int)sizeof(line) - 1) {
        if (text[0] == '\\' && text[1] == 'n') { line[n++] = '\n';text += 2; }
        else line[n++] = *text++;
    }
    line[n] = '\0';
    MCHType(line);
}

/**
 * @brief      Type -keys's text through the matrix : each key down for 3 frames, then up
 *             for 3.
 */
static void _Keys(int frame) {
    static int key = -1,timer = 0;
    // (Wait for the machine to start up. 120 frames is enough.)
    if (keying == NULL || frame < 120) return;
    // Waiting for the key to have been down, or up, long enough.
    if (timer > 0) { timer--;return; }
    if (key >= 0) {                                                                 // Let it go
        MCHSetKey(key & 0xFF,false);
        if (key & MCH_SHIFTED) MCHSetKey(MCH_KEY_SHIFT,false);
        key = -1;timer = 3;
        return;
    }
    if (*keying == '\0') return;
    // The next character, and the key that types it.
    char c = *keying++;
    key = -1;
    if (c == '\\' && *keying == 'n') { c = 13;keying++; }
    if (c == '\\' && *keying >= '1' && *keying <= '3') key = 4 + *keying++ - '1';      // \1-\3 : f1-f3
    if (c >= 'A' && c <= 'Z') c += 32;                                              // (Upper case, unshifted.)
    if (key < 0) key = MCHCharacterKey(c);
    if (key < 0) { LOG("No key for '%c'",c);return; }
    MCHSetKey(key & 0xFF,true);
    if (key & MCH_SHIFTED) MCHSetKey(MCH_KEY_SHIFT,true);
    timer = 3;
}

/**
 * @brief      The PC key (and shift) for the next of -pctype's characters or {names},
 *             US layout.
 *
 * @return     The key, with 0x100 if shift is needed ; 0 if there's none
 */
static int _PCKey(const char **text) {
    // The keys that have no character, by the name they are given between { and }.
    static const struct { const char *name;uint8_t key; } names[] = {
        { "KP+",KEY_KP_PLUS },{ "KP-",KEY_KP_MINUS },{ "KP*",KEY_KP_ASTERISK },{ "KP/",KEY_KP_SLASH },
        { "KP.",KEY_KP_DOT },{ "KP=",0x67 },{ "KPENTER",KEY_KP_ENTER },{ "KP0",KEY_KP_0 },
        { "UP",KEY_UP },{ "DOWN",KEY_DOWN },{ "LEFT",KEY_LEFT },{ "RIGHT",KEY_RIGHT },
        { "HOME",KEY_HOME },{ "TAB",KEY_TAB },{ "ESC",KEY_ESCAPE },{ "BACKSPACE",KEY_BACKSPACE },{ "GRAVE",KEY_GRAVE },
    };
    // Each character, and in the same place the key it is on.
    static const char plain[] = "1234567890-=[]\\;',./`";
    static const uint8_t plainKey[] = { KEY_1,KEY_1 + 1,KEY_1 + 2,KEY_1 + 3,KEY_1 + 4,KEY_1 + 5,KEY_1 + 6,
        KEY_1 + 7,KEY_1 + 8,KEY_0,KEY_MINUS,KEY_EQUAL,KEY_LEFTBRACKET,KEY_RIGHTBRACKET,KEY_BACKSLASH,
        KEY_SEMICOLON,KEY_APOSTROPHE,KEY_COMMA,KEY_DOT,KEY_SLASH,KEY_GRAVE };
    // The same keys with shift.
    static const char shifted[] = "!@#$%^&*()_+{}|:\"<>?~";
    char c = *(*text)++;
    if (c == '{') {                                                                 // A key by name
        const char *end = strchr(*text,'}');
        if (end == NULL) return 0;
        int length = end - *text;
        const char *name = *text;
        *text = end + 1;
        // {KP1} to {KP9} are next to each other.
        // {+KEY} is with shift, and F1 to F12 are next to each other too.
        int shift = 0;
        if (length > 1 && name[0] == '+') { shift = 0x100;name++;length--; }
        if (name[0] == 'F' && atoi(name + 1) >= 1 && atoi(name + 1) <= 12) return (KEY_F1 + atoi(name + 1) - 1) | shift;
        if (length == 1) {
            int plainCode = _PCKey(&name);
            return plainCode | (plainCode != 0 ? shift : 0);
        }
        if (length == 3 && name[0] == 'K' && name[1] == 'P' && name[2] >= '1' && name[2] <= '9') return KEY_KP_1 + name[2] - '1';
        for (unsigned i = 0;i < sizeof(names) / sizeof(names[0]);i++) {
            if ((int)strlen(names[i].name) == length && strncmp(names[i].name,name,length) == 0) return names[i].key | shift;
        }
        return 0;
    }
    if (c == '\\' && **text == 'n') { (*text)++;return KEY_ENTER; }
    if (c == ' ') return KEY_SPACE;
    if (c >= 'a' && c <= 'z') return KEY_A + c - 'a';
    if (c >= 'A' && c <= 'Z') return KEY_A + c - 'A';                               // (Unshifted : upper case.)
    const char *p = strchr(plain,c);
    if (p != NULL && c != '\0') return plainKey[p - plain];
    p = strchr(shifted,c);
    if (p != NULL && c != '\0') return plainKey[p - shifted] | 0x100;
    return 0;
}

/**
 * @brief      -pctype : press each key through the input library, as a keyboard would :
 *             down for 3 frames, then up for 3.
 */
static void _PCType(int frame) {
    static int key = -1,timer = 0;
    // (As in _Keys().)
    if (pcTyping == NULL || frame < 120) return;
    if (timer > 0) { timer--;return; }
    if (key >= 0) {                                                                 // Let it go
        INPSimulateKey(key & 0xFF,false);
        if (key & 0x100) INPSimulateKey(KEY_LEFTSHIFT,false);
        key = -1;timer = 3;
        return;
    }
    if (*pcTyping == '\0') return;
    key = _PCKey(&pcTyping);
    if (key <= 0) { LOG("-pctype : no key");key = -1;return; }
    if (key & 0x100) INPSimulateKey(KEY_LEFTSHIFT,true);
    INPSimulateKey(key & 0xFF,true);
    timer = 3;
}

/**
 * @brief      The screen's text, as the kernal leaves it ($0C00, 40 x 25 screen codes), and
 *             the menu's if it is open.
 */
static void _Dump(void) {
    for (int row = 0;row < 25;row++) {
        char line[41];
        for (int c = 0;c < 40;c++) {
            // From screen codes : letters are at 1, and the reverse bit is dropped.
            uint8_t code = MCHPeek(0x0C00 + row * 40 + c) & 0x7F;
            line[c] = code < 0x20 ? code + 0x40 : (code < 0x40 ? code : (code < 0x60 ? code + 0x20 : '.'));
        }
        line[40] = '\0';
        // Without the spaces on the end.
        int end = 40;
        while (end > 0 && line[end - 1] == ' ') line[--end] = '\0';
        LOG("|%s",line);
    }
    for (int row = 0;MNULine(row) != NULL;row++) LOG("#%s",MNULine(row));
    for (int row = 0;DBGLine(row) != NULL;row++) LOG("#%s",DBGLine(row));
}

/**
 * @brief      Write the display as a .ppm (the PC).
 */
static void _Screenshot(const char *name) {
    FILE *f = fopen(name,"wb");
    if (f == NULL) { LOG("Can't write %s",name);return; }
    fprintf(f,"P6\n%d %d\n255\n",DSP_WIDTH,DSP_HEIGHT);
    const uint8_t *fb = DSPFrameBuffer();
    for (int y = 0;y < DSP_HEIGHT;y++) {
        for (int x = 0;x < DSP_WIDTH;x++) {
            const uint8_t *p = fb + y * DSP_STRIDE + x * 3;
            // The frame buffer is blue first, and the file red first.
            uint8_t rgb[3] = { p[2],p[1],p[0] };
            fwrite(rgb,1,3,f);
        }
    }
    fclose(f);
}

/**
 * @brief      -wav : a .wav header (its sizes filled in at the end).
 */
static void _WavHeader(uint32_t samples) {
    uint32_t rate = SNDSampleRate(),bytes = samples * 2;
    uint8_t h[44] = { 'R','I','F','F' };
    // A .wav's numbers have the low byte first.
    #define PUT32(o,v)  { h[o] = (v) & 0xFF;h[o+1] = ((v) >> 8) & 0xFF;h[o+2] = ((v) >> 16) & 0xFF;h[o+3] = (v) >> 24; }
    PUT32(4,36 + bytes);
    memcpy(h + 8,"WAVEfmt ",8);
    PUT32(16,16);h[20] = 1;h[22] = 1;                                               // PCM, mono
    PUT32(24,rate);PUT32(28,rate * 2);h[32] = 2;h[34] = 16;
    memcpy(h + 36,"data",4);
    PUT32(40,bytes);
    // (It is written twice : at the start to leave room, and at the end with the sizes.)
    fseek(wav,0,SEEK_SET);
    fwrite(h,1,44,wav);
}

/**
 * @brief      -wav : this frame's sound, from the TED.
 */
static void _WavFrame(void) {
    int16_t stereo[2 * 2048];
    static uint32_t owed = 0;                                                       // (Samples x 100, a frame at a time.)
    // A frame isn't a whole number of samples, so what is left over goes to the next.
    owed += SNDSampleRate() * 10000 / MCHFrameRate100();
    int n = owed / 100;owed %= 100;
    if (n > 2048) n = 2048;
    TEDSoundSource(stereo,n);
    // Both sides are the same, so one will do.
    for (int i = 0;i < n;i++) fwrite(&stereo[i * 2],2,1,wav);
    wavSamples += n;
}

/**
 * @brief      Run flat out : while a program is being started or the tape turns.
 */
static bool _FlatOut(void) {
    return MCHStarting() || TAPTurning();
}

/**
 * @brief      The turbo CPU's speed : as many times its own as there is time for. The time a
 *             frame takes is looked at every few frames, and the speed changed in proportion.
 *             As some of that time isn't the CPU's, that is never quite enough, so it gets
 *             there in a few steps, without going past.
 *
 * @param[in]  took       Microseconds this frame took
 * @param[in]  frameTime  and how long a frame is
 */
static void _Turbo(int took,int frameTime) {
    static int times = 1,total = 0,count = 0;
    if (MNUSpeed() != SPEED_TURBO || _FlatOut()) {                                  // Not wanted, or not now
        // Start from normal speed the next time, and work up.
        times = 1;total = count = 0;
        MCHSetTurbo(1);
        return;
    }
    if (fast) { MCHSetTurbo(TURBO_FAST);return; }                                   // (Always the same, for tests.)
    if (MCHTurbo() != times) {                                                      // The machine is at its own speed
        total = count = 0;                                                          // for a tape : this frame says
        MCHSetTurbo(times);                                                         // nothing
        return;
    }
    total += took;count++;
    if (count < TURBO_FRAMES && took < frameTime) return;                           // (At once if it is too slow.)
    // If the frames took half the time there is, the CPU can go twice as fast.
    int target = frameTime * TURBO_PERCENT / 100,average = total / count;
    if (average < 1) average = 1;
    int next = (int)((int64_t)times * target / average);
    if (next == times && average < target * 9 / 10) next++;                         // (Rounded down to what it was.)
    if (next > TURBO_MOST) next = TURBO_MOST;
    if (next < 1) next = 1;
    times = next;total = count = 0;
    MCHSetTurbo(times);
}

/**
 * @brief      The emulator : set everything up from the options and settings, then run frames
 *             until it is told to stop.
 *
 * @return     0 (the program's exit code is SYSExit()'s)
 */
int AppMain(void) {
    if (!_Options()) return 0;                                                      // (-help, or a mistake.)
    // The platform's parts.
    DSPInitialise();
    INPInitialise();
    SNDInitialise();
    STGInitialise();
    if (keepSettings) CFGLoad();
    if (pal < 0) pal = settings.pal;                                                // The command line's, or those.
    if (hannes < 0) hannes = settings.hannes;
    if (keyJoystick < 0) keyJoystick = settings.keyJoystick;

    // The ROMs are part of the program.
    MCHROMS roms = {
        .kernalPAL = rom_kernalPAL,.kernalNTSC = rom_kernalNTSC,
        .basic = rom_basic,
        .functionLow = rom_3plus1lo,.functionHigh = rom_3plus1hi
    };
    MCHCONFIG config = { .pal = pal,.hannes = hannes };
    MCHInitialise(&roms,&config);
    MCHSetKeyJoystick(keyJoystick);
    MNUInitialise(rom_kernalPAL + MENU_FONT,speed >= 0 ? (SPEED)speed : settings.speed,keepSettings);
    // The units' disks : the command line's, or where they were left.
    for (int d = 0;d < DRV_UNITS;d++) {
        if (diskName[d] != NULL) DRVInsert(d,diskName[d]);
        else if (settings.disk[d][0] != '\0') DRVInsert(d,settings.disk[d]);
    }
    // What is plugged in, then what is to be started, then what is to be typed.
    if (cartridgeName != NULL) MCHInsertCartridge(cartridgeName);
    if (tapeName != NULL && TAPInsert(tapeName)) TAPPlay(true);
    if (startName != NULL) MCHStart(startName);
    if (typeText != NULL) _TypeText(typeText);
    // With -wav the sound goes to the file and not the speaker.
    if (wavName != NULL) {
        wav = fopen(wavName,"wb");
        if (wav != NULL) _WavHeader(0);
    } else {
        SNDSetSource(TEDSoundSource);
    }
    if (debug) DBGStop("power on");
    LOG("C264 on %s : %s%s",SYSPlatform(),pal ? "PAL" : "NTSC",hannes ? ", Hannes 256K" : "");

    // next is when the next frame is due.
    uint64_t next = SYSMicroseconds();
    int count = 0;
    uint64_t busy = 0;
    bool still = false;                                                             // The machine isn't running
    while (SYSRunning() && (frames == 0 || count < frames)) {
        // The tests' typing and joystick.
        _Keys(count);
        _PCType(count);
        if (joyPort != 0 && count == joyFrame) MCHSetJoystick(joyPort,joyBits);
        uint64_t frameTime = 100000000ull / MCHFrameRate100();                      // Microseconds (the menu can change it)
        uint64_t start = SYSMicroseconds();
        // The menu and the debugger can't both be open : whichever is has the keys.
        bool hold = (!DBGStopped() && MNUUpdate()) || DBGUpdate();
        if (hold != still) {
            // (The sound's source is taken away while the machine is still, or it would hold the last
            // note.)
            still = hold;
            if (wav == NULL) SNDSetSource(still ? NULL : TEDSoundSource);
        }
        // It only runs while they are closed.
        if (!still) {
            if (!MCHFrame()) DBGStop("breakpoint");
            else if (wav != NULL) _WavFrame();
        }
        CTLUpdate();
        // The time it took is for the log, and to set the turbo CPU's speed.
        int took = (int)(SYSMicroseconds() - start);
        busy += took;
        if (!still) _Turbo(took,(int)frameTime);
        count++;
        if (count % 300 == 0) {                                                     // How long a frame takes
            static uint64_t cycles = 0;                                             // and how fast the CPU was
            LOG("Frame %d : %d us of %d, the CPU at %d kHz",count,(int)(busy / 300),(int)frameTime,
                (int)((cpu.cycles - cycles) * 1000 / (300 * frameTime)));
            busy = 0;cycles = cpu.cycles;
        }
        SYSUpdate();
        // Wait for the frame's time to be up, unless it is to go as fast as it can.
        if (!fast && (still || (MNUSpeed() != SPEED_UNLIMITED && !_FlatOut()))) {
            next += frameTime;
            uint64_t now = SYSMicroseconds();
            if (now + 100000 < next || now > next + 100000) next = now;             // (Far out : start again.)
            while (SYSMicroseconds() < next) { SYSUpdate();CTLUpdate(); }
        }
    }
    // -ram, -wav, -dump and -screenshot, now that it has stopped.
    if (ramName != NULL) {
        FILE *f = fopen(ramName,"wb");
        for (int a = 0;a < 0x10000 && f != NULL;a++) fputc(MCHPeek(a),f);
        if (f != NULL) fclose(f);
    }
    if (wav != NULL) {
        _WavHeader(wavSamples);
        fclose(wav);
    }
    if (dump || screenshot != NULL) {
        _Dump();
        if (screenshot != NULL) _Screenshot(screenshot);
        LOG("Frames %d, PC $%04X, jiffies %d",count,cpu.pc,(MCHPeek(0xA3) << 16) | (MCHPeek(0xA4) << 8) | MCHPeek(0xA5));
    }
    return 0;
}
