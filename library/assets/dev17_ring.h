#ifndef ASSET_IMG_DEV17_RING_H
#define ASSET_IMG_DEV17_RING_H
#include "core/exam_gfx.h"

static const uint8_t img_dev17_ring_bits[] = {
    0x00, 0x3c, 0x7e, 0x66, 0x66, 0x7e, 0x3c, 0x00,
};
typedef char img_dev17_ring_size_check[(sizeof(img_dev17_ring_bits) == EX_BITMAP_BYTES(8u, 8u)) ? 1 : -1];
static const ExBitmap img_dev17_ring = {8u, 8u, img_dev17_ring_bits};
#define ASSET_IMG_DEV17_RING_X (0)
#define ASSET_IMG_DEV17_RING_Y (0)
#define ASSET_IMG_DEV17_RING_TIP_X (0)
#define ASSET_IMG_DEV17_RING_TIP_Y (0)

#endif
