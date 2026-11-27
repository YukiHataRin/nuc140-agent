#include "template_loop.h"
#include "assets/target_hunter.h"
#include "assets/danger_hunter.h"

#define ROUND_MS 30000u
#define STEP_MS 300u
#define MOVE_MS 80u
#define AIM_STEP 2
#define TARGET_STEP 2
static const ExRect danger_rect = {93, 41, DANGER_HUNTER_W, DANGER_HUNTER_H};
static ExRect target_rect;
static ExGameState phase;
static int aim_x, aim_y, vx;
static uint8_t hp;
static unsigned score, seconds;
static uint32_t started, move_at, paused_at;

static void reset_round(uint32_t now)
{
    ex_board_sound_stop();
    aim_x = 64;
    aim_y = 35;
    target_rect.x = 18;
    target_rect.y = 16;
    target_rect.w = TARGET_HUNTER_W;
    target_rect.h = TARGET_HUNTER_H;
    vx = TARGET_STEP;
    score = 0u;
    hp = 3u;
    seconds = ROUND_MS / 1000u;
    started = move_at = now;
    dirty = 1u;
}

static void app_init(uint32_t now)
{
    ex_input_set_timing(15u, MOVE_MS, MOVE_MS);
    ex_rng_seed(now);
    reset_round(now);
    phase = EX_READY;
}

static void fire(void)
{
    const int max_x = EX_W - TARGET_HUNTER_W;
    int x;
    if (ex_point_in_rect(aim_x, aim_y, target_rect)) {
        score = (unsigned)ex_clamp(score + 10u, 0, 9999);
        x = (int)ex_rng_range((uint32_t)max_x);
        if (x >= target_rect.x) ++x;
        target_rect.x = x;
        ex_board_beep(1200u, 80u);
    } else {
        --hp;
        if (ex_point_in_rect(aim_x, aim_y, danger_rect)) {
            score = score >= 10u ? score - 10u : 0u;
            ex_board_beep(300u, 200u);
        } else {
            ex_board_beep(400u, 80u);
        }
        if (!hp) phase = EX_GAME_OVER;
    }
    dirty = 1u;
}

static void app_tick(uint32_t now, uint8_t key, uint8_t pb15, uint8_t repeat)
{
    const int max_x = EX_W - TARGET_HUNTER_W;
    uint32_t age;
    unsigned remaining;
    int dx, dy;
    if (key == EX_KEY_CENTER) {
        if (phase == EX_READY || phase == EX_GAME_OVER) {
            reset_round(now);
            phase = EX_PLAYING;
        } else if (phase == EX_PLAYING) {
            phase = EX_PAUSED;
            paused_at = now;
        } else {
            started += now - paused_at;
            move_at += now - paused_at;
            phase = EX_PLAYING;
        }
        dirty = 1u;
        return;
    }
    if (phase != EX_PLAYING) return;
    age = now - started;
    if (age >= ROUND_MS) {
        seconds = 0u;
        phase = EX_GAME_OVER;
        dirty = 1u;
        return;
    }
    remaining = (ROUND_MS - age + 999u) / 1000u;
    if (seconds != remaining) {
        seconds = remaining;
        dirty = 1u;
    }
    if (ex_timer_due(now, &move_at, STEP_MS)) {
        target_rect.x = ex_clamp(target_rect.x + vx, 0, max_x);
        if (target_rect.x == 0) vx = TARGET_STEP;
        if (target_rect.x == max_x) vx = -TARGET_STEP;
        dirty = 1u;
    }
    direction(repeat, &dx, &dy);
    if (dx || dy) {
        aim_x = ex_clamp(aim_x + AIM_STEP*dx, 5, 122);
        aim_y = ex_clamp(aim_y + AIM_STEP*dy, 15, 55);
        dirty = 1u;
    }
    if (pb15) fire();
}

static void app_draw(void)
{
    ex_board_7seg((uint16_t)score, 1u);
    ex_board_leds(led_count(hp));
    if (phase == EX_READY) {
        ex_gfx_text(24, 17, "TARGET HUNTER", 1u);
        ex_gfx_text(43, 35, "PRESS 5", 1u);
        return;
    }
    ex_gfx_text(0, 0, "SCORE", 1u);
    number_at(34, 0, score);
    ex_gfx_text(77, 0, "TIME", 1u);
    number_at(107, 0, seconds);
    ex_gfx_line(0, 9, 127, 9, 1u);
    ex_gfx_fillrect(0, 60, (int)(EX_W * seconds / (ROUND_MS / 1000u)), 4, 1u);
    ex_gfx_bitmap(target_rect.x, target_rect.y, &target_hunter, EX_BITMAP_TRANSPARENT);
    ex_gfx_bitmap(danger_rect.x, danger_rect.y, &danger_hunter, EX_BITMAP_TRANSPARENT);
    ex_gfx_crosshair(aim_x, aim_y, 1u);
    if (phase != EX_PLAYING) {
        ex_gfx_fillrect(29, 29, 70, 12, 0u);
        ex_gfx_text(38, 31, phase == EX_PAUSED ? "PAUSED" : "GAME OVER", 1u);
    }
}
