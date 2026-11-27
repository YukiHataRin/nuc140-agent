#ifndef OIL_MASK_BITMAP_H
#define OIL_MASK_BITMAP_H
#include "core/exam_gfx.h"
/* From oil_mask.bmp, black = 1, page-major. */
#define OIL_MASK_W 8
#define OIL_MASK_H 8
static const uint8_t oil_mask_pixels[8] = {
    0x00u, 0x18u, 0x24u, 0x4Au, 0xA3u, 0xD6u, 0x1Cu, 0x00u,
};
static const ExBitmap oil_mask = {OIL_MASK_W, OIL_MASK_H, oil_mask_pixels};
#endif
