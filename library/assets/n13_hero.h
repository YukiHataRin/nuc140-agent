#ifndef ASSET_IMG_HERO_H
#define ASSET_IMG_HERO_H
#include "core/exam_gfx.h"

static const uint8_t img_hero_bits[] = {
    0xff, 0x87, 0x87, 0x89, 0x91, 0xa1, 0x81, 0xff,
};
typedef char img_hero_size_check[(sizeof(img_hero_bits) == EX_BITMAP_BYTES(8u, 8u)) ? 1 : -1];
static const ExBitmap img_hero = {8u, 8u, img_hero_bits};
#define ASSET_IMG_HERO_X (0)
#define ASSET_IMG_HERO_Y (0)
#define ASSET_IMG_HERO_TIP_X (0)
#define ASSET_IMG_HERO_TIP_Y (0)

#endif
