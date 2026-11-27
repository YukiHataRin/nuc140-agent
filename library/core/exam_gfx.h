#ifndef EXAM_GFX_H
#define EXAM_GFX_H
#include <stdint.h>

/* 128x64 1-bit screen: page-major, row of 128 bytes per eight scan lines. */
#define EX_W 128
#define EX_H 64
#define EX_FB_SIZE 1024
#define EX_BITMAP_BYTES(w,h) ((unsigned)((w) * (((h) + 7) / 8)))

typedef struct {
    uint16_t w;
    uint16_t h;
    const uint8_t *data;
} ExBitmap;

enum { EX_BITMAP_OPAQUE=0, EX_BITMAP_TRANSPARENT=1, EX_BITMAP_XOR=2 };

void ex_gfx_clear(uint8_t color);
uint8_t *ex_gfx_buffer(void);
void ex_gfx_pixel(int x, int y, uint8_t color);
uint8_t ex_gfx_get(int x, int y);
void ex_gfx_line(int x0, int y0, int x1, int y1, uint8_t color);
void ex_gfx_rect(int x, int y, int w, int h, uint8_t color);
void ex_gfx_fillrect(int x, int y, int w, int h, uint8_t color);
void ex_gfx_circle(int cx, int cy, int radius, uint8_t color);
void ex_gfx_fillcircle(int cx, int cy, int radius, uint8_t color);
void ex_gfx_bitmap(int x, int y, const ExBitmap *image, int mode);
void ex_gfx_text(int x, int y, const char *str, uint8_t color);
void ex_gfx_crosshair(int x, int y, uint8_t color);
void ex_gfx_frame_outline(void);
/* Persistent pixels: don't put the moving cursor into persistent ink! */
void ex_gfx_ink_clear(void);
void ex_gfx_ink_pixel(int x, int y, uint8_t color);
void ex_gfx_ink_line(int x0,int y0,int x1,int y1,uint8_t color);
void ex_gfx_ink_erase_rect(int x,int y,int w,int h);
void ex_gfx_ink_composite(void);
const uint8_t *ex_gfx_ink_buffer(void);
#endif
