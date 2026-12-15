// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      menu.c
//      Purpose :   The menu (F12) : files, the machine's settings, and reset
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      There are two pages : the menu, and the list of files one of its lines opens.
//
//          Up, down, Page Up, Page Down, Home, End     Move
//          Return                                      Choose
//          Left, right                                 Change a setting ; in the files, left
//                                                      (or Backspace) is up a directory
//          Letters and digits                          The next file starting with them ; the
//                                                      same letter again, the one after
//          Escape                                      Back ; from the menu, close it
//          F12                                         Close it
//
//      PAL or NTSC, and the memory, are changed when the menu closes, as that powers on.
//      What is chosen is kept in C264.CFG then, too. The machine isn't run again until the
//      key that closed the menu is up, so it doesn't see it.
//
//      The page is made as text, then the characters that aren't as they were are drawn on
//      the display, over the TED's picture, with the kernal's own characters.
//
// *******************************************************************************************
// *******************************************************************************************

#include <strings.h>
#include <ctype.h>
#include <stdarg.h>
#include "platform.h"
#include "c264.h"
#include "ted.h"
#include "tape.h"
#include "settings.h"
#include "menu.h"

#define COLUMNS         (46)                                                        // Characters, with the edges
#define ROWS            (25)
#define SCALE           (3)                                                         // Display pixels a pixel
#define CELL            (8 * SCALE)
// The box is in the middle of the display.
#define BOX_X           ((DSP_WIDTH - COLUMNS * CELL) / 2)
#define BOX_Y           ((DSP_HEIGHT - ROWS * CELL) / 2)
#define LEFT            (2)                                                         // Where text starts
#define WIDTH           (COLUMNS - LEFT * 2)                                        // and the most of it
#define VALUE           (14)                                                        // Where a line's value starts
#define LIST_TOP        (4)                                                         // The files' first row
#define LIST_ROWS       (17)
#define MESSAGE_ROW     (ROWS - 3)
#define HELP_ROW        (ROWS - 2)
#define MAX_FILES       (2000)
#define TYPING_PAUSE    (50)                                                        // Frames between letters of a name

typedef enum { INK,TITLE,CHOSEN,HELP,WARNING,STYLES } STYLE;
static const uint32_t colours[STYLES][2] = {                                        // Ink and paper
    { 0xFFFFFF,0x102050 },{ 0xFFD040,0x102050 },{ 0x102050,0xFFFFFF },{ 0x90A8E0,0x102050 },{ 0xFF9080,0x102050 } };

typedef enum { CLOSED,MENU,FILES,CLOSING } PAGE;

// The menu's lines, in order, and the row each is on. The gaps between rows group them.
typedef enum { M_START,M_UNIT8,M_UNIT9,M_UNIT10,M_UNIT11,M_TAPE,M_PLAY,M_REWIND,M_CARTRIDGE,
               M_VIDEO,M_MEMORY,M_SPEED,M_KEYPAD,M_RESET,M_POWER,M_COUNT } LINE;
static const struct { const char *name;int row; } lines[M_COUNT] = {
    { "Start",3 },{ "Unit 8",5 },{ "Unit 9",6 },{ "Unit 10",7 },{ "Unit 11",8 },
    { "Tape",10 },{ "PLAY",11 },{ "Rewind",12 },{ "Cartridge",13 },
    { "Video",15 },{ "Memory",16 },{ "Speed",17 },{ "Keypad",18 },{ "Reset",20 },{ "Power on",21 } };

typedef struct _listfile {
    char *name;                                                                     // (Its own memory.)
    bool isDirectory;
    bool isNone;                                                                    // "(no tape)", or this directory
} LISTFILE;

// The kernal's characters, 8 bytes each.
static const uint8_t *font;
static SPEED speed = SPEED_NORMAL;
static bool keep = false;
static PAGE page = CLOSED;
static int line = M_START;                                                          // Chosen in the menu
static int choosing;                                                                // The line the files are for
static MCHCONFIG config;                                                            // As it will be when the menu closes
static uint32_t updates = 0;                                                        // Frames
static bool changed;                                                                // Settings to keep
static char message[WIDTH + 1];                                                     // What went wrong

static char folder[STG_MAX_PATH] = "/";                                             // The files' directory
static LISTFILE *files = NULL;
static int fileCount = 0,file = 0,fileTop = 0;                                      // How many, chosen, first shown

// The page is made as text, then what is different from last time is drawn : so moving the bar draws
// two lines, not the whole box.
static char text[ROWS][COLUMNS + 1],shown[ROWS][COLUMNS + 1];                       // The page, and as it is drawn
static uint8_t style[ROWS][COLUMNS],shownStyle[ROWS][COLUMNS];

// *******************************************************************************************
//
//                                          Drawing
//
// *******************************************************************************************

/**
 * @brief      A character's 8 bytes in the kernal's lower case set.
 */
static const uint8_t *_Glyph(char c) {
    // The kernal's characters are in screen code order, so letters start at 1, and capitals are
    // where ASCII has them.
    int code = 0x3F;                                                                // (? if it hasn't got it.)
    if (c >= 'a' && c <= 'z') code = c - 'a' + 1;
    else if (c >= ' ' && c <= 'Z') code = (c == '@') ? 0 : c;
    else if (c == '[' || c == ']') code = c - 0x40;
    // Those that PETSCII hasn't got are shown as the nearest there is.
    else if (c == '_') code = 0x64;
    else if (c == '`') code = 0x27;
    else if (c == '{') code = '(';
    else if (c == '}') code = ')';
    else if (c == '~') code = '-';
    return font + code * 8;
}

/**
 * @brief      Put text on the page, filling a width.
 */
static void _Put(int row,int column,int width,STYLE s,const char *what) {
    for (int i = 0;i < width;i++) {
        // The text, then spaces to the width.
        text[row][column + i] = (*what != '\0') ? *what++ : ' ';
        style[row][column + i] = s;
    }
}

/**
 * @brief      Put text on the page, as printf() makes it.
 *
 * @param[in]  row     The row
 * @param[in]  column  and column
 * @param[in]  width   How wide to fill
 * @param[in]  s       Its style
 * @param[in]  format  As printf()'s
 */
static void _Print(int row,int column,int width,STYLE s,const char *format,...) {
    char buffer[STG_MAX_PATH + 32];
    va_list arguments;
    va_start(arguments,format);
    vsnprintf(buffer,sizeof(buffer),format,arguments);
    va_end(arguments);
    _Put(row,column,width,s,buffer);
}

/**
 * @brief      A name in no more than a width : one too long loses its middle, as the end
 *             often says which side or part it is. Only ASCII : any other character is a ?.
 */
static const char *_Fit(const char *name,int width) {
    static char out[COLUMNS + 1];
    char plain[STG_MAX_PATH];
    int n = 0;
    for (;*name != '\0' && n < STG_MAX_PATH - 1;name++) {
        // UTF-8's bytes after the first are $80-$BF.
        if ((*name & 0xC0) != 0x80) plain[n++] = (*name < ' ') ? '?' : *name;       // (One for all a character's bytes.)
    }
    plain[n] = '\0';
    if (n <= width) strcpy(out,plain);
    else {
        // The front, two dots, and the end.
        int tail = width / 2 - 1,head = width - tail - 2;
        snprintf(out,sizeof(out),"%.*s..%s",head,plain,plain + n - tail);
    }
    return out;
}

/**
 * @brief      Draw the characters that have changed.
 */
static void _Show(void) {
    uint8_t *screen = NULL;
    for (int row = 0;row < ROWS;row++) {
        // Most rows are the same.
        if (memcmp(text[row],shown[row],COLUMNS) == 0 && memcmp(style[row],shownStyle[row],COLUMNS) == 0) continue;
        // (Only asked for if something is to be drawn.)
        if (screen == NULL) screen = DSPFrameBuffer();
        int y = BOX_Y + row * CELL;
        for (int c = 0;c < COLUMNS;c++) {
            if (text[row][c] == shown[row][c] && style[row][c] == shownStyle[row][c]) continue;
            const uint8_t *glyph = _Glyph(text[row][c]);
            const uint32_t *colour = colours[style[row][c]];
            // Each of its pixels is a square of SCALE by SCALE.
            for (int py = 0;py < CELL;py++) {
                uint8_t *p = screen + (y + py) * DSP_STRIDE + (BOX_X + c * CELL) * DSP_BYTES;
                for (int px = 0;px < CELL;px++) {
                    uint32_t rgb = colour[(glyph[py / SCALE] & (0x80 >> (px / SCALE))) ? 0 : 1];
                    *p++ = rgb & 0xFF;*p++ = (rgb >> 8) & 0xFF;*p++ = rgb >> 16;
                }
            }
        }
        memcpy(shown[row],text[row],COLUMNS);memcpy(shownStyle[row],style[row],COLUMNS);
        // The board's display only sees what is sent to it from the cache.
        DSPFlush(y,CELL);
    }
}

/**
 * @brief      The last part of a path.
 */
static const char *_Leaf(const char *path) {
    const char *slash = strrchr(path,'/');
    return (slash != NULL) ? slash + 1 : path;
}

/**
 * @brief      A line of the menu's value.
 */
static const char *_Value(int n) {
    static char value[COLUMNS + 1];
    const int width = WIDTH - VALUE;
    const char *s = "";
    switch (n) {
        case M_START:       s = "a program, disk, tape..";break;
        case M_UNIT8: case M_UNIT9: case M_UNIT10: case M_UNIT11: {
            const char *disk = DRVDisk(n - M_UNIT8);
            // A unit is at a directory, which ends in /, or has a disk in it.
            bool isDirectory = disk[strlen(disk) - 1] == '/';
            s = _Fit(isDirectory ? disk : _Leaf(disk),width);
            break;
        }
        case M_TAPE:        s = TAPName()[0] != '\0' ? _Fit(_Leaf(TAPName()),width) : "none";break;
        case M_PLAY:
            snprintf(value,sizeof(value),"%s, %d%%",TAPPlayPressed() ? "pressed" : "not pressed",TAPPosition());
            s = TAPName()[0] != '\0' ? value : "";
            break;
        case M_CARTRIDGE:   s = MCHCartridge()[0] != '\0' ? _Fit(_Leaf(MCHCartridge()),width) : "none";break;
        case M_VIDEO:       s = config.pal ? "PAL" : "NTSC";break;
        case M_MEMORY:      s = config.hannes ? "64K and Hannes 256K" : "64K";break;
        case M_SPEED: {
            static const char *speeds[SPEEDS] = { "normal","turbo CPU","unlimited" };
            s = speeds[speed];
            break;
        }
        case M_KEYPAD:
            snprintf(value,sizeof(value),"joystick %d",MCHKeyJoystick());
            s = MCHKeyJoystick() != 0 ? value : "numbers";
            break;
        case M_RESET:       s = "keeps the memory";break;
        case M_POWER:       s = "clears it";break;
    }
    return s;
}

/**
 * @brief      Make the page open now, and draw it.
 */
static void _Draw(void) {
    // Start with nothing on it.
    for (int row = 0;row < ROWS;row++) _Put(row,0,COLUMNS,INK,"");
    if (page == MENU) {
        _Put(1,LEFT,WIDTH,TITLE,"Commodore 264");
        for (int n = 0;n < M_COUNT;n++) {
            _Print(lines[n].row,LEFT,WIDTH,n == line ? CHOSEN : INK,"%-*s%s",VALUE,lines[n].name,_Value(n));
        }
        // A change to the machine waits until the menu closes, so say so.
        const MCHCONFIG *now = MCHConfig();
        if (now->pal != config.pal || now->hannes != config.hannes) _Put(MESSAGE_ROW,LEFT,WIDTH,WARNING,"Closing the menu will power on.");
        _Put(HELP_ROW,LEFT,WIDTH,HELP,"Return choose Left/Right change F12 close");
    } else {
        _Print(1,LEFT,WIDTH,TITLE,"%s%s",lines[choosing].name,choosing == M_START ? " a file" : "");
        _Put(2,LEFT,WIDTH,HELP,_Fit(folder,WIDTH));
        // Scroll the list just enough to show the one chosen.
        if (file < fileTop) fileTop = file;
        if (file >= fileTop + LIST_ROWS) fileTop = file - LIST_ROWS + 1;
        for (int i = 0;i < LIST_ROWS && fileTop + i < fileCount;i++) {
            LISTFILE *f = &files[fileTop + i];
            STYLE s = (fileTop + i == file) ? CHOSEN : INK;
            _Put(LIST_TOP + i,LEFT,WIDTH,s,_Fit(f->name,WIDTH - 6));
            if (f->isDirectory) _Put(LIST_TOP + i,LEFT + WIDTH - 5,5,s,"<dir>");
        }
        if (fileCount == 0) _Put(LIST_TOP,LEFT,WIDTH,INK,STGAvailable() ? "Nothing here" : "No SD card");
        _Put(HELP_ROW,LEFT,WIDTH,HELP,"Return choose  Left up a folder  Esc back");
    }
    // What went wrong, if anything, instead of anything else there.
    if (message[0] != '\0') _Put(MESSAGE_ROW,LEFT,WIDTH,WARNING,message);
    _Show();
}

// *******************************************************************************************
//
//                                          The files
//
// *******************************************************************************************

static void _FreeFiles(void) {
    for (int i = 0;i < fileCount;i++) free(files[i].name);
    free(files);
    files = NULL;fileCount = 0;
}

/**
 * @brief      Is a file one that the line of the menu can use ?
 */
static bool _Wanted(const char *name) {
    static const char disks[] = ".d64.d71.d81.",tapes[] = ".tap.",cartridges[] = ".crt.bin.rom.",programs[] = ".prg.p00.";
    // The extension, small and with dots around it, is looked for in the lists.
    const char *dot = strrchr(name,'.');
    char key[8];
    if (dot == NULL || strlen(dot) != 4) return false;
    for (int i = 0;i < 4;i++) key[i] = tolower((unsigned char)dot[i]);
    key[4] = '.';key[5] = '\0';
    if (choosing == M_TAPE) return strstr(tapes,key) != NULL;
    if (choosing == M_CARTRIDGE) return strstr(cartridges,key) != NULL;
    if (strstr(disks,key) != NULL) return true;
    // "Start" can use any kind.
    return choosing == M_START && (strstr(tapes,key) != NULL || strstr(cartridges,key) != NULL || strstr(programs,key) != NULL);
}

/**
 * @brief      Add one to the list.
 */
static void _AddFile(const char *name,bool isDirectory,bool isNone) {
    LISTFILE *f = &files[fileCount];
    f->name = strdup(name);f->isDirectory = isDirectory;f->isNone = isNone;
    if (f->name != NULL) fileCount++;
}

/**
 * @brief      The list's order : what isn't a file, directories, then files, by name.
 */
static int _Compare(const void *a,const void *b) {
    const LISTFILE *x = a,*y = b;
    if (x->isNone != y->isNone) return x->isNone ? -1 : 1;
    if (x->isDirectory != y->isDirectory) return x->isDirectory ? -1 : 1;
    return strcasecmp(x->name,y->name);
}

/**
 * @brief      Read the directory.
 *
 * @param[in]  at    The name to choose to start with, or NULL
 // The directory, with the name of a file in it to have chosen.
 */
static void _ReadFiles(const char *at) {
    STGENTRY entry;
    _FreeFiles();
    file = fileTop = 0;
    STGDIRECTORY *d = STGOpenDirectory(folder);
    if (d == NULL && strcmp(folder,"/") != 0) {                                     // (It has gone.)
        strcpy(folder,"/");
        d = STGOpenDirectory(folder);
    }
    files = malloc((MAX_FILES + 1) * sizeof(LISTFILE));
    if (files != NULL) {
        // A line at the top to take out what is in.
        if (choosing == M_TAPE) _AddFile("(no tape)",false,true);
        else if (choosing == M_CARTRIDGE) _AddFile("(no cartridge)",false,true);
        else if (choosing != M_START && d != NULL) _AddFile("(this folder)",false,true);
        while (d != NULL && fileCount < MAX_FILES && STGReadDirectory(d,&entry)) {
            // (Hidden, or the PC's . and ..)
            if (entry.name[0] == '.') continue;
            if (entry.isDirectory || _Wanted(entry.name)) _AddFile(entry.name,entry.isDirectory,false);
        }
        qsort(files,fileCount,sizeof(LISTFILE),_Compare);
    }
    STGCloseDirectory(d);
    // Start on the one in use now.
    for (int i = 0;i < fileCount && at != NULL;i++) if (strcmp(files[i].name,at) == 0) file = i;
}

/**
 * @brief      Up a directory, with the one left chosen.
 */
static void _Up(void) {
    char was[STG_MAX_PATH];
    char *slash = strrchr(folder,'/');
    if (slash == NULL || slash[1] == '\0') return;                                  // (The top.)
    strcpy(was,slash + 1);
    // Cut the path at its last /.
    slash[(slash == folder || slash[-1] == '!') ? 1 : 0] = '\0';                    // ("/" or the PC's "!/" stays.)
    _ReadFiles(was);
}

/**
 * @brief      Open the files for a line of the menu.
 */
static void _OpenFiles(int n) {
    const char *now = "";
    choosing = n;
    // Open with what is in now chosen, if it is in this directory.
    if (n >= M_UNIT8 && n <= M_UNIT11) now = DRVDisk(n - M_UNIT8);
    else if (n == M_TAPE) now = TAPName();
    else if (n == M_CARTRIDGE) now = MCHCartridge();
    page = FILES;
    _ReadFiles(_Leaf(now));
}

// *******************************************************************************************
//
//                                          Choosing
//
// *******************************************************************************************

/**
 * @brief      Close the menu : what was changed is done and kept.
 */
static void _Close(void) {
    const MCHCONFIG *now = MCHConfig();
    // A different machine is a power on.
    if (now->pal != config.pal || now->hannes != config.hannes) MCHConfigure(&config);
    if (changed && keep) CFGSave();
    changed = false;
    _FreeFiles();
    // The menu was drawn over the picture, so it is all sent again.
    TEDRedraw();
    // It isn't closed until the key that did it is let go, or the machine would see that.
    page = CLOSING;
}

/**
 * @brief      Use a file, for the line the list was opened from.
 *
 * @param[in]  path    It, or NULL for none (or the directory)
 *
 * @return     false if it can't be used
 */
static bool _Use(const char *path) {
    if (choosing == M_START) {
        // The machine as chosen, before it starts.
        const MCHCONFIG *now = MCHConfig();
        if (now->pal != config.pal || now->hannes != config.hannes) MCHConfigure(&config);
        MCHRemoveCartridge();                                                       // (It would start instead.)
        return MCHStart(path);
    }
    if (choosing == M_TAPE) return TAPInsert(path);
    if (choosing == M_CARTRIDGE) {
        if (path != NULL) return MCHInsertCartridge(path);
        MCHRemoveCartridge();
        return true;
    }
    // A unit : a disk, or the directory being looked at. It is kept in the settings.
    int unit = choosing - M_UNIT8;
    if (!DRVInsert(unit,path != NULL ? path : folder)) return false;
    snprintf(settings.disk[unit],STG_MAX_PATH,"%s",path != NULL ? path : folder);
    return true;
}

/**
 * @brief      Return on a file : into a directory, or use it.
 */
static void _ChooseFile(void) {
    if (file >= fileCount) return;
    LISTFILE *f = &files[file];
    char path[STG_MAX_PATH];
    int n = snprintf(path,sizeof(path),"%s%s%s",folder,folder[strlen(folder) - 1] == '/' ? "" : "/",f->name);
    // (It has been cut short, so isn't a real path.)
    if (!f->isNone && n >= (int)sizeof(path)) { strcpy(message,"That name is too long");return; }
    if (f->isDirectory) {
        strcpy(folder,path);
        _ReadFiles(NULL);
        return;
    }
    if (!_Use(f->isNone ? NULL : path)) { snprintf(message,sizeof(message),"That file can't be used");return; }
    // Start from here the next time.
    strcpy(settings.folder,folder);
    changed = true;
    if (choosing == M_START || (choosing == M_CARTRIDGE && !f->isNone)) _Close();   // (They have started.)
    else { page = MENU;_FreeFiles(); }
}

/**
 * @brief      Change the menu's line, if it is a setting.
 *
 * @param[in]  step  1 or -1
 *
 * @return     true if it is one
 */
static bool _Change(int step) {
    switch (line) {
        case M_VIDEO:   settings.pal = config.pal = !config.pal;break;
        case M_MEMORY:  settings.hannes = config.hannes = !config.hannes;break;
        case M_SPEED:   settings.speed = speed = (speed + step + SPEEDS) % SPEEDS;break;
        case M_KEYPAD:
            MCHSetKeyJoystick((MCHKeyJoystick() + step + 3) % 3);
            settings.keyJoystick = MCHKeyJoystick();
            break;
        // (Not a setting, so there is nothing to keep.)
        case M_PLAY:    TAPPlay(!TAPPlayPressed());return true;
        default:        return false;
    }
    changed = true;
    return true;
}

/**
 * @brief      Return on a line of the menu.
 */
static void _ChooseLine(void) {
    // Return on a setting goes to its next value.
    if (_Change(1)) return;
    switch (line) {
        case M_REWIND:  TAPRewind();break;
        case M_RESET:   MCHResetButton();_Close();break;
        case M_POWER:   MCHReset();_Close();break;
        default:        _OpenFiles(line);break;
    }
}

/**
 * @brief      Choose the first file from a place (and round again) whose name starts with
 *             what has been typed.
 *
 * @return     false if there's none
 */
static bool _FindFrom(int start,const char *what) {
    for (int i = 0;i < fileCount;i++) {
        // From start, and round the end.
        int n = (start + i) % fileCount;
        if (strncasecmp(files[n].name,what,strlen(what)) == 0) { file = n;return true; }
    }
    return false;
}

/**
 * @brief      A character typed at the files : it goes on the end of the ones just before it,
 *             or after a pause (or if nothing starts with them all) begins again.
 */
static void _Find(char c) {
    static char typed[32];
    static uint32_t last = 0;
    int n = strlen(typed);
    // A pause starts another name.
    if (updates - last > TYPING_PAUSE) n = 0;
    last = updates;
    // Try with what was typed before. If it still fits the file chosen, stay there.
    if (n > 0 && n < (int)sizeof(typed) - 1) {
        typed[n] = c;typed[n + 1] = '\0';
        if (_FindFrom(file,typed)) return;
    }
    typed[0] = c;typed[1] = '\0';
    _FindFrom(file + 1,typed);
}

/**
 * @brief      A key, with the menu open.
 */
static void _Key(int key) {
    int code = key & 0xFF;
    // The keys that move work the same in the menu and the files.
    int *at = (page == MENU) ? &line : &file,count = (page == MENU) ? M_COUNT : fileCount;
    int move = 0;
    message[0] = '\0';
    switch (code) {
        case KEY_UP:        move = -1;break;
        case KEY_DOWN:      move = 1;break;
        case KEY_PAGEUP:    move = -LIST_ROWS;break;
        case KEY_PAGEDOWN:  move = LIST_ROWS;break;
        case KEY_HOME:      move = -count;break;
        case KEY_END:       move = count;break;
        case KEY_ENTER: case KEY_KP_ENTER:
            if (page == MENU) _ChooseLine(); else _ChooseFile();
            return;
        case KEY_LEFT: case KEY_RIGHT: case KEY_BACKSPACE:
            // In the menu, left and right change a setting. In the files, left and backspace go up.
            if (page == MENU) { if (code != KEY_BACKSPACE) _Change(code == KEY_LEFT ? -1 : 1); }
            else if (code != KEY_RIGHT) _Up();
            return;
        case KEY_ESCAPE:
            if (page == MENU) _Close(); else { page = MENU;_FreeFiles(); }
            return;
        default: {
            char c = INPKeyCharacter(key);
            if (page == FILES && c >= ' ') _Find(c);
            return;
        }
    }
    // Move, and stop at the ends.
    *at += move;
    if (*at >= count) *at = count - 1;
    if (*at < 0) *at = 0;
}

/**
 * @brief      Open it.
 */
static void _Open(void) {
    page = MENU;
    // A copy to change, and nothing on the display yet.
    config = *MCHConfig();
    message[0] = '\0';
    // (A 0 is no character, so all of it is drawn.)
    memset(shown,0,sizeof(shown));
}

/**
 * @brief      Set it up, closed. settings has been read.
 *
 * @param[in]  characters  The kernal's lower case characters, 8 bytes each
 * @param[in]  first       The speed to start with
 * @param[in]  keepThem    Write the settings to the storage when they change
 */
void MNUInitialise(const uint8_t *characters,SPEED first,bool keepThem) {
    font = characters;speed = first;keep = keepThem;
    if (settings.folder[0] != '\0') strcpy(folder,settings.folder);
}

/**
 * @brief      Once a frame : look for F12 and F11, and do what the menu's keys say.
 *
 * @return     true if it is open, so the machine shouldn't run.
 */
bool MNUUpdate(void) {
    static bool f11 = false,f12 = false;                                            // They were down
    static uint8_t closer = 0;                                                      // The key that closed it
    bool now11 = INPKeyDown(KEY_F1 + 10),now12 = INPKeyDown(KEY_F12);
    bool press11 = now11 && !f11,press12 = now12 && !f12;
    int key;
    // A key is pressed if it's down, and wasn't last frame.
    f11 = now11;f12 = now12;
    updates++;
    if (page == CLOSED) {
        while (INPReadKey() != 0) { }                                               // (The machine reads them itself.)
        // F11 is the next disk of unit 8's list, and with Shift the one before.
        if (press11 && !DRVSwap(0,(INPModifiers() & KEY_MOD_SHIFT) ? -1 : 1)) LOG("Unit 8 has no swap list");
        if (!press12) return false;
        _Open();
    } else if (page != CLOSING) {
        if (press12) { closer = KEY_F12;_Close(); }
        // All the keys since last time. One of them may close it.
        while (page != CLOSING && (key = INPReadKey()) != 0) {
            closer = key & 0xFF;
            if (closer != KEY_F12) _Key(key);
        }
    }
    if (page == CLOSING) {
        // Still held : wait.
        if (INPKeyDown(closer)) return true;
        page = CLOSED;
        return false;
    }
    _Draw();
    return true;
}

/**
 * @brief      The speed chosen.
 *
 * @return     It
 */
SPEED MNUSpeed(void) {
    return speed;
}

/**
 * @brief      A row of the page as text, for the tests.
 *
 * @param[in]  row  0 to 24
 *
 * @return     It, or NULL if the menu isn't open
 */
const char *MNULine(int row) {
    static char buffer[COLUMNS + 1];
    if (page == CLOSED || page == CLOSING || row < 0 || row >= ROWS) return NULL;
    snprintf(buffer,sizeof(buffer),"%.*s",COLUMNS,text[row]);
    return buffer;
}
