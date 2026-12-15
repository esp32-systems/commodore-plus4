// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      board_private.h
//      Purpose :   The board's parts : what they share with each other
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#ifdef PLATFORM_BOARD

//
//      The board's I2C bus (port 1, SDA GPIO7, SCL GPIO8), which the LT8912B (HDMI) and
//      the ES8311 (sound) are on. Made the first time it is wanted.
//
void *_BoardI2CBus(void);                                                           // An i2c_master_bus_handle_t

//
//      The second core runs the board's own work (USB, sound) : the application has the
//      first.
//
#define BOARD_SERVICE_CORE  (1)

#endif
