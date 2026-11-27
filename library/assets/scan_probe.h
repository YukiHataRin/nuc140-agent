#ifndef SCAN_PROBE_BITMAP_H
#define SCAN_PROBE_BITMAP_H
#include "core/exam_gfx.h"
/* From scan_probe.bmp, black = 1, page-major. */
#define SCAN_PROBE_W 8
#define SCAN_PROBE_H 8
static const uint8_t scan_probe_pixels[8] = {
    0x18u, 0x3Cu, 0x66u, 0xC3u, 0xC3u, 0x66u, 0x3Cu, 0x18u,
};
static const ExBitmap scan_probe = {SCAN_PROBE_W, SCAN_PROBE_H, scan_probe_pixels};
#endif
