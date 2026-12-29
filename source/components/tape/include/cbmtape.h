// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cbmtape.h
//      Purpose :   Reading the KERNAL's blocks from a tape. See cbmtape.c.
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>

typedef struct {
    int32_t (*next)(void);                                                          // The next whole wave's length, 0 at the end
    long (*tell)(void);                                                             // Where the tape is
    void (*seek)(long at);                                                          // Back there
    int medium,longer,longest;                                                      // The least that is medium, long, and neither, as percent of short
} CBMTAPE;

int CBTReadBlock(const CBMTAPE *t,uint8_t *to,int most);
int32_t CBTShortWave(void);                                                         // How long a short one was, in the last block
