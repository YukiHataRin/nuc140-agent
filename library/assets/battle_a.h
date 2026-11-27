#ifndef BATTLE_A_BITMAP_H
#define BATTLE_A_BITMAP_H
#include "core/exam_gfx.h"
/* From battle_a.bmp, black = 1, page-major. */
#define BATTLE_A_W 8
#define BATTLE_A_H 8
static const uint8_t battle_a_pixels[8] = {
    0x88u, 0xDCu, 0x7Eu, 0x3Bu, 0x3Bu, 0x7Eu, 0xDCu, 0x88u,
};
static const ExBitmap battle_a = {BATTLE_A_W, BATTLE_A_H, battle_a_pixels};
#endif
