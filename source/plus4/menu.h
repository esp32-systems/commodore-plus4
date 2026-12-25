// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      menu.h
//      Purpose :   The menu, and the settings
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>

#define MEN_COLUMNS     (44)
#define MEN_ROWS        (27)

bool MENKey(uint8_t code,uint8_t modifiers);                                        // One has gone down : true if it is the menu's
bool MENUpdate(void);                                                               // Call it all the time : true if it is open
bool MENIsOpen(void);
int MENGetSelected(void);                                                           // For control.py : the row,
const char *MENGetText(int row);                                                    // and what each shows

void SETLoad(void);                                                                 // Before the command line's options
bool SETSave(void);
void SETForget(void);                                                               // -noconfig : never read or write them
int SETGetVolume(void);
void SETSetVolume(int percent);
