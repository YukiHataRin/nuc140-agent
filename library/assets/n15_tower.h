#ifndef ASSET_IMG_TOWER_H
#define ASSET_IMG_TOWER_H
#include "core/exam_gfx.h"

static const uint8_t img_tower_bits[] = {
    0xff, 0x87, 0x87, 0xa9, 0x91, 0xa1, 0x81, 0xff,
};
typedef char img_tower_size_check[(sizeof(img_tower_bits) == EX_BITMAP_BYTES(8u, 8u)) ? 1 : -1];
static const ExBitmap img_tower = {8u, 8u, img_tower_bits};
#define ASSET_IMG_TOWER_X (0)
#define ASSET_IMG_TOWER_Y (0)
#define ASSET_IMG_TOWER_TIP_X (0)
#define ASSET_IMG_TOWER_TIP_Y (0)

#endif
