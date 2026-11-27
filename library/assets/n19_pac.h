#ifndef ASSET_IMG_PAC_H
#define ASSET_IMG_PAC_H
#include "core/exam_gfx.h"

static const uint8_t img_pac_bits[] = {
    0x7f, 0x47, 0x47, 0x49, 0x51, 0x41, 0x7f,
};
typedef char img_pac_size_check[(sizeof(img_pac_bits) == EX_BITMAP_BYTES(7u, 7u)) ? 1 : -1];
static const ExBitmap img_pac = {7u, 7u, img_pac_bits};
#define ASSET_IMG_PAC_X (0)
#define ASSET_IMG_PAC_Y (0)
#define ASSET_IMG_PAC_TIP_X (0)
#define ASSET_IMG_PAC_TIP_Y (0)

#endif
