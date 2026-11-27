#ifndef ASSET_IMG_DINO1_H
#define ASSET_IMG_DINO1_H
#include "core/exam_gfx.h"

static const uint8_t img_dino1_bits[] = {
    0xff, 0x07, 0x07, 0x09, 0x11, 0x21, 0x41, 0x01, 0x01, 0x01, 0x01, 0xff,
    0x3f, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x28, 0x20, 0x3f,
};
typedef char img_dino1_size_check[(sizeof(img_dino1_bits) == EX_BITMAP_BYTES(12u, 14u)) ? 1 : -1];
static const ExBitmap img_dino1 = {12u, 14u, img_dino1_bits};
#define ASSET_IMG_DINO1_X (0)
#define ASSET_IMG_DINO1_Y (0)
#define ASSET_IMG_DINO1_TIP_X (0)
#define ASSET_IMG_DINO1_TIP_Y (0)

#endif
