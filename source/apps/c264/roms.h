// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      roms.h
//      Purpose :   The ROMs, built in (roms.c is made from source/roms by bin2c.py)
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>

extern const uint8_t rom_kernalPAL[],rom_kernalNTSC[],rom_basic[],rom_3plus1lo[],rom_3plus1hi[];
