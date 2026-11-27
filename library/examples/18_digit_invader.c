#include "template_loop.h"

#define CAPACITY 14u
static uint8_t phase, enemies[CAPACITY], length, digit, hp, speed, lights;
static unsigned score;
static uint32_t spawn_at, blink_at;

static void app_init(uint32_t now)
{
    phase = EX_READY;
    length = digit = lights = 0u;
    hp = 4u;
    speed = 1u;
    score = 0u;
    spawn_at = blink_at = now;
    dirty = 1u;
}

static void remove_at(unsigned index)
{
    for (; index + 1u < length; ++index) enemies[index] = enemies[index + 1u];
    --length;
}

static void match_digit(uint32_t now)
{
    unsigned i;
    uint8_t new_speed;
    for (i = 0; i < length; ++i) {
        if (enemies[i] != digit) continue;
        score = (unsigned)ex_clamp(score + enemies[i], 0, 9999);
        remove_at(i);
        new_speed = score >= 200u ? 3u : score >= 100u ? 2u : 1u;
        if (new_speed != speed) {
            speed = new_speed;
            spawn_at = blink_at = now;
        }
        dirty = 1u;
        return;
    }
}

static void app_tick(uint32_t now, uint8_t key, uint8_t pb15, uint8_t repeat)
{
    uint8_t next_lights;
    uint32_t step_ms;
    (void)pb15;
    (void)repeat;
    if (phase != EX_PLAYING) {
        if (key == EX_KEY_CENTER) {
            app_init(now);
            ex_rng_seed(now);
            phase = EX_PLAYING;
        }
        return;
    }
    if (key == EX_KEY_DOWN || key == EX_KEY_7) {
        digit = (digit + (key == EX_KEY_DOWN ? 1u : 9u)) % 10u;
        dirty = 1u;
    }
    if (key == EX_KEY_9) match_digit(now);
    step_ms = (4u - speed) * 500u;
    if (ex_timer_due(now, &spawn_at, step_ms)) {
        if (length == CAPACITY) {
            remove_at(0u);
            if (--hp == 0u) phase = EX_GAME_OVER;
        }
        enemies[length++] = (uint8_t)ex_rng_range(10u);
        dirty = 1u;
    }
    next_lights = ((now - blink_at) % step_ms >= (4u - speed)*300u) ? led_count(hp) : 0u;
    if (next_lights != lights) {
        lights = next_lights;
        ex_board_leds(lights);
    }
}

static void app_draw(void)
{
    unsigned i;
    ex_gfx_text(0, 0, "DIGIT INVADER", 1u);
    if (phase == EX_READY) {
        ex_gfx_text(0, 16, "PRESS 5", 1u);
        ex_board_7seg_off();
        return;
    }
    if (phase == EX_PLAYING) {
        number_at(0, 16, digit);
        ex_gfx_text(8, 16, ":", 1u);
        for (i = 0; i < length; ++i)
            number_at(8*(16u - length + i), 16, enemies[i]);
    } else {
        ex_gfx_text(0, 16, "GAME OVER", 1u);
        ex_gfx_text(0, 30, "SCORE", 1u);
        number_at(30, 30, score);
    }
    ex_gfx_text(0, 48, "SPEED", 1u);
    number_at(30, 48, speed);
    ex_board_7seg((uint16_t)score, 0u);
}
