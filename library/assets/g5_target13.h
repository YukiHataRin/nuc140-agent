#ifndef ASSET_IMG_TARGET13_H
#define ASSET_IMG_TARGET13_H
#include "core/exam_gfx.h"

static const uint8_t img_target13_bits[] = {
    0xff, 0x07, 0x07, 0x09, 0x11, 0x21, 0x41, 0x01, 0x01, 0x01, 0x01, 0x01,
    0xff, 0x1f, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x14, 0x10, 0x14,
    0x10, 0x1f,
};
typedef char img_target13_size_check[(sizeof(img_target13_bits) == EX_BITMAP_BYTES(13u, 13u)) ? 1 : -1];
static const ExBitmap img_target13 = {13u, 13u, img_target13_bits};
#define ASSET_IMG_TARGET13_X (0)
#define ASSET_IMG_TARGET13_Y (0)
#define ASSET_IMG_TARGET13_TIP_X (0)
#define ASSET_IMG_TARGET13_TIP_Y (0)

#endif
