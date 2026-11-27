#include "template_loop.h"

enum { POINT, LINE, RECTANGLE };
static uint8_t mode, anchored;
static int x, y, ax, ay;
static uint16_t operations;

static void app_init(uint32_t now)
{
    (void)now;
    mode = anchored = 0u;
    operations = 0u;
    x = 64;
    y = 34;
    ex_gfx_ink_clear();
    dirty = 1u;
}

static void draw_shape(uint8_t ink)
{
    void (*line)(int, int, int, int, uint8_t) = ink ? ex_gfx_ink_line : ex_gfx_line;
    if (mode == POINT) {
        ex_gfx_ink_pixel(x, y, 1u);
    } else if (mode == LINE) {
        line(ax, ay, x, y, 1u);
    } else {
        line(ax, ay, x, ay, 1u);
        line(x, ay, x, y, 1u);
        line(x, y, ax, y, 1u);
        line(ax, y, ax, ay, 1u);
    }
}

static void app_tick(uint32_t now, uint8_t key, uint8_t pb15, uint8_t repeat)
{
    int dx, dy;
    if (key == EX_KEY_9) {
        app_init(now);
        return;
    }
    if (key == EX_KEY_CENTER) {
        mode = (mode + 1u) % 3u;
        anchored = 0u;
        dirty = 1u;
    }
    direction(repeat, &dx, &dy);
    if (dx || dy) {
        x = ex_clamp(x + 2*dx, 1, 126);
        y = ex_clamp(y + 2*dy, 12, 62);
        dirty = 1u;
    }
    if (!pb15) return;
    if (mode == POINT || anchored) {
        draw_shape(1u);
        if (operations < 9999u) ++operations;
        anchored = 0u;
    } else {
        ax = x;
        ay = y;
        anchored = 1u;
    }
    dirty = 1u;
}

static void app_draw(void)
{
    static const char *const modes[] = {"POINT", "LINE", "RECT"};
    ex_gfx_ink_composite();
    ex_gfx_rect(0, 11, 128, 53, 1u);
    if (anchored) ex_gfx_fillcircle(ax, ay, 1, 1u);
    if (anchored) draw_shape(0u);
    ex_gfx_rect(x - 1, y - 1, 3, 3, 1u);
    ex_gfx_text(0, 0, modes[mode], 1u);
    ex_gfx_text(34, 0, anchored ? "SET END" : "PB DRAW", 1u);
    ex_board_7seg(operations, 0u);
    ex_board_leds((uint8_t)(1u << mode));
}
