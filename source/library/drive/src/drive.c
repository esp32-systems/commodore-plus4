// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      drive.c
//      Purpose :   The drives : units 8-11, each in a directory on the storage or in a disk
//                  image (D64, D71, D81), as an SD2IEC does
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The kernal's serial routines are trapped (c264_memory.c) and come here, so everything
//      that uses the kernal (LOAD, SAVE, OPEN, BASIC's disk commands) reaches these drives.
//      They are SD2IECs : there is no 6502 in them, so a program that puts its own code in a
//      1541 won't work, as it won't with a real one. It is the c65-emulator's c65_drive.c,
//      with the block commands, HEADER, COLLECT and COPY added.
//
//      A unit is in a directory : its files are PRG, unless named .seq or .usr (shown
//      without the extension, as .prg is), its directories and disk images are shown as
//      DIR, and CD goes into either. In an image, it is a CBM DOS disk (image.c).
//
//      Channels 0 (LOAD) and 1 (SAVE) and 2-14 are files ; 15 is the command channel :
//      written, a command (CD MD RD S R C N I V UI U1 U2 B-x) ; read, the status ("00, OK,00,00").
//
//      Names are PETSCII. On the storage, unshifted letters are lower case and shifted
//      ones upper case (as SD2IEC), and matching ignores case.
//
// *******************************************************************************************
// *******************************************************************************************

#include <strings.h>
#include "platform.h"
#include "drive.h"
#include "drive_private.h"
#include "image.h"

#define FIRST_UNIT      (8)
#define CHANNELS        (16)
#define NAME_SIZE       (64)                                                        // A file name or command, as sent
#define PATH_SIZE       (IMG_PATH_SIZE)
#define MAX_LISTED      (512)                                                       // Entries in a directory listing

#define ST_TIMEOUT      (0x02)                                                      // Status bits ($90)
#define ST_EOI          (0x40)

#define TYPE_DEL        (0)                                                         // File types, as in a directory
#define TYPE_SEQ        (1)
#define TYPE_PRG        (2)
#define TYPE_USR        (3)
#define TYPE_REL        (4)
#define TYPE_DIR        (6)

enum { CH_CLOSED,CH_BUFFER,CH_HOSTREAD,CH_HOSTWRITE,CH_IMGREAD,CH_IMGWRITE,CH_BLOCK };

typedef struct {
    int mode;                                                                       // CH_xxx
    uint8_t *data;int len,pos;                                                      // What is being read : all of it (a
    bool last;                                                                      // listing), or a block (and if it is
    bool ended;                                                                     // the file's last) ; all read.
    FILE *handle;uint32_t remaining;                                                // A file on the storage
    int track,sector;                                                               // Image : the next sector to read, or
    int firstTrack,firstSector,blocks;                                              // the one being written ; and its
    IMGDIRPOS entryPos;uint8_t entry[32];                                           // directory entry, when writing.
    uint8_t block[256];
} CHANNEL;

typedef struct {
    char dir[PATH_SIZE];                                                            // The directory, "/" or "/a/b"
    bool inImage;IMAGE image;                                                       // In a disk image, in that directory
    CHANNEL channels[CHANNELS];
    uint8_t name[NAME_SIZE];int nameLength;int naming;                              // OPEN's name, for channel (or -1)
    uint8_t command[NAME_SIZE];int commandLength;                                   // Written to channel 15
    char status[80];int statusPos,statusLength;
    char list[PATH_SIZE];                                                           // Its swap list, or ""
} UNIT;

typedef struct {                                                                    // A directory entry, either kind
    uint8_t name[NAME_SIZE];int nameLength;                                         // PETSCII
    int type;bool closed,locked;
    int blocks;
    char host[STG_MAX_NAME];                                                        // On the storage : its name there,
    bool isImage;                                                                   // and if it is a disk image.
    uint32_t size;
    IMGDIRPOS pos;uint8_t entry[32];                                                // In an image : where, and the entry
} FILEINFO;

static UNIT units[DRV_UNITS];
static int listener = -1,talker = -1;                                               // Units on the bus, or -1
static int listenChannel,listenCode,talkChannel;

// *******************************************************************************************
//
//                                      Names and status
//
// *******************************************************************************************

static uint8_t _Fold(uint8_t c) {                                                   // PETSCII, letters one case
    if (c >= 0xC1 && c <= 0xDA) return c - 0x80;
    if (c >= 0x61 && c <= 0x7A) return c - 0x20;
    return c;
}

//
//      PETSCII to a name on the storage, and back.
//
static void _ToHost(const uint8_t *name,int length,char *out,int size) {
    int n = 0;
    for (int i = 0;i < length && n < size - 1;i++) {
        uint8_t c = name[i];
        if (c >= 0x41 && c <= 0x5A) c += 0x20;                                      // Unshifted : lower case
        else if (c >= 0xC1 && c <= 0xDA) c -= 0x80;                                 // Shifted : upper case
        else if (c >= 0x61 && c <= 0x7A) c -= 0x20;
        if (c < 0x20 || c > 0x7E || strchr("\\/:*?\"<>|",c) != NULL) c = '_';
        out[n++] = c;
    }
    out[n] = '\0';
}

static int _ToPetscii(const char *name,uint8_t *out,int size) {
    int n = 0;
    for (;*name != '\0' && n < size;name++) {
        uint8_t c = *name;
        if (c >= 'a' && c <= 'z') c -= 0x20;
        else if (c >= 'A' && c <= 'Z') c += 0x80;
        else if (c < 0x20 || c > 0x7E) c = '?';
        out[n++] = c;
    }
    return n;
}

//
//      Does a name match a pattern (* the rest, ? any one) ? A name longer than 16 is
//      matched by its first 16, as that is all a listing shows.
//
static bool _Match(const uint8_t *pattern,int pLength,const uint8_t *name,int nLength) {
    if (nLength > 16 && pLength == 16) nLength = 16;
    int i;
    for (i = 0;i < pLength;i++) {
        if (pattern[i] == '*') return true;
        if (i >= nLength) return false;
        if (pattern[i] != '?' && _Fold(pattern[i]) != _Fold(name[i])) return false;
    }
    return i == nLength;
}

static bool _HasWildcard(const uint8_t *name,int length) {
    for (int i = 0;i < length;i++) if (name[i] == '*' || name[i] == '?') return true;
    return false;
}

static void _Status(UNIT *u,int code,const char *text,int track,int sector) {
    snprintf(u->status,sizeof(u->status),"%02d,%s,%02d,%02d\r",code,text,track,sector);
    u->statusPos = 0;u->statusLength = strlen(u->status);
}

static void _OK(UNIT *u) {
    _Status(u,0," OK",0,0);
}

//
//      A directory and a name, as a path (cut short, so not found, if too long).
//
static void _Join(char *out,const char *dir,const char *name) {
    size_t d = strlen(dir),n = strlen(name);
    bool root = strcmp(dir,"/") == 0;
    if (d + n + 2 > PATH_SIZE) { strcpy(out,"/?");return; }
    memcpy(out,dir,d);
    if (!root) out[d++] = '/';
    memcpy(out + d,name,n + 1);
}

static bool _IsImageName(const char *name) {
    int n = strlen(name);
    if (n < 4) return false;
    return strcasecmp(name + n - 4,".d64") == 0 || strcasecmp(name + n - 4,".d71") == 0 ||
           strcasecmp(name + n - 4,".d81") == 0;
}

// *******************************************************************************************
//
//                                  Finding files
//
// *******************************************************************************************

//
//      A file on the storage, as a directory entry : .prg .seq .usr shown without it.
//
static void _HostInfo(const STGENTRY *info,FILEINFO *f) {
    char name[STG_MAX_NAME];
    strcpy(name,info->name);
    f->type = TYPE_PRG;f->closed = true;f->locked = false;
    f->isImage = !info->isDirectory && _IsImageName(info->name);
    int n = strlen(name);
    if (info->isDirectory || f->isImage) {
        f->type = TYPE_DIR;
    } else if (n > 4 && name[n-4] == '.') {
        const char *ext = name + n - 3;
        if (strcasecmp(ext,"prg") == 0) name[n-4] = '\0';
        else if (strcasecmp(ext,"seq") == 0) { name[n-4] = '\0';f->type = TYPE_SEQ; }
        else if (strcasecmp(ext,"usr") == 0) { name[n-4] = '\0';f->type = TYPE_USR; }
    }
    f->nameLength = _ToPetscii(name,f->name,NAME_SIZE);
    strcpy(f->host,info->name);
    f->size = info->size;
    uint32_t blocks = info->isDirectory ? 0 : (info->size + 253) / 254;
    f->blocks = blocks > 65535 ? 65535 : blocks;
}

static void _ImageInfo(const uint8_t *entry,FILEINFO *f) {
    int n = 0;
    while (n < 16 && entry[5+n] != 0xA0) n++;
    memcpy(f->name,entry + 5,n);f->nameLength = n;
    f->type = entry[2] & 7;f->closed = (entry[2] & 0x80) != 0;f->locked = (entry[2] & 0x40) != 0;
    f->blocks = entry[30] | (entry[31] << 8);
    f->isImage = false;f->host[0] = '\0';
    memcpy(f->entry,entry,32);
}

/**
 * @brief      Find the first entry matching a pattern.
 *
 * @param      u         The unit
 * @param      pattern   The name (PETSCII, wildcards)
 * @param[in]  pLength   Its length
 * @param[in]  files     Only files (not directories or disk images)
 * @param      f         The entry found
 *
 * @return     true if found.
 */
static bool _Find(UNIT *u,const uint8_t *pattern,int pLength,bool files,FILEINFO *f) {
    if (u->inImage) {
        uint8_t entry[32];
        if (!IMGDirectoryStart(&u->image,&f->pos)) return false;
        while (IMGDirectoryNext(&u->image,&f->pos,entry)) {
            if ((entry[2] & 7) == TYPE_DEL && !(entry[2] & 0x80)) continue;         // (Scratched, or never used.)
            _ImageInfo(entry,f);
            if (files && f->type == TYPE_DIR) continue;
            if (_Match(pattern,pLength,f->name,f->nameLength)) return true;
        }
        return false;
    }
    STGDIRECTORY *h = STGOpenDirectory(u->dir);
    if (h == NULL) return false;
    STGENTRY info;
    bool found = false;
    while (!found && STGReadDirectory(h,&info)) {
        if (info.name[0] == '.') continue;
        _HostInfo(&info,f);
        if (files && f->type == TYPE_DIR) continue;
        found = _Match(pattern,pLength,f->name,f->nameLength);
    }
    STGCloseDirectory(h);
    return found;
}

// *******************************************************************************************
//
//                                  The directory listing
//
// *******************************************************************************************

typedef struct {
    uint8_t *data;int length,size;
} OUTPUT;

static void _Put(OUTPUT *o,uint8_t b) {
    if (o->data == NULL) return;
    if (o->length == o->size) {
        uint8_t *bigger = realloc(o->data,o->size * 2);
        if (bigger == NULL) { free(o->data);o->data = NULL;return; }
        o->data = bigger;o->size *= 2;
    }
    o->data[o->length++] = b;
}

static void _PutText(OUTPUT *o,const char *s) {
    while (*s != '\0') _Put(o,*s++);
}

static void _LineStart(OUTPUT *o,int number) {
    _Put(o,1);_Put(o,1);                                                            // (Any link : LOAD relinks it.)
    _Put(o,number & 0xFF);_Put(o,number >> 8);
}

static void _ListEntry(OUTPUT *o,FILEINFO *f) {
    static const char *types[8] = { "DEL","SEQ","PRG","USR","REL","CBM","DIR","???" };
    int start = o->length;
    _LineStart(o,f->blocks);
    for (int b = f->blocks;b < 1000;b *= 10) { _Put(o,' ');if (b == 0) b = 1; }      // Line the names up.
    int n = f->nameLength > 16 ? 16 : f->nameLength;
    _Put(o,'"');
    for (int i = 0;i < n;i++) _Put(o,f->name[i]);
    _Put(o,'"');
    for (int i = n;i < 16;i++) _Put(o,' ');
    _Put(o,f->closed ? ' ' : '*');
    _PutText(o,types[f->type & 7]);
    _Put(o,f->locked ? '<' : ' ');
    while (o->data != NULL && o->length - start < 31) _Put(o,' ');                 // A line is 32 bytes, as the DOS
    _Put(o,0);                                                                      // sends them : BASIC 10's DIR
}                                                                                   // relies on it.

typedef struct {                                                                    // A listing line, to be sorted
    uint8_t name[16],nameLength,type;
    uint16_t blocks;
} LISTED;

static int _CompareListed(const void *a,const void *b) {
    const LISTED *la = a,*lb = b;
    if ((la->type == TYPE_DIR) != (lb->type == TYPE_DIR)) return la->type == TYPE_DIR ? -1 : 1;
    for (int i = 0;i < 16;i++) {
        int ca = i < la->nameLength ? _Fold(la->name[i]) : 0,cb = i < lb->nameLength ? _Fold(lb->name[i]) : 0;
        if (ca != cb) return ca - cb;
    }
    return 0;
}

/**
 * @brief      Make the directory listing, as a BASIC program loaded at $0401.
 *
 * @param      u         The unit
 * @param      pattern   Only names matching it (NULL : all)
 * @param[in]  pLength   Its length
 * @param      o         Filled in
 */
static void _Listing(UNIT *u,const uint8_t *pattern,int pLength,OUTPUT *o) {
    o->size = 1024;o->length = 0;o->data = malloc(o->size);
    _Put(o,0x01);_Put(o,0x04);
    uint8_t name[16],id[5];
    int free_;
    if (u->inImage) {
        if (!IMGHeader(&u->image,name,id)) { memset(name,0xA0,16);memcpy(id,"?? ??",5); }
        free_ = IMGBlocksFree(&u->image);
    } else {
        const char *leaf = strrchr(u->dir,'/');
        leaf = (leaf == NULL || leaf[1] == '\0') ? "sd card" : leaf + 1;               // (Lower case : unshifted.)
        memset(name,0xA0,16);_ToPetscii(leaf,name,16);
        memcpy(id,"SD 2A",5);
        free_ = 65535;
    }
    _LineStart(o,0);
    _Put(o,0x12);_Put(o,'"');                                                       // Reversed, the name and id.
    for (int i = 0;i < 16;i++) _Put(o,name[i] == 0xA0 ? ' ' : name[i]);
    _Put(o,'"');_Put(o,' ');
    for (int i = 0;i < 5;i++) _Put(o,id[i] == 0xA0 ? ' ' : id[i]);
    _Put(o,0);

    FILEINFO f;
    if (u->inImage) {
        uint8_t entry[32];
        if (IMGDirectoryStart(&u->image,&f.pos)) {
            while (IMGDirectoryNext(&u->image,&f.pos,entry)) {
                if (entry[2] == 0) continue;
                _ImageInfo(entry,&f);
                if (pattern == NULL || _Match(pattern,pLength,f.name,f.nameLength)) _ListEntry(o,&f);
            }
        }
    } else {
        LISTED *all = malloc(sizeof(LISTED) * MAX_LISTED);
        int count = 0;
        STGDIRECTORY *h = STGOpenDirectory(u->dir);
        if (h != NULL && all != NULL) {
            STGENTRY info;
            while (count < MAX_LISTED && STGReadDirectory(h,&info)) {
                if (info.name[0] == '.') continue;
                _HostInfo(&info,&f);
                if (pattern != NULL && !_Match(pattern,pLength,f.name,f.nameLength)) continue;
                LISTED *l = &all[count++];
                l->nameLength = f.nameLength > 16 ? 16 : f.nameLength;
                memcpy(l->name,f.name,l->nameLength);
                l->type = f.type;l->blocks = f.blocks;
            }
        }
        if (h != NULL) STGCloseDirectory(h);
        if (all != NULL) {
            qsort(all,count,sizeof(LISTED),_CompareListed);
            for (int i = 0;i < count;i++) {
                memcpy(f.name,all[i].name,all[i].nameLength);f.nameLength = all[i].nameLength;
                f.type = all[i].type;f.blocks = all[i].blocks;f.closed = true;f.locked = false;
                _ListEntry(o,&f);
            }
            free(all);
        }
    }
    _LineStart(o,free_);
    _PutText(o,"BLOCKS FREE");
    for (int i = 0;i < 14;i++) _Put(o,' ');
    _Put(o,0);
    _Put(o,0);_Put(o,0);
}

// *******************************************************************************************
//
//                                          Channels
//
// *******************************************************************************************

//
//      The next block of a file being read.
//
static void _NextBlock(UNIT *u,CHANNEL *c) {
    c->pos = 0;c->len = 0;c->last = true;
    if (c->mode == CH_HOSTREAD) {
        uint32_t want = c->remaining > 256 ? 256 : c->remaining;
        size_t got = (want > 0) ? fread(c->block,1,want,c->handle) : 0;
        c->len = got;c->remaining -= got;
        c->last = (c->remaining == 0 || got == 0);
        c->data = c->block;
    } else if (c->mode == CH_IMGREAD) {
        uint8_t sector[256];
        if (c->track == 0 || !IMGRead(&u->image,c->track,c->sector,sector)) return;
        memcpy(c->block,sector + 2,254);
        c->data = c->block;
        if (sector[0] == 0) {
            c->len = sector[1] >= 2 ? sector[1] - 1 : 0;
            c->track = 0;
        } else {
            c->len = 254;c->last = false;
            c->track = sector[0];c->sector = sector[1];
        }
    }
}

/**
 * @brief      Read a byte from a channel.
 *
 * @param      eoi   Set if it is the last
 *
 * @return     The byte, or -1 if there is none (not open, or all read).
 */
static int _ReadChannel(UNIT *u,CHANNEL *c,bool *eoi) {
    *eoi = false;
    if (c->mode == CH_BLOCK) {                                                      // A buffer : round and round
        int b = c->block[c->pos];
        *eoi = (c->pos == c->len);                                                  // (len : the last byte's place)
        c->pos = *eoi ? 0 : (c->pos + 1) & 0xFF;
        return b;
    }
    if (c->mode != CH_BUFFER && c->mode != CH_HOSTREAD && c->mode != CH_IMGREAD) return -1;
    if (c->ended) return -1;
    while (c->pos >= c->len) {                                                      // (An empty block : the next.)
        if (c->last || c->mode == CH_BUFFER) { c->ended = true;return -1; }
        _NextBlock(u,c);
    }
    int b = c->data[c->pos++];
    if (c->pos >= c->len && (c->last || c->mode == CH_BUFFER)) { *eoi = true;c->ended = true; }
    return b;
}

static bool _FlushImageBlock(UNIT *u,CHANNEL *c,bool final) {
    uint8_t sector[256];
    int t = 0,s = 0;
    if (!final && !IMGAllocate(&u->image,false,&t,&s)) return false;
    sector[0] = t;sector[1] = final ? c->len + 1 : s;
    memcpy(sector + 2,c->block,254);
    if (!IMGWrite(&u->image,c->track,c->sector,sector)) return false;
    c->blocks++;
    c->track = t;c->sector = s;c->len = 0;
    return true;
}

static void _WriteChannel(UNIT *u,CHANNEL *c,uint8_t b) {
    if (c->mode == CH_BLOCK) {
        c->block[c->pos] = b;
        c->pos = (c->pos + 1) & 0xFF;
    } else if (c->mode == CH_HOSTWRITE) {
        c->block[c->len++] = b;
        if (c->len == 256) { fwrite(c->block,1,256,c->handle);c->len = 0; }
    } else if (c->mode == CH_IMGWRITE) {
        if (c->len == 254 && !_FlushImageBlock(u,c,false)) {
            _Status(u,72,"DISK FULL",0,0);
            c->mode = CH_CLOSED;
            return;
        }
        c->block[c->len++] = b;
    }
}

static void _CloseChannel(UNIT *u,CHANNEL *c) {
    switch (c->mode) {
        case CH_BUFFER:
            if (c->data != c->block) free(c->data);
            break;
        case CH_HOSTREAD:
            fclose(c->handle);
            break;
        case CH_HOSTWRITE:
            if (c->len > 0) fwrite(c->block,1,c->len,c->handle);
            fclose(c->handle);
            break;
        case CH_IMGWRITE:
            if (_FlushImageBlock(u,c,true)) {
                c->entry[2] |= 0x80;                                                // Closed,
                c->entry[30] = c->blocks & 0xFF;c->entry[31] = c->blocks >> 8;      // and its size.
                IMGDirectoryUpdate(&u->image,&c->entryPos,c->entry);
            }
            break;
    }
    c->mode = CH_CLOSED;c->data = NULL;
}

static void _CloseAll(UNIT *u) {
    for (int i = 0;i < CHANNELS;i++) _CloseChannel(u,&u->channels[i]);
    IMGRelease();
}

// *******************************************************************************************
//
//                                          OPEN
//
// *******************************************************************************************

//
//      Open a file to read.
//
static void _OpenRead(UNIT *u,CHANNEL *c,const uint8_t *name,int length,int type) {
    FILEINFO f;
    if (!_Find(u,name,length,true,&f)) { _Status(u,62," FILE NOT FOUND",0,0);return; }
    if (type >= 0 && f.type != type) { _Status(u,64," FILE TYPE MISMATCH",0,0);return; }
    c->pos = c->len = 0;c->last = false;c->ended = false;
    if (u->inImage) {
        c->mode = CH_IMGREAD;
        c->track = f.entry[3];c->sector = f.entry[4];
    } else {
        char path[PATH_SIZE];
        _Join(path,u->dir,f.host);
        c->handle = STGOpen(path,"rb");
        if (c->handle == NULL) { _Status(u,62," FILE NOT FOUND",0,0);return; }
        c->mode = CH_HOSTREAD;
        c->remaining = f.size;
    }
    _OK(u);
}

//
//      Open a file to write (or, on the storage, to add to).
//
static void _OpenWrite(UNIT *u,CHANNEL *c,const uint8_t *name,int length,int type,bool replace,bool append) {
    FILEINFO f;
    if (length == 0 || _HasWildcard(name,length)) { _Status(u,33," SYNTAX ERROR",0,0);return; }
    bool exists = _Find(u,name,length,false,&f);
    if (append && !exists) { _Status(u,62," FILE NOT FOUND",0,0);return; }
    if (exists && !replace && !append) { _Status(u,63," FILE EXISTS",0,0);return; }
    if (exists && f.type == TYPE_DIR) { _Status(u,64," FILE TYPE MISMATCH",0,0);return; }
    c->len = 0;
    if (!u->inImage) {
        char host[NAME_SIZE+8],path[PATH_SIZE];
        if (exists) {
            strcpy(host,f.host);
        } else {
            _ToHost(name,length,host,NAME_SIZE);
            strcat(host,type == TYPE_SEQ ? ".seq" : type == TYPE_USR ? ".usr" : ".prg");
        }
        _Join(path,u->dir,host);
        c->handle = STGOpen(path,append ? "ab" : "wb");
        if (c->handle == NULL) { _Status(u,26," WRITE PROTECT ON",0,0);return; }
        c->mode = CH_HOSTWRITE;
        _OK(u);
        return;
    }
    if (append) { _Status(u,31," SYNTAX ERROR",0,0);return; }                     // (Not in images.)
    if (exists) {                                                                   // @ : the old one goes.
        IMGFreeChain(&u->image,f.entry[3],f.entry[4]);
        f.entry[2] = 0;
        IMGDirectoryUpdate(&u->image,&f.pos,f.entry);
    }
    if (!IMGDirectoryFree(&u->image,&c->entryPos) ||
            !IMGAllocate(&u->image,false,&c->track,&c->sector)) {
        _Status(u,72," DISK FULL",0,0);return;
    }
    memset(c->entry,0,32);
    c->entry[2] = type;                                                             // Not closed until it is.
    c->entry[3] = c->firstTrack = c->track;c->entry[4] = c->firstSector = c->sector;
    memset(c->entry + 5,0xA0,16);
    memcpy(c->entry + 5,name,length > 16 ? 16 : length);
    IMGDirectoryUpdate(&u->image,&c->entryPos,c->entry);
    c->blocks = 0;
    c->mode = CH_IMGWRITE;
    _OK(u);
}

static void _Command(UNIT *u,uint8_t *text,int length);

/**
 * @brief      OPEN : the name has all been sent.
 */
static void _Open(UNIT *u,int channel,uint8_t *name,int length) {
    if (channel == 15) { _Command(u,name,length);return; }
    CHANNEL *c = &u->channels[channel];
    _CloseChannel(u,c);
    if (length > 0 && name[0] == '$') {                                             // The directory : $, $0, $:name, $0:name
        int i = 1;
        while (i < length && name[i] >= '0' && name[i] <= '9') i++;
        OUTPUT o;
        if (i < length && name[i] == ':') _Listing(u,name + i + 1,length - i - 1,&o);
        else _Listing(u,NULL,0,&o);
        if (o.data == NULL) { _Status(u,70," NO CHANNEL",0,0);return; }
        c->mode = CH_BUFFER;c->data = o.data;c->len = o.length;c->pos = 0;
        c->ended = false;c->last = true;
        _OK(u);
        return;
    }
    if (length > 0 && name[0] == '#') {                                             // A buffer, for the block commands
        c->mode = CH_BLOCK;memset(c->block,0,256);c->len = 255;c->pos = 0;
        _OK(u);
        return;
    }
    bool replace = false;
    int i = 0;
    if (i < length && name[i] == '@') { replace = true;i++; }
    int colon = -1;                                                                 // A drive ("0:") or ":" before the name.
    for (int j = i;j < length && name[j] != ',';j++) if (name[j] == ':') { colon = j;break; }
    if (colon >= 0) i = colon + 1;
    int end = i;
    while (end < length && name[end] != ',') end++;
    int type = -1;char mode = (channel == 1) ? 'W' : 'R';
    for (int j = end;j < length;j++) {                                              // ,P ,S ,U ,L and ,R ,W ,A
        if (name[j] != ',' || j + 1 >= length) continue;
        switch (_Fold(name[j+1])) {
            case 'P':   type = TYPE_PRG;break;
            case 'S':   type = TYPE_SEQ;break;
            case 'U':   type = TYPE_USR;break;
            case 'L':   type = TYPE_REL;break;
            case 'R':   mode = 'R';break;
            case 'W':   mode = 'W';break;
            case 'A':   mode = 'A';break;
        }
    }
    if (type == TYPE_REL) { _Status(u,64," FILE TYPE MISMATCH",0,0);return; }       // (Relative files : not done.)
    if (channel <= 1 && type < 0) type = TYPE_PRG;
    if (mode == 'R') {
        _OpenRead(u,c,name + i,end - i,(channel == 0) ? -1 : type);
    } else {
        if (type < 0) type = TYPE_SEQ;
        _OpenWrite(u,c,name + i,end - i,type,replace,mode == 'A');
    }
}

// *******************************************************************************************
//
//                                          Commands
//
// *******************************************************************************************

//
//      Set where a unit is : closes its files.
//
static bool _SetLocation(UNIT *u,const char *dir,const char *image) {
    if (image != NULL) {
        IMAGE img;
        if (!IMGOpen(&img,image)) return false;
        _CloseAll(u);
        u->image = img;u->inImage = true;
    } else {
        STGDIRECTORY *h = STGOpenDirectory(dir);
        if (h == NULL) return false;
        STGCloseDirectory(h);
        _CloseAll(u);
        u->inImage = false;
    }
    snprintf(u->dir,PATH_SIZE,"%s",dir);
    return true;
}

static void _Parent(char *dir) {
    char *slash = strrchr(dir,'/');
    if (slash == NULL || slash == dir) strcpy(dir,"/"); else *slash = '\0';
}

//
//      CD : a path of directories (and an image), / between ; // first is the top ;
//      .. or _ (the left arrow) is up.
//
static void _ChangeDirectory(UNIT *u,const uint8_t *path,int length) {
    char dir[PATH_SIZE];
    bool inImage = u->inImage;
    strcpy(dir,u->dir);
    char image[PATH_SIZE];image[0] = '\0';
    if (inImage) strcpy(image,u->image.path);
    int i = 0;
    if (length >= 2 && path[0] == '/' && path[1] == '/') { strcpy(dir,"/");inImage = false;i = 2; }
    else if (length == 1 && path[0] == '/') { strcpy(dir,"/");inImage = false;i = 1; }
    while (i < length) {
        while (i < length && path[i] == '/') i++;
        int start = i;
        while (i < length && path[i] != '/') i++;
        int n = i - start;
        if (n == 0) break;
        if ((n == 2 && path[start] == '.' && path[start+1] == '.') || (n == 1 && path[start] == 0x5F)) {
            if (inImage) inImage = false; else _Parent(dir);
            continue;
        }
        if (inImage) { _Status(u,39," FILE NOT FOUND",0,0);return; }                // (No directories in images.)
        char saved[PATH_SIZE];                                                      // (Look there, without moving.)
        bool savedImage = u->inImage;
        strcpy(saved,u->dir);strcpy(u->dir,dir);u->inImage = false;
        FILEINFO f;
        bool found = _Find(u,path + start,n,false,&f);
        strcpy(u->dir,saved);u->inImage = savedImage;
        if (!found || f.type != TYPE_DIR) { _Status(u,39," FILE NOT FOUND",0,0);return; }
        char next[PATH_SIZE];
        _Join(next,dir,f.host);
        if (f.isImage) { strcpy(image,next);inImage = true; }
        else strcpy(dir,next);
    }
    if (!_SetLocation(u,dir,inImage ? image : NULL)) { _Status(u,74," DRIVE NOT READY",0,0);return; }
    _OK(u);
}

static int _Scratch(UNIT *u,const uint8_t *name,int length) {
    int count = 0;
    FILEINFO f;
    while (count < 1000 && _Find(u,name,length,true,&f)) {
        if (u->inImage) {
            IMGFreeChain(&u->image,f.entry[3],f.entry[4]);
            f.entry[2] = 0;
            IMGDirectoryUpdate(&u->image,&f.pos,f.entry);
        } else {
            char path[PATH_SIZE];
            _Join(path,u->dir,f.host);
            if (!STGDelete(path)) break;
        }
        count++;
    }
    return count;
}

static bool _IsDirectory(const char *path) {
    STGENTRY entry;
    return STGExists(path,&entry) && entry.isDirectory;
}

/**
 * @brief      The numbers after a block command : "U1:2 0 18 1", "B-P,2,0".
 *
 * @return     How many there are (up to 4)
 */
static int _Numbers(const uint8_t *text,int length,int *n) {
    int count = 0,i = 0;
    while (i < length && count < 4) {
        while (i < length && (text[i] < '0' || text[i] > '9')) i++;
        if (i == length) break;
        n[count] = 0;
        while (i < length && text[i] >= '0' && text[i] <= '9') n[count] = (n[count] * 10 + text[i++] - '0') & 0xFFFF;
        count++;
    }
    return count;
}

/**
 * @brief      The block commands : U1 U2 (UA UB) and B-R B-W with a channel, drive, track and
 *             sector, B-P with a channel and place, B-A and B-F with a drive, track and sector.
 */
static void _Block(UNIT *u,char what,const uint8_t *text,int length) {
    int n[4],count = _Numbers(text,length,n);
    bool allocate = (what == 'A' || what == 'F');
    if (!u->inImage) { _Status(u,74," DRIVE NOT READY",0,0);return; }
    if (count < (allocate ? 3 : (what == 'P' ? 2 : 4))) { _Status(u,30," SYNTAX ERROR",0,0);return; }
    int track = n[allocate ? 1 : 2],sector = n[allocate ? 2 : 3];
    if (what != 'P' && (sector >= IMGSectors(&u->image,track))) { _Status(u,66," ILLEGAL TRACK OR SECTOR",track,sector);return; }
    if (what == 'A') IMGAllocateSector(&u->image,track,sector);
    else if (what == 'F') IMGFreeSector(&u->image,track,sector);
    if (allocate) { _OK(u);return; }

    CHANNEL *c = &u->channels[n[0] & 15];
    if (c->mode != CH_BLOCK) { _Status(u,70," NO CHANNEL",0,0);return; }
    bool ok = true;
    switch (what) {
        case 'P':                                                                   // The place in the buffer
            c->pos = n[1] & 0xFF;
            break;
        case '1':                                                                   // Read : all of it,
            ok = IMGRead(&u->image,track,sector,c->block);
            c->pos = 0;c->len = 255;
            break;
        case 'R':                                                                   // or as a counted block
            ok = IMGRead(&u->image,track,sector,c->block);
            c->pos = 1;c->len = c->block[0];
            break;
        case 'W':                                                                   // Write : B-W puts the count first
            c->block[0] = (c->pos - 1) & 0xFF;
            // fall through
        case '2':
            ok = IMGWrite(&u->image,track,sector,c->block);
            break;
    }
    if (ok) _OK(u);
    else _Status(u,(what == '2' || what == 'W') ? 26 : 20,(what == '2' || what == 'W') ? " WRITE PROTECT ON" : " READ ERROR",track,sector);
}

//
//      "0:NAME" without the drive.
//
static const uint8_t *_SkipDrive(const uint8_t *name,int *length) {
    for (int i = 0;i < *length && i < 2;i++) {
        if (name[i] == ':') { *length -= i + 1;return name + i + 1; }
    }
    return name;
}

static void _OpenRead(UNIT *u,CHANNEL *c,const uint8_t *name,int length,int type);

/**
 * @brief      C:new=old,old2... : copy files, joined if there is more than one.
 */
static void _Copy(UNIT *u,const uint8_t *arg,int length) {
    int eq = 0;
    while (eq < length && arg[eq] != '=') eq++;
    if (eq == 0 || eq == length) { _Status(u,30," SYNTAX ERROR",0,0);return; }
    static CHANNEL from,to;                                                         // (Big : not on the stack.)
    from.mode = to.mode = CH_CLOSED;
    for (int at = eq + 1;at < length;) {
        int end = at;
        while (end < length && arg[end] != ',') end++;
        int n = end - at;
        const uint8_t *name = _SkipDrive(arg + at,&n);
        FILEINFO f;
        if (!_Find(u,name,n,true,&f)) { _CloseChannel(u,&to);_Status(u,62," FILE NOT FOUND",0,0);return; }
        if (to.mode == CH_CLOSED) {
            _OpenWrite(u,&to,arg,eq,f.type,false,false);
            if (to.mode == CH_CLOSED) return;                                       // (The status says why.)
        }
        _OpenRead(u,&from,name,n,-1);
        if (from.mode == CH_CLOSED) { _CloseChannel(u,&to);return; }
        bool eoi;
        int b;
        while (to.mode != CH_CLOSED && (b = _ReadChannel(u,&from,&eoi)) >= 0) _WriteChannel(u,&to,b);
        _CloseChannel(u,&from);
        if (to.mode == CH_CLOSED) return;                                           // (Full.)
        at = end + 1;
    }
    _CloseChannel(u,&to);
    _OK(u);
}

/**
 * @brief      A command, sent to channel 15 (or as its OPEN name).
 */
static void _Command(UNIT *u,uint8_t *text,int length) {
    bool memory = length > 2 && _Fold(text[0]) == 'M' && text[1] == '-';            // (Those may be bytes of code.)
    while (!memory && length > 0 && (text[length-1] == 0x0D || text[length-1] == ' ')) length--;
    if (length == 0) return;
    int colon = -1;
    for (int i = 0;i < length;i++) if (text[i] == ':') { colon = i;break; }
    uint8_t *arg = (colon >= 0) ? text + colon + 1 : text + 1;                      // After the colon (or the letter)
    int argLength = (colon >= 0) ? length - colon - 1 : length - 1;
    uint8_t c0 = _Fold(text[0]),c1 = length > 1 ? _Fold(text[1]) : 0;

    if (c0 == 'C' && c1 == 'D') {                                                   // CD:path, CD/path/, CD_
        if (colon < 0) { arg = text + 2;argLength = length - 2; }
        _ChangeDirectory(u,arg,argLength);
    } else if ((c0 == 'M' || c0 == 'R') && c1 == 'D') {                             // MD:name, RD:name
        if (u->inImage || colon < 0) { _Status(u,31," SYNTAX ERROR",0,0);return; }
        char host[NAME_SIZE],path[PATH_SIZE];
        _ToHost(arg,argLength,host,NAME_SIZE);
        _Join(path,u->dir,host);
        bool there = _IsDirectory(path);                                            // (The storage ignores "exists",
        if (c0 == 'M') {                                                            // and a directory not removed.)
            FILEINFO f;
            if (there || _Find(u,arg,argLength,false,&f)) { _Status(u,63," FILE EXISTS",0,0);return; }
            STGMakeDirectory(path);
            if (!_IsDirectory(path)) { _Status(u,26," WRITE PROTECT ON",0,0);return; }
        } else {
            if (!there) { _Status(u,62," FILE NOT FOUND",0,0);return; }
            STGRemoveDirectory(path);
            if (_IsDirectory(path)) { _Status(u,63," FILE EXISTS",0,0);return; }  // (Not empty.)
        }
        _OK(u);
    } else if (c0 == 'S' && colon >= 0) {                                           // S:name,name
        int count = 0,start = 0;
        for (int i = 0;i <= argLength;i++) {
            if (i == argLength || arg[i] == ',') {
                if (i > start) count += _Scratch(u,arg + start,i - start);
                start = i + 1;
            }
        }
        _Status(u,1," FILES SCRATCHED",count,0);
    } else if (c0 == 'R' && colon >= 0) {                                           // R:new=old
        int eq = -1;
        for (int i = 0;i < argLength;i++) if (arg[i] == '=') { eq = i;break; }
        if (eq <= 0) { _Status(u,30," SYNTAX ERROR",0,0);return; }
        FILEINFO f,g;
        if (_Find(u,arg,eq,false,&g)) { _Status(u,63," FILE EXISTS",0,0);return; }
        int oldLength = argLength - eq - 1;
        const uint8_t *old = _SkipDrive(arg + eq + 1,&oldLength);
        if (!_Find(u,old,oldLength,false,&f)) { _Status(u,62," FILE NOT FOUND",0,0);return; }
        if (u->inImage) {
            memset(f.entry + 5,0xA0,16);
            memcpy(f.entry + 5,arg,eq > 16 ? 16 : eq);
            IMGDirectoryUpdate(&u->image,&f.pos,f.entry);
        } else {
            char host[NAME_SIZE+8],from[PATH_SIZE],to[PATH_SIZE];
            _ToHost(arg,eq,host,NAME_SIZE);
            const char *dot = strrchr(f.host,'.');                                  // Keep a .prg .seq .usr
            if (dot != NULL && strlen(dot) == 4 && f.type != TYPE_DIR &&
                    (strcasecmp(dot,".prg") == 0 || strcasecmp(dot,".seq") == 0 || strcasecmp(dot,".usr") == 0)) strcat(host,dot);
            _Join(from,u->dir,f.host);_Join(to,u->dir,host);
            if (!STGRename(from,to)) { _Status(u,62," FILE NOT FOUND",0,0);return; }
        }
        _OK(u);
    } else if (c0 == 'U' && (c1 == 'I' || c1 == 'J' || c1 == ':' || c1 == ';')) {     // UI, UJ : reset
        _CloseAll(u);
        _Status(u,73,"SD2IEC V1.0.0",0,0);
    } else if (c0 == 'C' && colon >= 0) {                                           // C:new=old
        _Copy(u,arg,argLength);
    } else if (c0 == 'U' && (c1 == '1' || c1 == 'A')) {                             // Blocks
        _Block(u,'1',text + 2,length - 2);
    } else if (c0 == 'U' && (c1 == '2' || c1 == 'B')) {
        _Block(u,'2',text + 2,length - 2);
    } else if (c0 == 'B' && c1 == '-' && length > 2 && strchr("RWPAF",_Fold(text[2])) != NULL) {
        _Block(u,_Fold(text[2]),text + 3,length - 3);
    } else if (c0 == 'N' && colon >= 0) {                                           // N:name,id : format
        int comma = 0;
        while (comma < argLength && arg[comma] != ',') comma++;
        if (!u->inImage || comma == 0) { _Status(u,u->inImage ? 30 : 74,u->inImage ? " SYNTAX ERROR" : " DRIVE NOT READY",0,0);return; }
        _CloseAll(u);
        if (IMGFormat(&u->image,arg,comma,comma + 2 < argLength ? arg + comma + 1 : NULL)) _OK(u);
        else _Status(u,26," WRITE PROTECT ON",0,0);
    } else if (c0 == 'V') {                                                         // Validate (COLLECT)
        if (u->inImage) { _CloseAll(u);IMGValidate(&u->image); }
        _OK(u);
    } else if (c0 == 'M' && c1 == '-' && length >= 5) {                             // Memory : fast loaders
        uint16_t address = text[3] | (text[4] << 8);
        int count = length > 5 ? text[5] : 1;
        switch (_Fold(text[2])) {
            case 'W':
                _DRVFastMemory(address,text + 6,count < length - 6 ? count : (length > 6 ? length - 6 : 0));
                break;
            case 'E':
                _DRVFastExecute((int)(u - units),address);
                break;
            case 'R':                                                               // (No ROM to look in : 0s.)
                if (count == 0 || count > (int)sizeof(u->status) - 1) count = sizeof(u->status) - 1;
                memset(u->status,0,sizeof(u->status));
                u->statusPos = 0;u->statusLength = count;
                return;
        }
        _OK(u);
    } else if (c0 == 'X' && c1 == 'S' && colon >= 0) {                              // XS:name : use a swap list
        FILEINFO f;
        if (!_Find(u,arg,argLength,true,&f) || u->inImage) { _Status(u,62," FILE NOT FOUND",0,0);return; }
        _Join(u->list,u->dir,f.host);
        if (!DRVSwap((int)(u - units),0)) { _Status(u,62," FILE NOT FOUND",0,0);return; }
        _OK(u);
    } else if (c0 == 'I') {                                                         // Initialise : nothing to do.
        _OK(u);
    } else {
        _Status(u,31," SYNTAX ERROR",0,0);
    }
}

// *******************************************************************************************
//
//                                          The bus
//
// *******************************************************************************************

//
//      The log : each OPEN and command, and its status.
//
static void _Log(UNIT *u,const char *what,int channel,const uint8_t *text,int length) {
    char shown[NAME_SIZE+1];
    for (int i = 0;i < length;i++) {
        uint8_t c = _Fold(text[i]);
        shown[i] = (c >= 0x20 && c < 0x7F) ? c : '.';
    }
    shown[length] = '\0';
    LOG("Unit %d : %s %d \"%s\" : %.2s",(int)(u - units) + FIRST_UNIT,what,channel,shown,u->status);
}

/**
 * @brief      Which of the drives a device number is, if it is one done here.
 *
 * @return     0-3, or -1
 */
static int _Unit(uint8_t device) {
    int n = (device & 0x1F) - FIRST_UNIT;
    return (n >= 0 && n < DRV_UNITS) ? n : -1;
}

/**
 * @brief      The end of what was sent to the listener : open the file named, or do the
 *             command.
 */
static void _Unlisten(void) {
    UNIT *u = &units[listener];
    if (u->naming >= 0) {
        int channel = u->naming;
        u->naming = -1;
        _Open(u,channel,u->name,u->nameLength);
        _Log(u,"open",channel,u->name,u->nameLength);
    } else if (listenChannel == 15 && u->commandLength > 0) {
        _Command(u,u->command,u->commandLength);
        _Log(u,"command",15,u->command,u->commandLength);
        u->commandLength = 0;
    }
    listener = -1;
}

/**
 * @return     true if the device last sent TALK or LISTEN is one of these drives, and hasn't
 *             been released.
 */
bool DRVTrapping(void) {
    return listener >= 0 || talker >= 0;
}

/**
 * @brief      A byte sent with ATN low : LISTEN ($20 + device), TALK ($40), UNLISTEN ($3F),
 *             UNTALK ($5F), or a secondary address ($60 + channel ; $E0 close, $F0 open).
 *
 * @param[in]  byte    The byte
 * @param      status  Bits for ST
 *
 * @return     false if it isn't for one of these drives.
 */
bool DRVAttention(uint8_t byte,uint8_t *status) {
    if (byte == 0x3F || byte == 0x5F) {
        if (!DRVTrapping()) return false;
        if (listener >= 0) _Unlisten();
        talker = -1;
        IMGRelease();
        return true;
    }
    if (byte < 0x60) {
        if (listener >= 0) _Unlisten();                                             // (No UNLISTEN first.)
        listener = talker = -1;
        int n = _Unit(byte);
        if (n < 0) return false;
        _DRVFastReset();
        if (byte < 0x40) { listener = n;listenChannel = 0;listenCode = 0x60; }
        else { talker = n;talkChannel = 0; }
        return true;
    }
    if (listener >= 0) {
        UNIT *u = &units[listener];
        listenChannel = byte & 0x0F;listenCode = byte & 0xF0;
        if (listenCode == 0xF0) { u->naming = listenChannel;u->nameLength = 0; }
        if (listenCode == 0xE0) {
            if (listenChannel == 15) _CloseAll(u); else _CloseChannel(u,&u->channels[listenChannel]);
        }
        return true;
    }
    if (talker >= 0) {
        talkChannel = byte & 0x0F;
        return true;
    }
    return false;
}

/**
 * @brief      A byte sent to the listener : of a name, a command or a file.
 */
bool DRVSend(uint8_t byte,uint8_t *status) {
    if (listener < 0) return false;
    UNIT *u = &units[listener];
    if (u->naming >= 0) {
        if (u->nameLength < NAME_SIZE) u->name[u->nameLength++] = byte;
    } else if (listenChannel == 15) {
        if (u->commandLength < NAME_SIZE) u->command[u->commandLength++] = byte;
    } else if (listenCode == 0x60) {
        _WriteChannel(u,&u->channels[listenChannel],byte);
    }
    return true;
}

/**
 * @brief      A byte from the talker : of its status or a file.
 */
bool DRVReceive(uint8_t *byte,uint8_t *status) {
    if (talker < 0) return false;
    UNIT *u = &units[talker];
    if (talkChannel == 15) {
        *byte = u->status[u->statusPos++];
        if (u->statusPos >= u->statusLength) { *status |= ST_EOI;_OK(u); }          // Read : back to OK.
        return true;
    }
    bool eoi;
    int b = _ReadChannel(u,&u->channels[talkChannel],&eoi);
    *byte = (b < 0) ? 0x0D : b;
    if (b < 0) *status |= ST_TIMEOUT | ST_EOI;
    else if (eoi) *status |= ST_EOI;
    return true;
}

// *******************************************************************************************
//
//                              Where each unit is : the outside
//
// *******************************************************************************************

/**
 * @brief      Set where a unit is : a disk image, or a directory.
 *
 * @param[in]  drive  0-3, units 8-11
 * @param[in]  path   A D64, D71 or D81 file, or a directory ; NULL is the top directory.
 *
 * @return     false if it can't be used (the unit is where it was).
 */
bool DRVInsert(int drive,const char *path) {
    if (drive < 0 || drive >= DRV_UNITS) return false;
    UNIT *u = &units[drive];
    char full[PATH_SIZE];
    if (path == NULL || path[0] == '\0') path = "/";
    snprintf(full,sizeof(full),"%s%s",(path[0] == '/' || path[0] == '!') ? "" : "/",path);
    int n = strlen(full);
    while (n > 1 && full[n-1] == '/') full[--n] = '\0';
    bool ok;
    if (_IsImageName(full)) {
        char dir[PATH_SIZE];
        strcpy(dir,full);_Parent(dir);
        ok = _SetLocation(u,dir,full);
    } else {
        ok = _SetLocation(u,full,NULL);
    }
    if (ok) LOG("Unit %d : %s",drive + FIRST_UNIT,DRVDisk(drive));
    else LOG("Unit %d : can't use %s",drive + FIRST_UNIT,full);
    return ok;
}

/**
 * @brief      Where a unit is : a disk image, or a directory (ending in /).
 */
const char *DRVDisk(int drive) {
    static char buffer[PATH_SIZE+1];
    if (drive < 0 || drive >= DRV_UNITS) return "";
    UNIT *u = &units[drive];
    if (u->inImage) return u->image.path;
    snprintf(buffer,sizeof(buffer),"%s%s",u->dir,strcmp(u->dir,"/") == 0 ? "" : "/");
    return buffer;
}

/**
 * @brief      A line of a swap list : blank ones and ; comments are skipped.
 */
static bool _ListLine(FILE *f,char *line,int size) {
    while (fgets(line,size,f) != NULL) {
        int n = strlen(line);
        while (n > 0 && (line[n-1] == '\n' || line[n-1] == '\r' || line[n-1] == ' ')) line[--n] = '\0';
        if (n > 0 && line[0] != ';') return true;
    }
    return false;
}

/**
 * @brief      Where a name is in a swap list.
 *
 * @param[in]  list   The list
 * @param[in]  name   The name, or NULL
 * @param      count  Set to how many there are
 *
 * @return     0 up, or -1 if it isn't in it
 */
static int _ListPlace(const char *list,const char *name,int *count) {
    char line[PATH_SIZE];
    int place = -1;
    *count = 0;
    FILE *f = STGOpen(list,"r");
    if (f == NULL) return -1;
    while (_ListLine(f,line,sizeof(line))) {
        const char *leaf = strrchr(line,'/');
        if (name != NULL && place < 0 && strcasecmp(leaf != NULL ? leaf + 1 : line,name) == 0) place = *count;
        (*count)++;
    }
    fclose(f);
    return place;
}

/**
 * @brief      Find the swap list for where a unit is : in its directory, one with its disk
 *             in, or autoswap.lst if it has no disk.
 */
static bool _FindList(UNIT *u,const char *disk) {
    STGDIRECTORY *h = STGOpenDirectory(u->dir);
    if (h == NULL) return false;
    STGENTRY info;
    bool found = false;
    int count;
    while (!found && STGReadDirectory(h,&info)) {
        int n = strlen(info.name);
        if (n < 4 || strcasecmp(info.name + n - 4,".lst") != 0) continue;
        _Join(u->list,u->dir,info.name);
        found = (disk != NULL) ? _ListPlace(u->list,disk,&count) >= 0 : strcasecmp(info.name,"autoswap.lst") == 0;
    }
    STGCloseDirectory(h);
    if (!found) u->list[0] = '\0';
    return found;
}

/**
 * @brief      Change to another disk of a swap list, as an SD2IEC's buttons do. The list is
 *             the one XS: gave, or is found in the unit's directory.
 *
 * @param[in]  drive  0-3
 * @param[in]  step   1 the next, -1 the one before, 0 the first
 */
bool DRVSwap(int drive,int step) {
    UNIT *u = &units[drive];
    const char *disk = NULL;
    if (u->inImage) { disk = strrchr(u->image.path,'/');if (disk != NULL) disk++; }
    int count = 0;
    if (u->list[0] == '\0' && !_FindList(u,disk)) return false;
    int place = _ListPlace(u->list,disk,&count);
    if (count == 0) { u->list[0] = '\0';return false; }
    if (step == 0 || place < 0) place = 0;
    else place = (place + step + count) % count;
    char line[PATH_SIZE],dir[PATH_SIZE],path[PATH_SIZE];
    FILE *f = STGOpen(u->list,"r");
    if (f == NULL) return false;
    bool ok = true;
    for (int i = 0;ok && i <= place;i++) ok = _ListLine(f,line,sizeof(line));
    fclose(f);
    if (!ok) return false;
    if (line[0] == '/') strcpy(path,line);                                          // From the top, or beside the list
    else { strcpy(dir,u->list);_Parent(dir);_Join(path,dir,line); }
    return DRVInsert(drive,path);
}

/**
 * @brief      A file for a fast loader, on channel 0.
 */
bool _DRVFastOpen(int drive,const uint8_t *name,int length) {
    UNIT *u = &units[drive];
    CHANNEL *c = &u->channels[0];
    _CloseChannel(u,c);
    _OpenRead(u,c,name,length,TYPE_PRG);
    _Log(u,"fast load",0,name,length);
    return c->mode != CH_CLOSED;
}

/**
 * @brief      The file last opened, from its start, for a fast loader that begins with an
 *             ordinary OPEN.
 */
bool _DRVFastReopen(int drive) {
    UNIT *u = &units[drive];
    uint8_t name[NAME_SIZE];
    memcpy(name,u->name,NAME_SIZE);
    _Open(u,0,name,u->nameLength);
    _Log(u,"fast load",0,name,u->nameLength);
    return u->channels[0].mode == CH_IMGREAD || u->channels[0].mode == CH_HOSTREAD;
}

int _DRVFastByte(int drive,bool *last) {
    UNIT *u = &units[drive];
    int b = _ReadChannel(u,&u->channels[0],last);
    if (b < 0 || *last) { _CloseChannel(u,&u->channels[0]);IMGRelease();*last = true; }
    return b;
}

/**
 * @brief      Reset : files closed (and written), the status "73", the bus free. Where the
 *             units are is kept.
 */
void DRVReset(void) {
    static bool first = true;
    for (int i = 0;i < DRV_UNITS;i++) {
        UNIT *u = &units[i];
        if (first && u->dir[0] == '\0') { strcpy(u->dir,"/");u->inImage = false; }
        _CloseAll(u);
        u->naming = -1;u->commandLength = 0;
        _Status(u,73,"SD2IEC V1.0.0",0,0);
    }
    first = false;
    listener = talker = -1;
    _DRVFastReset();
}
