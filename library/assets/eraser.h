#ifndef ASSET_IMG_ERASER_H
#define ASSET_IMG_ERASER_H
#include "core/exam_gfx.h"

static const uint8_t img_eraser_bits[] = {
    0x1f, 0x19, 0x19, 0x19, 0x1f,
};
typedef char img_eraser_size_check[(sizeof(img_eraser_bits) == EX_BITMAP_BYTES(5u, 5u)) ? 1 : -1];
static const ExBitmap img_eraser = {5u, 5u, img_eraser_bits};
#define ASSET_IMG_ERASER_X (0)
#define ASSET_IMG_ERASER_Y (0)
#define ASSET_IMG_ERASER_TIP_X (0)
#define ASSET_IMG_ERASER_TIP_Y (0)

#endif
