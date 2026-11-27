#ifndef ASSET_IMG_FIGHTER_H
#define ASSET_IMG_FIGHTER_H
#include "core/exam_gfx.h"

static const uint8_t img_fighter_bits[] = {
    0xff, 0x07, 0x07, 0x09, 0x11, 0x01, 0x01, 0x01, 0x01, 0x01, 0x41, 0x01,
    0xff, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
    0x01, 0x01,
};
typedef char img_fighter_size_check[(sizeof(img_fighter_bits) == EX_BITMAP_BYTES(13u, 9u)) ? 1 : -1];
static const ExBitmap img_fighter = {13u, 9u, img_fighter_bits};
#define ASSET_IMG_FIGHTER_X (0)
#define ASSET_IMG_FIGHTER_Y (0)
#define ASSET_IMG_FIGHTER_TIP_X (0)
#define ASSET_IMG_FIGHTER_TIP_Y (0)

#endif
