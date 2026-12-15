// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      draw.c
//      Purpose :   Drawing on the frame buffer, the same on the board and the PC
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "platform.h"

/**
 * @brief      Fill a rectangle, clipped to the display, and flush it.
 *
 * @param[in]  x       Left
 * @param[in]  y       Top
 * @param[in]  width   Width
 * @param[in]  height  Height
 * @param[in]  rgb     Colour, $RRGGBB
 */
void DSPFill(int x,int y,int width,int height,uint32_t rgb) {
    // Cut off what is outside.
    if (x < 0) { width += x;x = 0; }
    if (y < 0) { height += y;y = 0; }
    if (x + width > DSP_WIDTH) width = DSP_WIDTH - x;
    if (y + height > DSP_HEIGHT) height = DSP_HEIGHT - y;
    if (width <= 0 || height <= 0) return;
    uint8_t *top = DSPFrameBuffer() + y * DSP_STRIDE + x * DSP_BYTES;
    for (int i = 0;i < width;i++) {                                                 // The top line,
        top[i * 3] = rgb & 0xFF;top[i * 3 + 1] = (rgb >> 8) & 0xFF;top[i * 3 + 2] = rgb >> 16;
    }
    for (int j = 1;j < height;j++) {                                                // copied down.
        memcpy(top + j * DSP_STRIDE,top,width * DSP_BYTES);
    }
    DSPFlush(y,height);
}
