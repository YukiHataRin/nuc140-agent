#ifndef ORBIT_PEN_BITMAP_H
#define ORBIT_PEN_BITMAP_H
#include "core/exam_gfx.h"
/* From pen.bmp, black = 1, page-major. */
#define ORBIT_PEN_W 8
#define ORBIT_PEN_H 8
static const uint8_t orbit_pen_pixels[8] = {
    0xC0u, 0x70u, 0x38u, 0x3Cu, 0x1Eu, 0x0Fu, 0x07u, 0x02u,
};
static const ExBitmap orbit_pen = {ORBIT_PEN_W, ORBIT_PEN_H, orbit_pen_pixels};
#endif
