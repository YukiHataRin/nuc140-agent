#ifndef ASSET_IMG_PLAYER_H
#define ASSET_IMG_PLAYER_H
#include "core/exam_gfx.h"

static const uint8_t img_player_bits[] = {
    0xff, 0x87, 0x87, 0x89, 0x91, 0xa1, 0x81, 0xff,
};
typedef char img_player_size_check[(sizeof(img_player_bits) == EX_BITMAP_BYTES(8u, 8u)) ? 1 : -1];
static const ExBitmap img_player = {8u, 8u, img_player_bits};
#define ASSET_IMG_PLAYER_X (0)
#define ASSET_IMG_PLAYER_Y (0)
#define ASSET_IMG_PLAYER_TIP_X (0)
#define ASSET_IMG_PLAYER_TIP_Y (0)

#endif
