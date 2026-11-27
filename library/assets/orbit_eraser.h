#ifndef ORBIT_ERASER_BITMAP_H
#define ORBIT_ERASER_BITMAP_H
#include "core/exam_gfx.h"
/* From eraser.bmp, black = 1, page-major. */
#define ORBIT_ERASER_W 8
#define ORBIT_ERASER_H 8
static const uint8_t orbit_eraser_pixels[8] = {
    0xF0u, 0x98u, 0x8Cu, 0x86u, 0xC6u, 0x66u, 0x36u, 0x1Cu,
};
static const ExBitmap orbit_eraser = {ORBIT_ERASER_W, ORBIT_ERASER_H, orbit_eraser_pixels};
#endif
