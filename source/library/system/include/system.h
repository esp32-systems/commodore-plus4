// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      system.h
//      Purpose :   The system : the application, the log, time, the command line and the
//                  serial link
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

//
//      The application : called once the platform has started. On the board it should
//      never return ; on the PC, returning ends the program (SYSRunning() going false is
//      the sign to return).
//
int AppMain(void);

//
//      The log : the board's USB-C port, or the PC's standard output. A line at a time.
//
void SYSLog(const char *format,...);
void SYSFail(const char *message,const char *file,int line);                       // Logged ; the PC stops.
void SYSLogging(bool on);                                                           // Off while the serial link is in use.

#define LOG(...)        SYSLog(__VA_ARGS__)
#define ERROR(message)  SYSFail(message,__FILE__,__LINE__)

//
//      Time.
//
uint32_t SYSClock(void);                                                            // Milliseconds since start
uint64_t SYSMicroseconds(void);                                                     // Microseconds since start
void SYSWait(uint32_t ms);                                                          // Wait, calling SYSUpdate()

//
//      Keeping the platform going : SYSUpdate() should be called at least every few
//      milliseconds. On the PC it reads the keyboard and gamepads, and shows the frame
//      buffer 60 times a second. SYSRunning() is false once the PC's window is closed, or
//      SYSExit() has been called ; on the board it is always true.
//
void SYSUpdate(void);
bool SYSRunning(void);
void SYSExit(int code);                                                             // The PC's exit code (0 : success)

//
//      The command line (the PC's, after the platform's own options) : the board has none.
//
int SYSArgumentCount(void);
const char *SYSArgument(int n);                                                     // NULL if there is no n'th.

//
//      What it is running on.
//
const char *SYSPlatform(void);                                                      // "ESP32-P4" or "PC"
uint32_t SYSFreeMemory(void);                                                       // Free internal RAM (board), bytes

//
//      The serial link : the board's USB-C port, which the log shares, or on the PC a TCP
//      port (-control). Without that there is nothing to read.
//
void SYSSerialWrite(const uint8_t *data,int count);                                 // Waits for room, up to a second
int SYSSerialRead(void);                                                            // The next byte, or -1

//
//      FASTCODE(function) : on the board, the function is kept in internal RAM, for code
//      that runs very often, or while the flash is busy.
//
#ifdef PLATFORM_BOARD
#include "esp_attr.h"
#define FASTCODE(f)     IRAM_ATTR f
#else
#define FASTCODE(f)     f
#endif
