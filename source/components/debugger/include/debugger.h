// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      debugger.h
//      Purpose :   The debugger (F10) : stop the machine, look at it, and step through it
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      DBGUpdate() is called once a frame. While the machine is stopped it returns true, and
//      the debugger's page is on the display. When MCHFrame() stops at a breakpoint, call
//      DBGStop(). Control from the PC stops and starts the machine here too.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>

void DBGStop(const char *why);                                                      // Stop, and say why
void DBGRun(void);                                                                  // Go on
void DBGStep(void);                                                                 // One instruction (if stopped)
bool DBGStopped(void);
bool DBGUpdate(void);                                                               // All the time : true if stopped
bool DBGKey(uint8_t code,uint8_t modifiers);                                        // One has gone down : true if it is the debugger's
void DBGSetBreakpoint(int address);                                                 // -1 for none
int DBGBreakpoint(void);
const char *DBGLine(int row);                                                       // Its page's text, for the tests ; NULL
                                                                                    //> after the last, or if not stopped
