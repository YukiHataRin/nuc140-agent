/* Modify phase_seconds, next_phase and app_draw for traffic light variants. */
#include "template_loop.h"

enum { IDLE, CAR_GREEN, CAR_YELLOW, WALK, ALL_RED };
static const unsigned phase_seconds[] = {0, 6, 2, 5, 3};
static const char *const phase_label[] = {
    "CROSSING", "CAR GREEN", "CAR YELLOW", "WALK", "ALL RED"
};
static uint8_t phase, paused, pose, blink;
static unsigned seconds;
static uint32_t second_at, walk_at, paused_at;

static void enter_phase(uint8_t next, uint32_t now)
{
    phase = next;
    seconds = phase_seconds[phase];
    second_at = walk_at = now;
    pose = 0u;
    blink = 1u;
    dirty = 1u;
}

static void app_init(uint32_t now)
{
    enter_phase(IDLE, now);
}

static void app_tick(uint32_t now, uint8_t key, uint8_t pb15, uint8_t repeat)
{
    static const uint8_t next_phase[] = {CAR_GREEN, CAR_YELLOW, WALK, CAR_GREEN, WALK};
    uint8_t next_pose, next_blink;
    (void)repeat;
    if (phase == IDLE) {
        if (key == EX_KEY_9) enter_phase(CAR_GREEN, now);
        return;
    }
    if (pb15) {
        paused = 0u;
        enter_phase(ALL_RED, now);
        ex_board_beep(880u, 100u);
        return;
    }
    if (key == EX_KEY_CENTER && phase != ALL_RED) {
        if (paused) {
            second_at += now - paused_at;
            walk_at += now - paused_at;
        } else {
            paused_at = now;
        }
        paused = !paused;
        dirty = 1u;
    }
    if (paused) return;
    while (elapsed(now, second_at, 1000u)) {
        second_at += 1000u;
        if (--seconds == 0u) enter_phase(next_phase[phase], second_at);
        dirty = 1u;
    }
    if (phase == WALK) {
        next_pose = (uint8_t)(((now - walk_at) / 160u) % 2u);
        next_blink = (seconds > 2u || ((now - second_at) / 250u) % 2u == 0u);
        if (pose != next_pose || blink != next_blink) dirty = 1u;
        pose = next_pose;
        blink = next_blink;
    }
}

static void app_draw(void)
{
    uint8_t lights = 0u;
    int foot;
    ex_gfx_text(0, 0, phase_label[phase], 1u);
    if (phase == IDLE) {
        ex_gfx_text(0, 12, "PRESS 9", 1u);
        ex_board_7seg_off();
    } else {
        number_at(0, 12, seconds);
        Seg_Set(0u, phase);
        Seg_Set(1u, SEG_BLANK);
        Seg_Set(2u, SEG_BLANK);
        Seg_Set(3u, (uint8_t)seconds);
    }
    if (paused) ex_gfx_text(36, 12, "PAUSE", 1u);
    if (phase == CAR_GREEN) lights = 15u;
    if (phase == CAR_YELLOW) lights = 3u;
    if (phase == WALK) {
        foot = pose ? 8 : 3;
        ex_gfx_circle(60, 32, 4, 1u);
        ex_gfx_line(60, 36, 60, 49, 1u);
        ex_gfx_line(60, 41, 53, 46, 1u);
        ex_gfx_line(60, 41, 67, 45, 1u);
        ex_gfx_line(60, 49, 60 - foot, 58, 1u);
        ex_gfx_line(60, 49, 60 + 11 - foot, 58, 1u);
        lights = blink;
    }
    ex_board_leds(lights);
}
