#include "template_loop.h"

#define STEP_MS 200u
static uint8_t mode, position, mask;
static uint32_t moved_at;

static void app_init(uint32_t now)
{
    mode = position = 0u;
    mask = 1u;
    moved_at = now;
    dirty = 1u;
}

static void app_tick(uint32_t now, uint8_t key, uint8_t pb15, uint8_t repeat)
{
    static const uint8_t walk[] = {1u, 2u, 4u, 8u};
    (void)key;
    if (pb15) {
        app_init(now);
        return;
    }
    if (key == EX_KEY_CENTER) {
        mode = (mode + 1u) % 3u;
        moved_at = now;
        dirty = 1u;
    }
    if (mode == 0u) {
        if (repeat == EX_KEY_LEFT || repeat == EX_KEY_RIGHT) {
            position = (position + (repeat == EX_KEY_LEFT ? 3u : 1u)) % 4u;
            mask = walk[position];
            dirty = 1u;
        }
    } else if (ex_timer_due(now, &moved_at, STEP_MS)) {
        position = (position + 1u) % 4u;
        mask = mode == 1u ? walk[position] : ((position & 1u) ? 0xAu : 0x5u);
        dirty = 1u;
    }
}

static void app_draw(void)
{
    unsigned i;
    ex_board_leds(mask);
    ex_gfx_text(0, 0, "LED PATTERN", 1u);
    ex_gfx_text(0, 14, mode == 0u ? "MANUAL" : mode == 1u ? "CHASE" : "ALTERNATE", 1u);
    for (i = 0; i < 4u; ++i)
        ex_gfx_rect(10 + 22*i, 32, 12, 12, 1u);
    for (i = 0; i < 4u; ++i)
        if (mask & (1u << i)) ex_gfx_fillrect(12 + 22*i, 34, 8, 8, 1u);
    ex_board_7seg(mode + 1u, 0u);
}
