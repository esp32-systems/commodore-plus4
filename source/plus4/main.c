// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   The Commodore Plus/4 emulator
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Runs the Plus/4 a frame at a time. Print Screen opens the menu, and Scroll Lock the debugger. On the PC the options
//      in help.txt can be given.
//

#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "plus4.h"
#include "roms_module.h"
#include "ted.h"
#include "tape.h"
#include "drive.h"
#include "cpu7501.h"
#include "textpage.h"
#include "debugger.h"
#include "input.h"
#include "menu.h"

#define MENU_FONT       (0x1400)                                                    // The kernal's lower case characters
#define REPORT_FRAMES   (300)

enum { KERNAL_PAL,KERNAL_NTSC,BASIC,FUNCTION_LOW,FUNCTION_HIGH };

static ROMFILE roms[] = {                                                           // In /systems/roms/commodore-plus4
    { "kernal-318004-05.bin",0x4000,NULL },
    { "kernal-318005-05.bin",0x4000,NULL },
    { "basic-318006-01.bin",0x4000,NULL },
    { "3plus1-317053-01.bin",0x4000,NULL },
    { "3plus1-317054-01.bin",0x4000,NULL },
    { NULL,0,NULL }
};

static uint32_t framesWanted = 0;
static const char *pictureFile = NULL,*dumpFile = NULL;

/**
 * @brief      Type -type's text, with \\n as RETURN.
 */
static void _Type(const char *from) {
    char *text = strdup(from),*to = text;
    if (text == NULL) return;
    for (const char *p = from;*p != '\0';p++) if (p[0] == '\\' && p[1] == 'n') { *to++ = '\n';p++; } else *to++ = *p;
    *to = '\0';
    MCHType(text);
    free(text);
}

/**
 * @brief      -noconfig, which is wanted before the settings are read.
 */
static bool _NoSettings(void) {
    for (int i = 0;i < COMArgumentCount();i++) if (strcmp(COMArgument(i),"-noconfig") == 0) return true;
    return false;
}

/**
 * @brief      The command line's options, over the settings. (The board has none.)
 */
static void _Options(void) {
    MCHCONFIG config = *MCHConfig();
    const char *load = NULL,*type = NULL,*tape = NULL,*cartridge = NULL;
    for (int i = 0;i < COMArgumentCount();i++) {
        const char *option = COMArgument(i),*value = COMArgument(i + 1);
        if (strcmp(option,"-pal") == 0) config.pal = true;
        if (strcmp(option,"-ntsc") == 0) config.pal = false;
        if (strcmp(option,"-64k") == 0) config.hannes = false;
        if (strcmp(option,"-256k") == 0) config.hannes = true;
        if (strcmp(option,"-turbo") == 0) MCHSetTurboCPU(true);
        if (strcmp(option,"-noturbo") == 0) MCHSetTurboCPU(false);
        if (value == NULL) continue;
        const int drive = (option[0] == '-') ? atoi(option + 1) - 8 : -1;
        if (drive >= 0 && drive < DRV_UNITS && !DRVInsert(drive,value)) LOG("There is no %s",value);
        if (strcmp(option,"-load") == 0) load = value;
        if (strcmp(option,"-tape") == 0) tape = value;
        if (strcmp(option,"-cart") == 0) cartridge = value;
        if (strcmp(option,"-type") == 0) type = value;
        if (strcmp(option,"-keyjoy") == 0) MCHSetKeyJoystick(atoi(value));
        if (strcmp(option,"-speed") == 0) MCHSetSpeed((strcasecmp(value,"max") == 0) ? 0 : atoi(value));
        if (strcmp(option,"-frames") == 0) framesWanted = atoi(value);
        if (strcmp(option,"-screenshot") == 0) pictureFile = value;
        if (strcmp(option,"-dump") == 0) dumpFile = value;
        if (strcmp(option,"-break") == 0) DBGSetBreakpoint(strtol(value,NULL,16) & 0xFFFF);
        if (strcmp(option,"-wav") == 0 && !MCHRecordSound(value)) LOG("Can't write %s",value);
    }
    MCHConfigure(&config);                                                          // (It powers on.)
    if (cartridge != NULL && !MCHInsertCartridge(cartridge)) LOG("%s can't be used as a cartridge",cartridge);
    if (tape != NULL && TAPInsert(tape)) TAPPlay(true);
    if (load != NULL && !MCHStart(load)) LOG("%s can't be started",load);
    if (type != NULL) _Type(type);
}

/**
 * @brief      Save the display, for -screenshot : a PPM file, which is red, green, blue. The frame buffer is blue first.
 */
static bool _SavePicture(void) {
    FILE *f = fopen(pictureFile,"wb");
    if (f == NULL) { LOG("Can't write %s",pictureFile);return false; }
    fprintf(f,"P6\n%d %d\n255\n",DSP_WIDTH,DSP_HEIGHT);
    const uint8_t *p = DSPGetFrameBuffer();
    for (int i = 0;i < DSP_WIDTH * DSP_HEIGHT;i++,p += 3) { fputc(p[2],f);fputc(p[1],f);fputc(p[0],f); }
    return fclose(f) == 0;
}

/**
 * @brief      Save memory, for -dump : the 64K the CPU sees, then PC (low byte first), A, X, Y, SP and P.
 */
static bool _SaveMemory(void) {
    FILE *f = fopen(dumpFile,"wb");
    if (f == NULL) { LOG("Can't write %s",dumpFile);return false; }
    for (int a = 0;a < 0x10000;a++) fputc(MCHPeek(a),f);
    const uint8_t registers[] = { cpu.pc & 0xFF,cpu.pc >> 8,cpu.a,cpu.x,cpu.y,cpu.s,cpu.p };
    fwrite(registers,1,sizeof(registers),f);
    return fclose(f) == 0;
}

/**
 * @brief      Log how it is doing, every few seconds.
 */
static void _Report(void) {
    static MCHSTATISTICS last;
    const MCHSTATISTICS *s = MCHStatistics();
    if (s->frames % REPORT_FRAMES != 0) return;
    LOG("Frame %d : %d us of %d, the CPU at %d kHz",(int)s->frames,(int)((s->busy - last.busy) / REPORT_FRAMES),100000000 / MCHFrameRate100(),
        (int)((s->cycles - last.cycles) * MCHFrameRate100() / (REPORT_FRAMES * 100000ull)));
    last = *s;
}

/**
 * @brief      Run the Plus/4.
 *
 * @return     Never returns on the board.
 */
int MAINPROGRAM(void) {
    STGInitialise();
    DSPInitialise();
    HIDInitialise();
    SNDInitialise();
    CTLSetWaiting(true);
    if (!ROMLoad("commodore-plus4",roms,CTLUpdate)) return 1;
    CTLSetWaiting(false);
    const MCHROMS machineROMs = {
        .kernalPAL = roms[KERNAL_PAL].data,.kernalNTSC = roms[KERNAL_NTSC].data,.basic = roms[BASIC].data,
        .functionLow = roms[FUNCTION_LOW].data,.functionHigh = roms[FUNCTION_HIGH].data
    };
    const MCHCONFIG usual = { .pal = true,.hannes = true };
    MCHInitialise(&machineROMs,&usual);
    TXTInitialise(machineROMs.kernalPAL + MENU_FONT);
    static const CTLMENU menu = { MEN_ROWS,MEN_COLUMNS,MENIsOpen,MENGetSelected,MENGetText };
    CTLSetMenu(&menu);
    INPInitialise();
    if (_NoSettings()) SETForget();
    SETSetVolume(SETGetVolume());
    SETLoad();
    _Options();
    SNDSetSource(TEDSoundSource);
    LOG("Plus/4 : Print Screen the menu, Scroll Lock the debugger");
    MCHStartClock();
    while (COMAppRunning()) {
        CTLUpdate();
        if (MENUpdate() || DBGUpdate()) { COMUpdate();continue; }                   // The Plus/4 is stopped.
        INPUpdate();
        if (MCHUpdate()) {
            _Report();
            if (framesWanted != 0 && MCHStatistics()->frames >= framesWanted) break;
        } else if (MCHAtBreakpoint()) DBGStop("breakpoint");
        COMUpdate();
    }
    MCHStopRecording();
    if (pictureFile != NULL && !_SavePicture()) return 1;
    if (dumpFile != NULL && !_SaveMemory()) return 1;
    return 0;
}
