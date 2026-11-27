#ifndef ASSET_IMG_HOLE_H
#define ASSET_IMG_HOLE_H
#include "core/exam_gfx.h"

static const uint8_t img_hole_bits[] = {
    0x7f, 0x47, 0x47, 0x49, 0x51, 0x41, 0x7f,
};
typedef char img_hole_size_check[(sizeof(img_hole_bits) == EX_BITMAP_BYTES(7u, 7u)) ? 1 : -1];
static const ExBitmap img_hole = {7u, 7u, img_hole_bits};
#define ASSET_IMG_HOLE_X (0)
#define ASSET_IMG_HOLE_Y (0)
#define ASSET_IMG_HOLE_TIP_X (0)
#define ASSET_IMG_HOLE_TIP_Y (0)

#endif
