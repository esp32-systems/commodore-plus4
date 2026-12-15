// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      control.h
//      Purpose :   Control of the emulator from the PC, over the serial link
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdbool.h>

void CTLUpdate(void);                                                               // Do what has been asked. Between frames,
                                                                                    //> as often as there is time
