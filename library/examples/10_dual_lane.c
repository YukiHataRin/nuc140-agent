#include "template_loop.h"

#define CAPACITY 3u
#define FAST_SCORE 20u
#define SEND_MS 2200u
typedef struct { uint8_t data[CAPACITY], length, high_water; } Lane;
static const uint8_t sequence[] = {1, 2, 1, 1, 2};
static Lane lanes[2];
static uint8_t phase, hp, selected, next_item;
static unsigned score;
static uint32_t send_at, spawn_at;

static void app_init(uint32_t now)
{
    lanes[0].length = lanes[1].length = 0u;
    lanes[0].high_water = lanes[1].high_water = 0u;
    hp = 4u;
    score = selected = next_item = 0u;
    phase = EX_READY;
    send_at = spawn_at = now;
    dirty = 1u;
}

static uint8_t take(Lane *lane)
{
    unsigned i;
    uint8_t value = lane->data[0];
    for (i = 1u; i < lane->length; ++i) lane->data[i - 1u] = lane->data[i];
    --lane->length;
    return value;
}

static void put(Lane *lane, uint8_t value)
{
    lane->data[lane->length++] = value;
    if (lane->length > lane->high_water) lane->high_water = lane->length;
    dirty = 1u;
}

static void fault(void)
{
    if (--hp == 0u) {
        phase = EX_GAME_OVER;
        ex_board_beep(330u, 150u);
    }
    dirty = 1u;
}

static void send_item(unsigned lane)
{
    uint8_t item;
    if (!lanes[lane].length) return;
    item = take(&lanes[lane]);
    if (item == lane + 1u) score = (unsigned)ex_clamp(score + 5u, 0, 9999);
    else fault();
    dirty = 1u;
}

static void app_tick(uint32_t now, uint8_t key, uint8_t pb15, uint8_t repeat)
{
    uint8_t item;
    (void)pb15;
    (void)repeat;
    if (key == EX_KEY_9) {
        app_init(now);
        phase = EX_PLAYING;
        return;
    }
    if (phase != EX_PLAYING) return;
    if (ex_timer_due(now, &send_at, SEND_MS)) {
        send_item(0u);
        if (phase == EX_GAME_OVER) return;
        send_item(1u);
        if (phase == EX_GAME_OVER) return;
    }
    if (ex_timer_due(now, &spawn_at, score >= FAST_SCORE ? 500u : 700u)) {
        item = sequence[next_item];
        next_item = (next_item + 1u) % (sizeof sequence / sizeof sequence[0]);
        if (lanes[selected].length == CAPACITY) fault();
        else put(&lanes[selected], item);
        if (phase == EX_GAME_OVER) return;
    }
    if (key == EX_KEY_1 || key == EX_KEY_UP) {
        selected = (key == EX_KEY_UP);
        dirty = 1u;
    }
    if (key == EX_KEY_CENTER) send_item(selected);
    if (key == EX_KEY_7 && lanes[selected].length && lanes[1u - selected].length < CAPACITY)
        put(&lanes[1u - selected], take(&lanes[selected]));
}

static void app_draw(void)
{
    unsigned i, j;
    ex_gfx_text(0, 0, phase == EX_READY ? "PRESS 9" : phase == EX_GAME_OVER ? "FAIL" : "DUAL LANE", 1u);
    for (i = 0u; i < 2u; ++i) {
        ex_gfx_text(0, 15 + 18*i, i == 0u ? "A" : "B", 1u);
        if (i == selected) {
            ex_gfx_line(8, 14 + 18*i, 11, 16 + 18*i, 1u);
            ex_gfx_line(11, 16 + 18*i, 8, 18 + 18*i, 1u);
        }
        for (j = 0u; j < CAPACITY; ++j) {
            ex_gfx_rect(22 + 15*j, 12 + 18*i, 13, 14, 1u);
            if (j < lanes[i].length) number_at(26 + 15*j, 15 + 18*i, lanes[i].data[j]);
        }
        ex_gfx_text(74, 15 + 18*i, "MAX", 1u);
        number_at(98, 15 + 18*i, lanes[i].high_water);
    }
    ex_gfx_text(0, 51, "SCORE", 1u);
    number_at(40, 51, score);
    ex_board_7seg((uint16_t)score, 0u);
    ex_board_leds(led_count(hp));
}
