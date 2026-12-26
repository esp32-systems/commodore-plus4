// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      relative.c
//      Purpose :   Relative files : records of one length, read and written in any order
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      In a disk image it is as the drives have it. The records follow one another in an ordinary
//      chain of sectors, 254 bytes in each. Side sectors say where each of those is :
//
//          0-1     The next side sector, or 0 and the place of the last byte used
//          2       Its number, 0-5
//          3       The record length
//          4-15    Where all six of the group are
//          16-255  Where 120 of the file's sectors are
//
//      A 1541 or 1571 has one group, so 720 sectors. A 1581 can have 126, and a "super side sector"
//      before them : 0-1 the first side sector, 2 $FE, then where each group starts. The directory
//      entry has the (super) side sector at $15, and the record length at $17.
//
//      On the storage it is a .rel file : a byte with the record length, then the records.
//
//      A record that has never been written is $FF then 0s. Writing one that isn't there makes all
//      those up to it, and as many more as fit in the last sector. Reading one stops at its last byte
//      that isn't 0, and the next read is of the next record.
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdlib.h>
#include <string.h>
#include "files_module.h"
#include "relative.h"

#define DATA_SIZE       (254)                                                       // Of the file, in a sector
#define POINTERS        (120)                                                       // In a side sector
#define GROUP           (6)                                                         // Side sectors
#define FIRST_POINTER   (16)
#define SUPER_MARK      (0xFE)
#define SUPER_GROUPS    (126)
#define TYPE_RELATIVE   (4)

typedef struct { uint8_t track,sector; } PLACE;

typedef struct {                                                                    // Sectors, in order
    PLACE *at;
    int count,room;
} PLACES;

struct _RelativeFile {
    IMAGE *img;                                                                     // NULL on the storage
    IMGDIRPOS pos;uint8_t entry[32];
    PLACES data,side;PLACE super;                                                   // Where it all is
    STGFILE *handle;
    int length,records;                                                             // Of a record, and how many
    int record,at;                                                                  // The next byte's, from 0
    bool isLoaded,isChanged,isOver;
    uint8_t buffer[REL_LONGEST];                                                    // That record
};

// *******************************************************************************************
//
//                                      In an image
//
// *******************************************************************************************

static bool _Add(PLACES *p,int track,int sector) {
    if (p->count == p->room) {
        const int room = p->room ? p->room * 2 : 32;
        PLACE *bigger = realloc(p->at,room * sizeof(PLACE));
        if (bigger == NULL) return false;
        p->at = bigger;p->room = room;
    }
    p->at[p->count].track = track;p->at[p->count++].sector = sector;
    return true;
}

/**
 * @brief      Find all of a file's sectors, from its side sectors.
 */
static int _ReadPlaces(RELFILE *r) {
    uint8_t s[256];
    int track = r->entry[0x15],sector = r->entry[0x16];
    if (track == 0 || !IMGRead(r->img,track,sector,s)) return REL_CANTREAD;
    if (r->img->type == IMG_D81 && s[2] == SUPER_MARK) {
        r->super.track = track;r->super.sector = sector;
        track = s[0];sector = s[1];
    }
    while (track != 0) {
        if (r->side.count > GROUP * SUPER_GROUPS || !IMGRead(r->img,track,sector,s) || !_Add(&r->side,track,sector)) return REL_CANTREAD;
        const int end = (s[0] == 0) ? s[1] : 255;
        for (int i = FIRST_POINTER;i < end;i += 2) if (s[i] != 0 && !_Add(&r->data,s[i],s[i + 1])) return REL_CANTREAD;
        track = s[0];sector = s[1];
    }
    if (r->data.count == 0) return REL_CANTREAD;
    const PLACE *last = &r->data.at[r->data.count - 1];
    if (!IMGRead(r->img,last->track,last->sector,s)) return REL_CANTREAD;
    const int used = (s[0] == 0 && s[1] > 0) ? s[1] - 1 : DATA_SIZE;
    r->records = ((r->data.count - 1) * DATA_SIZE + used) / r->length;
    return 0;
}

/**
 * @brief      Write the side sectors, from one on.
 */
static bool _WriteSides(RELFILE *r,int from) {
    uint8_t s[256];
    for (int n = from;n < r->side.count;n++) {
        const bool isLast = n == r->side.count - 1;
        const int group = n - n % GROUP;
        memset(s,0,256);
        s[2] = n % GROUP;s[3] = r->length;
        for (int i = 0;i < GROUP && group + i < r->side.count;i++) memcpy(s + 4 + i * 2,&r->side.at[group + i],2);
        int count = r->data.count - n * POINTERS;
        if (count > POINTERS) count = POINTERS;
        memcpy(s + FIRST_POINTER,&r->data.at[n * POINTERS],count * 2);
        if (isLast) s[1] = FIRST_POINTER + count * 2 - 1; else memcpy(s,&r->side.at[n + 1],2);
        if (!IMGWrite(r->img,r->side.at[n].track,r->side.at[n].sector,s)) return false;
    }
    if (r->super.track != 0) {
        memset(s,0,256);
        memcpy(s,&r->side.at[0],2);s[2] = SUPER_MARK;
        for (int n = 0;n < r->side.count;n += GROUP) memcpy(s + 3 + n / GROUP * 2,&r->side.at[n],2);
        if (!IMGWrite(r->img,r->super.track,r->super.sector,s)) return false;
    }
    return true;
}

/**
 * @brief      Make a file in an image long enough for a record.
 */
static int _GrowImage(RELFILE *r,int record) {
    const int was = r->data.count,wasSides = r->side.count;
    const int blocks = ((record + 1) * r->length + DATA_SIZE - 1) / DATA_SIZE,sides = (blocks + POINTERS - 1) / POINTERS;
    const int records = blocks * DATA_SIZE / r->length;
    if (sides > ((r->img->type == IMG_D81) ? GROUP * SUPER_GROUPS : GROUP)) return REL_TOOLARGE;
    int t,s;
    const bool needsSuper = r->img->type == IMG_D81 && r->super.track == 0 && (was == 0 || sides > GROUP);
    if (blocks - was + sides - wasSides + needsSuper > IMGBlocksFree(r->img)) return REL_FULL; // (So nothing is changed.)
    if (needsSuper) {
        if (!IMGAllocate(r->img,false,&t,&s)) return REL_FULL;
        r->super.track = t;r->super.sector = s;
    }
    while (r->data.count < blocks) if (!IMGAllocate(r->img,false,&t,&s) || !_Add(&r->data,t,s)) return REL_FULL;
    while (r->side.count < sides) if (!IMGAllocate(r->img,false,&t,&s) || !_Add(&r->side,t,s)) return REL_FULL;

    // The sectors, from the one that was the last. Its records stay.
    uint8_t b[256];
    for (int n = was ? was - 1 : 0;n < blocks;n++) {
        if (n >= was) memset(b,0,256);
        else if (!IMGRead(r->img,r->data.at[n].track,r->data.at[n].sector,b)) return REL_CANTREAD;
        const int start = n * DATA_SIZE;                                            // Each new record that starts in it
        int first = (start + r->length - 1) / r->length;
        if (first < r->records) first = r->records;
        if (n < was) { const int used = r->records * r->length - start;memset(b + 2 + (used > 0 ? used : 0),0,DATA_SIZE - (used > 0 ? used : 0)); }
        for (int i = first;i < records && i * r->length < start + DATA_SIZE;i++) b[2 + i * r->length - start] = 0xFF;
        if (n == blocks - 1) { b[0] = 0;b[1] = records * r->length - start + 1; }
        else memcpy(b,&r->data.at[n + 1],2);
        if (!IMGWrite(r->img,r->data.at[n].track,r->data.at[n].sector,b)) return REL_CANTWRITE;
    }
    if (!_WriteSides(r,(wasSides == 0 || sides != wasSides) ? 0 : wasSides - 1)) return REL_CANTWRITE;
    const int all = blocks + sides + (r->super.track != 0);
    const PLACE first = r->super.track ? r->super : r->side.at[0];
    r->entry[2] = 0x80 | (r->entry[2] & 0x40) | TYPE_RELATIVE;
    r->entry[3] = r->data.at[0].track;r->entry[4] = r->data.at[0].sector;
    r->entry[0x15] = first.track;r->entry[0x16] = first.sector;r->entry[0x17] = r->length;
    r->entry[30] = all & 0xFF;r->entry[31] = all >> 8;
    if (!IMGDirectoryUpdate(r->img,&r->pos,r->entry)) return REL_CANTWRITE;
    r->records = records;
    return 0;
}

// *******************************************************************************************
//
//                                  Records, wherever they are
//
// *******************************************************************************************

/**
 * @brief      Read or write the record it is at.
 */
static bool _Transfer(RELFILE *r,bool isWrite) {
    int from = r->record * r->length;
    if (r->img == NULL) {
        if (!STGSeek(r->handle,from + 1)) return false;
        return isWrite ? STGWrite(r->handle,r->buffer,r->length) : STGRead(r->handle,r->buffer,r->length) == (size_t)r->length;
    }
    uint8_t s[256];
    for (int done = 0;done < r->length;) {
        const PLACE *p = &r->data.at[from / DATA_SIZE];
        const int at = from % DATA_SIZE;
        int n = DATA_SIZE - at;
        if (n > r->length - done) n = r->length - done;
        if (!IMGRead(r->img,p->track,p->sector,s)) return false;
        if (isWrite) {
            memcpy(s + 2 + at,r->buffer + done,n);
            if (!IMGWrite(r->img,p->track,p->sector,s)) return false;
        } else memcpy(r->buffer + done,s + 2 + at,n);
        done += n;from += n;
    }
    return true;
}

static int _Grow(RELFILE *r,int record) {
    if (r->img != NULL) return _GrowImage(r,record);
    uint8_t empty[REL_LONGEST] = { 0xFF };
    if (!STGSeek(r->handle,1 + r->records * r->length)) return REL_CANTWRITE;
    for (;r->records <= record;r->records++) if (!STGWrite(r->handle,empty,r->length)) return REL_FULL;
    return 0;
}

static void _Next(RELFILE *r) { r->record++;r->at = 0;r->isLoaded = false; }

int RELLength(const RELFILE *r) { return r->length; }

int RELPosition(RELFILE *r,int record,int place) {
    const int error = RELEndWrite(r);
    if (error != 0) return error;
    r->record = (record > 0) ? record - 1 : 0;r->at = (place > 0) ? place - 1 : 0;r->isLoaded = false;
    if (r->at >= r->length) { r->at = 0;return REL_OVERFLOW; }
    return (r->record < r->records) ? 0 : REL_NOTPRESENT;
}

int RELRead(RELFILE *r,bool *eoi) {
    *eoi = true;
    if (r->record >= r->records) return -1;
    if (!r->isLoaded && !_Transfer(r,false)) return -1;
    r->isLoaded = true;
    int last = r->length - 1;
    while (last > r->at && r->buffer[last] == 0) last--;
    const int byte = r->buffer[r->at];
    *eoi = r->at >= last;
    if (*eoi) _Next(r); else r->at++;
    return byte;
}

int RELWrite(RELFILE *r,uint8_t byte) {
    if (r->isOver || r->at >= r->length) { r->isOver = true;return REL_OVERFLOW; }  // (The rest is lost.)
    if (!r->isChanged) {
        if (r->record >= r->records) {
            const int error = _Grow(r,r->record);
            if (error != 0) { r->isOver = true;return error; }
        }
        if (!r->isLoaded && !_Transfer(r,false)) return REL_CANTREAD;
        r->isLoaded = r->isChanged = true;
        memset(r->buffer + r->at,0,r->length - r->at);
    }
    r->buffer[r->at++] = byte;
    return 0;
}

int RELEndWrite(RELFILE *r) {
    r->isOver = false;
    if (!r->isChanged) return 0;
    const bool ok = _Transfer(r,true);
    r->isChanged = false;
    _Next(r);
    return ok ? 0 : REL_CANTWRITE;
}

int RELCopy(RELFILE *from,RELFILE *to) {
    int error = (from->records > to->records) ? _Grow(to,from->records - 1) : 0;
    for (int n = 0;n < from->records && error == 0;n++) {
        from->record = to->record = n;
        if (!_Transfer(from,false)) error = REL_CANTREAD;
        memcpy(to->buffer,from->buffer,from->length);
        if (error == 0 && !_Transfer(to,true)) error = REL_CANTWRITE;
    }
    return error;
}

// *******************************************************************************************
//
//                                  Opening and closing
//
// *******************************************************************************************

int RELClose(RELFILE *r) {
    if (r == NULL) return 0;
    const int error = (r->records > 0) ? RELEndWrite(r) : 0;
    if (r->handle != NULL) STGClose(r->handle);
    free(r->data.at);free(r->side.at);free(r);
    return error;
}

static RELFILE *_Finish(RELFILE *r,int *error) {
    if (*error == 0) return r;
    if (r != NULL) { r->isChanged = false;RELClose(r); }
    return NULL;
}

RELFILE *RELOpenImage(IMAGE *img,const IMGDIRPOS *pos,const uint8_t *entry,int length,int *error) {
    RELFILE *r = calloc(1,sizeof(RELFILE));
    *error = REL_NOTPRESENT;
    if (r == NULL || entry[0x17] == 0 || entry[0x17] > REL_LONGEST || (length != 0 && length != entry[0x17])) return _Finish(r,error);
    r->img = img;r->pos = *pos;memcpy(r->entry,entry,32);r->length = entry[0x17];
    *error = _ReadPlaces(r);
    return _Finish(r,error);
}

RELFILE *RELCreateImage(IMAGE *img,const uint8_t *name,int nameLength,int length,int *error) {
    RELFILE *r = calloc(1,sizeof(RELFILE));
    *error = REL_FULL;
    if (r == NULL) return NULL;
    r->img = img;r->length = length;
    if (IMGBlocksFree(img) < 3 || !IMGDirectoryFree(img,&r->pos)) return _Finish(r,error);
    memset(r->entry + 5,0xA0,16);
    memcpy(r->entry + 5,name,nameLength > 16 ? 16 : nameLength);
    *error = _GrowImage(r,0);
    return _Finish(r,error);
}

RELFILE *RELOpenFile(const char *path,int length,int *error) {
    RELFILE *r = calloc(1,sizeof(RELFILE));
    uint8_t first = 0;
    *error = REL_CANTREAD;
    if (r == NULL) return NULL;
    r->handle = STGOpen(path,"r+");
    if (r->handle == NULL) r->handle = STGOpen(path,"r");
    if (r->handle == NULL || STGRead(r->handle,&first,1) != 1) return _Finish(r,error);
    r->length = first;
    *error = (first == 0 || first > REL_LONGEST || (length != 0 && length != first)) ? REL_NOTPRESENT : 0;
    if (*error == 0) r->records = (STGSize(r->handle) - 1) / r->length;
    return _Finish(r,error);
}

RELFILE *RELCreateFile(const char *path,int length,int *error) {
    const uint8_t first = length;
    STGFILE *f = STGOpen(path,"w");
    *error = REL_CANTWRITE;
    if (f == NULL) return NULL;
    const bool ok = STGWrite(f,&first,1);
    STGClose(f);
    RELFILE *r = ok ? RELOpenFile(path,length,error) : NULL;
    if (r != NULL) *error = _Grow(r,0);
    return _Finish(r,error);
}
