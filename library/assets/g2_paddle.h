#ifndef ASSET_IMG_PADDLE_H
#define ASSET_IMG_PADDLE_H
#include "core/exam_gfx.h"

static const uint8_t img_paddle_bits[] = {
    0xff, 0x07, 0xff, 0xff, 0x80, 0xff,
};
typedef char img_paddle_size_check[(sizeof(img_paddle_bits) == EX_BITMAP_BYTES(3u, 16u)) ? 1 : -1];
static const ExBitmap img_paddle = {3u, 16u, img_paddle_bits};
#define ASSET_IMG_PADDLE_X (0)
#define ASSET_IMG_PADDLE_Y (0)
#define ASSET_IMG_PADDLE_TIP_X (0)
#define ASSET_IMG_PADDLE_TIP_Y (0)

#endif
