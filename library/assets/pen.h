#ifndef ASSET_IMG_PEN_H
#define ASSET_IMG_PEN_H
#include "core/exam_gfx.h"

static const uint8_t img_pen_bits[] = {
    0x03, 0x07, 0x0e, 0x0c, 0x10,
};
typedef char img_pen_size_check[(sizeof(img_pen_bits) == EX_BITMAP_BYTES(5u, 5u)) ? 1 : -1];
static const ExBitmap img_pen = {5u, 5u, img_pen_bits};
#define ASSET_IMG_PEN_X (0)
#define ASSET_IMG_PEN_Y (0)
#define ASSET_IMG_PEN_TIP_X (0)
#define ASSET_IMG_PEN_TIP_Y (0)

#endif
