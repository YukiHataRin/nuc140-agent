#ifndef ASSET_IMG_DEV17_CROSS_H
#define ASSET_IMG_DEV17_CROSS_H
#include "core/exam_gfx.h"

static const uint8_t img_dev17_cross_bits[] = {
    0x81, 0x42, 0x24, 0x18, 0x18, 0x24, 0x42, 0x81,
};
typedef char img_dev17_cross_size_check[(sizeof(img_dev17_cross_bits) == EX_BITMAP_BYTES(8u, 8u)) ? 1 : -1];
static const ExBitmap img_dev17_cross = {8u, 8u, img_dev17_cross_bits};
#define ASSET_IMG_DEV17_CROSS_X (0)
#define ASSET_IMG_DEV17_CROSS_Y (0)
#define ASSET_IMG_DEV17_CROSS_TIP_X (0)
#define ASSET_IMG_DEV17_CROSS_TIP_Y (0)

#endif
