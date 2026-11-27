#ifndef ASSET_IMG_CACTUS_H
#define ASSET_IMG_CACTUS_H
#include "core/exam_gfx.h"

static const uint8_t img_cactus_bits[] = {
    0xff, 0x87, 0x07, 0x89, 0x01, 0xff, 0x03, 0x02, 0x02, 0x02, 0x02, 0x03,
};
typedef char img_cactus_size_check[(sizeof(img_cactus_bits) == EX_BITMAP_BYTES(6u, 10u)) ? 1 : -1];
static const ExBitmap img_cactus = {6u, 10u, img_cactus_bits};
#define ASSET_IMG_CACTUS_X (0)
#define ASSET_IMG_CACTUS_Y (0)
#define ASSET_IMG_CACTUS_TIP_X (0)
#define ASSET_IMG_CACTUS_TIP_Y (0)

#endif
