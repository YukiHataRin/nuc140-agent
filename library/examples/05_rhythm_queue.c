#include "template_loop.h"

#define CAPACITY 4u
#define SPAWN_MS 900u
#define EXPIRE_MS 2700u
static const uint8_t sequence[] = {1, 3, 2, 1, 2, 3};
static uint8_t queue[CAPACITY], length, cursor, hp, phase;
static unsigned score, streak;
static uint32_t spawn_at, head_at, pause_at;

static void app_init(uint32_t now)
{
    spawn_at = head_at = now;
    length = cursor = 0u;
    hp = 3u;
    score = streak = 0u;
    phase = EX_READY;
    dirty = 1u;
}

static void lose_life(void)
{
    streak = 0u;
    if (--hp == 0u) {
        phase = EX_GAME_OVER;
        ex_board_beep(330u, 160u);
    }
    dirty = 1u;
}

static void remove_head(uint32_t now)
{
    unsigned i;
    for (i = 1u; i < length; ++i) queue[i - 1u] = queue[i];
    --length;
    head_at = now;
    dirty = 1u;
}

static void app_tick(uint32_t now, uint8_t key, uint8_t pb15, uint8_t repeat)
{
    uint8_t answer;
    (void)repeat;
    if (key == EX_KEY_9 && (phase == EX_READY || phase == EX_GAME_OVER)) {
        app_init(now);
        phase = EX_PLAYING;
        return;
    }
    if (pb15) {
        if (phase == EX_PLAYING) {
            phase = EX_PAUSED;
            pause_at = now;
        } else if (phase == EX_PAUSED) {
            spawn_at += now - pause_at;
            head_at += now - pause_at;
            phase = EX_PLAYING;
        }
        dirty = 1u;
        return;
    }
    if (phase != EX_PLAYING) return;
    if (length && elapsed(now, head_at, EXPIRE_MS)) {
        remove_head(now);
        lose_life();
        if (phase == EX_GAME_OVER) return;
    }
    if (ex_timer_due(now, &spawn_at, SPAWN_MS)) {
        if (length == CAPACITY) {
            remove_head(now);
            lose_life();
            if (phase == EX_GAME_OVER) return;
        }
        if (!length) head_at = now;
        queue[length++] = sequence[cursor];
        cursor = (cursor + 1u) % (sizeof sequence / sizeof sequence[0]);
        dirty = 1u;
    }
    answer = key == EX_KEY_1 ? 1u : key == EX_KEY_UP ? 2u : key == EX_KEY_3 ? 3u : 0u;
    if (!length || !answer) return;
    if (answer == queue[0]) {
        remove_head(now);
        ++streak;
        score = (unsigned)ex_clamp(score + (streak >= 3u ? 20u : 10u), 0, 9999);
        ex_board_beep(880u, 80u);
    } else {
        lose_life();
    }
}

static void app_draw(void)
{
    unsigned i;
    ex_gfx_text(0, 0, phase == EX_READY ? "PRESS 9" : phase == EX_PAUSED ? "PAUSED" :
                phase == EX_GAME_OVER ? "GAME OVER" : "COMMAND QUEUE", 1u);
    for (i = 0; i < CAPACITY; ++i) {
        ex_gfx_rect(27*i, 16, 24, 15, 1u);
        if (i < length) number_at(27*i + 8, 20, queue[i]);
    }
    ex_gfx_text(0, 38, "SCORE", 1u);
    number_at(44, 38, score);
    ex_gfx_text(0, 50, "COMBO", 1u);
    number_at(44, 50, streak);
    ex_board_7seg((uint16_t)score, 0u);
    ex_board_leds(led_count(hp));
}
