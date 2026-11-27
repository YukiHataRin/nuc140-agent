#ifndef ASSET_IMG_MOLE_H
#define ASSET_IMG_MOLE_H
#include "core/exam_gfx.h"

static const uint8_t img_mole_bits[] = {
    0xbc, 0xc2, 0x85, 0x91, 0x91, 0x85, 0xc2, 0xbc,
};
typedef char img_mole_size_check[(sizeof(img_mole_bits) == EX_BITMAP_BYTES(8u, 8u)) ? 1 : -1];
static const ExBitmap img_mole = {8u, 8u, img_mole_bits};
#define ASSET_IMG_MOLE_X (0)
#define ASSET_IMG_MOLE_Y (0)
#define ASSET_IMG_MOLE_TIP_X (0)
#define ASSET_IMG_MOLE_TIP_Y (0)

#endif
