// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      platform_pc.h
//      Purpose :   The PC's parts : what they share with each other (SDL3)
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#ifdef PLATFORM_PC

#include <SDL3/SDL.h>

// From the command line.
extern bool pcHeadless;                                                             // -headless : no window or sound
extern const char *pcStorage;                                                       // -storage : the SD card's directory

bool _PCListen(int port);                                                           // -control : the serial link on TCP

void _PCDisplayPresent(SDL_Window *window);                                         // Draw the frame buffer in the window
SDL_Window *_PCDisplayWindow(void);                                                 // The window, or NULL
void _PCInputEvent(SDL_Event *event);                                               // A keyboard or gamepad event

#endif
