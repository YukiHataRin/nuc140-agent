#ifndef ASSET_IMG_TANK_H
#define ASSET_IMG_TANK_H
#include "core/exam_gfx.h"

static const uint8_t img_tank_bits[] = {
    0xff, 0x07, 0x07, 0x09, 0x11, 0x21, 0x01, 0x01, 0x01, 0x01, 0xff, 0x07,
    0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x05, 0x04, 0x07,
};
typedef char img_tank_size_check[(sizeof(img_tank_bits) == EX_BITMAP_BYTES(11u, 11u)) ? 1 : -1];
static const ExBitmap img_tank = {11u, 11u, img_tank_bits};
#define ASSET_IMG_TANK_X (0)
#define ASSET_IMG_TANK_Y (0)
#define ASSET_IMG_TANK_TIP_X (0)
#define ASSET_IMG_TANK_TIP_Y (0)

#endif
