#include "template_loop.h"
#include "assets/battle_a.h"
#include "assets/danger_hunter.h"
#include "assets/target_hunter.h"
#include "assets/assets_generated.h"

static const ExBitmap fourth = {EXAM_BITMAP_W, EXAM_BITMAP_H, exam_bitmap};
static const ExBitmap *const frames[] = {&battle_a, &danger_hunter, &target_hunter, &fourth};
static uint32_t frame_at, move_at, pause_at;
static int center, dx, max_width;
static unsigned turns;
static uint8_t frame, paused, fast;

static void app_init(uint32_t now)
{
    unsigned i;
    max_width = 0;
    for (i = 0u; i < sizeof frames / sizeof frames[0]; ++i)
        if (frames[i]->w > max_width) max_width = frames[i]->w;
    center = 64;
    dx = 3;
    frame = paused = fast = 0u;
    turns = 0u;
    frame_at = move_at = now;
    dirty = 1u;
}

static void app_tick(uint32_t now, uint8_t key, uint8_t pb15, uint8_t repeat)
{
    int lo = max_width/2;
    int hi = EX_W - (max_width - lo);
    (void)repeat;
    if (pb15) {
        if (paused) {
            frame_at += now - pause_at;
            move_at += now - pause_at;
        } else {
            pause_at = now;
        }
        paused = !paused;
        dirty = 1u;
        return;
    }
    if (paused) return;
    if (key == EX_KEY_CENTER) {
        fast = !fast;
        frame_at = move_at = now;
        dirty = 1u;
    }
    if (ex_timer_due(now, &frame_at, fast ? 60u : 120u)) {
        frame = (frame + 1u) % 4u;
        dirty = 1u;
    }
    if (ex_timer_due(now, &move_at, fast ? 100u : 200u)) {
        center = ex_clamp(center + dx, lo, hi);
        if ((center == lo && dx < 0) || (center == hi && dx > 0)) {
            dx = -dx;
            if (turns < 999u) ++turns;
            ex_board_beep(880u, 80u);
        }
        dirty = 1u;
    }
}

static void app_draw(void)
{
    const ExBitmap *image = frames[frame];
    int x;
    ex_gfx_line(0, 52, 127, 52, 1u);
    for (x = 0; x < 128; x += 8) ex_gfx_line(x, 53, x + 3, 59, 1u);
    ex_gfx_bitmap(center - image->w/2, 35 - image->h/2, image, EX_BITMAP_TRANSPARENT);
    ex_gfx_text(0, 0, paused ? "PAUSE" : fast ? "FAST" : "SLOW", 1u);
    ex_gfx_text(34, 0, "FRAME", 1u);
    number_at(62, 0, frame + 1u);
    ex_board_7seg((uint16_t)(1000u*(frame + 1u) + turns), 1u);
}
