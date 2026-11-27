#ifndef ASSET_IMG_PLAYER_H
#define ASSET_IMG_PLAYER_H
#include "core/exam_gfx.h"

static const uint8_t img_player_bits[] = {
    0xff, 0x07, 0x07, 0x09, 0x11, 0x01, 0x41, 0x01, 0xff, 0x01, 0x01, 0x01,
    0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
};
typedef char img_player_size_check[(sizeof(img_player_bits) == EX_BITMAP_BYTES(9u, 9u)) ? 1 : -1];
static const ExBitmap img_player = {9u, 9u, img_player_bits};
#define ASSET_IMG_PLAYER_X (0)
#define ASSET_IMG_PLAYER_Y (0)
#define ASSET_IMG_PLAYER_TIP_X (0)
#define ASSET_IMG_PLAYER_TIP_Y (0)

#endif
