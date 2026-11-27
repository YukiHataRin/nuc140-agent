#ifndef TEMPLATE_LOOP_H
#define TEMPLATE_LOOP_H
#include <stdint.h>
#include "core/exam_gfx.h"
#include "core/exam_game.h"
#include "core/exam_input.h"
#include "board/exam_board.h"
#include "lab_support.h"

/* Each example owns its state. A single tick receives both fresh edges,
 * so an emergency or reset can win over another event from the same tick. */
static uint8_t dirty = 1u;
static void app_init(uint32_t now);
static void app_tick(uint32_t now, uint8_t key, uint8_t pb15, uint8_t repeat);
static void app_draw(void);

static inline uint8_t elapsed(uint32_t now, uint32_t start, uint32_t ms)
{
    return (uint32_t)(now - start) >= ms;
}

static inline uint8_t led_count(unsigned count)
{
    return (uint8_t)((1u << (count > 4u ? 4u : count)) - 1u);
}

static inline void number_at(int x, int y, unsigned value)
{
    char text[11];
    int at = 10;
    text[at] = '\0';
    do {
        text[--at] = (char)('0' + value % 10u);
        value /= 10u;
    } while (value != 0u);
    ex_gfx_text(x, y, &text[at], 1u);
}

static inline void direction(uint8_t key, int *dx, int *dy)
{
    *dx = (key == EX_KEY_RIGHT) - (key == EX_KEY_LEFT);
    *dy = (key == EX_KEY_DOWN) - (key == EX_KEY_UP);
}

static void draw_if_dirty(void)
{
    if (dirty) {
        dirty = 0u;
        ex_gfx_clear(0u);
        app_draw();
        ex_board_present(ex_gfx_buffer());
    }
}

int main(void)
{
    uint32_t now, previous;
    uint8_t event, key, pb15, repeat;
    ex_board_init();
    ex_input_init();
    previous = ex_board_ms();
    app_init(previous);
    draw_if_dirty();
    for (;;) {
        now = ex_board_ms();
        if (now == previous) continue;
        previous = now;
        key = 0u;
        pb15 = 0u;
        ex_input_update(now, ex_board_scan_raw(), ex_board_pb15_pressed());
        while ((event = ex_input_pop()) != 0u) {
            if (event == EX_KEY_PB15) pb15 = 1u;
            else key = event;
        }
        repeat = ex_input_pop_repeat();
        app_tick(now, key, pb15, repeat);
        draw_if_dirty();
    }
}
#endif
