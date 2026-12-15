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
#include "roms.h"

static bool pal = true,hannes = true,fast = false,dump = false;
static int frames = 0;                                                              // -frames : 0 runs for ever
static const char *screenshot = NULL;                                               // -screenshot's file
static const char *ramName = NULL;                                                  // -ram's file
static const char *startName = NULL;                                                // The file to start
static const char *tapeName = NULL,*cartridgeName = NULL;                           // -tape, -cart
static const char *diskName[DRV_UNITS];                                             // -disk, -disk9 ...
static int keyJoystick = 0;                                                         // -keyjoy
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
    { "-pal",NULL,"PAL (the default)" },
    { "-ntsc",NULL,"NTSC" },
    { "-nohannes",NULL,"without the Hannes 256K" },
    { "-disk","<file>","unit 8 : a .d64 .d71 .d81 or a directory (-disk9 -disk10 -disk11 too)" },
    { "-tape","<file>","a .tap in the datasette, PLAY pressed" },
    { "-cart","<file>","a .crt or raw ROM plugged in" },
    { "-keyjoy","<1 or 2>","the numeric keypad is that joystick (0 or 5 fires)" },
    { "-frames","<n>","stop after n frames" },
    { "-fast",NULL,"don't keep to the real speed" },
    { "-dump",NULL,"when it stops, print the screen's text" },
    { "-type","<text>","type, into the keyboard buffer once BASIC is ready (\\n is RETURN)" },
    { "-keys","<text>","type through the keyboard matrix (\\n is RETURN, \\1-\\3 f1-f3)" },
    { "-pctype","<text>","press PC keys through the key mapping (US layout ; \\n is Enter ;\n"
                         "                      {KP0}-{KP9} {KP+} {KP-} {KP*} {KP/} {KP.} {KP=} {KPENTER}\n"
                         "                      {F1}-{F4} {UP} {DOWN} {LEFT} {RIGHT} {HOME} {ESC}\n"
                         "                      {BACKSPACE} {GRAVE})" },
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
        if (options[n].value != NULL) {
            if (i + 1 >= SYSArgumentCount()) return _OptionError("%s needs a value",a);
            v = SYSArgument(++i);
        }
        if (strcmp(a,"-help") == 0) { _Usage();SYSExit(0);return false; }
        else if (strcmp(a,"-pal") == 0) pal = true;
        else if (strcmp(a,"-ntsc") == 0) pal = false;
        else if (strcmp(a,"-nohannes") == 0) hannes = false;
        else if (strcmp(a,"-disk") == 0 || strcmp(a,"-tape") == 0 || strcmp(a,"-cart") == 0) {
            const char **name = (a[1] == 'd') ? &diskName[0] : (a[1] == 't' ? &tapeName : &cartridgeName);
            *name = _HostName(v);
            if (*name == NULL) return _OptionError("can't read '%s'",v);
        }
        else if (strcmp(a,"-keyjoy") == 0) {
            if (!_Number(v,&keyJoystick) || keyJoystick < 1 || keyJoystick > 2) return _OptionError("-keyjoy needs 1 or 2, not '%s'",v);
        }
        else if (strcmp(a,"-fast") == 0) fast = true;
        else if (strcmp(a,"-dump") == 0) dump = true;
        else if (strcmp(a,"-frames") == 0) {
            if (!_Number(v,&frames) || frames < 1) return _OptionError("-frames needs a number of frames, not '%s'",v);
        }
        else if (strcmp(a,"-type") == 0) typeText = v;
        else if (strcmp(a,"-keys") == 0) keying = v;
        else if (strcmp(a,"-pctype") == 0) pcTyping = v;
        else if (strcmp(a,"-joy") == 0) {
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
    if (keying == NULL || frame < 120) return;
    if (timer > 0) { timer--;return; }
    if (key >= 0) {                                                                 // Let it go
        MCHSetKey(key & 0xFF,false);
        if (key & MCH_SHIFTED) MCHSetKey(MCH_KEY_SHIFT,false);
        key = -1;timer = 3;
        return;
    }
    if (*keying == '\0') return;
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
    static const struct { const char *name;uint8_t key; } names[] = {
        { "KP+",KEY_KP_PLUS },{ "KP-",KEY_KP_MINUS },{ "KP*",KEY_KP_ASTERISK },{ "KP/",KEY_KP_SLASH },
        { "KP.",KEY_KP_DOT },{ "KP=",0x67 },{ "KPENTER",KEY_KP_ENTER },{ "KP0",KEY_KP_0 },
        { "F1",KEY_F1 },{ "F2",KEY_F1 + 1 },{ "F3",KEY_F1 + 2 },{ "F4",KEY_F1 + 3 },
        { "UP",KEY_UP },{ "DOWN",KEY_DOWN },{ "LEFT",KEY_LEFT },{ "RIGHT",KEY_RIGHT },
        { "HOME",KEY_HOME },{ "ESC",KEY_ESCAPE },{ "BACKSPACE",KEY_BACKSPACE },{ "GRAVE",KEY_GRAVE },
    };
    static const char plain[] = "1234567890-=[]\\;',./`";
    static const uint8_t plainKey[] = { KEY_1,KEY_1 + 1,KEY_1 + 2,KEY_1 + 3,KEY_1 + 4,KEY_1 + 5,KEY_1 + 6,
        KEY_1 + 7,KEY_1 + 8,KEY_0,KEY_MINUS,KEY_EQUAL,KEY_LEFTBRACKET,KEY_RIGHTBRACKET,KEY_BACKSLASH,
        KEY_SEMICOLON,KEY_APOSTROPHE,KEY_COMMA,KEY_DOT,KEY_SLASH,KEY_GRAVE };
    static const char shifted[] = "!@#$%^&*()_+{}|:\"<>?~";
    char c = *(*text)++;
    if (c == '{') {                                                                 // A key by name
        const char *end = strchr(*text,'}');
        if (end == NULL) return 0;
        int length = end - *text;
        const char *name = *text;
        *text = end + 1;
        if (length == 3 && name[0] == 'K' && name[1] == 'P' && name[2] >= '1' && name[2] <= '9') return KEY_KP_1 + name[2] - '1';
        for (unsigned i = 0;i < sizeof(names) / sizeof(names[0]);i++) {
            if ((int)strlen(names[i].name) == length && strncmp(names[i].name,name,length) == 0) return names[i].key;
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
 * @brief      The screen's text, as the kernal leaves it ($0C00, 40 x 25 screen codes).
 */
static void _Dump(void) {
    for (int row = 0;row < 25;row++) {
        char line[41];
        for (int c = 0;c < 40;c++) {
            uint8_t code = MCHPeek(0x0C00 + row * 40 + c) & 0x7F;
            line[c] = code < 0x20 ? code + 0x40 : (code < 0x40 ? code : (code < 0x60 ? code + 0x20 : '.'));
        }
        line[40] = '\0';
        int end = 40;
        while (end > 0 && line[end - 1] == ' ') line[--end] = '\0';
        LOG("|%s",line);
    }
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
    #define PUT32(o,v)  { h[o] = (v) & 0xFF;h[o+1] = ((v) >> 8) & 0xFF;h[o+2] = ((v) >> 16) & 0xFF;h[o+3] = (v) >> 24; }
    PUT32(4,36 + bytes);
    memcpy(h + 8,"WAVEfmt ",8);
    PUT32(16,16);h[20] = 1;h[22] = 1;                                               // PCM, mono
    PUT32(24,rate);PUT32(28,rate * 2);h[32] = 2;h[34] = 16;
    memcpy(h + 36,"data",4);
    PUT32(40,bytes);
    fseek(wav,0,SEEK_SET);
    fwrite(h,1,44,wav);
}

/**
 * @brief      -wav : this frame's sound, from the TED.
 */
static void _WavFrame(void) {
    int16_t stereo[2 * 2048];
    static uint32_t owed = 0;                                                       // (Samples x 100, a frame at a time.)
    owed += SNDSampleRate() * 10000 / MCHFrameRate100();
    int n = owed / 100;owed %= 100;
    if (n > 2048) n = 2048;
    TEDSoundSource(stereo,n);
    for (int i = 0;i < n;i++) fwrite(&stereo[i * 2],2,1,wav);
    wavSamples += n;
}

/**
 * @brief      Run flat out : while a program is being started or the tape turns.
 */
static bool _FlatOut(void) {
    return MCHStarting() || TAPTurning();
}

int AppMain(void) {
    if (!_Options()) return 0;                                                      // (-help, or a mistake.)
    DSPInitialise();
    INPInitialise();
    SNDInitialise();
    STGInitialise();

    MCHROMS roms = {
        .kernalPAL = rom_kernalPAL,.kernalNTSC = rom_kernalNTSC,
        .basic = rom_basic,
        .functionLow = rom_3plus1lo,.functionHigh = rom_3plus1hi
    };
    MCHCONFIG config = { .pal = pal,.hannes = hannes };
    MCHInitialise(&roms,&config);
    MCHSetKeyJoystick(keyJoystick);
    for (int d = 0;d < DRV_UNITS;d++) if (diskName[d] != NULL) DRVInsert(d,diskName[d]);
    if (cartridgeName != NULL) MCHInsertCartridge(cartridgeName);
    if (tapeName != NULL && TAPInsert(tapeName)) TAPPlay(true);
    if (startName != NULL) MCHStart(startName);
    if (typeText != NULL) _TypeText(typeText);
    if (wavName != NULL) {
        wav = fopen(wavName,"wb");
        if (wav != NULL) _WavHeader(0);
    } else {
        SNDSetSource(TEDSoundSource);
    }
    LOG("C264 on %s : %s%s",SYSPlatform(),pal ? "PAL" : "NTSC",hannes ? ", Hannes 256K" : "");

    uint64_t frameTime = 100000000ull / MCHFrameRate100();                          // Microseconds
    uint64_t next = SYSMicroseconds();
    int count = 0;
    uint64_t busy = 0;
    while (SYSRunning() && (frames == 0 || count < frames)) {
        _Keys(count);
        _PCType(count);
        if (joyPort != 0 && count == joyFrame) MCHSetJoystick(joyPort,joyBits);
        uint64_t start = SYSMicroseconds();
        MCHFrame();
        if (wav != NULL) _WavFrame();
        busy += SYSMicroseconds() - start;
        count++;
        if (count % 300 == 0) {                                                     // How long a frame takes
            LOG("Frame %d : %d us of %d",count,(int)(busy / 300),(int)frameTime);
            busy = 0;
        }
        SYSUpdate();
        if (!fast && !_FlatOut()) {
            next += frameTime;
            uint64_t now = SYSMicroseconds();
            if (now + 100000 < next || now > next + 100000) next = now;             // (Far out : start again.)
            while (SYSMicroseconds() < next) SYSUpdate();
        }
    }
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
