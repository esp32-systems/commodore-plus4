// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ted_palette.c
//      Purpose :   The TED's 121 colours, worked out
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A colour is a brightness (0-7) and one of sixteen hues, of which 0 is black at any brightness, and 1 has no
//      colour. The others are an angle on a television's colour circle, all as strong as each other, whatever the
//      brightness. So each is worked out here, from the brightness, the angle and the strength, as a television does.
//
//      The angles and brightnesses aren't measurements. They were chosen to look like the colours' names in the
//      manual, on a television.
//

#include <math.h>
#include "ted.h"

#define STRENGTH        (0.22f)                                                     // How strong the colours are, where white is 1
#define DEGREES         (0.0174533f)

uint32_t tedPalette[128];

static const float brightness[8] = { 0.15f,0.21f,0.26f,0.33f,0.47f,0.64f,0.78f,1.0f };

static const float angles[16] = {                                                   // 0 is blue, and 90 red
    0,0,103,283,                                                                    // Black, white, red, cyan
    57,238,347,167,                                                                 // Purple, green, blue, yellow
    126,146,194,80,                                                                 // Orange, brown, yellow green, pink
    262,325,5,213                                                                   // Blue green, light blue, dark blue, light green
};

static uint32_t _Level(float v) { return (v <= 0) ? 0 : (v >= 1) ? 255 : (uint32_t)(v * 255 + 0.5f); }

/**
 * @brief      Work them all out.
 */
void TEDMakePalette(void) {
    for (int i = 0;i < 128;i++) {
        const int hue = i & 15;
        const float y = (hue == 0) ? 0 : brightness[i >> 4],strength = (hue < 2) ? 0 : STRENGTH;
        const float u = strength * cosf(angles[hue] * DEGREES),v = strength * sinf(angles[hue] * DEGREES);
        tedPalette[i] = (_Level(y + 1.140f * v) << 16) | (_Level(y - 0.395f * u - 0.581f * v) << 8) | _Level(y + 2.032f * u);
    }
}
