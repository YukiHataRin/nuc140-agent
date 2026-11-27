#ifndef ASSET_IMG_GUNMAN_H
#define ASSET_IMG_GUNMAN_H
#include "core/exam_gfx.h"

static const uint8_t img_gunman_bits[] = {
    0xff, 0x07, 0x07, 0x09, 0x11, 0x21, 0x01, 0x01, 0x01, 0xff, 0x0f, 0x08,
    0x08, 0x08, 0x08, 0x08, 0x08, 0x0a, 0x08, 0x0f,
};
typedef char img_gunman_size_check[(sizeof(img_gunman_bits) == EX_BITMAP_BYTES(10u, 12u)) ? 1 : -1];
static const ExBitmap img_gunman = {10u, 12u, img_gunman_bits};
#define ASSET_IMG_GUNMAN_X (0)
#define ASSET_IMG_GUNMAN_Y (0)
#define ASSET_IMG_GUNMAN_TIP_X (0)
#define ASSET_IMG_GUNMAN_TIP_Y (0)

#endif
