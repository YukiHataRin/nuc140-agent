#include "template_loop.h"
#include "assets/battle_a.h"
#include "assets/battle_b.h"

enum { ATTACK, GUARD, CHARGE };
enum { WAIT_START, CHOOSE, ENEMY_WAIT, FINISHED };
typedef struct { uint32_t start; uint8_t active; } Animation;
static Animation attack[2], hit[2];
static const int lunge_offsets[] = {2, -2, 2, 0};
static const int hit_offsets[] = {-2, 2, 0};
static uint8_t hp[2], energy, action, round_id, phase, guard;
static uint32_t enemy_at, redraw_at;
static int offset[2];

static void begin_animation(Animation *animation, uint32_t now)
{
    animation->start = now;
    animation->active = 1u;
}

static int frame_offset(Animation *animation, uint32_t now, unsigned period,
                        const int *offsets, unsigned count)
{
    uint32_t frame;
    if (!animation->active) return 0;
    frame = (now - animation->start) / period;
    if (frame >= count) {
        animation->active = 0u;
        return 0;
    }
    return offsets[frame];
}

static void app_init(uint32_t now)
{
    hp[0] = hp[1] = 6u;
    energy = action = round_id = guard = 0u;
    phase = WAIT_START;
    attack[0].active = attack[1].active = hit[0].active = hit[1].active = 0u;
    offset[0] = offset[1] = 0;
    enemy_at = redraw_at = now;
    dirty = 1u;
}

static void attack_target(unsigned actor, unsigned damage, uint32_t now)
{
    unsigned victim = 1u - actor;
    hp[victim] = (uint8_t)ex_clamp((int)hp[victim] - (int)damage, 0, 6);
    begin_animation(&attack[actor], now);
    begin_animation(&hit[victim], now);
    if (!hp[victim]) {
        phase = FINISHED;
        ex_board_beep(actor == 0u ? 1200u : 330u, 160u);
    }
    dirty = 1u;
}

static void app_tick(uint32_t now, uint8_t key, uint8_t pb15, uint8_t repeat)
{
    static const unsigned damage[] = {2u, 3u, 1u};
    unsigned i, strength;
    int next;
    (void)pb15;
    (void)repeat;
    if (key == EX_KEY_9 && (phase == WAIT_START || phase == FINISHED)) {
        app_init(now);
        phase = CHOOSE;
        return;
    }
    if (phase == ENEMY_WAIT && elapsed(now, enemy_at, 500u)) {
        strength = hp[1] <= 2u ? 3u : damage[round_id];
        round_id = (round_id + 1u) % 3u;
        phase = CHOOSE;
        attack_target(1u, guard ? 1u : strength, now);
        key = 0u;
    }
    if (phase == CHOOSE) {
        if (key == EX_KEY_LEFT || key == EX_KEY_RIGHT) {
            action = (action + (key == EX_KEY_LEFT ? 2u : 1u)) % 3u;
            dirty = 1u;
        }
        if (key == EX_KEY_CENTER) {
            guard = (action == GUARD);
            enemy_at = now;
            phase = ENEMY_WAIT;
            if (action == ATTACK) {
                attack_target(0u, energy >= 2u ? 4u : 2u, now);
                energy = 0u;
            }
            if (action == CHARGE && energy < 3u) ++energy;
            dirty = 1u;
        }
    }
    if (ex_timer_due(now, &redraw_at, 20u)) {
        for (i = 0; i < 2u; ++i) {
            next = frame_offset(&attack[i], now, 60u, lunge_offsets, 4u) +
                   frame_offset(&hit[i], now, 80u, hit_offsets, 3u);
            if (next != offset[i]) dirty = 1u;
            offset[i] = next;
        }
    }
}

static void app_draw(void)
{
    static const char *const names[] = {"ATTACK", "GUARD", "CHARGE"};
    ex_gfx_text(0, 0, phase == WAIT_START ? "PRESS 9" :
                phase == FINISHED ? (hp[0] ? "YOU WIN" : "YOU LOSE") : names[action], 1u);
    if (phase == ENEMY_WAIT) ex_gfx_text(48, 0, "WAIT", 1u);
    ex_gfx_text(0, 13, "ENERGY", 1u);
    number_at(42, 13, energy);
    ex_gfx_bitmap(10 + offset[0], 38, &battle_a, EX_BITMAP_TRANSPARENT);
    ex_gfx_bitmap(93 + offset[1], 17, &battle_b, EX_BITMAP_TRANSPARENT);
    ex_board_7seg((uint16_t)(100u * hp[0] + hp[1]), 1u);
}
