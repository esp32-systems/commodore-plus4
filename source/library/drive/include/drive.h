// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      drive.h
//      Purpose :   The disk drives, units 8 to 11
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Each unit is an SD2IEC : a drive that is in a directory on the storage, or in a disk
//      image of one of several kinds of drive (.d64 1541, .d71 1571, .d81 1581). The kernal's
//      serial routines are trapped and done a byte at a time ; the fast loaders it knows
//      (fastload.c) are done on the bus's lines.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>

#define DRV_UNITS       (4)                                                         // Units 8 to 11

void DRVReset(void);                                                                // The machine has been reset
bool DRVInsert(int drive,const char *path);                                         // Drive 0-3 : an image or directory (NULL
                                                                                    // the top) ; false if it can't be
const char *DRVDisk(int drive);                                                     // Where it is (a directory ends with /)

//
//      The kernal's serial routines, done at once : false if the drive isn't done this way,
//      so the routine should run. status is bits to set in ST ($90).
//
bool DRVTrapping(void);                                                             // Is the device on the bus one of these ?
bool DRVAttention(uint8_t byte,uint8_t *status);                                    // A byte sent with ATN low
bool DRVSend(uint8_t byte,uint8_t *status);
bool DRVReceive(uint8_t *byte,uint8_t *status);

//
//      The bus's lines, for the fast loaders : true is low. now is in fast clock cycles.
//
void DRVBusWrite(bool atn,bool clock,bool data,uint64_t now);                       // What the computer pulls low
void DRVBusRead(bool *clock,bool *data,uint64_t now);                               // What the drive does
bool DRVFastLoading(void);                                                          // One is running

//
//      Swap lists (.lst : the names of disk images, a line each).
//
bool DRVSwap(int drive,int step);                                                   // The next (1) or last (-1) disk in
                                                                                    // the list ; false if there isn't one
