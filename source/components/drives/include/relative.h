// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      relative.h
//      Purpose :   Relative files : records of one length, read and written in any order
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "image.h"

#define REL_LONGEST     (254)                                                       // A record

typedef struct _RelativeFile RELFILE;

// The DOS's numbers for what can go wrong. 0 is OK.
#define REL_CANTREAD    (20)
#define REL_CANTWRITE   (26)
#define REL_NOTPRESENT  (50)
#define REL_OVERFLOW    (51)
#define REL_TOOLARGE    (52)
#define REL_FULL        (72)

//
//      One in an image has its directory entry, which is kept up to date. One on the storage has
//      its path. A length of 0 is whatever the file has.
//
RELFILE *RELOpenImage(IMAGE *img,const IMGDIRPOS *pos,const uint8_t *entry,int length,int *error);
RELFILE *RELCreateImage(IMAGE *img,const uint8_t *name,int nameLength,int length,int *error);
RELFILE *RELOpenFile(const char *path,int length,int *error);
RELFILE *RELCreateFile(const char *path,int length,int *error);
int RELClose(RELFILE *r);

int RELLength(const RELFILE *r);
int RELPosition(RELFILE *r,int record,int place);                                   // Both from 1. REL_NOTPRESENT is a warning
int RELRead(RELFILE *r,bool *eoi);                                                  // -1 : there is no such record
int RELWrite(RELFILE *r,uint8_t byte);
int RELEndWrite(RELFILE *r);                                                        // UNLISTEN : that was the record
int RELCopy(RELFILE *from,RELFILE *to);                                             // All of its records
