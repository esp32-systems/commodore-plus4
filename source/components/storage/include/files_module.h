// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      files_module.h
//      Purpose :   Files and directories, as pointers, with small reads kept back
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The storage part's files are handles, and each read goes to the card. These read ahead a sector at a time, for
//      code that reads a byte or a line at once, and give what is most often wanted of a name. Names are from the top
//      of the storage, with or without a / at the start.
//

#pragma once

#include "storage_module.h"

#define STG_MAX_NAME        (FS_MAXFILENAMESIZE + 1)
#define STG_MAX_PATH        (FS_MAXFILENAMESIZE + 1)

typedef struct {                                                                    // A file, or a directory, there is
    char name[STG_MAX_NAME];
    bool isDirectory;
    uint32_t size;
} STGENTRY;

typedef struct _stgfile STGFILE;
typedef struct _stgdirectory STGDIRECTORY;

STGFILE *STGOpen(const char *name,const char *mode);                                // "r" "r+" "w" "a". NULL if it can't be
int STGRead(STGFILE *f,void *data,int size);                                        // How many were
int STGGetByte(STGFILE *f);                                                         // -1 at the end
bool STGGetLine(STGFILE *f,char *line,int size);                                    // Without its end ; false when there are no more
bool STGWrite(STGFILE *f,const void *data,int size);
bool STGSeek(STGFILE *f,uint32_t position);
int32_t STGSize(STGFILE *f);
bool STGClose(STGFILE *f);                                                          // false if not all of it could be written

bool STGExists(const char *name,STGENTRY *entry);                                   // entry (or NULL) is filled in
bool STGDelete(const char *name);
bool STGRename(const char *from,const char *to);
bool STGMakeDirectory(const char *name);
bool STGRemoveDirectory(const char *name);

STGDIRECTORY *STGOpenDirectory(const char *name);
bool STGReadDirectory(STGDIRECTORY *d,STGENTRY *entry);                             // false when there are no more
void STGCloseDirectory(STGDIRECTORY *d);
