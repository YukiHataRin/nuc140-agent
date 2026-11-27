#ifndef ASSET_IMG_ENEMY_H
#define ASSET_IMG_ENEMY_H
#include "core/exam_gfx.h"

static const uint8_t img_enemy_bits[] = {
    0x7f, 0x47, 0x47, 0x49, 0x41, 0x41, 0x51, 0x41, 0x51, 0x41, 0x7f,
};
typedef char img_enemy_size_check[(sizeof(img_enemy_bits) == EX_BITMAP_BYTES(11u, 7u)) ? 1 : -1];
static const ExBitmap img_enemy = {11u, 7u, img_enemy_bits};
#define ASSET_IMG_ENEMY_X (0)
#define ASSET_IMG_ENEMY_Y (0)
#define ASSET_IMG_ENEMY_TIP_X (0)
#define ASSET_IMG_ENEMY_TIP_Y (0)

#endif
