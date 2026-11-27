#ifndef ASSET_IMG_FISH_H
#define ASSET_IMG_FISH_H
#include "core/exam_gfx.h"

static const uint8_t img_fish_bits[] = {
    0x7f, 0x47, 0x47, 0x49, 0x41, 0x41, 0x41, 0x51, 0x41, 0x51, 0x41, 0x7f,
};
typedef char img_fish_size_check[(sizeof(img_fish_bits) == EX_BITMAP_BYTES(12u, 7u)) ? 1 : -1];
static const ExBitmap img_fish = {12u, 7u, img_fish_bits};
#define ASSET_IMG_FISH_X (0)
#define ASSET_IMG_FISH_Y (0)
#define ASSET_IMG_FISH_TIP_X (0)
#define ASSET_IMG_FISH_TIP_Y (0)

#endif
