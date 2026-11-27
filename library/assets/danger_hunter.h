#ifndef DANGER_HUNTER_BITMAP_H
#define DANGER_HUNTER_BITMAP_H
#include "core/exam_gfx.h"
/* From danger_13x11.bmp, black = 1, page-major. */
#define DANGER_HUNTER_W 13
#define DANGER_HUNTER_H 11
static const uint8_t danger_hunter_pixels[26] = {
    0x00u, 0x00u, 0xC0u, 0x20u, 0x18u, 0x06u, 0xF9u, 0xFEu, 0x18u, 0x20u, 0xC0u, 0x00u,
    0x00u, 0x04u, 0x07u, 0x04u, 0x04u, 0x04u, 0x07u, 0x07u, 0x07u, 0x04u, 0x04u, 0x04u,
    0x07u, 0x04u,
};
static const ExBitmap danger_hunter = {DANGER_HUNTER_W, DANGER_HUNTER_H, danger_hunter_pixels};
#endif
