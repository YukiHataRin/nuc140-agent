#include "template_loop.h"

#define ROUNDS 5u
#define REACTION_MS 900u
#define RESULT_MS 800u
#define TEST_SEED 12345u
enum { READY, WAIT, SIGNAL, RESULT, DONE };
enum { GOOD, FALSE_START, WRONG, TIMEOUT };
static uint8_t phase, played, successes, target, outcome;
static uint16_t best, latest, wait_ms;
static uint32_t phase_at, sum;

static void app_init(uint32_t now)
{
    phase = READY;
    played = successes = 0u;
    sum = latest = best = 0u;
    phase_at = now;
    ex_rng_seed(TEST_SEED);
    dirty = 1u;
}

static void next_round(uint32_t now)
{
    phase = WAIT;
    phase_at = now;
    wait_ms = (uint16_t)(600u + ex_rng_range(1001u));
    target = (uint8_t)(1u + ex_rng_range(3u));
    dirty = 1u;
}

static void settle(uint8_t result, uint32_t now)
{
    if (result == GOOD) {
        latest = (uint16_t)(now - phase_at);
        sum += latest;
        if (!successes || latest < best) best = latest;
        ++successes;
    }
    ++played;
    outcome = result;
    phase = RESULT;
    phase_at = now;
    dirty = 1u;
}

static void app_tick(uint32_t now, uint8_t key, uint8_t pb15, uint8_t repeat)
{
    uint8_t answer = key == EX_KEY_1 ? 1u : key == EX_KEY_UP ? 2u : key == EX_KEY_3 ? 3u : 0u;
    (void)repeat;
    if (pb15) {
        app_init(now);
        return;
    }
    if (key == EX_KEY_9 && (phase == READY || phase == DONE)) {
        app_init(now);
        next_round(now);
        return;
    }
    if (phase == WAIT) {
        if (elapsed(now, phase_at, wait_ms)) {
            phase = SIGNAL;
            phase_at = now;
            dirty = 1u;
        } else if (answer) {
            settle(FALSE_START, now);
        }
    }
    if (phase == SIGNAL) {
        if (elapsed(now, phase_at, REACTION_MS)) settle(TIMEOUT, now);
        else if (answer) settle(answer == target ? GOOD : WRONG, now);
    }
    if (phase == RESULT && elapsed(now, phase_at, RESULT_MS)) {
        if (played == ROUNDS) {
            phase = DONE;
            dirty = 1u;
        } else {
            next_round(now);
        }
    }
}

static void app_draw(void)
{
    static const char *const result_labels[] = {"CORRECT", "FALSE START", "WRONG", "TIMEOUT"};
    if (phase == READY) ex_gfx_text(0, 0, "REACTION  PRESS 9", 1u);
    if (phase == WAIT) ex_gfx_text(0, 0, "WAIT", 1u);
    if (phase == SIGNAL) {
        ex_gfx_text(0, 0, "PRESS", 1u);
        number_at(36, 0, target);
    }
    if (phase == RESULT) {
        ex_gfx_text(0, 0, result_labels[outcome], 1u);
        if (outcome == GOOD) number_at(50, 0, latest);
    }
    if (phase == DONE) {
        ex_gfx_text(0, 0, "CORRECT", 1u);
        number_at(50, 0, successes);
        ex_gfx_text(0, 15, "BEST MS", 1u);
        ex_gfx_text(0, 30, "AVG MS", 1u);
        if (successes) {
            number_at(50, 15, best);
            number_at(50, 30, (sum + successes/2u) / successes);
        } else {
            ex_gfx_text(50, 15, "N/A", 1u);
            ex_gfx_text(50, 30, "N/A", 1u);
        }
    }
    if (successes) ex_board_7seg(latest, 0u);
    else ex_board_7seg_off();
    ex_board_leds(phase == SIGNAL ? 1u : 0u);
}
