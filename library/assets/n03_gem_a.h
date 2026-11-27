#ifndef ASSET_IMG_GEM_A_H
#define ASSET_IMG_GEM_A_H
#include "core/exam_gfx.h"

static const uint8_t img_gem_a_bits[] = {
    0xff, 0x07, 0x07, 0x09, 0x11, 0x21, 0x01, 0x81, 0x01, 0xff, 0x03, 0x02,
    0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x03,
};
typedef char img_gem_a_size_check[(sizeof(img_gem_a_bits) == EX_BITMAP_BYTES(10u, 10u)) ? 1 : -1];
static const ExBitmap img_gem_a = {10u, 10u, img_gem_a_bits};
#define ASSET_IMG_GEM_A_X (0)
#define ASSET_IMG_GEM_A_Y (0)
#define ASSET_IMG_GEM_A_TIP_X (0)
#define ASSET_IMG_GEM_A_TIP_Y (0)

#endif
