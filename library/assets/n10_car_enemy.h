#ifndef ASSET_IMG_CAR_ENEMY_H
#define ASSET_IMG_CAR_ENEMY_H
#include "core/exam_gfx.h"

static const uint8_t img_car_enemy_bits[] = {
    0xff, 0x07, 0x07, 0x09, 0x11, 0x21, 0x01, 0x01, 0x01, 0xff, 0x3f, 0x20,
    0x20, 0x20, 0x20, 0x28, 0x20, 0x28, 0x20, 0x3f,
};
typedef char img_car_enemy_size_check[(sizeof(img_car_enemy_bits) == EX_BITMAP_BYTES(10u, 14u)) ? 1 : -1];
static const ExBitmap img_car_enemy = {10u, 14u, img_car_enemy_bits};
#define ASSET_IMG_CAR_ENEMY_X (0)
#define ASSET_IMG_CAR_ENEMY_Y (0)
#define ASSET_IMG_CAR_ENEMY_TIP_X (0)
#define ASSET_IMG_CAR_ENEMY_TIP_Y (0)

#endif
