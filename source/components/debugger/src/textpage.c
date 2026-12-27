// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      textpage.c
//      Purpose :   A page of text over the picture, for the menu and the debugger
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include "display_module.h"
#include "textpage.h"

static const uint32_t colours[TXT_STYLES][2] = {                                    // Ink and paper
    { 0xFFFFFF,0x102050 },{ 0xFFD040,0x102050 },{ 0x102050,0xFFFFFF },{ 0x90A8E0,0x102050 },{ 0xFF9080,0x102050 },
    { 0x00FF00,0x102050 },{ 0x00FFFF,0x102050 },{ 0xFFFF00,0x102050 },{ 0x00FF00,0xFF0000 } };  // The debugger's, as in the other systems

static const uint8_t *font;                                                         // 8 bytes a character
static int columns = 0,rows = 0,scale = 1;                                          // The page now ; display pixels a pixel
static int left,top;                                                                // Its corner

// The page, and as it was last drawn. Only what is different is drawn, so moving the menu's bar draws
// two lines, not the whole box.
static char text[TXT_ROWS][TXT_COLUMNS + 1],shown[TXT_ROWS][TXT_COLUMNS + 1];
static uint8_t style[TXT_ROWS][TXT_COLUMNS],shownStyle[TXT_ROWS][TXT_COLUMNS];

/**
 * @brief      Set the characters to draw with.
 *
 * @param[in]  characters  The kernal's lower case set, 8 bytes each, in screen code order
 */
void TXTInitialise(const uint8_t *characters) {
    font = characters;
}

/**
 * @brief      Start a page. All of it is drawn at the first TXTShow().
 *
 * @param[in]  c  Its columns
 * @param[in]  r  and rows
 * @param[in]  s  Display pixels to each of a character's
 */
void TXTOpen(int c,int r,int s) {
    columns = (c > TXT_COLUMNS) ? TXT_COLUMNS : c;
    rows = (r > TXT_ROWS) ? TXT_ROWS : r;
    scale = s;
    left = (DSP_WIDTH - columns * 8 * scale) / 2;
    top = (DSP_HEIGHT - rows * 8 * scale) / 2;
    memset(shown,0,sizeof(shown));                                                  // (A 0 is no character, so is drawn.)
    TXTClear();
}

/**
 * @brief      Clear the page, to make it again. Nothing is drawn.
 */
void TXTClear(void) {
    for (int row = 0;row < rows;row++) TXTPut(row,0,columns,TXT_INK,"");
}

/**
 * @brief      A character's 8 bytes in the kernal's lower case set.
 */
static const uint8_t *_Glyph(char c) {
    // The kernal's characters are in screen code order, so letters start at 1, and capitals are
    // where ASCII has them.
    int code = 0x3F;                                                                // (? if it hasn't got it.)
    if (c >= 'a' && c <= 'z') code = c - 'a' + 1;
    else if (c >= ' ' && c <= 'Z') code = (c == '@') ? 0 : c;
    else if (c == '[' || c == ']') code = c - 0x40;
    // Those that PETSCII hasn't got are shown as the nearest there is.
    else if (c == '_') code = 0x64;
    else if (c == '`') code = 0x27;
    else if (c == '{') code = '(';
    else if (c == '}') code = ')';
    else if (c == '~') code = '-';
    return font + code * 8;
}

/**
 * @brief      Put text on the page, filling a width. What doesn't fit is left off.
 *
 * @param[in]  row     The row
 * @param[in]  column  and column
 * @param[in]  width   How wide to fill
 * @param[in]  s       Its style
 * @param[in]  what    The text
 */
void TXTPut(int row,int column,int width,TXTSTYLE s,const char *what) {
    if (row < 0 || row >= rows) return;
    for (int i = 0;i < width && column + i < columns;i++) {
        // The text, then spaces to the width.
        text[row][column + i] = (*what != '\0') ? *what++ : ' ';
        style[row][column + i] = s;
    }
}

/**
 * @brief      Put text on the page, as printf() makes it.
 *
 * @param[in]  row     The row
 * @param[in]  column  and column
 * @param[in]  width   How wide to fill
 * @param[in]  s       Its style
 * @param[in]  format  As printf()'s
 */
void TXTPrint(int row,int column,int width,TXTSTYLE s,const char *format,...) {
    char buffer[256];
    va_list arguments;
    va_start(arguments,format);
    vsnprintf(buffer,sizeof(buffer),format,arguments);
    va_end(arguments);
    TXTPut(row,column,width,s,buffer);
}

/**
 * @brief      Put names (green) and values (cyan) on the page, as printf() makes them. The first is a name, and a tab changes to the
 *             other. The spaces between are in it.
 */
void TXTFields(int row,int column,int width,const char *format,...) {
    char buffer[256],*from = buffer;
    TXTSTYLE s = TXT_NAME;
    va_list arguments;
    va_start(arguments,format);
    vsnprintf(buffer,sizeof(buffer),format,arguments);
    va_end(arguments);
    while (from != NULL && width > 0) {
        char *tab = strchr(from,'\t');
        if (tab != NULL) *tab++ = '\0';
        const int length = strlen(from);
        TXTPut(row,column,(tab == NULL || length > width) ? width : length,s,from);
        column += length;width -= length;from = tab;
        s = (s == TXT_NAME) ? TXT_VALUE : TXT_NAME;
    }
}

/**
 * @brief      Draw the characters that have changed.
 */
void TXTShow(void) {
    const int cell = 8 * scale;
    uint8_t *screen = NULL;
    for (int row = 0;row < rows;row++) {
        // Most rows are the same.
        if (memcmp(text[row],shown[row],columns) == 0 && memcmp(style[row],shownStyle[row],columns) == 0) continue;
        // (Only asked for if something is to be drawn.)
        if (screen == NULL) screen = DSPGetFrameBuffer();
        int y = top + row * cell;
        for (int c = 0;c < columns;c++) {
            if (text[row][c] == shown[row][c] && style[row][c] == shownStyle[row][c]) continue;
            const uint8_t *glyph = _Glyph(text[row][c]);
            const uint32_t *colour = colours[style[row][c]];
            // Each of its pixels is a square of scale by scale.
            for (int py = 0;py < cell;py++) {
                uint8_t *p = screen + (y + py) * DSP_STRIDE + (left + c * cell) * DSP_BYTES_PER_PIXEL;
                for (int px = 0;px < cell;px++) {
                    uint32_t rgb = colour[(glyph[py / scale] & (0x80 >> (px / scale))) ? 0 : 1];
                    *p++ = rgb & 0xFF;*p++ = (rgb >> 8) & 0xFF;*p++ = rgb >> 16;
                }
            }
        }
        memcpy(shown[row],text[row],columns);memcpy(shownStyle[row],style[row],columns);
        // The board's display only sees what is sent to it from the cache.
        DSPFlush(y,cell);
    }
}

/**
 * @brief      A row of the page as text, for the tests.
 *
 * @param[in]  row  From 0
 *
 * @return     It, or NULL if there isn't one
 */
const char *TXTLine(int row) {
    if (row < 0 || row >= rows) return NULL;
    text[row][columns] = '\0';
    return text[row];
}
