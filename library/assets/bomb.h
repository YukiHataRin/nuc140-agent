#ifndef ASSET_IMG_BOMB_H
#define ASSET_IMG_BOMB_H
#include "core/exam_gfx.h"

static const uint8_t img_bomb_bits[] = {
    0x30, 0x78, 0xfc, 0xfc, 0xfe, 0xfd, 0x78, 0x30,
};
typedef char img_bomb_size_check[(sizeof(img_bomb_bits) == EX_BITMAP_BYTES(8u, 8u)) ? 1 : -1];
static const ExBitmap img_bomb = {8u, 8u, img_bomb_bits};
#define ASSET_IMG_BOMB_X (0)
#define ASSET_IMG_BOMB_Y (0)
#define ASSET_IMG_BOMB_TIP_X (0)
#define ASSET_IMG_BOMB_TIP_Y (0)

#endif
