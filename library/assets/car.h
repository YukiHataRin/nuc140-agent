#ifndef ASSET_IMG_CAR_H
#define ASSET_IMG_CAR_H
#include "core/exam_gfx.h"

static const uint8_t img_car_bits[] = {
    0x38, 0x3c, 0xfa, 0xf9, 0xf9, 0x3f, 0x39, 0x39, 0x39, 0x3f, 0xf9, 0xfa,
    0xfc, 0x38, 0x38, 0x38,
};
typedef char img_car_size_check[(sizeof(img_car_bits) == EX_BITMAP_BYTES(16u, 8u)) ? 1 : -1];
static const ExBitmap img_car = {16u, 8u, img_car_bits};
#define ASSET_IMG_CAR_X (0)
#define ASSET_IMG_CAR_Y (0)
#define ASSET_IMG_CAR_TIP_X (0)
#define ASSET_IMG_CAR_TIP_Y (0)

#endif
