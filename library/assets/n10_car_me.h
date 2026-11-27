#ifndef ASSET_IMG_CAR_ME_H
#define ASSET_IMG_CAR_ME_H
#include "core/exam_gfx.h"

static const uint8_t img_car_me_bits[] = {
    0xff, 0x07, 0x07, 0x09, 0x11, 0x21, 0x01, 0x01, 0x01, 0xff, 0x3f, 0x20,
    0x20, 0x20, 0x20, 0x20, 0x20, 0x28, 0x20, 0x3f,
};
typedef char img_car_me_size_check[(sizeof(img_car_me_bits) == EX_BITMAP_BYTES(10u, 14u)) ? 1 : -1];
static const ExBitmap img_car_me = {10u, 14u, img_car_me_bits};
#define ASSET_IMG_CAR_ME_X (0)
#define ASSET_IMG_CAR_ME_Y (0)
#define ASSET_IMG_CAR_ME_TIP_X (0)
#define ASSET_IMG_CAR_ME_TIP_Y (0)

#endif
