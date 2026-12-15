// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      sound.h
//      Purpose :   Sound : a source of 16 bit stereo samples, played at 48kHz
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The source is called as the output needs samples, from another task (the board's
//      second core, or SDL's audio thread), so it must only use what is safe there. The
//      board's output (the 3.5mm jack) is mono : left and right are mixed.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>

typedef void (*SNDSOURCE)(int16_t *stereo,int frames);                              // Fill frames pairs : left, right

void SNDInitialise(void);                                                           // Start it, silent
void SNDSetSource(SNDSOURCE source);                                                // NULL : silence
int SNDSampleRate(void);                                                            // Samples a second
void SNDSetVolume(int volume);                                                      // 0 to 100
