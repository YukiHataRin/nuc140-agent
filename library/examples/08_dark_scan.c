#include "template_loop.h"
#include "assets/scan_probe.h"
#include "assets/oil_mask.h"
#include <string.h>

#define FIELD_X 32
#define FIELD_Y 24
#define COOLDOWN_MS 300u
static uint8_t found[EX_BITMAP_BYTES(OIL_MASK_W, OIL_MASK_H)];
static unsigned score, total;
static int x, y, flash_x, flash_y;
static uint8_t battery, wide, cooling, flash;
static uint32_t last_scan, flash_at;

static uint8_t bitmap_bit(const ExBitmap *image, int px, int py)
{
    if (px < 0 || px >= image->w || py < 0 || py >= image->h) return 0u;
    return (uint8_t)((image->data[(py / 8) * image->w + px] >> (py % 8)) & 1u);
}

static void app_init(uint32_t now)
{
    int i, j;
    memset(found, 0, sizeof found);
    score = total = 0u;
    battery = 8u;
    wide = cooling = flash = 0u;
    x = 16;
    y = 24;
    last_scan = flash_at = now;
    for (j = 0; j < OIL_MASK_H; ++j)
        for (i = 0; i < OIL_MASK_W; ++i) total += bitmap_bit(&oil_mask, i, j);
    dirty = 1u;
}

static void scan(uint32_t now)
{
    int i, j, px, py, at;
    uint8_t mask, cost = wide ? 2u : 1u;
    unsigned before = score;
    if (cooling || battery < cost) return;
    battery -= cost;
    last_scan = now;
    cooling = 1u;
    for (j = 0; j < SCAN_PROBE_H; ++j) {
        for (i = 0; i < SCAN_PROBE_W; ++i) {
            px = x + i - FIELD_X;
            py = y + j - FIELD_Y;
            if ((!wide && !bitmap_bit(&scan_probe, i, j)) || !bitmap_bit(&oil_mask, px, py))
                continue;
            at = (py / 8) * OIL_MASK_W + px;
            mask = (uint8_t)(1u << (py % 8));
            if (!(found[at] & mask)) {
                found[at] |= mask;
                ++score;
            }
        }
    }
    if (score != before) {
        flash = 1u;
        flash_x = x;
        flash_y = y;
        flash_at = now;
    }
    dirty = 1u;
}

static void app_tick(uint32_t now, uint8_t key, uint8_t pb15, uint8_t repeat)
{
    int dx, dy;
    (void)pb15;
    (void)repeat;
    if (key == EX_KEY_9) {
        app_init(now);
        return;
    }
    if (cooling && elapsed(now, last_scan, COOLDOWN_MS)) cooling = 0u;
    if (flash && elapsed(now, flash_at, 120u)) {
        ++flash;
        if (flash == 3u) flash = 0u;
        flash_at = now;
        dirty = 1u;
    }
    if (key == EX_KEY_7) {
        wide = !wide;
        dirty = 1u;
    }
    if (key == EX_KEY_CENTER) scan(now);
    direction(key, &dx, &dy);
    if (dx || dy) {
        x = ex_clamp(x + 4*dx, 0, EX_W - SCAN_PROBE_W);
        y = ex_clamp(y + 4*dy, 16, EX_H - SCAN_PROBE_H);
        dirty = 1u;
    }
}

static void app_draw(void)
{
    const ExBitmap found_layer = {OIL_MASK_W, OIL_MASK_H, found};
    ex_gfx_text(0, 0, "X", 1u);
    number_at(8, 0, x);
    ex_gfx_text(30, 0, "Y", 1u);
    number_at(38, 0, y);
    ex_gfx_text(60, 0, "PWR", 1u);
    number_at(80, 0, battery);
    ex_gfx_text(100, 0, score == total ? "DONE" : wide ? "WIDE" : "MASK", 1u);
    ex_gfx_bitmap(FIELD_X, FIELD_Y, &found_layer, EX_BITMAP_TRANSPARENT);
    ex_gfx_bitmap(x, y, &scan_probe, EX_BITMAP_TRANSPARENT);
    if (flash) ex_gfx_rect(flash_x - flash, flash_y - flash,
                          SCAN_PROBE_W + 2*flash, SCAN_PROBE_H + 2*flash, 1u);
    ex_board_7seg((uint16_t)score, 0u);
    ex_board_leds(led_count((battery + 1u) / 2u));
}
