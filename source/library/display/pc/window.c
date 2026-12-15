// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      window.c
//      Purpose :   The display on the PC : the frame buffer, drawn scaled in a window
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "platform.h"
#include "platform_pc.h"

// The makefile gives the application's name.
#ifndef APPNAME
#define APPNAME "application"
#endif

static uint8_t *frameBuffer = NULL;
static SDL_Surface *frameSurface = NULL;                                            // The frame buffer, as SDL sees it
static SDL_Window *window = NULL;

/**
 * @brief      Start the display : the frame buffer, black, and (unless headless) a window
 *             the size of the board's display, which can be resized.
 */
void DSPInitialise(void) {
    if (frameBuffer != NULL) return;
    frameBuffer = calloc(DSP_STRIDE * DSP_HEIGHT,1);
    // SDL is given the same memory, so nothing need be copied.
    frameSurface = SDL_CreateSurfaceFrom(DSP_WIDTH,DSP_HEIGHT,SDL_PIXELFORMAT_BGR24,frameBuffer,DSP_STRIDE);
    if (pcHeadless) return;
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        printf("SDL video : %s\n",SDL_GetError());
        exit(1);
    }
    window = SDL_CreateWindow(APPNAME,DSP_WIDTH,DSP_HEIGHT,SDL_WINDOW_RESIZABLE);
    if (window == NULL) {
        printf("SDL window : %s\n",SDL_GetError());
        exit(1);
    }
}

/**
 * @return     The window, or NULL if there isn't one.
 */
SDL_Window *_PCDisplayWindow(void) {
    return window;
}

/**
 * @brief      Draw the frame buffer in the window, scaled to fill it.
 *
 * @param      w     The window
 */
void _PCDisplayPresent(SDL_Window *w) {
    SDL_Surface *surface = SDL_GetWindowSurface(w);                                 // (It changes when resized.)
    if (surface == NULL) return;
    SDL_BlitSurfaceScaled(frameSurface,NULL,surface,NULL,SDL_SCALEMODE_LINEAR);
    SDL_UpdateWindowSurface(w);
}

/**
 * @brief      The frame buffer, to draw straight into.
 *
 * @return     Its first byte : DSP_STRIDE bytes a line
 */
uint8_t *DSPFrameBuffer(void) {
    return frameBuffer;
}

/**
 * @brief      Lines written are drawn with the rest at the next frame : nothing to do.
 */
void DSPFlush(int y,int lines) {
}

/**
 * @return     A line to fill : on the PC there is no DMA, so it is always the same one.
 */
uint8_t *DSPLineBuffer(void) {
    static uint8_t line[DSP_STRIDE];
    return line;
}

/**
 * @brief      Copy a line to the frame buffer, on one or more lines.
 *
 * @param      line    From DSPLineBuffer()
 * @param[in]  y       The first line
 * @param[in]  repeat  How many lines (up to DSP_MAX_REPEAT)
 */
void DSPLineOutput(uint8_t *line,int y,int repeat) {
    for (int r = 0;r < repeat;r++) {
        if (y + r >= 0 && y + r < DSP_HEIGHT) memcpy(frameBuffer + (y + r) * DSP_STRIDE,line,DSP_STRIDE);
    }
}

/**
 * @brief      The frame's lines are done : on the PC they are already in the frame buffer.
 */
void DSPLineEnd(void) {
}
