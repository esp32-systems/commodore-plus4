// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ted_draw.c
//      Purpose :   Drawing the TED's lines on the display
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      240 lines are shown, 16 before raster line 0 and 224 from it, so the 200 lines of
//      the picture (4 to 203) have the same border above and below. They are counted from
//      vertical sync, as a TV would, so a program that moves the raster doesn't move the
//      picture. Each is three display
//      lines high, and each pixel three across : the 320 pixels of the picture are 960 of
//      the display's 1280, with 53 pixels of border (159 of the display's) each side.
//
//      A line is made as colours, a byte a TED pixel, from the registers as they were when
//      it started ; then for each register changed in the line, again from where the beam
//      was when it changed (the picture starts at cycle 15, 4 pixels a cycle). The result
//      is hashed : if it is as it was at that place last frame it isn't expanded or sent
//      again, as most aren't from one frame to the next. TEDRedraw() sends them all again.
//
//      The modes, as VICE's ted-draw.c has them ($FF06 bit 6 extended colour, bit 5
//      bitmap ; $FF07 bit 4 multicolour) :
//
//      text            attribute : bits 0-6 colour, 7 flash ; 128 characters and their
//                      reverse ($FF07 bit 7 clear) or 256. The cursor at $FF0C/D.
//      multicolour     attribute bit 3 set : pairs of bits, $FF15 $FF16 $FF17 and the
//      text            attribute's colour (& $77) ; clear, one colour (& $77).
//      extended        64 characters ; the code's top bits pick the background, $FF15-8.
//      bitmap          $FF12 bits 3-5 the 8K ; 1 bits ((attribute & 7) << 4 | code >> 4),
//                      0 bits (attribute & $70 | code & 15).
//      multicolour     00 $FF15, 01 and 10 as bitmap's 1 and 0, 11 $FF16.
//      bitmap
//      the others      black.
//
//      The cursor and flashing share the frame counter's bit 4 : when it is set the
//      cursor shows, and so do flashing characters.
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include <stdlib.h>
#include <string.h>
#include "display_module.h"
#include "ted.h"
#include "ted_private.h"

// The display is 1280 wide, so there are 426 pixels of 3, with 2 over.
#define BORDER_PIXELS   (53)                                                        // TED pixels of border each side
#define LINE_PIXELS     (BORDER_PIXELS * 2 + 320)
#define LINE_WORDS      ((LINE_PIXELS + 3) / 4)
#define SCROLL_CYCLE    (18)                                                        // The last that a scroll shows in the line
#define PICTURE_CYCLE   (15)                                                        // The cycle the picture starts

static uint8_t colourBGR[128][3];                                                   // The palette, as the display wants it
static bool paletteReady = false;
// A line that is the same as it was needn't be sent again. The hash stands for it, so that the
// colours needn't be kept.
static uint32_t lineHash[TED_DISPLAY_LINES];                                        // What was sent to each line
static bool lineSent[TED_DISPLAY_LINES];
static uint8_t *picture = NULL;                                                     // TEDDrawTo()'s

/**
 * @brief      Send every line again from the next frame (something else has drawn on the
 *             display).
 */
void TEDRedraw(void) {
    for (int i = 0;i < TED_DISPLAY_LINES;i++) lineSent[i] = false;
}

/**
 * @brief      Draw in memory from now on, as the debugger has the display.
 *
 * @param      to  A copy of the display, DSP_STRIDE * DSP_HEIGHT bytes, kept up to date ;
 *                 NULL for the display again
 */
void TEDDrawTo(uint8_t *to) {
    picture = to;
}

/**
 * @brief      The line's colours as display pixels, each three wide.
 */
static void _Expand(uint8_t *out,const uint8_t *colour) {
    for (int x = 0;x < LINE_PIXELS;x++) {
        // The display's bytes are blue, green, red.
        const uint8_t *c = colourBGR[colour[x]];
        uint8_t b = c[0],g = c[1],r = c[2];
        // The same three times, written out as this is most of the work for a line.
        out[0] = b;out[1] = g;out[2] = r;
        out[3] = b;out[4] = g;out[5] = r;
        out[6] = b;out[7] = g;out[8] = r;
        out += 9;
    }
    for (int i = LINE_PIXELS * 9;i < DSP_STRIDE;i++) *out++ = 0;                    // (The 2 pixels left over.)
}

/**
 * @brief      8 pixels of two colours.
 */
static inline uint8_t *_Hires(uint8_t *p,uint8_t bits,uint8_t one,uint8_t zero) {
    for (int b = 0;b < 8;b++) {
        *p++ = (bits & 0x80) ? one : zero;
        bits <<= 1;
    }
    return p;
}

/**
 * @brief      8 pixels, 4 pairs, each picking one of four colours.
 */
static inline uint8_t *_Multi(uint8_t *p,uint8_t bits,const uint8_t *colour) {
    for (int b = 0;b < 4;b++) {
        uint8_t c = colour[bits >> 6];
        p[0] = p[1] = c;
        p += 2;bits <<= 2;
    }
    return p;
}

/**
 * @brief      The picture's 320 pixels for this line, as colours, from these registers.
 */
static void _Picture(uint8_t *p,const uint8_t *reg) {
    uint8_t background = reg[0x15] & 0x7F;
    // The three mode bits together : $40 extended, $20 bitmap, $10 multicolour.
    int mode = (reg[0x06] & 0x60) | (reg[0x07] & 0x10);
    if (ted.idle) {                                                                 // No row : nothing fetched
        uint8_t bits = MCHVideoMemory(0xFFFF,false)[0];                             // but this byte, in black
        for (int c = 0;c < 40;c++) p = _Hires(p,bits,0,background);
        return;
    }
    // Which of the character's 8 lines this is.
    int line = ted.ycounter;
    const uint8_t *attribute = ted.attributes,*code = ted.characters;
    bool characters256 = (reg[0x07] & 0x80) != 0;
    // $FF12 bit 2 : shapes from ROM or RAM.
    bool fromROM = (reg[0x12] & 0x04) != 0;
    // $FF13 has where the characters are. With 256 of them, or extended colour, it is every 2K, or
    // else every 1K. (The kernal's are in ROM at $D000.)
    uint16_t charBase = (reg[0x13] & (((reg[0x06] & 0x40) || characters256) ? 0xF8 : 0xFC)) << 8;
    const uint8_t *charset = MCHVideoMemory(charBase,fromROM) + line;
    // $FF12 bits 3-5 : which 8K the bitmap is in.
    const uint8_t *bitmap = MCHVideoMemory((reg[0x12] & 0x38) << 10,fromROM);
    bool showing = (ted.cursorPhase & 0x10) != 0;                                   // The cursor, and flashing characters

    switch (mode) {
        case 0x00: {                                                                // Text
            int cursor = ((reg[0x0C] & 3) << 8) | reg[0x0D];
            int position = cursor - ted.displayRow;                                 // (The column it's in, if any.)
            if (position < 0) position += 0x400;
            for (int c = 0;c < 40;c++) {
                uint8_t ch = code[c],a = attribute[c],bits;
                // Flashing characters (attribute bit 7) are blank when the cursor is.
                if (characters256) {
                    // All 256 have a shape, so there is no reverse.
                    bits = ((a & 0x80) && !showing) ? 0 : charset[ch * 8];
                } else {
                    // The top bit of the code turns the character inside out.
                    uint8_t reverse = (ch & 0x80) ? 0xFF : 0x00;
                    bits = ((a & 0x80) && !showing) ? reverse : (charset[(ch & 0x7F) * 8] ^ reverse);
                }
                // The cursor does the same again.
                if (c == position && showing) bits ^= 0xFF;
                p = _Hires(p,bits,a & 0x7F,background);
            }
            break;
        }
        case 0x10: {                                                                // Multicolour text
            uint8_t colour[4] = { background,reg[0x16] & 0x7F,reg[0x17] & 0x7F,0 };
            // (There is no reverse here : the top bit is ignored, or part of the code.)
            uint8_t mask = characters256 ? 0xFF : 0x7F;
            for (int c = 0;c < 40;c++) {
                uint8_t bits = charset[(code[c] & mask) * 8],a = attribute[c];
                // Attribute bit 3 picks multicolour or plain for each character, so only 8 colours
                // are left.
                if (a & 0x08) {
                    colour[3] = a & 0x77;
                    p = _Multi(p,bits,colour);
                } else {
                    p = _Hires(p,bits,a & 0x77,background);
                }
            }
            break;
        }
        case 0x40: {                                                                // Extended colour text
            for (int c = 0;c < 40;c++) {
                uint8_t ch = code[c];
                // The code's top two bits pick the background.
                p = _Hires(p,charset[(ch & 0x3F) * 8],attribute[c] & 0x7F,reg[0x15 + (ch >> 6)] & 0x7F);
            }
            break;
        }
        case 0x20:                                                                  // Bitmap
        case 0x30: {                                                                // Multicolour bitmap
            uint8_t colour[4] = { background,0,0,reg[0x16] & 0x7F };
            // A row of the bitmap is 40 groups of 8 bytes, as characters are.
            int address = ted.displayRow * 8 + line;
            for (int c = 0;c < 40;c++) {
                uint8_t bits = bitmap[(address + c * 8) & 0x1FFF],a = attribute[c],ch = code[c];
                // The character matrix has the two hues, and the attributes the two brightnesses.
                uint8_t one = ((a & 0x07) << 4) | (ch >> 4),zero = (a & 0x70) | (ch & 0x0F);
                if (mode == 0x20) {
                    p = _Hires(p,bits,one,zero);
                } else {
                    colour[1] = one;colour[2] = zero;
                    p = _Multi(p,bits,colour);
                }
            }
            break;
        }
        default:                                                                    // The invalid modes : black
            memset(p,0,320);
            break;
    }
}

/**
 * @brief      The whole line's colours, border and all, from these registers.
 */
static void _Line(uint8_t *colour,const uint8_t *reg) {
    uint8_t border = reg[0x19] & 0x7F;
    bool columns40 = (reg[0x07] & 0x08) != 0;
    if (ted.blank) {
        // The border covers it all.
        memset(colour,border,LINE_WORDS * 4);
        return;
    }
    int scroll = reg[0x07] & 7;
    uint8_t *p = colour + BORDER_PIXELS;
    // Scrolled right, the gap on the left is the background.
    memset(p,reg[0x15] & 0x7F,scroll);
    _Picture(p + scroll,reg);                                                       // (May run 7 into the right border.)
    // The border goes over the picture : 38 columns is the same picture with a wider one.
    memset(colour,border,BORDER_PIXELS + (columns40 ? 0 : 8));
    int right = BORDER_PIXELS + (columns40 ? 320 : 312);
    memset(colour + right,border,LINE_WORDS * 4 - right);
}

/**
 * @brief      Draw the raster line now, if it is one of those shown.
 */
void _TEDDrawLine(void) {
    int y = ted.tvLine - (ted.lines - TED_DISPLAY_TOP - ted.vsyncLine);             // (Raster lines-16 is y 0.)
    if (y < 0 || y >= TED_DISPLAY_LINES) return;

    // The first time, turn the palette round for the display.
    if (!paletteReady) {
        TEDMakePalette();
        for (int i = 0;i < 128;i++) {
            colourBGR[i][0] = tedPalette[i] & 0xFF;
            colourBGR[i][1] = (tedPalette[i] >> 8) & 0xFF;
            colourBGR[i][2] = tedPalette[i] >> 16;
        }
        paletteReady = true;
    }

    uint32_t words[LINE_WORDS + 3];                                                 // The line's colours
    uint8_t *colour = (uint8_t *)words;
    uint8_t reg[0x20];
    // Start with the registers as they were when the line did.
    memcpy(reg,ted.lineReg,sizeof(reg));
    _Line(colour,reg);
    for (int i = 0;i < ted.changes;i++) {                                           // Changes part way along
        const TEDCHANGE *c = &ted.change[i];
        uint8_t value = c->value;
        if (c->reg == 0x07 && c->tick > SCROLL_CYCLE) value = (value & ~7) | (reg[0x07] & 7);    // (From the next line.)
        // Draw the line again as it would be with the change, and use it from there on. Most lines
        // have none.
        reg[c->reg] = value;
        int x = BORDER_PIXELS + (c->tick - PICTURE_CYCLE) * 4;
        if (c->reg < 0x15) x -= (c->tick - PICTURE_CYCLE) & 1 ? 4 : 0;               // (Not a colour : by the character.)
        if (x < 0) x = 0;
        // (Past the right edge, but the next one still needs it.)
        if (x >= LINE_PIXELS) continue;
        uint32_t after[LINE_WORDS + 3];
        _Line((uint8_t *)after,reg);
        memcpy(colour + x,(uint8_t *)after + x,LINE_PIXELS - x);
    }

    uint32_t hash = 2166136261u;                                                    // FNV-1a, a word at a time
    // (The array is whole words, with nothing unset in it.)
    for (int i = 0;i < LINE_WORDS;i++) hash = (hash ^ words[i]) * 16777619u;
    if (!lineSent[y] || lineHash[y] != hash) {
        lineSent[y] = true;lineHash[y] = hash;
        // Three display lines for each.
        uint8_t *out = (picture != NULL) ? picture + y * 3 * DSP_STRIDE : DSPRowBuffer();
        _Expand(out,colour);
        if (picture == NULL) DSPRowOutput(out,0,DSP_STRIDE,y * 3,3);
        else for (int i = 1;i < 3;i++) memcpy(out + i * DSP_STRIDE,out,DSP_STRIDE);
    }
}
