#include "template_loop.h"

#define LAP_LIMIT 4u
static uint32_t accumulated, running_at, shown, laps[LAP_LIMIT];
static uint8_t running, lap_count, next_lap;

static uint32_t total_ms(uint32_t now)
{
    return accumulated + (running ? now - running_at : 0u);
}

static void app_init(uint32_t now)
{
    accumulated = shown = 0u;
    running_at = now;
    running = lap_count = next_lap = 0u;
    dirty = 1u;
}

static void app_tick(uint32_t now, uint8_t key, uint8_t pb15, uint8_t repeat)
{
    uint32_t tenths;
    (void)repeat;
    if (pb15 || key == EX_KEY_9) {
        app_init(now);
        return;
    }
    if (key == EX_KEY_CENTER) {
        accumulated = total_ms(now);
        running = !running;
        running_at = now;
        dirty = 1u;
    }
    if (key == EX_KEY_UP && running) {
        laps[next_lap] = total_ms(now) / 100u;
        next_lap = (next_lap + 1u) % LAP_LIMIT;
        if (lap_count < LAP_LIMIT) ++lap_count;
        dirty = 1u;
    }
    tenths = total_ms(now) / 100u;
    if (tenths != shown) {
        shown = tenths;
        dirty = 1u;
    }
}

static void app_draw(void)
{
    unsigned i;
    ex_gfx_text(0, 0, running ? "RUN" : "STOP", 1u);
    ex_gfx_text(38, 0, "TENTHS", 1u);
    number_at(78, 0, shown);
    for (i = 0; i < lap_count; ++i) {
        ex_gfx_text(0, 12 + 12*i, "LAP", 1u);
        number_at(26, 12 + 12*i, laps[(next_lap + LAP_LIMIT - 1u - i) % LAP_LIMIT]);
    }
    ex_board_7seg((uint16_t)(shown % 10000u), 1u);
}
