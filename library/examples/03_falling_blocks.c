#include "template_loop.h"
#include <string.h>

#define WIDTH 8
#define HEIGHT 12
#define GRAVITY_MS 500u
static const uint16_t shapes[] = {0x000Fu, 0x0033u, 0x0071u};
static uint8_t rows[HEIGHT], phase, kind, next_kind, cleared;
static uint16_t shape, score;
static int px, py;
static uint32_t fall_at;

static int has_cell(uint16_t mask, int x, int y)
{
    return (mask & (1u << (4 * y + x))) != 0u;
}

static int fits(uint16_t mask, int x, int y)
{
    int col, row, gx, gy;
    for (row = 0; row < 4; ++row) {
        for (col = 0; col < 4; ++col) {
            if (!has_cell(mask, col, row)) continue;
            gx = x + col;
            gy = y + row;
            if (gx < 0 || gx >= WIDTH || gy < 0 || gy >= HEIGHT ||
                    (rows[gy] & (1u << gx))) return 0;
        }
    }
    return 1;
}

static void spawn(uint32_t now)
{
    px = 2;
    py = 0;
    kind = next_kind;
    next_kind = (next_kind + 1u) % 3u;
    shape = shapes[kind];
    fall_at = now;
    if (!fits(shape, px, py)) phase = EX_GAME_OVER;
    dirty = 1u;
}

static void lock_piece(uint32_t now)
{
    int x, y, write = HEIGHT - 1;
    for (y = 0; y < 4; ++y)
        for (x = 0; x < 4; ++x)
            if (has_cell(shape, x, y)) rows[py + y] |= (uint8_t)(1u << (px + x));
    cleared = 0u;
    for (y = HEIGHT - 1; y >= 0; --y) {
        if (rows[y] == 0xFFu) ++cleared;
        else rows[write--] = rows[y];
    }
    while (write >= 0) rows[write--] = 0u;
    score = (uint16_t)ex_clamp(score + 100 * cleared, 0, 9999);
    spawn(now);
}

static void rotate(void)
{
    static const int kicks[] = {0, -1, 1};
    uint16_t rotated = 0u;
    int x, y, i;
    if (kind == 1u) return;
    for (y = 0; y < 4; ++y)
        for (x = 0; x < 4; ++x)
            if (has_cell(shape, x, y)) rotated |= (uint16_t)(1u << (4 * x + 3 - y));
    for (i = 0; i < 3; ++i) {
        if (fits(rotated, px + kicks[i], py)) {
            px += kicks[i];
            shape = rotated;
            dirty = 1u;
            return;
        }
    }
}

static void app_init(uint32_t now)
{
    (void)now;
    phase = EX_READY;
}

static void app_tick(uint32_t now, uint8_t key, uint8_t pb15, uint8_t repeat)
{
    int dx;
    (void)pb15;
    (void)repeat;
    if (phase != EX_PLAYING) {
        if (key != EX_KEY_9) return;
        memset(rows, 0, sizeof rows);
        score = cleared = next_kind = 0u;
        phase = EX_PLAYING;
        spawn(now);
        return;
    }
    if (key == EX_KEY_CENTER) {
        while (fits(shape, px, py + 1)) ++py;
        lock_piece(now);
        return;
    }
    if (key == EX_KEY_UP) rotate();
    dx = (key == EX_KEY_RIGHT) - (key == EX_KEY_LEFT);
    if (dx && fits(shape, px + dx, py)) {
        px += dx;
        dirty = 1u;
    }
    if (key == EX_KEY_DOWN || elapsed(now, fall_at, GRAVITY_MS)) {
        fall_at = now;
        if (fits(shape, px, py + 1)) ++py;
        else lock_piece(now);
        dirty = 1u;
    }
}

static void app_draw(void)
{
    int x, y;
    ex_gfx_rect(0, 7, 42, 62 - 7, 1u);
    for (y = 0; y < HEIGHT; ++y)
        for (x = 0; x < WIDTH; ++x)
            if (rows[y] & (1u << x)) ex_gfx_fillrect(2 + 5*x, 9 + 4*y, 4, 3, 1u);
    if (phase == EX_PLAYING) {
        for (y = 0; y < 4; ++y) {
            for (x = 0; x < 4; ++x) {
                if (has_cell(shape, x, y))
                    ex_gfx_rect(2 + 5*(px+x), 9 + 4*(py+y), 4, 3, 1u);
                if (has_cell(shapes[next_kind], x, y))
                    ex_gfx_fillrect(49 + 5*x, 23 + 4*y, 4, 3, 1u);
            }
        }
        ex_gfx_text(49, 12, "NEXT", 1u);
    } else {
        ex_gfx_text(49, 12, phase == EX_READY ? "PRESS 9" : "GAME OVER", 1u);
    }
    ex_board_7seg(score, 0u);
    ex_board_leds(led_count(cleared));
}
