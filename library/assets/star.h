#ifndef ASSET_IMG_STAR_H
#define ASSET_IMG_STAR_H
#include "core/exam_gfx.h"

static const uint8_t img_star_bits[] = {
    0xc4, 0x6c, 0x3c, 0x1f, 0x1f, 0x3c, 0x6c, 0xc4,
};
typedef char img_star_size_check[(sizeof(img_star_bits) == EX_BITMAP_BYTES(8u, 8u)) ? 1 : -1];
static const ExBitmap img_star = {8u, 8u, img_star_bits};
#define ASSET_IMG_STAR_X (0)
#define ASSET_IMG_STAR_Y (0)
#define ASSET_IMG_STAR_TIP_X (0)
#define ASSET_IMG_STAR_TIP_Y (0)

#endif
