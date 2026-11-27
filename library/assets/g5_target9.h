#ifndef ASSET_IMG_TARGET9_H
#define ASSET_IMG_TARGET9_H
#include "core/exam_gfx.h"

static const uint8_t img_target9_bits[] = {
    0xff, 0x07, 0x47, 0x09, 0x51, 0x01, 0x41, 0x01, 0xff, 0x01, 0x01, 0x01,
    0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
};
typedef char img_target9_size_check[(sizeof(img_target9_bits) == EX_BITMAP_BYTES(9u, 9u)) ? 1 : -1];
static const ExBitmap img_target9 = {9u, 9u, img_target9_bits};
#define ASSET_IMG_TARGET9_X (0)
#define ASSET_IMG_TARGET9_Y (0)
#define ASSET_IMG_TARGET9_TIP_X (0)
#define ASSET_IMG_TARGET9_TIP_Y (0)

#endif
