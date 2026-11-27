#ifndef ASSET_IMG_BIRD_H
#define ASSET_IMG_BIRD_H
#include "core/exam_gfx.h"

static const uint8_t img_bird_bits[] = {
    0xff, 0x07, 0x07, 0x09, 0x11, 0x21, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
    0xff, 0x07, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x05,
    0x04, 0x07,
};
typedef char img_bird_size_check[(sizeof(img_bird_bits) == EX_BITMAP_BYTES(13u, 11u)) ? 1 : -1];
static const ExBitmap img_bird = {13u, 11u, img_bird_bits};
#define ASSET_IMG_BIRD_X (0)
#define ASSET_IMG_BIRD_Y (0)
#define ASSET_IMG_BIRD_TIP_X (0)
#define ASSET_IMG_BIRD_TIP_Y (0)

#endif
