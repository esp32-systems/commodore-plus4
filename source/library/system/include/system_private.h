// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      system_private.h
//      Purpose :   The system : between its shared and its board or PC parts
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

// The board's has ESP-IDF's own log to stop too.
void _SYSLoggingChanged(bool on);                                                   // The log is going on or off
