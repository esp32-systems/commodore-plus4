// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      image.c
//      Purpose :   Commodore disk images (D64, D71, D81) as file systems : their sectors,
//                  directories and block maps, for the drives (drive.c).
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A disk image is a file of 256 byte sectors, track by track :
//
//          D64     35 (or 40) tracks : 21 sectors on tracks 1-17, 19 on 18-24, 18 on
//                  25-30, 17 after. Directory on track 18 : header and block map 18/0.
//          D71     Two D64 sides : tracks 36-70 are the second, as 1-35. The second
//                  side's block counts are in 18/0 too, its bitmaps in 53/0.
//          D81     80 tracks of 40 sectors. Directory on track 40 : header 40/0, block
//                  map 40/1 (tracks 1-40) and 40/2 (41-80).
//
//      A file is a chain of sectors : each starts with the track and sector of the next,
//      or 0 and the index of its last byte. A directory entry is 32 bytes, 8 a sector.
//
//      Sectors are read through a small cache, and written straight to the file. The
//      image file is kept open until IMGRelease() (the end of a bus transaction), so a
//      LOAD opens it once.
//
// *******************************************************************************************
// *******************************************************************************************

#include <strings.h>
#include "platform.h"
#include "image.h"

// Sectors kept in memory : enough for a file's, and the directory's and map's.
#define CACHE_SIZE      (4)

// One sector kept. age says when it was last used, so the one to lose is the oldest.
typedef struct {
    IMAGE *image;
    int track,sector;
    uint32_t age;
    uint8_t data[256];
} CACHEENTRY;

// The cache. cacheClock goes up by one at each use.
static CACHEENTRY cache[CACHE_SIZE];
static uint32_t cacheClock;
static FILE *handle = NULL;                                                         // The image file open now,
static char handlePath[IMG_PATH_SIZE];                                              // and its name.

// *******************************************************************************************
//
//                                  Geometry and the file
//
// *******************************************************************************************

/**
 * @brief      Sectors on a track.
 */
/**
 * @brief      Sectors on a track. The outer tracks of a 1541's disk are longer, so have more.
 *
 * @param[in]  img    The image
 * @param[in]  track  The track, from 1
 *
 * @return     How many ; 0 if there is no such track
 */
int IMGSectors(IMAGE *img,int track) {
    if (track < 1 || track > img->tracks) return 0;
    if (img->type == IMG_D81) return 40;
    // (The second side is the same as the first.)
    if (img->type == IMG_D71 && track > 35) track -= 35;
    if (track <= 17) return 21;
    if (track <= 24) return 19;
    if (track <= 30) return 18;
    return 17;
}

//
//      Where a sector is in the file, or -1.
//
/**
 * @brief      Where a sector is in the file.
 *
 * @param[in]  img     The image
 * @param[in]  track   Its track, from 1
 * @param[in]  sector  and sector, from 0
 *
 * @return     The place in bytes, or -1 if there is no such sector
 */
static int32_t _Offset(IMAGE *img,int track,int sector) {
    if (sector < 0 || sector >= IMGSectors(img,track)) return -1;
    // A D81's tracks are all the same.
    if (img->type == IMG_D81) return ((track - 1) * 40 + sector) * 256;
    int32_t base = 0;
    // A D71's second side follows the whole of the first : 683 sectors.
    if (img->type == IMG_D71 && track > 35) { base = 683 * 256;track -= 35; }
    int32_t blocks = 0;
    // Count the sectors of the tracks before it.
    for (int t = 1;t < track;t++) blocks += IMGSectors(img,t);
    return base + (blocks + sector) * 256;
}

/**
 * @brief      Have the image's file open : it is kept open from one sector to the next.
 *
 * @param[in]  img  The image
 *
 * @return     false if it can't be opened
 */
static bool _OpenFile(IMAGE *img) {
    // It may be open now.
    if (handle != NULL && strcmp(handlePath,img->path) == 0) return true;
    // Otherwise close the one that is.
    IMGRelease();
    handle = STGOpen(img->path,"r+b");
    if (handle == NULL) handle = STGOpen(img->path,"rb");                           // (It can't be written.)
    if (handle == NULL) return false;
    strcpy(handlePath,img->path);
    return true;
}

/**
 * @brief      The end of a bus transaction : close the file, forget the cache (the image
 *             could be changed by something else before the next).
 */
void IMGRelease(void) {
    if (handle != NULL) fclose(handle);
    handle = NULL;handlePath[0] = '\0';
    // (image is NULL : nothing in it.)
    for (int i = 0;i < CACHE_SIZE;i++) cache[i].image = NULL;
}

/**
 * @brief      Look at a file : is it a disk image, and which ?
 *
 * @param      img   Filled in
 * @param[in]  path  The file (absolute)
 *
 * @return     true if it is one.
 */
bool IMGOpen(IMAGE *img,const char *path) {
    int n = strlen(path);
    if (n < 4 || n >= IMG_PATH_SIZE) return false;
    // The extension says which kind,
    const char *ext = path + n - 4;
    if (strcasecmp(ext,".d64") == 0) img->type = IMG_D64;
    else if (strcasecmp(ext,".d71") == 0) img->type = IMG_D71;
    else if (strcasecmp(ext,".d81") == 0) img->type = IMG_D81;
    else return false;
    strcpy(img->path,path);
    IMGRelease();
    if (!_OpenFile(img)) return false;
    // and the size must be right for it. Some have a byte of error codes for each sector on the end
    // : those are ignored.
    fseek(handle,0,SEEK_END);
    int32_t size = ftell(handle);
    IMGRelease();
    switch (img->type) {
        case IMG_D64:
            // (A 1541's disk has 35 tracks, but some programs use 40.)
            if (size == 174848 || size == 175531) img->tracks = 35;
            else if (size == 196608 || size == 197376) img->tracks = 40;
            else return false;
            img->dirTrack = 18;
            break;
        case IMG_D71:
            if (size != 349696 && size != 351062) return false;
            img->tracks = 70;img->dirTrack = 18;
            break;
        default:
            if (size != 819200 && size != 822400) return false;
            img->tracks = 80;img->dirTrack = 40;
            break;
    }
    return true;
}

/**
 * @brief      Read a sector.
 */
/**
 * @brief      Read a sector, from the cache if it is there.
 *
 * @param[in]  img     The image
 * @param[in]  track   Its track
 * @param[in]  sector  and sector
 * @param      data    Where to put it : 256 bytes
 *
 * @return     false if there's no such sector, or it can't be read
 */
bool IMGRead(IMAGE *img,int track,int sector,uint8_t *data) {
    CACHEENTRY *oldest = &cache[0];
    for (int i = 0;i < CACHE_SIZE;i++) {
        CACHEENTRY *c = &cache[i];
        if (c->image == img && c->track == track && c->sector == sector) {
            memcpy(data,c->data,256);c->age = ++cacheClock;
            return true;
        }
        // Look out for one not in use, or the one used longest ago, to replace.
        if (c->image == NULL || c->age < oldest->age) oldest = c;
    }
    // Not there : read it from the file,
    int32_t offset = _Offset(img,track,sector);
    if (offset < 0 || !_OpenFile(img)) return false;
    if (fseek(handle,offset,SEEK_SET) != 0 || fread(data,1,256,handle) != 256) return false;
    // and keep it.
    oldest->image = img;oldest->track = track;oldest->sector = sector;oldest->age = ++cacheClock;
    memcpy(oldest->data,data,256);
    return true;
}

/**
 * @brief      Write a sector.
 */
/**
 * @brief      Write a sector, to the file at once.
 *
 * @param[in]  img     The image
 * @param[in]  track   Its track
 * @param[in]  sector  and sector
 * @param[in]  data    Its 256 bytes
 *
 * @return     false if there's no such sector, or it can't be written
 */
bool IMGWrite(IMAGE *img,int track,int sector,const uint8_t *data) {
    int32_t offset = _Offset(img,track,sector);
    if (offset < 0 || !_OpenFile(img)) return false;
    if (fseek(handle,offset,SEEK_SET) != 0 || fwrite(data,1,256,handle) != 256) return false;
    // If it is in the cache, that has to change too.
    for (int i = 0;i < CACHE_SIZE;i++) {
        if (cache[i].image == img && cache[i].track == track && cache[i].sector == sector) memcpy(cache[i].data,data,256);
    }
    return true;
}

// *******************************************************************************************
//
//                                      The header
//
// *******************************************************************************************

/**
 * @brief      Where a disk's name and id are.
 *
 * @param[in]  img     The image
 * @param      track   Set to the header's track
 * @param      sector  and sector
 * @param      name    Set to where in it the name is
 * @param      id      and the id
 */
static void _HeaderPlace(IMAGE *img,int *track,int *sector,int *name,int *id) {
    *track = img->dirTrack;*sector = 0;
    if (img->type == IMG_D81) { *name = 0x04;*id = 0x16; }
    else { *name = 0x90;*id = 0xA2; }
}

/**
 * @brief      The disk's name (16 bytes, $A0 padded) and its id and DOS type (5 bytes :
 *             "ID 2A").
 */
/**
 * @brief      The disk's name, and its id and DOS type.
 *
 * @param[in]  img   The image
 * @param      name  16 bytes, filled out with $A0
 * @param      id    5 bytes : "ID 2A"
 *
 * @return     false if it can't be read
 */
bool IMGHeader(IMAGE *img,uint8_t *name,uint8_t *id) {
    int t,s,n,i;
    uint8_t data[256];
    _HeaderPlace(img,&t,&s,&n,&i);
    if (!IMGRead(img,t,s,data)) return false;
    memcpy(name,data + n,16);
    memcpy(id,data + i,5);
    return true;
}

// *******************************************************************************************
//
//                                      The block map
//
// *******************************************************************************************

//
//      Where a track's free count and bitmap are : the sector holding each, and the
//      offsets. (D71's second side keeps its counts in 18/0, its bitmaps in 53/0.)
//
/**
 * @brief      Where a track's count of free sectors, and its bitmap (a bit each, 1 for free),
 *             are.
 *
 * @param[in]  img       The image
 * @param[in]  track     The track
 * @param      countT    Set to the track of the sector with the count in
 * @param      countS    its sector
 * @param      countOff  and where in it
 * @param      mapT      The same, for the bitmap
 * @param      mapS      its sector
 * @param      mapOff    and where in it
 *
 * @return     false if the track isn't in the block map
 */
static bool _BamPlace(IMAGE *img,int track,int *countT,int *countS,int *countOff,int *mapT,int *mapS,int *mapOff) {
    if (track < 1 || track > img->tracks) return false;
    // A D81 : 6 bytes a track, the count then 5 of bitmap, and 40 tracks in each of two sectors.
    if (img->type == IMG_D81) {
        *countT = *mapT = 40;*countS = *mapS = (track <= 40) ? 1 : 2;
        *countOff = 0x10 + 6 * ((track - 1) % 40);*mapOff = *countOff + 1;
        return true;
    }
    if (track > 35 && img->type == IMG_D64) return false;                           // (40 track D64s : not mapped.)
    // A D64, or a D71's first side : 4 bytes a track, the count then 3 of bitmap.
    if (track <= 35) {
        *countT = *mapT = 18;*countS = *mapS = 0;
        *countOff = 4 + 4 * (track - 1);*mapOff = *countOff + 1;
    // A D71's second side has its counts together, and its bitmaps in another sector.
    } else {
        *countT = 18;*countS = 0;*countOff = 0xDD + track - 36;
        *mapT = 53;*mapS = 0;*mapOff = 3 * (track - 36);
    }
    return true;
}

/**
 * @brief      Is a track kept for the directory ? Files don't use it, and its sectors aren't
 *             counted as free.
 *
 * @param[in]  img    The image
 * @param[in]  track  The track
 *
 * @return     true if it is
 */
static bool _IsDirectoryTrack(IMAGE *img,int track) {
    return track == img->dirTrack || (img->type == IMG_D71 && track == 53);
}

/**
 * @brief      Blocks free (the directory tracks not counted).
 */
/**
 * @brief      Blocks free, as the directory shows : the directory's own tracks aren't counted.
 *
 * @param[in]  img  The image
 *
 * @return     How many
 */
int IMGBlocksFree(IMAGE *img) {
    int total = 0;
    uint8_t data[256];
    for (int t = 1;t <= img->tracks;t++) {
        int ct,cs,co,mt,ms,mo;
        if (_IsDirectoryTrack(img,t) || !_BamPlace(img,t,&ct,&cs,&co,&mt,&ms,&mo)) continue;
        if (!IMGRead(img,ct,cs,data)) return 0;
        total += data[co];
    }
    return total;
}

//
//      Mark a sector used (allocate) or free.
//
/**
 * @brief      Mark a sector as used or free, in the bitmap and the count.
 *
 * @param[in]  img     The image
 * @param[in]  track   Its track
 * @param[in]  sector  and sector
 * @param[in]  used    Used (or free)
 *
 * @return     false if it can't be
 */
static bool _SetSector(IMAGE *img,int track,int sector,bool used) {
    int ct,cs,co,mt,ms,mo;
    if (!_BamPlace(img,track,&ct,&cs,&co,&mt,&ms,&mo)) return false;
    uint8_t map[256],counts[256];
    if (!IMGRead(img,mt,ms,map)) return false;
    // Its bit in the bitmap : 1 is free.
    uint8_t bit = 1 << (sector & 7);
    bool isFree = (map[mo + (sector >> 3)] & bit) != 0;
    if (isFree != used) return true;                                                // Already so.
    if (used) map[mo + (sector >> 3)] &= ~bit; else map[mo + (sector >> 3)] |= bit;
    if (!IMGWrite(img,mt,ms,map)) return false;
    // The count may be in the same sector as the map, so it is read after that was written.
    if (!IMGRead(img,ct,cs,counts)) return false;
    counts[co] += used ? -1 : 1;
    return IMGWrite(img,ct,cs,counts);
}

/**
 * @brief      Mark a sector as used (B-A).
 *
 * @param[in]  img     The image
 * @param[in]  track   Its track
 * @param[in]  sector  and sector
 *
 * @return     false if it can't be
 */
bool IMGAllocateSector(IMAGE *img,int track,int sector) {
    return _SetSector(img,track,sector,true);
}

/**
 * @brief      Mark a sector as free (B-F).
 *
 * @param[in]  img     The image
 * @param[in]  track   Its track
 * @param[in]  sector  and sector
 *
 * @return     false if it can't be
 */
bool IMGFreeSector(IMAGE *img,int track,int sector) {
    return _SetSector(img,track,sector,false);
}

//
//      A free sector on a track, or -1.
//
/**
 * @brief      Find a free sector on a track.
 *
 * @param[in]  img    The image
 * @param[in]  track  The track
 *
 * @return     The first, or -1 if there are none
 */
static int _FreeOnTrack(IMAGE *img,int track) {
    int ct,cs,co,mt,ms,mo;
    uint8_t data[256];
    if (!_BamPlace(img,track,&ct,&cs,&co,&mt,&ms,&mo) || !IMGRead(img,mt,ms,data)) return -1;
    for (int s = 0;s < IMGSectors(img,track);s++) {
        if (data[mo + (s >> 3)] & (1 << (s & 7))) return s;
    }
    return -1;
}

/**
 * @brief      Allocate a sector for a file : the nearest track to the directory with one
 *             free, as the DOS does (or, for the directory, on its own track).
 *
 * @return     false if the disk is full.
 */
/**
 * @brief      Find a free sector for a file, and mark it used : on the nearest track to the
 *             directory that has one, as the DOS does, so the head moves less.
 *
 * @param[in]  img        The image
 * @param[in]  directory  It is for the directory, so is on its track
 * @param      track      Set to its track
 * @param      sector     and sector
 *
 * @return     false if the disk is full
 */
bool IMGAllocate(IMAGE *img,bool directory,int *track,int *sector) {
    if (directory) {
        int s = _FreeOnTrack(img,img->dirTrack);
        if (s < 0) return false;
        *track = img->dirTrack;*sector = s;
        return _SetSector(img,*track,*sector,true);
    }
    // Out from the directory a track at a time, trying below then above.
    for (int distance = 1;distance < img->tracks;distance++) {
        for (int side = -1;side <= 1;side += 2) {
            int t = img->dirTrack + side * distance;
            if (t < 1 || t > img->tracks || _IsDirectoryTrack(img,t)) continue;
            int s = _FreeOnTrack(img,t);
            if (s >= 0) {
                *track = t;*sector = s;
                return _SetSector(img,t,s,true);
            }
        }
    }
    return false;
}

// *******************************************************************************************
//
//                                      The directory
//
// *******************************************************************************************

/**
 * @brief      Start reading the directory.
 */
/**
 * @brief      Start reading the directory.
 *
 * @param[in]  img  The image
 * @param      pos  Set to before the first slot
 *
 * @return     false if it can't be read
 */
bool IMGDirectoryStart(IMAGE *img,IMGDIRPOS *pos) {
    uint8_t data[256];
    // The header says where the first sector is.
    if (!IMGRead(img,img->dirTrack,0,data)) return false;
    pos->track = data[0];pos->sector = data[1];
    pos->index = -1;pos->count = 0;
    return pos->track != 0;
}

/**
 * @brief      The next directory slot, used or not.
 *
 * @param      entry  Its 32 bytes (0-1 are the link, in the first of a sector)
 *
 * @return     false at the end.
 */
/**
 * @brief      The next directory slot, used or not.
 *
 * @param[in]  img    The image
 * @param      pos    Where it has got to, moved on
 * @param      entry  Its 32 bytes. (0 and 1 aren't the file's : in a sector's first slot, they
 *                    are the link to the next sector.)
 *
 * @return     false at the end
 */
bool IMGDirectoryNext(IMAGE *img,IMGDIRPOS *pos,uint8_t *entry) {
    uint8_t data[256];
    if (pos->track == 0) return false;
    if (++pos->index == 8) {                                                        // On to the next sector
        if (!IMGRead(img,pos->track,pos->sector,data)) return false;
        if (data[0] == 0 || ++pos->count > 100) { pos->track = 0;return false; }    // (A loop : stop.)
        pos->track = data[0];pos->sector = data[1];pos->index = 0;
    }
    if (!IMGRead(img,pos->track,pos->sector,data)) return false;
    memcpy(entry,data + pos->index * 32,32);
    return true;
}

/**
 * @brief      Change a directory slot (the one IMGDirectoryNext() gave last).
 */
/**
 * @brief      Change a directory slot : the one IMGDirectoryNext() gave last.
 *
 * @param[in]  img    The image
 * @param[in]  pos    Where it is
 * @param[in]  entry  Its 32 bytes
 *
 * @return     false if it can't be written
 */
bool IMGDirectoryUpdate(IMAGE *img,IMGDIRPOS *pos,const uint8_t *entry) {
    uint8_t data[256];
    if (pos->track == 0 || !IMGRead(img,pos->track,pos->sector,data)) return false;
    memcpy(data + pos->index * 32 + 2,entry + 2,30);                                // (Not the link.)
    return IMGWrite(img,pos->track,pos->sector,data);
}

/**
 * @brief      A free directory slot, adding a sector to the directory if they are all
 *             used. pos is left on it.
 */
/**
 * @brief      Find a directory slot for a new file, adding a sector to the directory if they
 *             are all used.
 *
 * @param[in]  img  The image
 * @param      pos  Set to it
 *
 * @return     false if there is no room
 */
bool IMGDirectoryFree(IMAGE *img,IMGDIRPOS *pos) {
    uint8_t entry[32],data[256];
    int lastT = 0,lastS = 0;
    if (!IMGDirectoryStart(img,pos)) return false;
    // Look for one not used, keeping the last sector there was.
    while (IMGDirectoryNext(img,pos,entry)) {
        if (entry[2] == 0) return true;
        lastT = pos->track;lastS = pos->sector;
    }
    // None : another sector for the directory.
    int t,s;
    if (lastT == 0 || !IMGAllocate(img,true,&t,&s)) return false;
    if (!IMGRead(img,lastT,lastS,data)) return false;                               // Link the last to it,
    data[0] = t;data[1] = s;
    if (!IMGWrite(img,lastT,lastS,data)) return false;
    memset(data,0,256);data[1] = 0xFF;                                              // which is empty.
    if (!IMGWrite(img,t,s,data)) return false;
    pos->track = t;pos->sector = s;pos->index = 0;
    return true;
}

/**
 * @brief      Free a file's sectors.
 */
/**
 * @brief      Free a file's sectors, by following its chain.
 *
 * @param[in]  img     The image
 * @param[in]  track   The first one's track ; 0 for none
 * @param[in]  sector  and sector
 */
void IMGFreeChain(IMAGE *img,int track,int sector) {
    uint8_t data[256];
    // (The count stops a damaged disk's chain that goes round.)
    for (int n = 0;track != 0 && n < 4000;n++) {
        if (!IMGRead(img,track,sector,data)) return;
        IMGFreeSector(img,track,sector);
        track = data[0];sector = data[1];
    }
}

// *******************************************************************************************
//
//                                  Formatting and validating
//
// *******************************************************************************************

/**
 * @brief      Make the block map say everything is free but the directory tracks' own
 *             sectors : the header, the maps, and the first directory sector.
 */
/**
 * @brief      Make the block map say everything is free, but for the sectors the directory
 *             tracks need : the header, the maps, and the directory's first.
 *
 * @param[in]  img  The image
 *
 * @return     false if it can't be written
 */
static bool _ClearMap(IMAGE *img) {
    uint8_t data[256];
    for (int t = 1;t <= img->tracks;t++) {
        int ct,cs,co,mt,ms,mo,sectors = IMGSectors(img,t);
        if (!_BamPlace(img,t,&ct,&cs,&co,&mt,&ms,&mo)) continue;
        if (!IMGRead(img,mt,ms,data)) return false;
        // A bit for each sector the track has, and 0 for those it hasn't.
        for (int b = 0;b < (img->type == IMG_D81 ? 5 : 3);b++) {
            int left = sectors - b * 8;
            data[mo + b] = left >= 8 ? 0xFF : (left > 0 ? (1 << left) - 1 : 0);
        }
        // The count, which may be in another sector.
        if (!IMGWrite(img,mt,ms,data) || !IMGRead(img,ct,cs,data)) return false;
        data[co] = sectors;
        if (!IMGWrite(img,ct,cs,data)) return false;
    }
    // Then those that are used.
    bool ok = _SetSector(img,img->dirTrack,0,true) && _SetSector(img,img->dirTrack,1,true);
    if (img->type == IMG_D81) ok = ok && _SetSector(img,40,2,true) && _SetSector(img,40,3,true);
    if (img->type == IMG_D71) for (int s = 0;s < 19;s++) ok = ok && _SetSector(img,53,s,true);
    return ok;
}

/**
 * @brief      Format it : an empty directory, with a new name.
 *
 * @param      img         The image
 * @param[in]  name        The disk's name (PETSCII), up to 16
 * @param[in]  nameLength  Its length
 * @param[in]  id          Two characters, or NULL to keep the old ones
 */
/**
 * @brief      Format a disk : an empty directory, with a new name.
 *
 * @param[in]  img         The image
 * @param[in]  name        The disk's name (PETSCII), up to 16
 * @param[in]  nameLength  Its length
 * @param[in]  id          Two characters, or NULL to keep the old ones
 *
 * @return     false if it can't be written
 */
bool IMGFormat(IMAGE *img,const uint8_t *name,int nameLength,const uint8_t *id) {
    int t,s,nameAt,idAt;
    uint8_t header[256],data[256];
    _HeaderPlace(img,&t,&s,&nameAt,&idAt);
    if (!IMGRead(img,t,s,header)) return false;
    // The id is kept if there isn't a new one.
    uint8_t keep[2] = { header[idAt],header[idAt + 1] };
    if (id != NULL) { keep[0] = id[0];keep[1] = id[1]; }
    // The header : where the directory starts, the DOS's version, the name and the id.
    bool d81 = (img->type == IMG_D81);
    memset(header,0,256);
    header[0] = t;header[1] = d81 ? 3 : 1;header[2] = d81 ? 'D' : 'A';
    // ($80 : both sides are used.)
    if (img->type == IMG_D71) header[3] = 0x80;
    // Shifted spaces from the name to the end of the DOS type.
    memset(header + nameAt,0xA0,d81 ? 0x19 : 0x1B);
    memcpy(header + nameAt,name,nameLength > 16 ? 16 : nameLength);
    memcpy(header + idAt,keep,2);
    memcpy(header + idAt + 3,d81 ? "3D" : "2A",2);
    if (!IMGWrite(img,t,s,header)) return false;
    if (d81) {
        for (int n = 1;n <= 2;n++) {                                                // The two block maps
            memset(data,0,256);
            data[0] = (n == 1) ? 40 : 0;data[1] = (n == 1) ? 2 : 0xFF;
            data[2] = 'D';data[3] = 0xBB;data[4] = keep[0];data[5] = keep[1];data[6] = 0xC0;
            if (!IMGWrite(img,40,n,data)) return false;
        }
    }
    // The first sector of the directory : nothing follows it, and all its slots are empty.
    memset(data,0,256);
    if (img->type == IMG_D71 && !IMGWrite(img,53,0,data)) return false;
    data[1] = 0xFF;
    return IMGWrite(img,t,d81 ? 3 : 1,data) && _ClearMap(img);
}

/**
 * @brief      Validate (COLLECT) : work the block map out again from the files, and scratch
 *             those that weren't closed.
 */
/**
 * @brief      Validate (COLLECT) : work the block map out again from the files, and scratch
 *             those that weren't closed.
 *
 * @param[in]  img  The image
 *
 * @return     false if it can't be
 */
bool IMGValidate(IMAGE *img) {
    IMGDIRPOS pos;
    uint8_t entry[32],data[256];
    if (!_ClearMap(img)) return false;
    int track = img->dirTrack,sector = (img->type == IMG_D81) ? 3 : 1;              // The directory's own chain
    for (int n = 0;track != 0 && n < 100;n++) {
        if (!IMGRead(img,track,sector,data) || !_SetSector(img,track,sector,true)) return false;
        track = data[0];sector = data[1];
    }
    // Then each file's.
    if (!IMGDirectoryStart(img,&pos)) return true;
    while (IMGDirectoryNext(img,&pos,entry)) {
        if (entry[2] == 0) continue;
        // Never closed, so its chain can't be trusted.
        if (!(entry[2] & 0x80)) {
            entry[2] = 0;
            IMGDirectoryUpdate(img,&pos,entry);
            continue;
        }
        for (int chain = 0;chain < 2;chain++) {                                     // The file, and a REL's side sectors
            track = entry[chain ? 0x15 : 3];sector = entry[chain ? 0x16 : 4];
            if (chain && (entry[2] & 7) != 4) break;
            for (int n = 0;track != 0 && n < 4000;n++) {
                if (!IMGRead(img,track,sector,data) || !_SetSector(img,track,sector,true)) break;
                track = data[0];sector = data[1];
            }
        }
    }
    return true;
}
