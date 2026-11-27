#ifndef ASSET_IMG_GEM_C_H
#define ASSET_IMG_GEM_C_H
#include "core/exam_gfx.h"

static const uint8_t img_gem_c_bits[] = {
    0xff, 0x07, 0x07, 0x89, 0x11, 0xa1, 0x01, 0x81, 0x01, 0xff, 0x03, 0x02,
    0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x03,
};
typedef char img_gem_c_size_check[(sizeof(img_gem_c_bits) == EX_BITMAP_BYTES(10u, 10u)) ? 1 : -1];
static const ExBitmap img_gem_c = {10u, 10u, img_gem_c_bits};
#define ASSET_IMG_GEM_C_X (0)
#define ASSET_IMG_GEM_C_Y (0)
#define ASSET_IMG_GEM_C_TIP_X (0)
#define ASSET_IMG_GEM_C_TIP_Y (0)

#endif
