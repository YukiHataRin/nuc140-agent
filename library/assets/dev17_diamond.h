#ifndef ASSET_IMG_DEV17_DIAMOND_H
#define ASSET_IMG_DEV17_DIAMOND_H
#include "core/exam_gfx.h"

static const uint8_t img_dev17_diamond_bits[] = {
    0x18, 0x3c, 0x7e, 0xff, 0xff, 0x7e, 0x3c, 0x18,
};
typedef char img_dev17_diamond_size_check[(sizeof(img_dev17_diamond_bits) == EX_BITMAP_BYTES(8u, 8u)) ? 1 : -1];
static const ExBitmap img_dev17_diamond = {8u, 8u, img_dev17_diamond_bits};
#define ASSET_IMG_DEV17_DIAMOND_X (0)
#define ASSET_IMG_DEV17_DIAMOND_Y (0)
#define ASSET_IMG_DEV17_DIAMOND_TIP_X (0)
#define ASSET_IMG_DEV17_DIAMOND_TIP_Y (0)

#endif
