// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      settings.c
//      Purpose :   Keeps the settings, and what is in the drives
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The file is plus4.cfg : a line for each, its name and value. A line that isn't known, or a value that can't be, is
//      ignored. It is written when the menu closes, if something was changed. The command line's options are used after
//      it is read.
//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menu.h"
#include "plus4_module.h"
#include "drive.h"
#include "tape.h"
#include "sound_module.h"
#include "files_module.h"

#ifdef RUNTIME
#define FILE_NAME       "/plus4.cfg"
#else
#define FILE_NAME       "/commodore-plus4/plus4.cfg"                                          // The rest of the card is for other things.
#endif
#define USUAL_VOLUME    (70)
#define FIRST_DRIVE     (8)

static int volume = USUAL_VOLUME;
static bool forgotten = false;

void SETForget(void) { forgotten = true; }
int SETGetVolume(void) { return volume; }
void SETSetVolume(int percent) { volume = percent;SNDSetVolume(percent); }

static int _GetHertz(void) { return MCHConfig()->pal ? 50 : 60; }
static void _SetHertz(int n) { MCHCONFIG c = *MCHConfig();c.pal = n == 50;MCHConfigure(&c); }
static int _GetMemory(void) { return MCHConfig()->hannes ? 256 : 64; }
static void _SetMemory(int n) { MCHCONFIG c = *MCHConfig();c.hannes = n == 256;MCHConfigure(&c); }
static int _GetTurbo(void) { return MCHTurboCPU(); }
static void _SetTurbo(int n) { MCHSetTurboCPU(n != 0); }

static const struct {
    const char *name;
    int low,high;                                                                   // What it can be
    int (*get)(void);
    void (*set)(int value);
} settings[] = {
    { "hertz",50,60,_GetHertz,_SetHertz },
    { "memory",64,256,_GetMemory,_SetMemory },
    { "turbo",0,1,_GetTurbo,_SetTurbo },
    { "tapesfast",0,1,TAPGetFast,TAPSetFast },
    { "keypad",0,2,MCHKeyJoystick,MCHSetKeyJoystick },                              // Which joystick it is, 0 for none
    { "firstport",1,3,MCHFirstPort,MCHSetFirstPort },
    { "volume",0,100,SETGetVolume,SETSetVolume }
};

#define SETTINGS        ((int)(sizeof(settings) / sizeof(settings[0])))

/**
 * @brief      Read the settings, if there are any. The machine must be there.
 */
void SETLoad(void) {
    char line[STG_MAX_PATH + 32];
    STGFILE *f = forgotten ? NULL : STGOpen(FILE_NAME,"r");
    if (f == NULL) return;
    while (STGGetLine(f,line,sizeof(line))) {
        char *value = strchr(line,' ');
        if (value == NULL) continue;
        *value++ = '\0';
        const int number = atoi(value),drive = atoi(line + 5) - FIRST_DRIVE;
        if (strncmp(line,"drive",5) == 0 && drive >= 0 && drive < DRV_UNITS && !DRVInsert(drive,value)) LOG("There is no %s",value);
        for (int i = 0;i < SETTINGS;i++)
            if (strcmp(line,settings[i].name) == 0 && number >= settings[i].low && number <= settings[i].high) settings[i].set(number);
    }
    STGClose(f);
}

/**
 * @brief      Write the settings.
 *
 * @return     false if they can't be.
 */
bool SETSave(void) {
    char line[STG_MAX_PATH + 32];
    if (forgotten) return true;
    STGFILE *f = STGOpen(FILE_NAME,"w");
    if (f == NULL) return false;
    for (int i = 0;i < SETTINGS;i++) STGWrite(f,line,snprintf(line,sizeof(line),"%s %d\n",settings[i].name,settings[i].get()));
    for (int i = 0;i < DRV_UNITS;i++) STGWrite(f,line,snprintf(line,sizeof(line),"drive%d %s\n",i + FIRST_DRIVE,DRVDisk(i)));
    return STGClose(f);
}
