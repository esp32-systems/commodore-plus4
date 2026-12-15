// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      settings.c
//      Purpose :   The settings kept on the storage, in C264.CFG
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A line for each : its name, =, and its value. Lines that aren't known are ignored, and
//      anything missing stays as it was.
//
// *******************************************************************************************
// *******************************************************************************************

#include "platform.h"
#include "settings.h"

// At the top of the storage. A line for each setting, name=value.
#define FILE_NAME   "C264.CFG"

// The speeds in the file, in SPEED's order.
static const char *speedNames[SPEEDS] = { "normal","turbo","unlimited" };
// What they are without a file.
SETTINGS settings = { .pal = true,.hannes = true };

/**
 * @brief      Read the settings.
 */
void CFGLoad(void) {
    char line[STG_MAX_PATH + 32];
    FILE *f = STGOpen(FILE_NAME,"r");
    // (No file yet : leave them as they are.)
    if (f == NULL) return;
    while (fgets(line,sizeof(line),f) != NULL) {
        // Split the line at its =. One without, or with a name that isn't known, is ignored.
        line[strcspn(line,"\r\n")] = '\0';
        char *value = strchr(line,'=');
        if (value == NULL) continue;
        *value++ = '\0';
        // Anything that isn't right is the usual value.
        if (strcmp(line,"video") == 0) settings.pal = strcmp(value,"ntsc") != 0;
        else if (strcmp(line,"memory") == 0) settings.hannes = strcmp(value,"64") != 0;
        else if (strcmp(line,"speed") == 0) {
            for (int s = 0;s < SPEEDS;s++) if (strcmp(value,speedNames[s]) == 0) settings.speed = s;
        }
        else if (strcmp(line,"keypad") == 0) settings.keyJoystick = (value[0] == '1' || value[0] == '2') ? value[0] - '0' : 0;
        else if (strcmp(line,"folder") == 0) snprintf(settings.folder,STG_MAX_PATH,"%s",value);
        else if (strncmp(line,"unit",4) == 0) {
            // unit8 to unit11.
            int unit = atoi(line + 4) - 8;
            if (unit >= 0 && unit < DRV_UNITS) snprintf(settings.disk[unit],STG_MAX_PATH,"%s",value);
        }
    }
    fclose(f);
    LOG("Settings read from %s",FILE_NAME);
}

/**
 * @brief      Write them all.
 *
 * @return     false if they can't be
 */
bool CFGSave(void) {
    FILE *f = STGOpen(FILE_NAME,"w");
    if (f == NULL) { LOG("Can't write %s",FILE_NAME);return false; }
    fprintf(f,"video=%s\n",settings.pal ? "pal" : "ntsc");
    fprintf(f,"memory=%s\n",settings.hannes ? "256" : "64");
    fprintf(f,"speed=%s\n",speedNames[settings.speed]);
    fprintf(f,"keypad=%d\n",settings.keyJoystick);
    // A unit not set isn't written.
    for (int d = 0;d < DRV_UNITS;d++) {
        if (settings.disk[d][0] != '\0') fprintf(f,"unit%d=%s\n",d + 8,settings.disk[d]);
    }
    if (settings.folder[0] != '\0') fprintf(f,"folder=%s\n",settings.folder);
    bool ok = !ferror(f);
    // (Closing it writes the last of it, so can go wrong too.)
    if (fclose(f) != 0) ok = false;
    if (!ok) LOG("Can't write %s",FILE_NAME);
    return ok;
}
