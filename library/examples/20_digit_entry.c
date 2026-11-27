#include "template_loop.h"
#include <string.h>

#define DIGITS 4u
static const uint8_t pin[DIGITS] = {0u, 1u, 2u, 3u};
static uint8_t digits[DIGITS], at, submitted, correct, failures;

static void app_init(uint32_t now)
{
    (void)now;
    memset(digits, 0, sizeof digits);
    at = submitted = correct = failures = 0u;
    dirty = 1u;
}

static void app_tick(uint32_t now, uint8_t key, uint8_t pb15, uint8_t repeat)
{
    if (pb15) {
        app_init(now);
        return;
    }
    if (correct || failures == 3u) return;
    if (repeat == EX_KEY_LEFT || repeat == EX_KEY_RIGHT)
        at = (at + (repeat == EX_KEY_LEFT ? DIGITS - 1u : 1u)) % DIGITS;
    if (repeat == EX_KEY_UP || repeat == EX_KEY_DOWN) {
        digits[at] = (digits[at] + (repeat == EX_KEY_UP ? 1u : 9u)) % 10u;
        submitted = 0u;
    }
    if (key == EX_KEY_CENTER) {
        correct = (memcmp(digits, pin, DIGITS) == 0);
        submitted = 1u;
        if (!correct) ++failures;
        ex_board_beep(correct ? 880u : 330u, 100u);
    }
    if (key || repeat) dirty = 1u;
}

static void app_draw(void)
{
    unsigned i;
    ex_gfx_text(0, 0, correct ? "OPEN" : failures == 3u ? "LOCKED" :
                submitted ? "WRONG" : "EDIT PIN", 1u);
    for (i = 0u; i < DIGITS; ++i) {
        number_at(16 + 16*i, 18, digits[i]);
        Seg_Set((uint8_t)i, digits[i]);
    }
    ex_gfx_fillrect(15 + 16*at, 26, 6, 2, 1u);
    ex_gfx_text(0, 45, "PB15 RESET", 1u);
    ex_board_leds(led_count(failures));
}
