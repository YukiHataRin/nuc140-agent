#ifndef ASSET_IMG_TARGET_H
#define ASSET_IMG_TARGET_H
#include "core/exam_gfx.h"

static const uint8_t img_target_bits[] = {
    0xff, 0x07, 0x07, 0x09, 0x11, 0x21, 0x01, 0x01, 0x01, 0x01, 0x01, 0x81,
    0x01, 0xff, 0x03, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02,
    0x02, 0x02, 0x02, 0x03,
};
typedef char img_target_size_check[(sizeof(img_target_bits) == EX_BITMAP_BYTES(14u, 10u)) ? 1 : -1];
static const ExBitmap img_target = {14u, 10u, img_target_bits};
#define ASSET_IMG_TARGET_X (0)
#define ASSET_IMG_TARGET_Y (0)
#define ASSET_IMG_TARGET_TIP_X (0)
#define ASSET_IMG_TARGET_TIP_Y (0)

#endif
