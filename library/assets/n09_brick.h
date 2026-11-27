#ifndef ASSET_IMG_BRICK_H
#define ASSET_IMG_BRICK_H
#include "core/exam_gfx.h"

static const uint8_t img_brick_bits[] = {
    0xff, 0x87, 0x87, 0xa9, 0x91, 0xa1, 0x81, 0xff,
};
typedef char img_brick_size_check[(sizeof(img_brick_bits) == EX_BITMAP_BYTES(8u, 8u)) ? 1 : -1];
static const ExBitmap img_brick = {8u, 8u, img_brick_bits};
#define ASSET_IMG_BRICK_X (0)
#define ASSET_IMG_BRICK_Y (0)
#define ASSET_IMG_BRICK_TIP_X (0)
#define ASSET_IMG_BRICK_TIP_Y (0)

#endif
