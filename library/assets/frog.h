#ifndef ASSET_IMG_FROG_H
#define ASSET_IMG_FROG_H
#include "core/exam_gfx.h"

static const uint8_t img_frog_bits[] = {
    0x8a, 0xdd, 0x35, 0x3e, 0x3e, 0x35, 0xdd, 0x8a,
};
typedef char img_frog_size_check[(sizeof(img_frog_bits) == EX_BITMAP_BYTES(8u, 8u)) ? 1 : -1];
static const ExBitmap img_frog = {8u, 8u, img_frog_bits};
#define ASSET_IMG_FROG_X (0)
#define ASSET_IMG_FROG_Y (0)
#define ASSET_IMG_FROG_TIP_X (0)
#define ASSET_IMG_FROG_TIP_Y (0)

#endif
