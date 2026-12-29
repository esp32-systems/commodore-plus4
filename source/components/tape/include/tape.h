// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      tape.h
//      Purpose :   The datasette (a 1531), playing .tap files
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>

// The tape, and the buttons.
bool TAPInsert(const char *name);                                                   // Put a tape in (stopped, at its start) ;
                                                                                    // false if it isn't one. NULL : none
const char *TAPName(void);                                                          // "" if there is none
void TAPPlay(bool pressed);                                                         // PLAY, or STOP
void TAPRewind(void);
int TAPPosition(void);                                                              // Percent played
void TAPSetFast(int on);                                                            // As fast as it can be (the usual), or as a real one
int TAPGetFast(void);
bool TAPIsWanted(void);                                                             // It is turning, and a program is reading it
void TAPFrame(void);                                                                // After each frame, for that
bool TAPTurning(void);                                                              // PLAY is pressed and the motor is on
void TAPReset(void);                                                                // The machine has been powered on

//
//      From the machine : times are fast clock cycles since power on.
//
bool TAPPlayPressed(void);                                                          // $FD10 bit 2 : low if so
void TAPMotor(bool on,uint64_t now);                                                // $01 bit 3
bool TAPRead(uint64_t now);                                                         // $01 bit 4

int TAPReadBlock(uint8_t *to,int most,int wanted);                                  // The kernal's next block, at once
int TAPShortWave(void);                                                             // How long its short waves were
uint32_t TAPToNextFall(uint64_t now);                                               // Go on to where the line next falls, at once.
                                                                                    // How long this wave was, or 0 at the end

uint64_t MCHTime(void);                                                             // (From the machine : the time now.)
