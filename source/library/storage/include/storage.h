// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      storage.h
//      Purpose :   Storage : files and directories on the SD card
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      On the board, the microSD card ; on the PC, a directory standing in for it (-storage,
//      or the current directory). Names are relative to the top of the card, with / between
//      directories ("games/elite.d64") ; a / at the start is ignored.
//      On the PC a name starting with ! is a path of the host's ("!/home/me/game.d64"), for files
//      given on the command line.
//
//      Files are the C library's FILE, so fread() and the rest work on them.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>

#define STG_MAX_NAME        (256)                                                   // Longest name in a directory
#define STG_MAX_PATH        (512)                                                   // Longest path

typedef struct _stgentry {                                                          // A directory entry
    char        name[STG_MAX_NAME];
    bool        isDirectory;
    uint32_t    size;                                                               // Bytes (files)
} STGENTRY;

typedef struct _stgdirectory STGDIRECTORY;                                          // An open directory

// The card, files, then directories.
void STGInitialise(void);                                                           // Mount the card
bool STGAvailable(void);                                                            // Is there a card ?

FILE *STGOpen(const char *name,const char *mode);                                   // As fopen() ; NULL if it can't be
bool STGExists(const char *name,STGENTRY *entry);                                   // entry (if not NULL) is filled in
bool STGDelete(const char *name);
bool STGRename(const char *oldName,const char *newName);
bool STGMakeDirectory(const char *name);
bool STGRemoveDirectory(const char *name);                                          // It must be empty

STGDIRECTORY *STGOpenDirectory(const char *name);                                   // "" is the top ; NULL if it can't be
bool STGReadDirectory(STGDIRECTORY *directory,STGENTRY *entry);                      // false at the end ; not . or ..
void STGCloseDirectory(STGDIRECTORY *directory);

const char *STGPath(const char *name,char *path);                                   // The host's path (STG_MAX_PATH)
