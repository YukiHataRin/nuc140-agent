#ifndef ASSET_IMG_FOOD_H
#define ASSET_IMG_FOOD_H
#include "core/exam_gfx.h"

static const uint8_t img_food_bits[] = {
    0x1f, 0x17, 0x17, 0x11, 0x1f,
};
typedef char img_food_size_check[(sizeof(img_food_bits) == EX_BITMAP_BYTES(5u, 5u)) ? 1 : -1];
static const ExBitmap img_food = {5u, 5u, img_food_bits};
#define ASSET_IMG_FOOD_X (0)
#define ASSET_IMG_FOOD_Y (0)
#define ASSET_IMG_FOOD_TIP_X (0)
#define ASSET_IMG_FOOD_TIP_Y (0)

#endif
