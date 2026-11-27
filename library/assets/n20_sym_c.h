#ifndef ASSET_IMG_SYM_C_H
#define ASSET_IMG_SYM_C_H
#include "core/exam_gfx.h"

static const uint8_t img_sym_c_bits[] = {
    0xff, 0x07, 0x07, 0x09, 0x11, 0x21, 0x41, 0x01, 0x01, 0x01, 0x01, 0xff,
    0x0f, 0x08, 0x08, 0x08, 0x08, 0x0a, 0x08, 0x0a, 0x08, 0x0a, 0x08, 0x0f,
};
typedef char img_sym_c_size_check[(sizeof(img_sym_c_bits) == EX_BITMAP_BYTES(12u, 12u)) ? 1 : -1];
static const ExBitmap img_sym_c = {12u, 12u, img_sym_c_bits};
#define ASSET_IMG_SYM_C_X (0)
#define ASSET_IMG_SYM_C_Y (0)
#define ASSET_IMG_SYM_C_TIP_X (0)
#define ASSET_IMG_SYM_C_TIP_Y (0)

#endif
