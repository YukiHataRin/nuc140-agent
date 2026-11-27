#include "template_loop.h"
#include "assets/battle_a.h"

#define ROUND_MS 30000u
static ExGameState phase;
static uint8_t cursor, mole, hp;
static unsigned score, seconds;
static uint32_t start, changed, paused_at;

static void app_init(uint32_t now)
{
    phase = EX_READY;
    cursor = 4u;
    mole = (uint8_t)ex_rng_range(9u);
    hp = 3u;
    score = 0u;
    seconds = 30u;
    start = changed = now;
    dirty = 1u;
}

static void app_tick(uint32_t now, uint8_t key, uint8_t pb15, uint8_t repeat)
{
    uint32_t age;
    unsigned remaining;
    int dx, dy;
    uint8_t next;
    (void)repeat;
    if (key == EX_KEY_CENTER) {
        if (phase == EX_READY || phase == EX_GAME_OVER) {
            app_init(now);
            phase = EX_PLAYING;
        } else if (phase == EX_PLAYING) {
            phase = EX_PAUSED;
            paused_at = now;
        } else {
            start += now - paused_at;
            changed += now - paused_at;
            phase = EX_PLAYING;
        }
        dirty = 1u;
        return;
    }
    if (phase != EX_PLAYING) return;
    age = now - start;
    if (age >= ROUND_MS) {
        seconds = 0u;
        phase = EX_GAME_OVER;
        dirty = 1u;
        return;
    }
    /* A press scores the target currently shown, before this tick advances it. */
    if (pb15) {
        if (cursor == mole) {
            score = (unsigned)ex_clamp(score + 10u, 0, 9999);
            ex_board_beep(1200u, 80u);
        } else {
            score = score >= 2u ? score - 2u : 0u;
            ex_board_beep(400u, 80u);
            if (--hp == 0u) phase = EX_GAME_OVER;
        }
        dirty = 1u;
        if (phase == EX_GAME_OVER) return;
    }
    direction(key, &dx, &dy);
    if (dx || dy) {
        cursor = (uint8_t)(ex_clamp(cursor%3 + dx, 0, 2) + 3*ex_clamp(cursor/3 + dy, 0, 2));
        dirty = 1u;
    }
    if (ex_timer_due(now, &changed, age >= 10000u ? 500u : 1000u)) {
        next = (uint8_t)ex_rng_range(8u);
        mole = next >= mole ? next + 1u : next;
        dirty = 1u;
    }
    remaining = (ROUND_MS - age + 999u)/1000u;
    if (seconds != remaining) {
        seconds = remaining;
        dirty = 1u;
    }
}

static void app_draw(void)
{
    int i, x, y;
    for (i = 0; i < 9; ++i) {
        x = 17*(i%3);
        y = 11 + 17*(i/3);
        ex_gfx_rect(x, y, 18, 18, 1u);
        if (i == mole) ex_gfx_bitmap(x + 5, y + 5, &battle_a, EX_BITMAP_TRANSPARENT);
        if (i == cursor) ex_gfx_rect(x + 2, y + 2, 14, 14, 1u);
    }
    ex_gfx_text(62, 11, phase == EX_READY ? "PRESS 5" : phase == EX_PAUSED ? "PAUSE" :
                phase == EX_GAME_OVER ? "GAME OVER" : "WHACK", 1u);
    ex_gfx_text(62, 25, "TIME", 1u);
    number_at(89, 25, seconds);
    ex_gfx_text(62, 39, "SCORE", 1u);
    number_at(89, 39, score);
    ex_board_7seg((uint16_t)score, 0u);
    ex_board_leds(led_count(hp));
}
