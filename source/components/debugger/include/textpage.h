// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      textpage.h
//      Purpose :   A page of text over the picture, for the menu and the debugger
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The page is made as text each time, then TXTShow() draws the characters that aren't as
//      they were, in the kernal's own characters. There is one page : the menu or the debugger
//      has it, never both.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>

#define TXT_COLUMNS     (80)                                                        // The most there can be : the display,
#define TXT_ROWS        (45)                                                        // at a scale of 2

typedef enum { TXT_INK,TXT_TITLE,TXT_CHOSEN,TXT_HELP,TXT_WARNING,
               TXT_NAME,TXT_VALUE,TXT_HERE,TXT_BREAK,TXT_STYLES } TXTSTYLE;

void TXTInitialise(const uint8_t *characters);                                      // The kernal's lower case set
void TXTOpen(int columns,int rows,int scale);                                       // A new page, in the display's middle
void TXTClear(void);                                                                // Spaces
void TXTPut(int row,int column,int width,TXTSTYLE s,const char *what);              // Text, filling a width
void TXTPrint(int row,int column,int width,TXTSTYLE s,const char *format,...);      // The same, as printf()
void TXTFields(int row,int column,int width,const char *format,...);                 // Names and values in turn, with tabs between
void TXTShow(void);                                                                 // Draw what has changed
const char *TXTLine(int row);                                                       // A row, for the tests ; NULL past the last
