// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      display.h
//      Purpose :   The display : a 1280 x 720 frame buffer, 3 bytes a pixel, shown at 60Hz
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      On the board it is the HDMI output ; on the PC, a window it is scaled to fit. Each
//      pixel is blue, green, red, in that order. Colours are given as $RRGGBB.
//
//      There are two ways to draw :
//
//      -   Straight into the frame buffer, then DSPFlush() the lines changed (on the board
//          they are in PSRAM, through the cache).
//      -   A line at a time, top to bottom, for the emulated screen : DSPLineBuffer() gives
//          a line in fast memory to draw in, and DSPLineOutput() says where it goes, on one
//          or more display lines. DSPLineEnd() at the end of a frame. On the board lines
//          are collected in bands of a few lines, each copied to the frame buffer by DMA,
//          and only if it has changed since the last frame.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>

#define DSP_WIDTH           (1280)
#define DSP_HEIGHT          (720)
#define DSP_BYTES           (3)                                                     // Bytes a pixel : blue, green, red
#define DSP_STRIDE          (DSP_WIDTH * DSP_BYTES)                                 // Bytes a line
#define DSP_MAX_REPEAT      (3)                                                     // Display lines a line can fill

void DSPInitialise(void);                                                           // Start it, black

uint8_t *DSPFrameBuffer(void);                                                      // After any lines queued are done
void DSPFlush(int y,int lines);                                                     // Show lines written
void DSPFill(int x,int y,int width,int height,uint32_t rgb);                        // A rectangle, clipped, flushed

uint8_t *DSPLineBuffer(void);                                                       // A whole line to fill (DSP_STRIDE)
void DSPLineOutput(uint8_t *line,int y,int repeat);                                 // It goes on lines y .. y+repeat-1
void DSPLineEnd(void);                                                              // The frame's lines are done
