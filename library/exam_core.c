/* exam_core.c -- implementation of exam.h on top of exam_hw.h. Do not edit for a question. */
#include "exam.h"
#include "exam_hw.h"
#include "exam_config.h"

/* __attribute__((weak)) works on ARM Compiler 5, ARM Compiler 6 and GCC */
#define EXAM_WEAK __attribute__((weak))

EXAM_WEAK void app_init(void) {}
EXAM_WEAK void app_key(int k) { (void)k; }
EXAM_WEAK void app_pb15(void) {}
EXAM_WEAK void app_tick(void) {}
EXAM_WEAK void app_draw(void) {}
EXAM_WEAK void app_key_up(int k, uint32_t held_ms) { (void)k; (void)held_ms; }

/* ------------------------------------------------------------------ time */
static uint32_t s_now, s_game, s_last_poll, s_last_frame;
static int s_paused;
uint32_t now_ms(void) { return s_now; }
uint32_t game_ms(void) { return s_game; }
void game_pause(int on) { s_paused = on ? 1 : 0; }
void game_pause_toggle(void) { s_paused = !s_paused; }
int game_paused(void) { return s_paused; }
static int every_on(uint32_t clock, uint32_t *t, uint32_t period)
{
    uint32_t d;
    if (!t || period == 0u) return 0;
    d = (uint32_t)(clock - *t);
    if (d < period) return 0;
    if (d >= 2u * period) *t = clock; else *t += period;
    return 1;
}
int every(uint32_t *t, uint32_t period_ms) { return every_on(s_game, t, period_ms); }
int every_real(uint32_t *t, uint32_t period_ms) { return every_on(s_now, t, period_ms); }
void timer_reset(uint32_t *t) { if (t) *t = s_game; }
uint32_t since(uint32_t t) { return (uint32_t)(s_game - t); }
int blink(uint32_t period_ms) { return period_ms ? (int)((s_now / period_ms) & 1u) == 0 : 1; }

/* ------------------------------------------------------------------ random */
#define RNG_DEFAULT 0x6D2B79F5u
static uint32_t s_rng = RNG_DEFAULT;
static int s_rng_has_input;
void rand_seed(uint32_t seed) { s_rng = seed ? seed : RNG_DEFAULT; }
void exam_replay_seed(uint32_t seed)
{
    rand_seed(seed);
    s_rng_has_input = 1;
}
static uint32_t rng_next(void)
{
    uint32_t x = s_rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    s_rng = x ? x : RNG_DEFAULT;
    return s_rng;
}
static void rng_mix(uint32_t v) { s_rng ^= v * 2654435761u + 0x9E3779B9u; if (!s_rng) s_rng = 1u; rng_next(); }
static void rng_input(uint32_t timing)
{
    if (!s_rng_has_input) {
        s_rng = RNG_DEFAULT;
        s_rng_has_input = 1;
    }
    rng_mix(timing);
}
int rand_int(int lo, int hi)
{
    uint32_t span;
    if (hi < lo) { int t = lo; lo = hi; hi = t; }
    span = (uint32_t)(hi - lo) + 1u;
    return lo + (int)(rng_next() % span);
}

/* ------------------------------------------------------------------ tools */
int clamp(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
int iabs(int v) { return v < 0 ? -v : v; }
int sign(int v) { return (v > 0) - (v < 0); }
int rect_overlap(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh)
{
    return aw > 0 && ah > 0 && bw > 0 && bh > 0 && ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}
int point_in_rect(int px, int py, int x, int y, int w, int h)
{
    return px >= x && py >= y && px < x + w && py < y + h;
}
int circle_overlap(int x1, int y1, int r1, int x2, int y2, int r2)
{
    long dx = x1 - x2, dy = y1 - y2, r = r1 + r2;
    return dx * dx + dy * dy <= r * r;
}

/* ------------------------------------------------------------------ input */
static const uint8_t s_keymap[10] = EXAM_KEYMAP;
static int s_key_cand, s_key_stable, s_key_boot;   /* s_key_boot：開機時已經按著的鍵（放開前不算按下） */
static uint32_t s_key_t, s_key_down_t, s_last_key;
static int s_lcd_asleep;

uint32_t key_idle_ms(void) { return s_now - s_last_key; }
void lcd_sleep(int on)
{
    on = !!on;
    if (on == s_lcd_asleep) return;
    s_lcd_asleep = on;
    hw_lcd_sleep(on);
    if (!on) s_last_frame = s_now - EXAM_FRAME_MS;
}
static int map_key(int raw) { return (raw >= 0 && raw <= 9) ? s_keymap[raw] : 0; }
int key_held(int k) { return k != 0 && s_key_stable == k; }
int key_any_held(void) { return s_key_stable; }
int pb15_held(void) { return hw_pb15_down(); }

/* ------------------------------------------------------------------ frame */
static uint8_t s_ink[1024];
static uint8_t *s_fb;
static void put(uint8_t *buf, int x, int y, int c)
{
    int i; uint8_t m;
    if (x < 0 || y < 0 || x >= LCD_W || y >= LCD_H) return;
    i = (y >> 3) * LCD_W + x; m = (uint8_t)(1u << (y & 7));
    if (c == 2) buf[i] ^= m;
    else if (c) buf[i] |= m;
    else buf[i] &= (uint8_t)~m;
}
static int getp(const uint8_t *buf, int x, int y)
{
    if (x < 0 || y < 0 || x >= LCD_W || y >= LCD_H) return 0;
    return (buf[(y >> 3) * LCD_W + x] >> (y & 7)) & 1;
}
static void line_into(uint8_t *buf, int x0, int y0, int x1, int y1, int c)
{
    int dx = iabs(x1 - x0), dy = -iabs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy, e2, n = 0;
    for (;;) {
        put(buf, x0, y0, c);
        if ((x0 == x1 && y0 == y1) || ++n > 4096) break;
        e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}
static void fill_into(uint8_t *buf, int x, int y, int w, int h, int c)
{
    int xx, yy;
    if (w <= 0 || h <= 0) return;
    for (yy = y; yy < y + h; yy++) {
        if (yy < 0 || yy >= LCD_H) continue;
        for (xx = x; xx < x + w; xx++) put(buf, xx, yy, c);
    }
}
static void rect_into(uint8_t *buf, int x, int y, int w, int h, int c)
{
    if (w <= 0 || h <= 0) return;
    if (w == 1 || h == 1) { fill_into(buf, x, y, w, h, c); return; }
    line_into(buf, x, y, x + w - 1, y, c);
    line_into(buf, x, y + h - 1, x + w - 1, y + h - 1, c);
    if (h > 2) {
        line_into(buf, x, y + 1, x, y + h - 2, c);
        line_into(buf, x + w - 1, y + 1, x + w - 1, y + h - 2, c);
    }
}
static void circle_into(uint8_t *buf, int cx, int cy, int r, int c)
{
    int x = r, y = 0, err = 1 - r;
    if (r < 0 || r > 200) return;
    if (r == 0) { put(buf, cx, cy, c); return; }
    while (x >= y) {
        put(buf, cx + x, cy + y, c); put(buf, cx + y, cy + x, c);
        put(buf, cx - y, cy + x, c); put(buf, cx - x, cy + y, c);
        put(buf, cx - x, cy - y, c); put(buf, cx - y, cy - x, c);
        put(buf, cx + y, cy - x, c); put(buf, cx + x, cy - y, c);
        y++;
        if (err < 0) err += 2 * y + 1; else { x--; err += 2 * (y - x) + 1; }
    }
}
static void fcircle_into(uint8_t *buf, int cx, int cy, int r, int c)
{
    int dx, dy;
    if (r < 0 || r > 200) return;
    for (dy = -r; dy <= r; dy++) for (dx = -r; dx <= r; dx++)
        if (dx * dx + dy * dy <= r * r + r) put(buf, cx + dx, cy + dy, c);
}
int bitmap_pixel(const ExBitmap *img, int x, int y)
{
    if (!img || !img->data || x < 0 || y < 0 || x >= (int)img->w || y >= (int)img->h) return 0;
    return (img->data[(y >> 3) * img->w + x] >> (y & 7)) & 1;
}
/* mode 0 transparent, 1 opaque, 2 invert ; rot 0..3 ; flip 1 = mirror left-right */
static void bmp_into(uint8_t *buf, int x, int y, const ExBitmap *img, int mode, int rot, int flip)
{
    int W, H, dx, dy, sx, sy, p, w, h;
    if (!img || !img->data || img->w == 0 || img->h == 0 || img->w > 256 || img->h > 256) return;
    w = img->w; h = img->h; rot &= 3;
    W = (rot & 1) ? h : w; H = (rot & 1) ? w : h;
    for (dy = 0; dy < H; dy++) {
        if (y + dy < 0 || y + dy >= LCD_H) continue;
        for (dx = 0; dx < W; dx++) {
            int ddx = flip ? (W - 1 - dx) : dx;
            if (x + dx < 0 || x + dx >= LCD_W) continue;
            if (rot == 0) { sx = ddx; sy = dy; }
            else if (rot == 1) { sx = dy; sy = h - 1 - ddx; }
            else if (rot == 2) { sx = w - 1 - ddx; sy = h - 1 - dy; }
            else { sx = w - 1 - dy; sy = ddx; }
            p = bitmap_pixel(img, sx, sy);
            if (mode == 1) put(buf, x + dx, y + dy, p);
            else if (p) put(buf, x + dx, y + dy, mode == 2 ? 2 : 1);
        }
    }
}

void draw_pixel(int x, int y, int color) { put(s_fb, x, y, color); }
int get_pixel(int x, int y) { return getp(s_fb, x, y); }
void draw_line(int x0, int y0, int x1, int y1, int color) { line_into(s_fb, x0, y0, x1, y1, color); }
void draw_rect(int x, int y, int w, int h, int color) { rect_into(s_fb, x, y, w, h, color); }
void fill_rect(int x, int y, int w, int h, int color) { fill_into(s_fb, x, y, w, h, color); }
void draw_circle(int cx, int cy, int r, int color) { circle_into(s_fb, cx, cy, r, color); }
void fill_circle(int cx, int cy, int r, int color) { fcircle_into(s_fb, cx, cy, r, color); }
void draw_triangle(int x0, int y0, int x1, int y1, int x2, int y2, int color)
{
    line_into(s_fb, x0, y0, x1, y1, color); line_into(s_fb, x1, y1, x2, y2, color); line_into(s_fb, x2, y2, x0, y0, color);
}
void exam_rect_corners(int x0, int y0, int x1, int y1, int color, int filled)
{
    int t;
    if (x1 < x0) { t = x0; x0 = x1; x1 = t; }
    if (y1 < y0) { t = y0; y0 = y1; y1 = t; }
    if (filled) fill_into(s_fb, x0, y0, x1 - x0 + 1, y1 - y0 + 1, color);
    else rect_into(s_fb, x0, y0, x1 - x0 + 1, y1 - y0 + 1, color);
}
void draw_bitmap(int x, int y, const ExBitmap *img) { bmp_into(s_fb, x, y, img, 0, 0, 0); }
void draw_bitmap_opaque(int x, int y, const ExBitmap *img) { bmp_into(s_fb, x, y, img, 1, 0, 0); }
void draw_bitmap_invert(int x, int y, const ExBitmap *img) { bmp_into(s_fb, x, y, img, 2, 0, 0); }
void draw_bitmap_rot(int x, int y, const ExBitmap *img, int rot) { bmp_into(s_fb, x, y, img, 0, rot, 0); }
void draw_bitmap_flip(int x, int y, const ExBitmap *img) { bmp_into(s_fb, x, y, img, 0, 0, 1); }
void draw_bitmap_raw(int x, int y, int w, int h, const unsigned char *data)
{
    ExBitmap b;
    if (w <= 0 || h <= 0) return;
    b.w = (uint16_t)w; b.h = (uint16_t)h; b.data = data;
    bmp_into(s_fb, x, y, &b, 0, 0, 0);
}
int bitmap_overlap(const ExBitmap *a, int ax, int ay, const ExBitmap *b, int bx, int by)
{
    int x0, y0, x1, y1, x, y;
    if (!a || !b) return 0;
    x0 = ax > bx ? ax : bx; y0 = ay > by ? ay : by;
    x1 = (ax + a->w < bx + b->w) ? ax + a->w : bx + b->w;
    y1 = (ay + a->h < by + b->h) ? ay + a->h : by + b->h;
    for (y = y0; y < y1; y++) for (x = x0; x < x1; x++)
        if (bitmap_pixel(a, x - ax, y - ay) && bitmap_pixel(b, x - bx, y - by)) return 1;
    return 0;
}

/* text */
static const uint8_t s_small[][5] = {
{7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},
{7,4,7,1,7},{7,4,7,5,7},{7,1,1,1,1},{7,5,7,5,7},{7,5,7,1,7},
{2,5,7,5,5},{6,5,6,5,6},{3,4,4,4,3},{6,5,5,5,6},{7,4,6,4,7},
{7,4,6,4,4},{3,4,5,5,3},{5,5,7,5,5},{7,2,2,2,7},{1,1,1,5,2},
{5,5,6,5,5},{4,4,4,4,7},{5,7,7,5,5},{5,7,7,7,5},{2,5,5,5,2},
{6,5,6,4,4},{2,5,5,7,3},{6,5,6,5,5},{3,4,2,1,6},{7,2,2,2,2},
{5,5,5,5,7},{5,5,5,5,2},{5,5,7,7,5},{5,5,2,5,5},{5,5,2,2,2},{7,1,2,4,7}
};
#include "exam_font5x7.h"
void draw_text5x7(int x, int y, const char *s)
{
    int dx, dy; unsigned char c;
    if (!s) return;
    while ((c = (unsigned char)*s++) != 0 && x < LCD_W) {
        if (c < 32u || c > 127u) c = '?';
        for (dx = 0; dx < 5; dx++) for (dy = 0; dy < 8; dy++)
            if ((exam_font5x7[(c - 32u) * 5u + dx] >> dy) & 1u) put(s_fb, x + dx, y + dy, 1);
        x += 6;
    }
}
void draw_text_small(int x, int y, const char *s)
{
    int dx, dy, idx; uint8_t row; char c;
    if (!s) return;
    while ((c = *s++) != 0 && x < LCD_W) {
        idx = -1;
        if (c >= '0' && c <= '9') idx = c - '0';
        else if (c >= 'a' && c <= 'z') idx = 10 + c - 'a';
        else if (c >= 'A' && c <= 'Z') idx = 10 + c - 'A';
        for (dy = 0; dy < 5; dy++) {
            row = idx >= 0 ? s_small[idx][dy] : 0;
            if (c == '-' && dy == 2) row = 7;
            if (c == ':' && (dy == 1 || dy == 3)) row = 2;
            if (c == '.' && dy == 4) row = 2;
            if (c == '!' && dy != 3) row = 2;
            for (dx = 0; dx < 3; dx++) if (row & (1u << (2 - dx))) put(s_fb, x + dx, y + dy, 1);
        }
        x += 4;
    }
}
void draw_text_color(int x, int y, const char *s, int color)
{
    const unsigned char *font = hw_font8x16();
    int dx, dy; unsigned char c;
    if (!s) return;
    while ((c = (unsigned char)*s++) != 0 && x < LCD_W) {
        if (c < 32u || c > 126u) c = '?';
        for (dx = 0; dx < 8; dx++) for (dy = 0; dy < 16; dy++)
            if ((font[(c - 32u) * 16u + dx + (dy / 8) * 8] >> (dy % 8)) & 1u) put(s_fb, x + dx, y + dy, color);
        x += 8;
    }
}
void draw_text(int x, int y, const char *s) { draw_text_color(x, y, s, 1); }
void print_line(int line, const char *s) { draw_text_color(0, line * 16, s, 1); }
void draw_number(int x, int y, int value) { char b[16]; sprintf(b, "%d", value); draw_text(x, y, b); }

/* ink layer */
void ink_pixel(int x, int y, int color) { put(s_ink, x, y, color); }
void ink_line(int x0, int y0, int x1, int y1, int color) { line_into(s_ink, x0, y0, x1, y1, color); }
void ink_rect(int x, int y, int w, int h, int color) { rect_into(s_ink, x, y, w, h, color); }
void ink_fill_rect(int x, int y, int w, int h, int color) { fill_into(s_ink, x, y, w, h, color); }
void ink_circle(int cx, int cy, int r, int color) { circle_into(s_ink, cx, cy, r, color); }
void ink_bitmap(int x, int y, const ExBitmap *img) { bmp_into(s_ink, x, y, img, 0, 0, 0); }
void ink_erase(int x, int y, int w, int h) { fill_into(s_ink, x, y, w, h, 0); }
void ink_clear(void) { memset(s_ink, 0, sizeof s_ink); }
int ink_get(int x, int y) { return getp(s_ink, x, y); }

/* ------------------------------------------------------------------ 7-seg, LED */
void seg_digit(int pos, int d) { if (pos >= 0 && pos < 4) hw_seg(pos, (d >= 0 && d <= 9) ? d : -1); }
void seg_clear(void) { int i; for (i = 0; i < 4; i++) hw_seg(i, -1); }
void seg_show(int n)
{
    int i;
    if (n < 0) { seg_clear(); return; }
    n %= 10000;
    for (i = 3; i >= 0; i--) {
        if (i == 3 || n > 0) { hw_seg(i, n % 10); n /= 10; }
        else hw_seg(i, -1);
    }
}
void seg_dot(int pos, int on) { hw_seg_dot(pos, on); }
static int seg_mask_from(const char *segs)
{
    int m = 0;
    if (!segs) return 0;
    for (; *segs; segs++) {
        char c = *segs;
        if (c >= 'A' && c <= 'G') c = (char)(c - 'A' + 'a');
        if (c >= 'a' && c <= 'g') m |= 1 << (c - 'a');
    }
    return m;
}
void seg_segments(int pos, const char *segs) { hw_seg_raw(pos, seg_mask_from(segs)); }
static const char *seg_shape(char c)
{
    switch (c) {
    case '0': case 'O': case 'D': return "abcdef"; case '1': case 'I': case 'l': return "bc"; case '2': case 'Z': case 'z': return "abdeg";
    case '3': return "abcdg"; case '4': return "bcfg"; case '5': case 'S': case 's': return "acdfg"; case '6': return "acdefg";
    case '7': return "abc"; case '8': case 'B': return "abcdefg"; case '9': case 'g': return "abcdfg";
    case 'A': case 'a': return "abcefg"; case 'b': return "cdefg"; case 'C': return "adef"; case 'c': return "deg";
    case 'd': return "bcdeg"; case 'E': case 'e': return "adefg"; case 'F': case 'f': return "aefg"; case 'G': return "acdef";
    case 'H': return "bcefg"; case 'h': return "cefg"; case 'i': return "c"; case 'J': case 'j': return "bcde"; case 'L': return "def";
    case 'n': case 'N': return "ceg"; case 'o': return "cdeg"; case 'P': case 'p': return "abefg"; case 'q': case 'Q': return "abcfg";
    case 'r': case 'R': return "eg"; case 't': case 'T': return "defg"; case 'U': case 'V': return "bcdef"; case 'u': case 'v': return "cde";
    case 'y': case 'Y': return "bcdfg"; case '-': return "g"; case '_': return "d"; case '=': return "dg"; case '^': return "ab";
    default: return "";
    }
}
void seg_char(int pos, char c) { seg_segments(pos, seg_shape(c)); }
void seg_text(const char *s)
{
    int pos = 0;
    seg_dot_clear();
    if (!s) s = "";
    while (*s && pos < 4) {
        if (*s == '.') { if (pos > 0) seg_dot(pos - 1, 1); s++; continue; }
        seg_char(pos, *s); pos++; s++;
        if (*s == '.') { seg_dot(pos - 1, 1); s++; }
    }
    while (pos < 4) { seg_char(pos, ' '); pos++; }
}
void seg_dot_clear(void) { int i; for (i = 0; i < 4; i++) hw_seg_dot(i, 0); }
void seg_show_dp(int value, int decimals)
{
    int i, min_digits;
    if (decimals < 0) decimals = 0;
    if (decimals > 3) decimals = 3;
    if (value < 0) { seg_clear(); seg_dot_clear(); return; }
    if (value > 9999) value = 9999;
    min_digits = decimals + 1;
    for (i = 3; i >= 0; i--) {
        if (3 - i < min_digits || value > 0) { hw_seg(i, value % 10); value /= 10; }
        else hw_seg(i, -1);
    }
    for (i = 0; i < 4; i++) hw_seg_dot(i, decimals > 0 && i == 3 - decimals);
}
void seg_show_zero(int n)
{
    int i;
    if (n < 0) n = -n;
    n %= 10000;
    for (i = 3; i >= 0; i--) { hw_seg(i, n % 10); n /= 10; }
}
void seg_pair(int a, int b)
{
    a = clamp(a, 0, 99); b = clamp(b, 0, 99);
    hw_seg(0, a / 10); hw_seg(1, a % 10); hw_seg(2, b / 10); hw_seg(3, b % 10);
}
static int s_ledmask_shadow;
static int s_led_dim[4] = {-1, -1, -1, -1}, s_rgb_dim[3] = {-1, -1, -1}, s_dim_on;
static int mask_to_left(int mask)
{
    int left = 0, i;
    for (i = 0; i < 4; i++) if (mask & (8 >> i)) left |= 1 << i;   /* bit3 -> leftmost */
#if EXAM_LED_REVERSED
    { int r = 0; for (i = 0; i < 4; i++) if (left & (1 << i)) r |= 8 >> i; left = r; }
#endif
    return left;
}
void led_mask(int mask)
{
    int i;
    s_ledmask_shadow = mask & 0xF;
    for (i = 0; i < 4; i++) s_led_dim[i] = -1;
    s_dim_on = s_rgb_dim[0] >= 0 || s_rgb_dim[1] >= 0 || s_rgb_dim[2] >= 0;
    hw_leds_left(mask_to_left(mask));
}
void led_count_right(int n)
{
    static const int masks[5] = {0x0, 0x1, 0x3, 0x7, 0xF};
    led_mask(masks[clamp(n, 0, 4)]);
}
void led_count(int n)
{
    static const int masks[5] = {0x0, 0x8, 0xC, 0xE, 0xF};
    led_mask(masks[clamp(n, 0, 4)]);
}
static int s_rgb_shadow[3];
void rgb_led(int r, int g, int b)
{
    hw_rgb_pwm(-1, 0, 0);
    s_rgb_shadow[0] = !!r; s_rgb_shadow[1] = !!g; s_rgb_shadow[2] = !!b;
    s_rgb_dim[0] = s_rgb_dim[1] = s_rgb_dim[2] = -1;
    s_dim_on = s_led_dim[0] >= 0 || s_led_dim[1] >= 0 || s_led_dim[2] >= 0 || s_led_dim[3] >= 0;
    hw_rgb(r, g, b);
}
/* software PWM for LED / RGB brightness: 10 ms period, 1 ms steps (driven by the 1 ms tick) */
static void dim_service(void)
{
    int ph, i, mask = 0, rgb[3];
    if (!s_dim_on) return;
    ph = (int)(s_now % 10u) * 10;                         /* 0,10,...,90 */
    for (i = 0; i < 4; i++) {
        int on = s_led_dim[i] >= 0 ? (ph < s_led_dim[i]) : ((s_ledmask_shadow >> (3 - i)) & 1);
        if (on) mask |= 8 >> i;
    }
    hw_leds_left(mask_to_left(mask) | 0x100);             /* 0x100 = PWM frame (simulator does not log it) */
    for (i = 0; i < 3; i++) rgb[i] = s_rgb_dim[i] >= 0 ? (ph < s_rgb_dim[i]) : s_rgb_shadow[i];
    hw_rgb(rgb[0], rgb[1], rgb[2]);
}

/* ------------------------------------------------------------------ sound */
static uint32_t s_beep_end;
static int s_beeping;
static const int *s_mel;
static int s_mel_n, s_mel_i, s_mel_gap, s_mel_stage;
static uint32_t s_mel_t;
static int s_pwm_hz, s_route_pwm, s_pwm_timed;
static uint32_t s_pwm_end;
static void pwm_set(int hz) { if (hz != s_pwm_hz) { hw_pwm(hz); s_pwm_hz = hz; } }
static void pwm_release(void) { s_pwm_timed = 0; if (s_pwm_hz) { hw_pwm(0); s_pwm_hz = 0; } }
static void tone_hw_stop(void) { hw_tone_stop(); if (s_route_pwm) pwm_release(); }
static int hz_ok(int hz) { return hz < 100 ? 100 : (hz > 5000 ? 5000 : hz); }
static void tone_on(int hz, int ms)
{
    if (hz <= 0 || ms <= 0) { tone_hw_stop(); s_beeping = 0; return; }
    hz = hz_ok(hz);
    if (s_route_pwm) { hw_tone_stop(); s_pwm_timed = 0; pwm_set(hz); }
    else { pwm_release(); hw_tone(hz, ms); }
    s_beeping = 1; s_beep_end = s_now + (uint32_t)ms;
}
void beep(int hz, int ms) { s_mel = 0; tone_on(hz, ms); }
void beep_stop(void) { s_mel = 0; tone_hw_stop(); s_beeping = 0; }
int beep_busy(void) { return s_beeping || s_mel != 0 || s_pwm_timed; }
static int s_mel_buf[256];   /* 複製一份：AI 傳區域陣列也不會在函式結束後讀到垃圾 */
void melody_play(const int *notes, int count, int gap_ms)
{
    int i, n = 0;
    beep_stop();
    if (!notes || count <= 0) return;
    if (count > 128) count = 128;
    for (i = 0; i < count; i++) {
        int hz = notes[2 * i], ms = notes[2 * i + 1];
        if (hz < 0 || hz > 20000 || ms <= 0 || ms > 10000) break;   /* count 傳錯讀到陣列外：到此為止 */
        s_mel_buf[2 * n] = hz; s_mel_buf[2 * n + 1] = ms; n++;
    }
    if (n <= 0) return;
    s_mel = s_mel_buf; s_mel_n = n; s_mel_i = 0; s_mel_gap = gap_ms < 0 ? 0 : gap_ms;
    s_mel_stage = 1; s_mel_t = s_now;
    tone_on(s_mel_buf[0], s_mel_buf[1]);
}
void melody_stop(void) { beep_stop(); }
void melody_notes(const int *hz, int count, int ms_each, int gap_ms)
{
    static int buf[256];
    int i;
    if (!hz || count <= 0) { beep_stop(); return; }
    if (count > 128) count = 128;
    if (ms_each <= 0) ms_each = 200;
    for (i = 0; i < count; i++) { buf[2 * i] = hz[i]; buf[2 * i + 1] = ms_each; }
    melody_play(buf, count, gap_ms);
}

/* ---- Lab8：PWM 連續音（PB11）、VR1（ADC7） ---- */
void pwm_tone(int hz)
{
    if (hz <= 0) { pwm_release(); return; }
    hz = hz_ok(hz);
    if (s_beeping || s_mel) { s_mel = 0; hw_tone_stop(); s_beeping = 0; }
    s_pwm_timed = 0;
    pwm_set(hz);
}
void pwm_off(void) { if (s_route_pwm) { s_mel = 0; s_beeping = 0; } pwm_release(); }
int pwm_hz(void) { return s_pwm_hz; }
void pwm_beep(int hz, int ms)
{
    s_mel = 0; s_beeping = 0; hw_tone_stop();
    if (hz <= 0 || ms <= 0) { pwm_release(); return; }
    pwm_set(hz_ok(hz));
    s_pwm_timed = 1; s_pwm_end = s_now + (uint32_t)ms;
}
void sound_use_pwm(int on) { beep_stop(); pwm_release(); s_route_pwm = on ? 1 : 0; }
int pwm_busy(void) { return s_pwm_hz != 0; }
int vr_read(void) { int v = hw_vr(); return v < 0 ? 0 : (v > 4095 ? 4095 : v); }
int vr_map(int lo, int hi) { return lo + (int)((long)(hi - lo) * vr_read() / 4095L); }
int melody_busy(void) { return s_mel != 0; }
static void sound_service(void)
{
    if (s_pwm_timed && (int32_t)(s_now - s_pwm_end) >= 0) pwm_release();
    if (s_beeping && (int32_t)(s_now - s_beep_end) >= 0) { s_beeping = 0; tone_hw_stop(); }
    if (!s_mel) return;
    if (s_mel_stage == 1) {
        if ((uint32_t)(s_now - s_mel_t) >= (uint32_t)s_mel[2 * s_mel_i + 1]) {
            tone_hw_stop(); s_beeping = 0; s_mel_stage = 2; s_mel_t = s_now;
        }
    } else if ((uint32_t)(s_now - s_mel_t) >= (uint32_t)s_mel_gap) {
        if (++s_mel_i >= s_mel_n) { s_mel = 0; return; }
        s_mel_stage = 1; s_mel_t = s_now;
        if (s_mel[2 * s_mel_i] > 0) tone_on(s_mel[2 * s_mel_i], s_mel[2 * s_mel_i + 1]);
    }
}

/* ------------------------------------------------------------------ loop */
static void compose(void)
{
    memcpy(s_fb, s_ink, 1024);
    app_draw();
}
static void one_ms(void)
{
    int raw = map_key(hw_scan_key());
    if (raw != s_key_cand) { s_key_cand = raw; s_key_t = s_now; }
    else if (s_key_stable != s_key_cand && (uint32_t)(s_now - s_key_t) >= EXAM_DEBOUNCE_MS) {
        int prev = s_key_stable;
        uint32_t held = (uint32_t)(s_now - s_key_down_t);
        s_key_stable = s_key_cand;
        s_key_down_t = s_now;
        if (prev && prev != s_key_boot) app_key_up(prev, held);
        if (prev == s_key_boot) s_key_boot = 0;
        if (s_key_stable) { s_last_key = s_now; rng_input(s_now); app_key(s_key_stable); }
    }
    if (hw_take_pb15()) { s_last_key = s_now; rng_input(s_now ^ 0x55AAu); app_pb15(); }
    sound_service();
    dim_service();
    app_tick();
}
void exam_boot(void)
{
    hw_init();
    s_fb = hw_frame();
    memset(s_ink, 0, sizeof s_ink);
    s_now = s_last_poll = s_last_key = hw_ms();
    s_lcd_asleep = 0;
    s_rng = RNG_DEFAULT;
    s_rng_has_input = 0;
    s_game = 0; s_paused = 0;
    s_key_boot = s_key_cand = s_key_stable = map_key(hw_scan_key());   /* 重開機時手還按著（例：按 9 重開）不能再觸發一次 */
    s_key_t = s_key_down_t = s_now;
    seg_clear(); led_mask(0); rgb_led(0, 0, 0);
    app_init();
    s_last_frame = s_now;
    if (!s_lcd_asleep) compose();
}
void exam_poll(void)
{
    uint32_t t = hw_ms(), d;
    if (t == s_last_poll) return;
    d = (uint32_t)(t - s_last_poll);
    if (d > 50u) d = 50u;   /* never replay a huge gap */
    while (d--) {
        s_now++;
        if (!s_paused) s_game++;
        one_ms();
    }
    s_last_poll = t;
    if (!s_lcd_asleep && (uint32_t)(s_now - s_last_frame) >= EXAM_FRAME_MS) { s_last_frame = s_now; compose(); }
}

/* ================================================================== extended tools */
void print_line_right(int line, const char *s) { int n = s ? (int)strlen(s) : 0; draw_text_color(LCD_W - n * 8, line * 16, s, 1); }
void print_line_center(int line, const char *s) { int n = s ? (int)strlen(s) : 0; draw_text_color((LCD_W - n * 8) / 2, line * 16, s, 1); }
void draw_text_center(int y, const char *s) { int n = s ? (int)strlen(s) : 0; draw_text_color((LCD_W - n * 8) / 2, y, s, 1); }

int draw_marquee(int y, const char *s, uint32_t start, int ms_per_px, int loop)
{
    int w, travel, off, x;
    if (!s) return 0;
    if (ms_per_px <= 0) ms_per_px = 1;
    w = (int)strlen(s) * 8;
    travel = LCD_W + w;                       /* from fully right of screen to fully left */
    off = (int)(since(start) / (uint32_t)ms_per_px);
    if (!loop && off >= travel) return 0;
    if (loop) off %= travel;
    x = LCD_W - off;
    draw_text_color(x, y, s, 1);
    return 1;
}

int text_w(const char *s) { return s ? (int)strlen(s) * 8 : 0; }
int draw_text_move(const char *s, int x0, int y0, int x1, int y1, uint32_t start, int ms_per_px, int loop)
{
    int dx, dy, dist, off, x, y, done = 0;
    if (!s) return 0;
    if (ms_per_px <= 0) ms_per_px = 1;
    dx = x1 - x0; dy = y1 - y0;
    dist = (dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy) ? (dx < 0 ? -dx : dx) : (dy < 0 ? -dy : dy);
    off = (int)(since(start) / (uint32_t)ms_per_px);
    if (dist == 0) { draw_text_color(x0, y0, s, 1); return 0; }
    if (loop) off %= (dist + 1);
    else if (off >= dist) { off = dist; done = 1; }
    x = x0 + dx * off / dist; y = y0 + dy * off / dist;
    draw_text_color(x, y, s, 1);
    return done ? 0 : 1;
}
void seg_scroll(const char *s, uint32_t start, int ms_per_step, int dir, int loop)
{
    char win[5]; int n, total, step, i, k;
    if (!s) s = "";
    if (ms_per_step <= 0) ms_per_step = 1;
    n = (int)strlen(s);
    total = n + 4;                                /* 從全空到整串移出 */
    step = (int)(since(start) / (uint32_t)ms_per_step);
    if (loop) step %= total; else if (step >= total) step = total - 1;
    for (i = 0; i < 4; i++) {
        k = dir == 0 ? step - 3 + i : n - 1 - step + i;   /* 視窗第 i 位對應字串第 k 個字 */
        win[i] = (k >= 0 && k < n) ? s[k] : ' ';
    }
    win[4] = 0;
    seg_text(win);
}

int blink_on_off(uint32_t on_ms, uint32_t off_ms)
{
    uint32_t p = on_ms + off_ms;
    return p ? (s_now % p) < on_ms : 1;
}
int blink_since(uint32_t t0, uint32_t on_ms, uint32_t off_ms)
{
    uint32_t p = on_ms + off_ms;
    return p ? (since(t0) % p) < on_ms : 1;
}
int timeline(uint32_t t0, const uint16_t *ms, int n)
{
    uint32_t el = since(t0), acc = 0u; int i;
    if (!ms || n <= 0) return -1;
    for (i = 0; i < n; i++) { acc += ms[i]; if (el < acc) return i; }
    return -1;
}
int timeline_onoff(uint32_t t0, int on_ms, int off_ms, int n, int *lit)
{
    uint32_t el = since(t0), per; int i;
    if (on_ms < 0) on_ms = 0;
    if (off_ms < 0) off_ms = 0;
    per = (uint32_t)(on_ms + off_ms);
    if (n <= 0 || per == 0u || el >= per * (uint32_t)n) { if (lit) *lit = 0; return -1; }
    i = (int)(el / per);
    if (lit) *lit = (el % per) < (uint32_t)on_ms;
    return i;
}
int anim_frame(uint32_t t0, uint32_t frame_ms, int nframes)
{
    if (nframes <= 0 || frame_ms == 0) return 0;
    return (int)((since(t0) / frame_ms) % (uint32_t)nframes);
}

void cd_start(ExCountdown *c, uint32_t total_ms) { if (!c) return; c->start = s_game; c->total = total_ms; c->running = 1; }
void cd_stop(ExCountdown *c) { if (c) c->running = 0; }
uint32_t cd_left_ms(const ExCountdown *c)
{
    uint32_t used;
    if (!c || !c->running) return 0;
    used = (uint32_t)(s_game - c->start);
    return used >= c->total ? 0u : c->total - used;
}
int cd_left_s(const ExCountdown *c) { return (int)((cd_left_ms(c) + 999u) / 1000u); }
int cd_done(const ExCountdown *c) { return c && c->running && cd_left_ms(c) == 0; }

int once(int *flag, int cond)
{
    if (!flag) return 0;
    if (cond && !*flag) { *flag = 1; return 1; }
    if (!cond) *flag = 0;
    return 0;
}
int cooldown(uint32_t *t, uint32_t ms)
{
    /* *t == 0 means "never used": the first call is always allowed */
    if (!t) return 0;
    if (*t == 0u || (uint32_t)(s_game + 1u - *t) >= ms) { *t = s_game + 1u; return 1; }
    return 0;
}

int arr_remove_at(int *a, int *n, int idx)
{
    int i;
    if (!a || !n || idx < 0 || idx >= *n) return 0;
    for (i = idx; i < *n - 1; i++) a[i] = a[i + 1];
    (*n)--;
    return 1;
}
int arr_insert_at(int *a, int *n, int cap, int idx, int v)
{
    int i;
    if (!a || !n || *n >= cap || idx < 0 || idx > *n) return 0;
    for (i = *n; i > idx; i--) a[i] = a[i - 1];
    a[idx] = v; (*n)++;
    return 1;
}
int arr_push(int *a, int *n, int cap, int v) { return arr_insert_at(a, n, cap, n ? *n : 0, v); }
int arr_find(const int *a, int n, int v) { int i; for (i = 0; i < n; i++) if (a[i] == v) return i; return -1; }
int arr_find_last(const int *a, int n, int v) { int i; for (i = n - 1; i >= 0; i--) if (a[i] == v) return i; return -1; }

int rand_int_not(int lo, int hi, int avoid)
{
    int v, tries = 0;
    if (lo == hi) return lo;
    do { v = rand_int(lo, hi); } while (v == avoid && ++tries < 50);
    return v;
}

void draw_bar(int x, int y, int w, int h, int value, int max)
{
    int fw;
    rect_into(s_fb, x, y, w, h, 1);
    if (max <= 0 || w <= 2 || h <= 2) return;
    value = clamp(value, 0, max);
    fw = (w - 2) * value / max;
    fill_into(s_fb, x + 1, y + 1, fw, h - 2, 1);
}

/* sin table for 0..90 degrees, value*1024 */
static const short s_sin90[91] = {
0,18,36,54,71,89,107,125,143,160,178,195,213,230,248,265,282,299,316,333,350,367,384,400,416,433,449,465,481,496,512,
527,543,558,573,587,602,616,630,644,658,672,685,698,711,724,737,749,761,773,784,796,807,818,828,839,849,859,868,878,887,
896,904,912,920,928,935,943,949,956,962,968,974,979,984,989,994,998,1002,1005,1008,1011,1014,1016,1018,1020,1022,1023,1023,1024,1024};
int isin(int deg)
{
    deg %= 360; if (deg < 0) deg += 360;
    if (deg <= 90) return s_sin90[deg];
    if (deg <= 180) return s_sin90[180 - deg];
    if (deg <= 270) return -s_sin90[deg - 180];
    return -s_sin90[360 - deg];
}
int icos(int deg) { return isin(deg + 90); }

void draw_text_invert(int x, int y, const char *s) { int n = s ? (int)strlen(s) : 0; fill_rect(x, y, n * 8, 16, 1); draw_text_color(x, y, s, 0); }
void print_line_invert(int line, const char *s) { fill_rect(0, line * 16, LCD_W, 16, 1); draw_text_color(0, line * 16, s, 0); }
void draw_bitmap_ex(int x, int y, const ExBitmap *img, int mode, int rot, int flip) { bmp_into(s_fb, x, y, img, mode, rot, flip ? 1 : 0); }
void seg_pair_nopad(int a, int b)
{
    a = clamp(a, -1, 99); b = clamp(b, -1, 99);
    hw_seg(0, a >= 10 ? a / 10 : -1); hw_seg(1, a >= 0 ? a % 10 : -1);
    hw_seg(2, b >= 10 ? b / 10 : -1); hw_seg(3, b >= 0 ? b % 10 : -1);
}

void draw_dash_line(int x0, int y0, int x1, int y1, int dash, int gap, int color)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y1 - y0 : y0 - y1;
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx - dy, e2, k = 0, cyc;
    if (dash <= 0) dash = 1;
    if (gap < 0) gap = 0;
    cyc = dash + gap;
    for (;;) {
        if (k % cyc < dash) draw_pixel(x0, y0, color);
        k++;
        if (x0 == x1 && y0 == y1) break;
        e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx) { err += dx; y0 += sy; }
    }
}
void draw_arc(int cx, int cy, int r, int start_deg, int end_deg, int color)
{
    int a, px, py, x, y, step = 3;
    if (end_deg < start_deg) { a = start_deg; start_deg = end_deg; end_deg = a; }
    px = cx + icos(start_deg) * r / 1024; py = cy - isin(start_deg) * r / 1024;
    for (a = start_deg + step; ; a += step) {
        if (a > end_deg) a = end_deg;
        x = cx + icos(a) * r / 1024; y = cy - isin(a) * r / 1024;
        draw_line(px, py, x, y, color); px = x; py = y;
        if (a >= end_deg) break;
    }
}
void draw_curve(int x0, int y0, int cx, int cy, int x1, int y1, int color)
{
    int i, n = 24, px = x0, py = y0, x, y, t, u;
    for (i = 1; i <= n; i++) {
        t = i * 1024 / n; u = 1024 - t;
        x = (int)(((long)u * u * x0 + 2L * u * t * cx + (long)t * t * x1) / (1024L * 1024L));
        y = (int)(((long)u * u * y0 + 2L * u * t * cy + (long)t * t * y1) / (1024L * 1024L));
        draw_line(px, py, x, y, color); px = x; py = y;
    }
}
void draw_wave(int x0, int x1, int y_mid, int amp, int period_px, int color)
{
    int x, y, py = 0, first = 1;
    if (period_px <= 0) period_px = 1;
    if (x1 < x0) { x = x0; x0 = x1; x1 = x; }
    for (x = x0; x <= x1; x++) {
        y = y_mid - isin((x - x0) * 360 / period_px) * amp / 1024;
        if (first) { draw_pixel(x, y, color); first = 0; } else draw_line(x - 1, py, x, y, color);
        py = y;
    }
}

void grid_init(ExGrid *g, unsigned char *cells, int cols, int rows, int x0, int y0, int cw, int ch)
{
    if (!g) return;
    g->cells = cells; g->cols = cols; g->rows = rows; g->x0 = x0; g->y0 = y0; g->cw = cw; g->ch = ch;
}
int grid_in(const ExGrid *g, int c, int r) { return g && c >= 0 && r >= 0 && c < g->cols && r < g->rows; }
int grid_get(const ExGrid *g, int c, int r) { return grid_in(g, c, r) && g->cells ? g->cells[r * g->cols + c] : -1; }
void grid_set(ExGrid *g, int c, int r, int v) { if (grid_in(g, c, r) && g->cells) g->cells[r * g->cols + c] = (unsigned char)v; }
void grid_fill(ExGrid *g, int v) { if (g && g->cells) memset(g->cells, v, (size_t)(g->cols * g->rows)); }
int grid_count(const ExGrid *g, int v) { int i, n = 0; if (!g || !g->cells) return 0; for (i = 0; i < g->cols * g->rows; i++) if (g->cells[i] == v) n++; return n; }
int grid_px(const ExGrid *g, int c) { return g->x0 + c * g->cw; }
int grid_py(const ExGrid *g, int r) { return g->y0 + r * g->ch; }
int grid_col_at(const ExGrid *g, int x) { int c; if (x < g->x0) return -1; c = (x - g->x0) / g->cw; return c < g->cols ? c : -1; }
int grid_row_at(const ExGrid *g, int y) { int r; if (y < g->y0) return -1; r = (y - g->y0) / g->ch; return r < g->rows ? r : -1; }
void grid_draw_lines(const ExGrid *g)
{
    int i, w = g->cols * g->cw, h = g->rows * g->ch;
    for (i = 0; i <= g->cols; i++) line_into(s_fb, g->x0 + i * g->cw - (i == g->cols), g->y0, g->x0 + i * g->cw - (i == g->cols), g->y0 + h - 1, 1);
    for (i = 0; i <= g->rows; i++) line_into(s_fb, g->x0, g->y0 + i * g->ch - (i == g->rows), g->x0 + w - 1, g->y0 + i * g->ch - (i == g->rows), 1);
}
void grid_draw_cell(const ExGrid *g, int c, int r, int filled)
{
    int x = grid_px(g, c), y = grid_py(g, r);
    if (filled) fill_into(s_fb, x, y, g->cw - 1, g->ch - 1, 1);
    else rect_into(s_fb, x, y, g->cw - 1, g->ch - 1, 1);
}
void grid_draw_bitmap(const ExGrid *g, int c, int r, const ExBitmap *img)
{
    if (!img) return;
    bmp_into(s_fb, grid_px(g, c) + (g->cw - (int)img->w) / 2, grid_py(g, r) + (g->ch - (int)img->h) / 2, img, 0, 0, 0);
}
void grid_random_empty(const ExGrid *g, int empty_v, int *c, int *r)
{
    int n = grid_count(g, empty_v), k, i;
    *c = -1; *r = -1;
    if (n <= 0) return;
    k = rand_int(0, n - 1);
    for (i = 0; i < g->cols * g->rows; i++) {
        if (g->cells[i] == empty_v) {
            if (k == 0) { *c = i % g->cols; *r = i / g->cols; return; }
            k--;
        }
    }
}

int obj_spawn(ExObj *pool, int n)
{
    int i;
    for (i = 0; i < n; i++) if (!pool[i].on) { memset(&pool[i], 0, sizeof pool[i]); pool[i].on = 1; return i; }
    return -1;
}
void obj_clear(ExObj *pool, int n) { int i; for (i = 0; i < n; i++) pool[i].on = 0; }
int obj_count(const ExObj *pool, int n) { int i, k = 0; for (i = 0; i < n; i++) if (pool[i].on) k++; return k; }
void obj_move_all(ExObj *pool, int n) { int i; for (i = 0; i < n; i++) if (pool[i].on) { pool[i].x += pool[i].vx; pool[i].y += pool[i].vy; } }
void obj_kill_outside(ExObj *pool, int n, int x0, int y0, int x1, int y1)
{
    int i;
    for (i = 0; i < n; i++) {
        ExObj *o = &pool[i];
        if (o->on && (o->x + o->w <= x0 || o->x >= x1 || o->y + o->h <= y0 || o->y >= y1)) o->on = 0;
    }
}
int obj_hit(const ExObj *a, const ExObj *b) { return a && b && a->on && b->on && rect_overlap(a->x, a->y, a->w, a->h, b->x, b->y, b->w, b->h); }
int obj_hit_rect(const ExObj *a, int x, int y, int w, int h) { return a && a->on && rect_overlap(a->x, a->y, a->w, a->h, x, y, w, h); }
int obj_first_hit(const ExObj *pool, int n, int x, int y, int w, int h) { int i; for (i = 0; i < n; i++) if (obj_hit_rect(&pool[i], x, y, w, h)) return i; return -1; }
void obj_draw(const ExObj *o)
{
    if (!o || !o->on) return;
    if (o->img) bmp_into(s_fb, o->x, o->y, o->img, 0, 0, o->flip);
    else if (o->w > 0 && o->h > 0) fill_into(s_fb, o->x, o->y, o->w, o->h, 1);
}
void obj_draw_all(const ExObj *pool, int n) { int i; for (i = 0; i < n; i++) obj_draw(&pool[i]); }

/* ================================================================== more tools */
void lcd_printf(int line, const char *fmt, ...)
{
    char b[40]; va_list ap;
    va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    draw_text_color(0, line * 16, b, 1);
}
void draw_printf(int x, int y, const char *fmt, ...)
{
    char b[40]; va_list ap;
    va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    draw_text_color(x, y, b, 1);
}
void led_set(int pos, int on)
{
    int bitv; int s_ledmask = s_ledmask_shadow;
    if (pos < 0 || pos > 3) return;
    bitv = 8 >> pos;                       /* pos 0 = leftmost = bit3 */
    if (on) s_ledmask |= bitv; else s_ledmask &= ~bitv;
    led_mask(s_ledmask);
}
void led_toggle(int pos) { if (pos >= 0 && pos <= 3) led_set(pos, !(s_ledmask_shadow & (8 >> pos))); }
int led_get(int pos) { return (pos >= 0 && pos <= 3) ? ((s_ledmask_shadow >> (3 - pos)) & 1) : 0; }
uint32_t key_held_ms(int k) { return key_held(k) ? (uint32_t)(s_now - s_key_down_t) : 0u; }
void draw_bitmap_clip(int x, int y, const ExBitmap *img, int cx, int cy, int cw, int ch)
{
    int sx, sy;
    if (!img || !img->data) return;
    for (sy = 0; sy < (int)img->h; sy++) for (sx = 0; sx < (int)img->w; sx++) {
        int px = x + sx, py = y + sy;
        if (px < cx || py < cy || px >= cx + cw || py >= cy + ch) continue;
        if (bitmap_pixel(img, sx, sy)) put(s_fb, px, py, 1);
    }
}
void draw_bitmap_scale(int x, int y, const ExBitmap *img, int scale)
{
    int sx, sy;
    if (!img || !img->data || scale < 1) return;
    for (sy = 0; sy < (int)img->h; sy++) for (sx = 0; sx < (int)img->w; sx++)
        if (bitmap_pixel(img, sx, sy)) fill_into(s_fb, x + sx * scale, y + sy * scale, scale, scale, 1);
}
void hwtimer_start(uint32_t period_ms) { hw_timer2_start(period_ms); }
void hwtimer_stop(void) { hw_timer2_stop(); }
int hwtimer_take(void) { return hw_timer2_take(); }

/* ------------------------------------------------------------------ 題型元件 */
/* 每一段用哪個時鐘：PHASE_REAL 標記的段 → 真實時間；沒標記的段，在「進入後的下一次 phase_update」決定：
 * 那時遊戲在暫停（例如剛 game_pause(1) 進入時停）→ 這一段改用真實時間，否則用遊戲時間。
 * 所以時停中的等待就算忘了標 PHASE_REAL 也不會卡死；一般段落在玩家按暫停時照樣凍結。 */
static void phase_mark(ExPhase *p)
{
    p->t0 = s_game; p->t0n = s_now;
    p->clk = (p->idx >= 0 && p->idx < 32 && ((p->real_mask >> p->idx) & 1u)) ? 2 : 0;
}
static uint32_t phase_el(const ExPhase *p)
{
    int real = p->clk == 2 || (p->clk == 0 && s_paused);
    return real ? (uint32_t)(s_now - p->t0n) : (uint32_t)(s_game - p->t0);
}
void phase_start(ExPhase *p, const int *ms, int n, uint32_t real_mask, int loop)
{
    if (!p) return;
    p->ms = ms; p->n = n; p->real_mask = real_mask; p->loop = loop; p->cycles = 0;
    p->idx = (ms && n > 0) ? 0 : -1; p->fresh = p->idx >= 0;
    phase_mark(p);
}
int phase_update(ExPhase *p)
{
    int d;
    if (!p || !p->ms || p->idx < 0 || p->idx >= p->n) return -1;   /* 還沒 phase_start（全 0 的 static）也安全 */
    if (p->fresh) { p->fresh = 0; phase_mark(p); return p->idx; }
    if (p->clk == 0) p->clk = s_paused ? 2 : 1;
    d = p->ms[p->idx];
    if (d <= 0 || phase_el(p) < (uint32_t)d) return -1;
    p->idx++;
    if (p->idx >= p->n) {
        p->cycles++;
        if (!p->loop) { p->idx = -1; return PHASE_END; }
        p->idx = 0;
    }
    phase_mark(p);
    return p->idx;
}
int phase_now(const ExPhase *p) { return (p && p->ms && p->idx < p->n) ? p->idx : -1; }
int phase_cycles(const ExPhase *p) { return p ? p->cycles : 0; }
uint32_t phase_elapsed_ms(const ExPhase *p) { return (phase_now(p) < 0) ? 0 : phase_el(p); }
uint32_t phase_left_ms(const ExPhase *p)
{
    uint32_t e; int d;
    if (phase_now(p) < 0) return 0;
    d = p->ms[p->idx]; if (d <= 0) return 0;
    e = phase_elapsed_ms(p);
    return e >= (uint32_t)d ? 0 : (uint32_t)d - e;
}
void phase_goto(ExPhase *p, int idx) { if (!p || !p->ms || idx < 0 || idx >= p->n) return; p->idx = idx; p->fresh = 1; phase_mark(p); }
void phase_stop(ExPhase *p) { if (p) { p->idx = -1; p->fresh = 0; } }

void timed_start(ExTimed *t, uint32_t ms) { if (t) { t->real = 0; t->t0 = s_game; t->ms = ms; t->on = 1; } }
void timed_start_real(ExTimed *t, uint32_t ms) { if (t) { t->real = 1; t->t0 = s_now; t->ms = ms; t->on = 1; } }
uint32_t timed_left_ms(const ExTimed *t)
{
    uint32_t e;
    if (!t || !t->on) return 0;
    e = (uint32_t)((t->real ? s_now : s_game) - t->t0);
    return e >= t->ms ? 0 : t->ms - e;
}
int timed_on(ExTimed *t)
{
    if (!t || !t->on) return 0;
    if (timed_left_ms(t) == 0) { t->on = 0; return 0; }
    return 1;
}
void timed_stop(ExTimed *t) { if (t) t->on = 0; }

void mover_set(ExMover *m, int x, int y)
{
    if (!m) return;
    m->x = clamp(x, m->x0, m->x1);
    m->y = clamp(y, m->y0, m->y1);
}
void mover_init(ExMover *m, int x, int y, int w, int h, int x0, int y0, int x1, int y1, int step_px, int period_ms, int mode)
{
    if (!m) return;
    m->w = w; m->h = h; m->x0 = x0; m->y0 = y0; m->x1 = x1; m->y1 = y1;
    m->step = step_px > 0 ? step_px : 1; m->period = period_ms > 0 ? (uint32_t)period_ms : 1u;
    m->mode = mode; m->dirx = m->diry = 0; m->held = 0; m->t = s_game;
    m->ku = 2; m->kd = 8; m->kl = 4; m->kr = 6; m->ks = 5;
    mover_set(m, x, y);
}
void mover_keys(ExMover *m, int up, int down, int left, int right, int stop)
{
    if (!m) return;
    m->ku = up; m->kd = down; m->kl = left; m->kr = right; m->ks = stop;
}
static int mover_dir(const ExMover *m, int k, int *dx, int *dy)
{
    *dx = 0; *dy = 0;
    if (k <= 0) return 0;
    if (!m->ku && !m->kd && !m->kl && !m->kr) {   /* 自己填欄位、沒呼叫 mover_init：用預設 2/8/4/6 */
        if (k == 2) *dy = -1; else if (k == 8) *dy = 1; else if (k == 4) *dx = -1; else if (k == 6) *dx = 1; else return 0;
        return 1;
    }
    if (k == m->ku) *dy = -1; else if (k == m->kd) *dy = 1; else if (k == m->kl) *dx = -1; else if (k == m->kr) *dx = 1; else return 0;
    return 1;
}
static int mover_go(ExMover *m, int dx, int dy)
{
    int ox = m->x, oy = m->y;
    mover_set(m, m->x + dx * m->step, m->y + dy * m->step);
    return m->x != ox || m->y != oy;
}
int mover_key(ExMover *m, int k)
{
    int dx, dy;
    if (!m) return 0;
    if (k > 0 && k == (m->ks ? m->ks : (!m->ku && !m->kd && !m->kl && !m->kr ? 5 : -1)) && m->mode != MOVE_STEP) { m->dirx = m->diry = 0; return 1; }
    if (!mover_dir(m, k, &dx, &dy)) return 0;
    if (m->mode == MOVE_STEP) { mover_go(m, dx, dy); return 1; }
    if (m->dirx != dx || m->diry != dy || m->mode == MOVE_HOLD) m->t = s_game;   /* 換方向從現在起算一格 */
    m->dirx = dx; m->diry = dy; m->held = k;
    return 1;
}
int mover_tick(ExMover *m)
{
    int moved = 0;
    if (!m || m->mode == MOVE_STEP || m->period == 0) return 0;   /* 沒 mover_init 不動 */
    if (m->mode == MOVE_HOLD && (m->held == 0 || !key_held(m->held))) { m->dirx = m->diry = 0; m->held = 0; m->t = s_game; return 0; }
    if (m->dirx == 0 && m->diry == 0) { m->t = s_game; return 0; }
    while ((uint32_t)(s_game - m->t) >= m->period) { m->t += m->period; moved |= mover_go(m, m->dirx, m->diry); }
    return moved;
}
void mover_stop(ExMover *m) { if (m) { m->dirx = m->diry = 0; m->held = 0; } }

void shot_clear(ExShooter *g) { int i; if (!g) return; for (i = 0; i < EX_SHOT_MAX; i++) g->s[i].on = 0; }
void shot_init(ExShooter *g, int max_alive, int w, int h, int vx, int vy, int move_period_ms, int cooldown_ms)
{
    if (!g) return;
    shot_clear(g);
    g->max = clamp(max_alive, 1, EX_SHOT_MAX); g->w = w; g->h = h; g->vx = vx; g->vy = vy;
    g->period = move_period_ms > 0 ? (uint32_t)move_period_ms : 1u; g->t_move = s_game;
    g->cd = cooldown_ms > 0 ? (uint32_t)cooldown_ms : 0u; g->t_fire = s_game; g->fired = 0;
}
int shot_count(const ExShooter *g) { int i, n = 0; if (!g) return 0; for (i = 0; i < EX_SHOT_MAX; i++) n += g->s[i].on; return n; }
int shot_fire(ExShooter *g, int x, int y)
{
    int i;
    if (!g || shot_count(g) >= g->max) return 0;                         /* 先看有沒有空位，失敗不動冷卻 */
    if (g->fired && (uint32_t)(s_game - g->t_fire) < g->cd) return 0;     /* 再看冷卻 */
    for (i = 0; i < EX_SHOT_MAX; i++) if (!g->s[i].on) {
        if (shot_count(g) == 0) g->t_move = s_game;
        g->s[i].on = 1; g->s[i].x = x; g->s[i].y = y; g->t_fire = s_game; g->fired = 1;
        return 1;
    }
    return 0;
}
void shot_tick(ExShooter *g, int x0, int y0, int x1, int y1)
{
    int i;
    if (!g || g->period == 0) return;
    if (shot_count(g) == 0) { g->t_move = s_game; return; }
    while ((uint32_t)(s_game - g->t_move) >= g->period) {
        g->t_move += g->period;
        for (i = 0; i < EX_SHOT_MAX; i++) if (g->s[i].on) {
            g->s[i].x += g->vx; g->s[i].y += g->vy;
            if (g->s[i].x + g->w - 1 < x0 || g->s[i].x > x1 || g->s[i].y + g->h - 1 < y0 || g->s[i].y > y1) g->s[i].on = 0;
        }
    }
}
int shot_hit(ExShooter *g, int x, int y, int w, int h)
{
    int i;
    if (!g) return 0;
    for (i = 0; i < EX_SHOT_MAX; i++) if (g->s[i].on && rect_overlap(g->s[i].x, g->s[i].y, g->w, g->h, x, y, w, h)) { g->s[i].on = 0; return 1; }
    return 0;
}
void shot_draw(const ExShooter *g)
{
    int i;
    if (!g) return;
    for (i = 0; i < EX_SHOT_MAX; i++) if (g->s[i].on) fill_rect(g->s[i].x, g->s[i].y, g->w, g->h, 1);
}

static uint32_t spawn_pick(const ExSpawner *s) { return (uint32_t)rand_int(s->lo, s->hi); }
void spawn_init(ExSpawner *s, int min_ms, int max_ms) { if (!s) return; s->lo = min_ms; s->hi = max_ms; s->t0 = s_game; s->wait = spawn_pick(s); }
void spawn_set(ExSpawner *s, int min_ms, int max_ms) { if (s) { s->lo = min_ms; s->hi = max_ms; } }
uint32_t spawn_left_ms(const ExSpawner *s) { uint32_t e; if (!s) return 0; e = (uint32_t)(s_game - s->t0); return e >= s->wait ? 0 : s->wait - e; }
int spawn_due(ExSpawner *s)
{
    if (!s || (s->lo <= 0 && s->hi <= 0) || (uint32_t)(s_game - s->t0) < s->wait) return 0;   /* 沒 spawn_init 不觸發 */
    s->t0 += s->wait; s->wait = spawn_pick(s);
    if ((uint32_t)(s_game - s->t0) >= s->wait) s->t0 = s_game;   /* 落後太多不連發 */
    return 1;
}

int rect_inside(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh)
{
    return aw > 0 && ah > 0 && ax >= bx && ay >= by && ax + aw <= bx + bw && ay + ah <= by + bh;
}
int rect_outside_any(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh)
{
    return aw > 0 && ah > 0 && !rect_inside(ax, ay, aw, ah, bx, by, bw, bh);
}
int center_in_rect(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh)
{
    return point_in_rect(ax + aw / 2, ay + ah / 2, bx, by, bw, bh);
}
int judge_window(int dist, int perfect_px, int good_px)
{
    int d = iabs(dist);
    if (d <= perfect_px) return 2;
    if (d <= good_px) return 1;
    return 0;
}
int level_by(int value, const int *thresholds, int n)
{
    int i, lv = 0;
    for (i = 0; i < n; i++) if (value >= thresholds[i]) lv++;
    return lv;
}


/* ================================================================== exam 3: ADC input, PWM sfx, ball, UART, I2C */
int map_range(int v, int in_lo, int in_hi, int out_lo, int out_hi)
{
    long num, den;
    if (in_hi == in_lo) return out_lo;
    if (in_lo < in_hi) { if (v < in_lo) v = in_lo; if (v > in_hi) v = in_hi; }
    else { if (v > in_lo) v = in_lo; if (v < in_hi) v = in_hi; }
    num = (long)(v - in_lo) * (long)(out_hi - out_lo);
    den = (long)(in_hi - in_lo);
    /* round to nearest so both ends are reachable exactly */
    if ((num >= 0) == (den > 0)) num += (den > 0 ? den : -den) / 2; else num -= (den > 0 ? den : -den) / 2;
    return out_lo + (int)(num / den);
}
int adc_read(int ch) { int v; if (ch < 0 || ch > 7) return 0; v = hw_adc(ch); return v < 0 ? 0 : (v > 4095 ? 4095 : v); }
int adc_map(int ch, int lo, int hi) { return map_range(adc_read(ch), 0, 4095, lo, hi); }
int vr_pos(int obj_w) { if (obj_w < 0) obj_w = 0; if (obj_w > LCD_W) obj_w = LCD_W; return map_range(vr_read(), 0, 4095, 0, LCD_W - obj_w); }
int vr_pos_y(int obj_h) { if (obj_h < 0) obj_h = 0; if (obj_h > LCD_H) obj_h = LCD_H; return map_range(vr_read(), 0, 4095, 0, LCD_H - obj_h); }
int vr_percent(void) { return map_range(vr_read(), 0, 4095, 0, 100); }
int vr_zone(int n) { int z; if (n <= 1) return 0; z = (int)((long)vr_read() * n / 4096L); return z >= n ? n - 1 : z; }
static int s_vrf = -1, s_vr_out, s_vr_lo, s_vr_hi;
int vr_stable(int lo, int hi)
{
    int raw = vr_read(), span, pos16;
    if (s_vrf < 0 || lo != s_vr_lo || hi != s_vr_hi) { s_vrf = raw * 16; s_vr_lo = lo; s_vr_hi = hi; s_vr_out = map_range(raw, 0, 4095, lo, hi); return s_vr_out; }
    s_vrf += (raw * 16 - s_vrf) / 4;                         /* smoothing */
    span = hi - lo; if (span == 0) return lo;
    pos16 = (int)((long)(s_vrf) * span / 4095L);              /* position in 1/16 units relative to lo */
    if (iabs(pos16 - (s_vr_out - lo) * 16) >= 12) s_vr_out = map_range(s_vrf / 16, 0, 4095, lo, hi);   /* hysteresis */
    if (raw <= 8) s_vr_out = lo; else if (raw >= 4087) s_vr_out = hi;   /* ends always reachable */
    return s_vr_out;
}
int mirror_x(int x, int obj_w) { return LCD_W - x - obj_w; }

void seg_pair_signed(int a, int b)
{
    int v[2], i;
    v[0] = clamp(a, -9, 99); v[1] = clamp(b, -9, 99);
    for (i = 0; i < 2; i++) {
        int p = i * 2;
        if (v[i] < 0) { hw_seg_raw(p, 0x40); hw_seg(p + 1, -v[i]); }
        else { hw_seg(p, v[i] / 10); hw_seg(p + 1, v[i] % 10); }
    }
}

/* ---------------- ExBall ---------------- */
void ball_init(ExBall *b, int x, int y, int w, int h, int x0, int y0, int x1, int y1, int period_ms)
{
    memset(b, 0, sizeof *b);
    b->x = x; b->y = y; b->w = w; b->h = h; b->x0 = x0; b->y0 = y0; b->x1 = x1; b->y1 = y1;
    b->period = (uint32_t)(period_ms <= 0 ? 1 : period_ms); b->t = game_ms(); b->px = x; b->py = y;
    b->run = 1;   /* 直接設 b.dx b.dy 也會動（不一定要 ball_launch） */
}
void ball_launch(ExBall *b, int dx, int dy) { b->dx = dx; b->dy = dy; b->run = 1; b->t = game_ms(); }
void ball_launch_random4(ExBall *b, int speed)
{
    if (speed <= 0) speed = 1;
    ball_launch(b, rand_int(0, 1) ? speed : -speed, rand_int(0, 1) ? speed : -speed);
}
void ball_stop(ExBall *b) { b->run = 0; b->moved = 0; }
void ball_go(ExBall *b) { if (!b->run) { b->run = 1; b->t = game_ms(); } }
void ball_set_period(ExBall *b, int period_ms) { b->period = (uint32_t)(period_ms <= 0 ? 1 : period_ms); }
void ball_set_pos(ExBall *b, int x, int y) { b->x = b->px = x; b->y = b->py = y; }
int ball_move(ExBall *b)
{
    b->moved = 0;
    if (!b->run) return 0;
    if (!every(&b->t, b->period)) return 0;
    b->px = b->x; b->py = b->y;
    b->x += b->dx; b->y += b->dy;
    b->moved = 1;
    return 1;
}
int bounce_rect(int *x, int *y, int w, int h, int *dx, int *dy, int rx, int ry, int rw, int rh)
{
    int px = *x - *dx, py = *y - *dy;
    if (!rect_overlap(*x, *y, w, h, rx, ry, rw, rh)) return 0;
    if (py + h <= ry)            { *y = ry - h;  *dy = -iabs(*dy); }
    else if (py >= ry + rh)      { *y = ry + rh; *dy = iabs(*dy); }
    else if (px + w <= rx)       { *x = rx - w;  *dx = -iabs(*dx); }
    else if (px >= rx + rw)      { *x = rx + rw; *dx = iabs(*dx); }
    else if (*dy > 0)            { *y = ry - h;  *dy = -*dy; }      /* paddle moved into the ball */
    else if (*dy < 0)            { *y = ry + rh; *dy = -*dy; }
    else                         { *dx = -*dx; }
    return 1;
}
int ball_paddle(ExBall *b, int px, int py, int pw, int ph)
{
    int x, y, dx, dy;
    if (!b->moved) return 0;
    /* use the real previous position (dx/dy may already have been flipped) */
    x = b->x; y = b->y; dx = b->x - b->px; dy = b->y - b->py;
    if (!bounce_rect(&x, &y, b->w, b->h, &dx, &dy, px, py, pw, ph)) return 0;
    if (dy != b->y - b->py) b->dy = (dy < 0) ? -iabs(b->dy) : iabs(b->dy);
    if (dx != b->x - b->px) b->dx = (dx < 0) ? -iabs(b->dx) : iabs(b->dx);
    b->x = x; b->y = y;
    if (b->x < b->x0) b->x = b->x0;
    if (b->x + b->w - 1 > b->x1) b->x = b->x1 - b->w + 1;
    if (b->y < b->y0) b->y = b->y0;
    if (b->y + b->h - 1 > b->y1) b->y = b->y1 - b->h + 1;
    b->moved = 0;                         /* one hit per step */
    return 1;
}
int ball_walls(ExBall *b)
{
    int f = 0;
    if (b->x <= b->x0 && b->dx <= 0)              { b->x = b->x0; if (b->dx) { b->dx = -b->dx; } f |= BALL_LEFT; }
    else if (b->x + b->w - 1 >= b->x1 && b->dx >= 0) { b->x = b->x1 - b->w + 1; if (b->dx) b->dx = -b->dx; f |= BALL_RIGHT; }
    if (b->y <= b->y0 && b->dy <= 0)              { b->y = b->y0; if (b->dy) b->dy = -b->dy; f |= BALL_TOP; }
    else if (b->y + b->h - 1 >= b->y1 && b->dy >= 0) { b->y = b->y1 - b->h + 1; if (b->dy) b->dy = -b->dy; f |= BALL_BOTTOM; }
    if (f) b->moved = 0;
    return f;
}
int ball_tick(ExBall *b) { if (!ball_move(b)) return 0; return ball_walls(b); }
void ball_draw(const ExBall *b) { fill_rect(b->x, b->y, b->w, b->h, 1); }

/* ---------------- UART ---------------- */
static int s_uart_on, s_uart_rxn;
static unsigned char s_rq[256]; static int s_rqh, s_rqt;   /* 收到還沒讀的字元 */
static char s_line[96]; static int s_line_n;
void uart_begin(int port, int baud)
{
    if (baud <= 0) baud = 115200;
    hw_uart_begin(port ? 1 : 0, baud);
    s_uart_on = 1; s_rqh = s_rqt = 0; s_line_n = 0;
}
static uint32_t s_uart_last_rx;
static int uart_pull(void) { int c; if (!s_uart_on) uart_begin(0, 115200); c = hw_uart_rx(); if (c >= 0) { s_uart_rxn++; s_uart_last_rx = s_now; rng_input(s_now ^ (uint32_t)c); } return c; }
static void uart_fill(void)
{
    int c, n = (s_rqh - s_rqt + 256) % 256;
    while (n < 255 && (c = uart_pull()) >= 0) { s_rq[s_rqh] = (unsigned char)c; s_rqh = (s_rqh + 1) % 256; n++; }
}
int uart_available(void) { uart_fill(); return (s_rqh - s_rqt + 256) % 256; }   /* 目前收到、還沒讀的字元數 */
int uart_peek(void) { uart_fill(); return s_rqh == s_rqt ? -1 : s_rq[s_rqt]; }
int uart_getc(void) { int c = uart_peek(); if (c >= 0) s_rqt = (s_rqt + 1) % 256; return c; }
void uart_flush_rx(void) { while (uart_getc() >= 0) {} s_line_n = 0; }
int uart_rx_count(void) { return s_uart_rxn; }
void uart_putc(int c) { if (!s_uart_on) uart_begin(0, 115200); hw_uart_tx(c & 0xFF); }   /* 忘了 uart_begin 也能用 UART0 115200 */
void uart_write(const uint8_t *d, int n) { int i; if (!d) return; for (i = 0; i < n; i++) uart_putc(d[i]); }
void uart_print(const char *s) { if (!s) return; while (*s) uart_putc((unsigned char)*s++); }
void uart_printf(const char *fmt, ...)
{
    char buf[128]; va_list ap;
    va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    uart_print(buf);
}
void uart_send_int(int v) { uart_printf("%d\n", v); }
int uart_read_line(char *buf, int max)
{
    int c;
    while ((c = uart_getc()) >= 0) {
        if (c == '\r' || c == '\n') {
            int n;
            if (s_line_n == 0) continue;          /* skip empty line / the \n of \r\n */
            n = s_line_n; s_line_n = 0;
            if (buf && max > 0) { if (n > max - 1) n = max - 1; memcpy(buf, s_line, (size_t)n); buf[n] = 0; }
            return n;
        }
        if (s_line_n < (int)sizeof s_line - 1) s_line[s_line_n++] = (char)c;
    }
    return -1;
}
static int parse_int(const char *s, int *v)
{
    int neg = 0, d = 0, x = 0;
    while (*s == ' ' || *s == '=' || *s == ':' || *s == ',') s++;
    if (*s == '-') { neg = 1; s++; } else if (*s == '+') s++;
    while (*s >= '0' && *s <= '9') { x = x * 10 + (*s - '0'); s++; d++; }
    while (*s == ' ') s++;
    if (!d || *s) return 0;
    *v = neg ? -x : x; return 1;
}
int uart_read_int(int *v)
{
    char b[96]; int t;
    if (uart_read_line(b, sizeof b) < 0) return 0;
    if (!parse_int(b, &t)) return 0;
    if (v) *v = t;
    return 1;
}
void link_send(char tag, int value) { if (tag) uart_printf("%c%d\n", tag, value); else uart_printf("%d\n", value); }
int link_recv(char *tag, int *value)
{
    char b[96]; int t; char g = 0; const char *p = b;
    for (;;) {
        if (uart_read_line(b, sizeof b) < 0) return 0;
        p = b; g = 0;
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) continue;
        if (!((*p >= '0' && *p <= '9') || *p == '-' || *p == '+')) { g = *p; p++; }
        if (parse_int(p, &t)) break;              /* malformed line: drop it, try the next one */
    }
    if (tag) *tag = g;
    if (value) *value = t;
    return 1;
}

/* ---------------- I2C ---------------- */
#define EE_DEV 0x50
int i2c_write(int dev, const uint8_t *d, int n) { return hw_i2c_xfer(dev, d, n, 0, 0); }
int i2c_read(int dev, uint8_t *d, int n) { return hw_i2c_xfer(dev, 0, 0, d, n); }
int i2c_write_read(int dev, const uint8_t *w, int wn, uint8_t *r, int rn) { return hw_i2c_xfer(dev, w, wn, r, rn); }
int i2c_probe(int dev) { return hw_i2c_xfer(dev, 0, 0, 0, 0); }
static int ee_wait(void) { int i; for (i = 0; i < 3000; i++) if (i2c_probe(EE_DEV)) return 1; return 0; }
int eeprom_write_buf(int addr, const uint8_t *d, int n)
{
    uint8_t b[2 + 32];
    while (n > 0) {
        int room = 32 - (addr & 31), k = n < room ? n : room;   /* 24LC64 page = 32 bytes */
        if (addr < 0 || addr + k > 8192) return 0;
        b[0] = (uint8_t)(addr >> 8); b[1] = (uint8_t)addr;
        memcpy(b + 2, d, (size_t)k);
        if (!i2c_write(EE_DEV, b, 2 + k)) return 0;
        if (!ee_wait()) return 0;
        addr += k; d += k; n -= k;
    }
    return 1;
}
int eeprom_read_buf(int addr, uint8_t *d, int n)
{
    uint8_t a[2];
    if (addr < 0 || n <= 0 || addr + n > 8192) return 0;
    a[0] = (uint8_t)(addr >> 8); a[1] = (uint8_t)addr;
    return i2c_write_read(EE_DEV, a, 2, d, n);
}
int eeprom_write(int addr, int value) { uint8_t v = (uint8_t)value; return eeprom_write_buf(addr, &v, 1); }
int eeprom_read(int addr) { uint8_t v; return eeprom_read_buf(addr, &v, 1) ? v : -1; }
int eeprom_write_int(int addr, int v)
{
    uint8_t b[4]; b[0] = (uint8_t)((uint32_t)v >> 24); b[1] = (uint8_t)((uint32_t)v >> 16); b[2] = (uint8_t)((uint32_t)v >> 8); b[3] = (uint8_t)v;
    return eeprom_write_buf(addr, b, 4);
}
int eeprom_read_int(int addr, int def)
{
    uint8_t b[4]; uint32_t u;
    if (!eeprom_read_buf(addr, b, 4)) return def;
    u = ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | b[3];
    if (u == 0xFFFFFFFFu) return def;           /* never written */
    return (int)u;
}
static int s_slave_on;
void i2c_slave_begin(int addr) { hw_i2c_slave_begin(addr & 0x7F); s_slave_on = 1; }
static uint8_t s_srx[3]; static int s_srx_n;
int i2c_slave_getc(void) { int c; if (!s_slave_on) return -1; while ((c = hw_i2c_slave_rx()) == 0x100) s_srx_n = 0; return c; }   /* 0x100 = new write frame */
int i2c_slave_recv(char *tag, int *value)
{
    int c;
    while ((c = i2c_slave_getc()) >= 0) {
        s_srx[s_srx_n++] = (uint8_t)c;
        if (s_srx_n == 3) {
            s_srx_n = 0;
            if (tag) *tag = (char)s_srx[0];
            if (value) *value = (int)(int16_t)(((uint16_t)s_srx[1] << 8) | s_srx[2]);
            return 1;
        }
    }
    return 0;
}
void i2c_slave_set(char tag, int value)
{
    uint8_t b[3]; b[0] = (uint8_t)tag; b[1] = (uint8_t)((uint16_t)value >> 8); b[2] = (uint8_t)value;
    hw_i2c_slave_reply(b, 3);
}
int i2c_send_value(int dev, char tag, int value)
{
    uint8_t b[3]; b[0] = (uint8_t)tag; b[1] = (uint8_t)((uint16_t)value >> 8); b[2] = (uint8_t)value;
    return i2c_write(dev, b, 3);
}
int i2c_get_value(int dev, char *tag, int *value)
{
    uint8_t b[3];
    if (!i2c_read(dev, b, 3)) { if (tag) *tag = 0; if (value) *value = 0; return 0; }
    if (tag) *tag = (char)b[0];
    if (value) *value = (int)(int16_t)(((uint16_t)b[1] << 8) | b[2]);
    return 1;
}
void hwtimer3_start(uint32_t period_ms) { hw_timer3_start(period_ms); }
void hwtimer3_stop(void) { hw_timer3_stop(); }
int hwtimer3_take(void) { return hw_timer3_take(); }

/* ================================================================== exam 3 (2): general tools for any variation */
/* ---- LED / RGB brightness ---- */
void led_bright(int pos, int pct)
{
    if (pos < 0 || pos > 3) return;
    s_led_dim[pos] = clamp(pct, 0, 100);
    s_dim_on = 1;
}
void led_bright_all(int pct) { int i; for (i = 0; i < 4; i++) led_bright(i, pct); }
void rgb_bright(int r, int g, int b)
{
    hw_rgb_pwm(-1, 0, 0);
    s_rgb_dim[0] = clamp(r, 0, 100); s_rgb_dim[1] = clamp(g, 0, 100); s_rgb_dim[2] = clamp(b, 0, 100);
    s_dim_on = 1;
}
void pwm_volume(int pct) { pct = clamp(pct, 0, 100); hw_pwm_duty(pct == 0 ? 100 : 100 - pct / 2); }

/* ---- ADC extras ---- */
int vr_speed(int max, int dead_pct)
{
    int v = vr_read() - 2048, dead = 2048 * clamp(dead_pct, 0, 90) / 100;
    if (iabs(v) <= dead) return 0;
    if (v > 0) return map_range(v, dead, 2047, 1, max);
    return -map_range(-v, dead, 2048, 1, max);
}
int vr_changed(int *last, int tol)
{
    int v = vr_read();
    if (!last) return 0;
    if (*last < 0 || iabs(v - *last) > tol) { *last = v; return 1; }
    return 0;
}
static int s_adcf[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
int adc_smooth(int ch)
{
    int v;
    if (ch < 0 || ch > 7) return 0;
    v = adc_read(ch);
    if (s_adcf[ch] < 0) s_adcf[ch] = v * 8; else s_adcf[ch] += v - s_adcf[ch] / 8;
    return s_adcf[ch] / 8;
}
int adc_mv(int ch) { return (int)((long)adc_read(ch) * 3300L / 4095L); }
int vr_mv(void) { return (int)((long)vr_read() * 3300L / 4095L); }
int cross_up(int *state, int value, int on_at, int off_at)
{
    if (!state) return 0;
    if (!*state && value >= on_at) { *state = 1; return 1; }
    if (*state && value <= off_at) *state = 0;
    return 0;
}

/* ---- drawing extras ---- */
void draw_ray(int x, int y, int deg, int len, int color)
{
    draw_line(x, y, x + icos(deg) * len / 1024, y - isin(deg) * len / 1024, color);
}
void draw_gauge(int cx, int cy, int r, int value, int lo, int hi)
{
    int deg = map_range(value, lo, hi, 180, 0);
    draw_arc(cx, cy, r, 0, 180, 1);
    draw_line(cx - r, cy, cx + r, cy, 1);
    draw_ray(cx, cy, deg, r - 2, 1);
}
void plot_clear(ExPlot *p) { if (p) { p->n = 0; p->head = 0; } }
void plot_push(ExPlot *p, int v)
{
    if (!p) return;
    p->v[p->head] = (int16_t)v;
    p->head = (p->head + 1) % EX_PLOT_MAX;
    if (p->n < EX_PLOT_MAX) p->n++;
}
int plot_get(const ExPlot *p, int ago)
{
    if (!p || ago < 0 || ago >= p->n) return 0;
    return p->v[(p->head - 1 - ago + 2 * EX_PLOT_MAX) % EX_PLOT_MAX];
}
void plot_draw(const ExPlot *p, int x, int y, int w, int h, int lo, int hi)
{
    int i, n, px0 = 0, py0 = 0;
    if (!p || w <= 0 || h <= 0) return;
    n = p->n < w ? p->n : w;
    for (i = 0; i < n; i++) {                       /* newest sample at the right edge */
        int xx = x + w - 1 - i;
        int yy = y + map_range(plot_get(p, i), lo, hi, h - 1, 0);
        if (i) draw_line(px0, py0, xx, yy, 1); else draw_pixel(xx, yy, 1);
        px0 = xx; py0 = yy;
    }
}

/* ---- motion helpers ---- */
int approach(int cur, int target, int step)
{
    if (step < 0) step = -step;
    if (cur < target) return cur + step > target ? target : cur + step;
    if (cur > target) return cur - step < target ? target : cur - step;
    return cur;
}
int wrap(int v, int lo, int hi)
{
    int span = hi - lo + 1;
    if (span <= 0) return lo;
    v = (v - lo) % span; if (v < 0) v += span;
    return lo + v;
}
void rand_dir8(int *dx, int *dy)
{
    static const int d[8][2] = {{1,0},{1,1},{0,1},{-1,1},{-1,0},{-1,-1},{0,-1},{1,-1}};
    int i = rand_int(0, 7);
    if (dx) *dx = d[i][0];
    if (dy) *dy = d[i][1];
}
void arr_shuffle(int *a, int n)
{
    int i;
    if (!a) return;
    for (i = n - 1; i > 0; i--) { int j = rand_int(0, i), t = a[i]; a[i] = a[j]; a[j] = t; }
}
void rand_seed_hw(void)
{
    uint32_t s = now_ms() * 2654435761u;
    int i;
    for (i = 0; i < 8; i++) s = (s ^ (uint32_t)hw_adc(7)) * 16777619u + (uint32_t)i;
    rand_seed(s ^ 0xA5A5u);
}

/* ---- ball: paddle zones and grid (bricks) ---- */
int ball_paddle_zone(ExBall *b, int px, int py, int pw, int ph, int zones)
{
    int c, idx, s;
    if (!ball_paddle(b, px, py, pw, ph)) return 0;
    if (b->y + b->h <= py || b->y >= py + ph) {            /* hit the top / bottom face */
        c = b->x + b->w / 2 - px;
        idx = clamp(c * zones / (pw > 0 ? pw : 1), 0, zones - 1);
        s = iabs(b->dx) ? iabs(b->dx) : 1;
        if (zones == 2) b->dx = idx == 0 ? -s : s;
        else if (zones >= 5) { int m = zones / 2; if (idx < m) b->dx = -s * (idx == 0 ? 2 : 1); else if (idx > m) b->dx = s * (idx == zones - 1 ? 2 : 1); }
        else if (zones >= 3) { if (idx == 0) b->dx = -s; else if (idx == zones - 1) b->dx = s; }
    }
    return 1;
}
int ball_grid(ExBall *b, const ExGrid *g, int empty_v, int *col, int *row)
{
    int c0, c1, r0, r1, c, r;
    if (!b->moved || !g) return 0;
    c0 = (b->x - g->x0) / g->cw; c1 = (b->x + b->w - 1 - g->x0) / g->cw;
    r0 = (b->y - g->y0) / g->ch; r1 = (b->y + b->h - 1 - g->y0) / g->ch;
    if (b->x + b->w - 1 < g->x0 || b->y + b->h - 1 < g->y0) return 0;
    for (r = r0; r <= r1; r++) for (c = c0; c <= c1; c++) {
        if (!grid_in(g, c, r) || grid_get(g, c, r) == empty_v) continue;
        if (ball_paddle(b, grid_px(g, c), grid_py(g, r), g->cw, g->ch)) {
            if (col) *col = c;
            if (row) *row = r;
            return 1;
        }
    }
    return 0;
}

/* ---- ExBody: free motion in px/s with gravity (jump, cannon, falling) ---- */
void body_init(ExBody *o, int x, int y, int w, int h)
{
    memset(o, 0, sizeof *o);
    o->x = x; o->y = y; o->w = w; o->h = h;
    o->ux = (int32_t)x * 1000000; o->uy = (int32_t)y * 1000000;
    o->t = game_ms(); o->on = 1;
}
void body_set_pos(ExBody *o, int x, int y) { o->x = x; o->y = y; o->ux = (int32_t)x * 1000000; o->uy = (int32_t)y * 1000000; }
void body_vel(ExBody *o, int vx, int vy) { o->vx = vx * 1000; o->vy = vy * 1000; o->t = game_ms(); }
void body_vel_deg(ExBody *o, int deg, int speed) { o->vx = icos(deg) * speed * 1000 / 1024; o->vy = -isin(deg) * speed * 1000 / 1024; o->t = game_ms(); }
void body_gravity(ExBody *o, int g) { o->g = g; }
void body_jump(ExBody *o, int speed) { o->vy = -iabs(speed) * 1000; o->grounded = 0; o->t = game_ms(); }
void body_stop(ExBody *o) { o->vx = o->vy = 0; o->g = 0; }
static int floor_div(int32_t a, int32_t b) { return (int)(a >= 0 ? a / b : -((-a + b - 1) / b)); }
int body_tick(ExBody *o)
{
    uint32_t now = game_ms(), dt;
    int ox = o->x, oy = o->y;
    if (!o->on) { o->t = now; return 0; }
    dt = now - o->t; o->t = now;
    if (dt > 100u) dt = 100u;
    o->px = o->x; o->py = o->y;
    while (dt--) {
        o->vy += o->g;                          /* g px/s^2 = g mpx/s per ms */
        o->ux += o->vx; o->uy += o->vy;         /* mpx/s = upx per ms */
    }
    o->x = floor_div(o->ux, 1000000); o->y = floor_div(o->uy, 1000000);
    return o->x != ox || o->y != oy;
}
int body_walls(ExBody *o, int x0, int y0, int x1, int y1, int bounce)
{
    int f = 0;
    if (o->x < x0 && o->vx <= 0)            { body_set_pos(o, x0, o->y); f |= BALL_LEFT;   if (bounce & BALL_LEFT) o->vx = -o->vx; else o->vx = 0; }
    if (o->x + o->w - 1 > x1 && o->vx >= 0) { body_set_pos(o, x1 - o->w + 1, o->y); f |= BALL_RIGHT; if (bounce & BALL_RIGHT) o->vx = -o->vx; else o->vx = 0; }
    if (o->y < y0 && o->vy <= 0)            { body_set_pos(o, o->x, y0); f |= BALL_TOP;    if (bounce & BALL_TOP) o->vy = -o->vy; else o->vy = 0; }
    if (o->y + o->h - 1 > y1 && o->vy >= 0) { body_set_pos(o, o->x, y1 - o->h + 1); f |= BALL_BOTTOM; if (bounce & BALL_BOTTOM) o->vy = -o->vy; else o->vy = 0; }
    return f;
}
int body_land(ExBody *o, int ground_y)
{
    if (o->vy >= 0 && o->y + o->h >= ground_y) {      /* 剛好站在地面也算（開始時就是 grounded） */
        if (o->y + o->h > ground_y || o->uy != (int32_t)o->y * 1000000) body_set_pos(o, o->x, ground_y - o->h);
        o->vy = 0;
        if (!o->grounded) { o->grounded = 1; return 1; }
        return 0;
    }
    if (o->y + o->h < ground_y) o->grounded = 0;
    return 0;
}
int body_hit_rect(ExBody *o, int rx, int ry, int rw, int rh, int bounce)
{
    int x = o->x, y = o->y, dx = o->x - o->px, dy = o->y - o->py, sx = dx, sy = dy;
    if (!bounce_rect(&x, &y, o->w, o->h, &dx, &dy, rx, ry, rw, rh)) return 0;
    body_set_pos(o, x, y);
    if (dy != sy) o->vy = bounce ? ((dy < 0) ? -iabs(o->vy) : iabs(o->vy)) : 0;
    if (dx != sx) o->vx = bounce ? ((dx < 0) ? -iabs(o->vx) : iabs(o->vx)) : 0;
    return 1;
}
int body_out(const ExBody *o) { return o->x + o->w <= 0 || o->x >= LCD_W || o->y + o->h <= 0 || o->y >= LCD_H; }
void body_draw(const ExBody *o) { if (o->on) fill_rect(o->x, o->y, o->w, o->h, 1); }

/* ---- 7-seg time ---- */
void seg_mmss(int sec)
{
    if (sec < 0) sec = 0;
    if (sec > 5999) sec = 5999;
    hw_seg(0, sec / 600); hw_seg(1, (sec / 60) % 10); hw_seg(2, (sec % 60) / 10); hw_seg(3, sec % 10);
    seg_dot(1, 1);
}
void seg_sec_cs(uint32_t ms)
{
    int cs = (int)(ms / 10u);
    if (cs > 9999) cs = 9999;
    hw_seg(0, cs / 1000); hw_seg(1, (cs / 100) % 10); hw_seg(2, (cs / 10) % 10); hw_seg(3, cs % 10);
    seg_dot(1, 1);
}

/* ---- menu ---- */
void menu_init(ExMenu *m, const char *const *items, int n) { m->items = items; m->n = n; m->sel = 0; m->top = 0; }
int menu_key(ExMenu *m, int k)
{
    if (!m->n) return 0;
    if (k == KEY_UP)   { m->sel = (m->sel + m->n - 1) % m->n; return 1; }
    if (k == KEY_DOWN) { m->sel = (m->sel + 1) % m->n; return 1; }
    if (k == KEY_CENTER) return 2;
    return 0;
}
int menu_vr(ExMenu *m) { int old = m->sel; if (m->n) m->sel = vr_zone(m->n); return m->sel != old; }
void menu_draw(ExMenu *m, int first_line, int rows)
{
    int i;
    if (rows <= 0 || rows > 4 - first_line) rows = 4 - first_line;
    if (m->sel < m->top) m->top = m->sel;
    if (m->sel >= m->top + rows) m->top = m->sel - rows + 1;
    for (i = 0; i < rows && m->top + i < m->n; i++) {
        int idx = m->top + i;
        if (idx == m->sel) print_line_invert(first_line + i, m->items[idx]);
        else print_line(first_line + i, m->items[idx]);
    }
}

/* ---- UART extras ---- */
uint32_t uart_rx_age(void) { return s_uart_rxn == 0 ? 0xFFFFFFFFu : (uint32_t)(s_now - s_uart_last_rx); }
static int parse_list(const char *p, int *v, int max)
{
    int n = 0;
    for (;;) {
        int neg = 0, x = 0, d = 0;
        while (*p == ' ' || *p == ',' || *p == ';' || *p == ':' || *p == '=') p++;
        if (!*p) break;
        if (*p == '-') { neg = 1; p++; } else if (*p == '+') p++;
        while (*p >= '0' && *p <= '9') { x = x * 10 + (*p - '0'); p++; d++; }
        if (!d) return -1;
        if (n < max && v) v[n] = neg ? -x : x;
        n++;
        if (*p && *p != ' ' && *p != ',' && *p != ';') return -1;
    }
    return n;
}
void link_sendv(char tag, const int *v, int n)
{
    int i;
    if (tag) uart_putc(tag);
    for (i = 0; i < n; i++) uart_printf(i ? ",%d" : "%d", v[i]);
    uart_putc('\n');
}
int link_recvv(char *tag, int *v, int max)
{
    char b[96]; const char *p; char g; int n;
    for (;;) {
        if (uart_read_line(b, sizeof b) < 0) return -1;
        p = b; while (*p == ' ') p++;
        if (!*p) continue;
        g = 0;
        if (!((*p >= '0' && *p <= '9') || *p == '-' || *p == '+')) { g = *p; p++; }
        n = parse_list(p, v, max);
        if (n >= 0) { if (tag) *tag = g; return n > max ? max : n; }
    }
}
int uart_read_cmd(char *word, int wmax, int *args, int amax)
{
    char b[96]; char *p; int i = 0, n;
    for (;;) {
        if (uart_read_line(b, sizeof b) < 0) return -1;
        p = b; while (*p == ' ') p++;
        if (!*p) continue;
        while (*p && *p != ' ' && *p != ',' && *p != '=' && *p != ':') {
            char c = *p++;
            if (c >= 'a' && c <= 'z') c = (char)(c - 32);
            if (word && i < wmax - 1) word[i] = c;
            i++;
        }
        if (word && wmax > 0) word[i < wmax - 1 ? i : wmax - 1] = 0;
        n = parse_list(p, args, amax);
        if (n < 0) n = 0;
        return n > amax ? amax : n;
    }
}
int str_is(const char *a, const char *b)
{
    if (!a || !b) return 0;
    while (*a && *b) { char x = *a++, y = *b++; if (x >= 'a' && x <= 'z') x = (char)(x - 32); if (y >= 'a' && y <= 'z') y = (char)(y - 32); if (x != y) return 0; }
    return *a == *b;
}
void textlog_clear(ExTextLog *l) { if (l) l->n = 0; }
void textlog_add(ExTextLog *l, const char *s)
{
    int i;
    if (!l || !s) return;
    if (l->n == EX_LOG_LINES) { for (i = 1; i < EX_LOG_LINES; i++) memcpy(l->line[i - 1], l->line[i], sizeof l->line[0]); l->n--; }
    strncpy(l->line[l->n], s, sizeof l->line[0] - 1); l->line[l->n][sizeof l->line[0] - 1] = 0;
    l->n++;
}
void textlog_printf(ExTextLog *l, const char *fmt, ...)
{
    char buf[40]; va_list ap;
    va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    textlog_add(l, buf);
}
void textlog_draw(const ExTextLog *l, int x, int y, int rows, int small)
{
    int i, first;
    if (!l) return;
    first = l->n > rows ? l->n - rows : 0;
    for (i = first; i < l->n; i++) {
        if (small) draw_text5x7(x, y + (i - first) * 8, l->line[i]);
        else draw_text(x, y + (i - first) * 16, l->line[i]);
    }
}

/* ---- I2C / EEPROM extras ---- */
int i2c_reg_write(int dev, int reg, int value) { uint8_t b[2]; b[0] = (uint8_t)reg; b[1] = (uint8_t)value; return i2c_write(dev, b, 2); }
int i2c_reg_read(int dev, int reg) { uint8_t r = (uint8_t)reg, v; return i2c_write_read(dev, &r, 1, &v, 1) ? v : -1; }
int i2c_reg_read_buf(int dev, int reg, uint8_t *d, int n) { uint8_t r = (uint8_t)reg; return i2c_write_read(dev, &r, 1, d, n); }
int eeprom_fill(int addr, int n, int value)
{
    uint8_t b[32]; memset(b, value, sizeof b);
    while (n > 0) { int k = n < 32 ? n : 32; if (!eeprom_write_buf(addr, b, k)) return 0; addr += k; n -= k; }
    return 1;
}
static uint8_t sum8(const uint8_t *d, int n) { uint8_t s = 0x5A; while (n--) s = (uint8_t)(s * 31u + *d++); return s; }
int eeprom_save(int addr, const void *data, int n)
{
    uint8_t h[4];
    if (!data || n <= 0 || n > 1000) return 0;
    h[0] = 0xA5; h[1] = (uint8_t)n; h[2] = (uint8_t)(n >> 8); h[3] = sum8((const uint8_t *)data, n);
    return eeprom_write_buf(addr, h, 4) && eeprom_write_buf(addr + 4, (const uint8_t *)data, n);
}
int eeprom_load(int addr, void *data, int n)
{
    uint8_t h[4]; static uint8_t tmp[1000];
    if (!data || n <= 0 || n > 1000) return 0;
    if (!eeprom_read_buf(addr, h, 4)) return 0;
    if (h[0] != 0xA5 || (h[1] | (h[2] << 8)) != n) return 0;
    if (!eeprom_read_buf(addr + 4, tmp, n)) return 0;
    if (sum8(tmp, n) != h[3]) return 0;
    memcpy(data, tmp, (size_t)n);
    return 1;
}
int rank_insert(int *a, int n, int score, int higher_better)
{
    int i, j;
    if (!a || n <= 0) return -1;
    for (i = 0; i < n; i++) if (higher_better ? score > a[i] : score < a[i]) break;
    if (i >= n) return -1;
    for (j = n - 1; j > i; j--) a[j] = a[j - 1];
    a[i] = score;
    return i;
}
void rank_fill(int *a, int n, int value) { int i; for (i = 0; i < n; i++) a[i] = value; }

void soft_reset(void) { hw_reset(); }

/* ================================================================== Lab9：UART 固定長度封包、數字輸入、1A2B */
static char s_frame[16]; static int s_frame_n; static uint32_t s_frame_t;
int uart_read_frame(char *buf, int n)
{
    int c;
    if (n < 1) n = 1;
    if (n > 15) n = 15;
    if (s_frame_n > 0 && (uint32_t)(s_now - s_frame_t) > 300u) s_frame_n = 0;   /* 300 ms 沒收齊：丟掉半包 */
    while ((c = uart_getc()) >= 0) {
        if (c == '\r' || c == '\n' || c == ' ') continue;                        /* 有沒有換行都可以 */
        s_frame_t = s_now;
        s_frame[s_frame_n++] = (char)c;
        if (s_frame_n >= n) {
            int i;
            for (i = 0; i < n; i++) buf[i] = s_frame[i];
            buf[n] = 0; s_frame_n = 0;
            return 1;
        }
    }
    return 0;
}
void digits_init(ExDigits *e, int max, int unique)
{
    if (!e) return;
    if (max < 1) max = 1;
    if (max > 8) max = 8;
    e->n = 0; e->max = max; e->unique = unique; e->s[0] = 0;
}
int digits_key(ExDigits *e, int k)
{
    int i;
    if (!e || k < 0 || k > 9 || e->n >= e->max) return 0;
    if (e->unique) for (i = 0; i < e->n; i++) if (e->s[i] == (char)('0' + k)) return 0;
    e->s[e->n++] = (char)('0' + k); e->s[e->n] = 0;
    return 1;
}
void digits_back(ExDigits *e) { if (e && e->n > 0) e->s[--e->n] = 0; }
void digits_clear(ExDigits *e) { if (e) { e->n = 0; e->s[0] = 0; } }
int digits_full(const ExDigits *e) { return e && e->n >= e->max; }
int digits_value(const ExDigits *e) { int i, v = 0; if (!e) return 0; for (i = 0; i < e->n; i++) v = v * 10 + (e->s[i] - '0'); return v; }
void ab_secret(char *out, int n)
{
    int d[9], i;
    if (!out) return;
    if (n < 1) n = 1;
    if (n > 9) n = 9;
    for (i = 0; i < 9; i++) d[i] = i + 1;
    arr_shuffle(d, 9);
    for (i = 0; i < n; i++) out[i] = (char)('0' + d[i]);
    out[n] = 0;
}
void ab_score(const char *secret, const char *guess, int *a, int *b)
{
    int i, j, na = 0, nb = 0;
    if (secret && guess) {
        for (i = 0; secret[i] && guess[i]; i++) {
            if (guess[i] == secret[i]) na++;
            else for (j = 0; secret[j]; j++) if (j != i && secret[j] == guess[i]) { nb++; break; }
        }
    }
    if (a) *a = na;
    if (b) *b = nb;
}
int str_digits_unique(const char *s, int n)
{
    int i, j;
    if (!s) return 0;
    for (i = 0; i < n; i++) {
        if (s[i] < '0' || s[i] > '9') return 0;
        for (j = 0; j < i; j++) if (s[j] == s[i]) return 0;
    }
    return s[n] == 0;
}

/* ================================================================== RGB LED 硬體 PWM（助教 pwm_rgb 範例） */
void rgb_pwm(int r, int g, int b)
{
    s_rgb_dim[0] = s_rgb_dim[1] = s_rgb_dim[2] = -1;          /* 關掉軟體 PWM 的 RGB 部分 */
    s_rgb_shadow[0] = s_rgb_shadow[1] = s_rgb_shadow[2] = 0;
    s_dim_on = s_led_dim[0] >= 0 || s_led_dim[1] >= 0 || s_led_dim[2] >= 0 || s_led_dim[3] >= 0;
    hw_rgb_pwm(clamp(r, 0, 255), clamp(g, 0, 255), clamp(b, 0, 255));
}
void rgb_pwm_off(void) { hw_rgb_pwm(-1, 0, 0); hw_rgb(0, 0, 0); }
void hsv_to_rgb(int h, int s, int v, int *r, int *g, int *b)
{
    int region, rem, p, q, t, rr, gg, bb;
    h %= 360; if (h < 0) h += 360;
    s = clamp(s, 0, 255); v = clamp(v, 0, 255);
    region = h / 60; rem = (h % 60) * 255 / 60;
    p = v * (255 - s) / 255;
    q = v * (255 - s * rem / 255) / 255;
    t = v * (255 - s * (255 - rem) / 255) / 255;
    switch (region) {
    case 0: rr = v; gg = t; bb = p; break;
    case 1: rr = q; gg = v; bb = p; break;
    case 2: rr = p; gg = v; bb = t; break;
    case 3: rr = p; gg = q; bb = v; break;
    case 4: rr = t; gg = p; bb = v; break;
    default: rr = v; gg = p; bb = q; break;
    }
    if (r) *r = rr;
    if (g) *g = gg;
    if (b) *b = bb;
}
void rgb_hue(int hue) { int r, g, b; hsv_to_rgb(hue, 255, 255, &r, &g, &b); rgb_pwm(r, g, b); }
void rgb_hsv(int h, int s, int v) { int r, g, b; hsv_to_rgb(h, s, v, &r, &g, &b); rgb_pwm(r, g, b); }
int vr_hue(void) { return vr_read() * 360 / 4096; }
