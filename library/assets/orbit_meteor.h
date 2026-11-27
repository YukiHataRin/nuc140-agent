#ifndef ORBIT_METEOR_BITMAP_H
#define ORBIT_METEOR_BITMAP_H
#include "core/exam_gfx.h"
/* From meteor.bmp, black = 1, page-major. */
#define ORBIT_METEOR_W 8
#define ORBIT_METEOR_H 8
static const uint8_t orbit_meteor_pixels[8] = {
    0x3Cu, 0x46u, 0xE3u, 0x99u, 0x9Du, 0xCBu, 0x62u, 0x3Cu,
};
static const ExBitmap orbit_meteor = {ORBIT_METEOR_W, ORBIT_METEOR_H, orbit_meteor_pixels};
#endif
