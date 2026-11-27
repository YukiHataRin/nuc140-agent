#ifndef ASSET_IMG_KEY_H
#define ASSET_IMG_KEY_H
#include "core/exam_gfx.h"

static const uint8_t img_key_bits[] = {
    0x7f, 0x47, 0x57, 0x49, 0x51, 0x41, 0x7f,
};
typedef char img_key_size_check[(sizeof(img_key_bits) == EX_BITMAP_BYTES(7u, 7u)) ? 1 : -1];
static const ExBitmap img_key = {7u, 7u, img_key_bits};
#define ASSET_IMG_KEY_X (0)
#define ASSET_IMG_KEY_Y (0)
#define ASSET_IMG_KEY_TIP_X (0)
#define ASSET_IMG_KEY_TIP_Y (0)

#endif
