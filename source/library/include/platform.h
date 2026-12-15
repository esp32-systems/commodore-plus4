// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      platform.h
//      Purpose :   The platform : everything an application uses of the board or the PC
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The same interface on both : the ESP32-P4-PC board (ESP-IDF) and the PC (SDL3). An
//      application is a function, AppMain(), which the platform calls once it has started.
//      Each part is started by its own xxxInitialise(), which can be called more than once.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "system.h"                                                                 // Log, clock, arguments, serial link
#include "display.h"                                                                // The 1280 x 720 frame buffer
#include "input.h"                                                                  // Keyboard and gamepads
#include "sound.h"                                                                  // Stereo sound output
#include "storage.h"                                                                // Files on the SD card
