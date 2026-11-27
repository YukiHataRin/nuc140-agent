#ifndef ASSET_IMG_FRUIT_H
#define ASSET_IMG_FRUIT_H
#include "core/exam_gfx.h"

static const uint8_t img_fruit_bits[] = {
    0x38, 0x7c, 0xfc, 0xfa, 0xfd, 0xfc, 0x78, 0x30,
};
typedef char img_fruit_size_check[(sizeof(img_fruit_bits) == EX_BITMAP_BYTES(8u, 8u)) ? 1 : -1];
static const ExBitmap img_fruit = {8u, 8u, img_fruit_bits};
#define ASSET_IMG_FRUIT_X (0)
#define ASSET_IMG_FRUIT_Y (0)
#define ASSET_IMG_FRUIT_TIP_X (0)
#define ASSET_IMG_FRUIT_TIP_Y (0)

#endif
