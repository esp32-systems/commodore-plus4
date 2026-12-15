// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      image.h
//      Purpose :   Commodore disk images as file systems (image.c), used by the drives
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>

// The longest path of an image.
#define IMG_PATH_SIZE   (512)

// The kinds : a 1541's disk, a 1571's and a 1581's.
#define IMG_D64         (1)
#define IMG_D71         (2)
#define IMG_D81         (3)

// An image : what IMGOpen() found out about it. The file isn't kept open in here.
typedef struct {
    char path[IMG_PATH_SIZE];                                                       // The file, on the storage
    int type;                                                                       // IMG_xxx
    int tracks;
    int dirTrack;                                                                   // 18, or 40
} IMAGE;

typedef struct {                                                                    // A place in the directory
    int track,sector,index;                                                         // (index 0-7 in the sector)
    int count;                                                                      // Sectors read : stops a loop
} IMGDIRPOS;

//
//      Opening. IMGRelease() is for the end of each transfer, so the file isn't left open.
//
bool IMGOpen(IMAGE *img,const char *path);
void IMGRelease(void);
int IMGSectors(IMAGE *img,int track);
//
//      Sectors, and what is in the header.
//
bool IMGRead(IMAGE *img,int track,int sector,uint8_t *data);
bool IMGWrite(IMAGE *img,int track,int sector,const uint8_t *data);
bool IMGHeader(IMAGE *img,uint8_t *name,uint8_t *id);
int IMGBlocksFree(IMAGE *img);
//
//      The block map. IMGAllocate() finds a free sector near the directory ; a file's chain can be
//      freed all at once.
//
bool IMGAllocate(IMAGE *img,bool directory,int *track,int *sector);
bool IMGFreeSector(IMAGE *img,int track,int sector);
void IMGFreeChain(IMAGE *img,int track,int sector);
//
//      The directory : start, then each slot in turn. One can be changed, or a free one found.
//
bool IMGDirectoryStart(IMAGE *img,IMGDIRPOS *pos);
bool IMGDirectoryNext(IMAGE *img,IMGDIRPOS *pos,uint8_t *entry);
bool IMGDirectoryUpdate(IMAGE *img,IMGDIRPOS *pos,const uint8_t *entry);
bool IMGDirectoryFree(IMAGE *img,IMGDIRPOS *pos);
//
//      The whole disk : format it, or work its block map out again.
//
bool IMGFormat(IMAGE *img,const uint8_t *name,int nameLength,const uint8_t *id);
bool IMGValidate(IMAGE *img);
bool IMGAllocateSector(IMAGE *img,int track,int sector);
