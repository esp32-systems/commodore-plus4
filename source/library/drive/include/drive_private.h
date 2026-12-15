// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      drive_private.h
//      Purpose :   Between the drives (drive.c) and their fast loaders (fastload.c)
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>

//
//      The drive's commands tell the fast loaders what they have been sent.
//
void _DRVFastReset(void);                                                           // Forget any loader
void _DRVFastMemory(uint16_t address,const uint8_t *data,int count);                // M-W : code sent to the drive
bool _DRVFastExecute(int drive,uint16_t address);                                   // M-E : true if the loader is known

//
//      The loaders get their files from the drive.
//
bool _DRVFastOpen(int drive,const uint8_t *name,int length);                        // A file for a loader (wildcards),
bool _DRVFastReopen(int drive);                                                     // the file last opened, again,
int _DRVFastByte(int drive,bool *last);                                             // and its bytes, -1 after the last
