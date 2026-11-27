#ifndef ASSET_IMG_GHOST_H
#define ASSET_IMG_GHOST_H
#include "core/exam_gfx.h"

static const uint8_t img_ghost_bits[] = {
    0xff, 0x07, 0x07, 0x09, 0x51, 0x01, 0x41, 0x01, 0xff, 0x01, 0x01, 0x01,
    0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
};
typedef char img_ghost_size_check[(sizeof(img_ghost_bits) == EX_BITMAP_BYTES(9u, 9u)) ? 1 : -1];
static const ExBitmap img_ghost = {9u, 9u, img_ghost_bits};
#define ASSET_IMG_GHOST_X (0)
#define ASSET_IMG_GHOST_Y (0)
#define ASSET_IMG_GHOST_TIP_X (0)
#define ASSET_IMG_GHOST_TIP_Y (0)

#endif
