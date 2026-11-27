#ifndef BATTLE_B_BITMAP_H
#define BATTLE_B_BITMAP_H
#include "core/exam_gfx.h"
/* From battle_b.bmp, black = 1, page-major. */
#define BATTLE_B_W 8
#define BATTLE_B_H 8
static const uint8_t battle_b_pixels[8] = {
    0x0Bu, 0x5Fu, 0x76u, 0x3Cu, 0x3Cu, 0x76u, 0x5Fu, 0x0Bu,
};
static const ExBitmap battle_b = {BATTLE_B_W, BATTLE_B_H, battle_b_pixels};
#endif
