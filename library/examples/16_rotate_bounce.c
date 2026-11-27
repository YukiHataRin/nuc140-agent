#include "template_loop.h"

#define STEP_MS 200u
static ExObject box;
static uint32_t last_step;

static void app_init(uint32_t now)
{
    box.w = 16;
    box.h = 8;
    box.x = (EX_W - box.w) / 2;
    box.y = (EX_H - box.h) / 2;
    box.vx = box.vy = 0;
    box.alive = 1u;
    last_step = now;
}

static void rotate(void)
{
    int cx = box.x + box.w / 2;
    int cy = box.y + box.h / 2;
    int previous_width = box.w;
    box.w = box.h;
    box.h = previous_width;
    box.x = ex_clamp(cx - box.w / 2, 0, EX_W - box.w);
    box.y = ex_clamp(cy - box.h / 2, 0, EX_H - box.h);
}

static void app_tick(uint32_t now, uint8_t key, uint8_t pb15, uint8_t repeat)
{
    int dx, dy;
    (void)pb15;
    (void)repeat;
    if (key == EX_KEY_CENTER) {
        rotate();
        dirty = 1u;
    }
    direction(key, &dx, &dy);
    if (dx || dy) {
        box.vx = dx;
        box.vy = dy;
        last_step = now;
    }
    if (!(box.vx || box.vy) || !ex_timer_due(now, &last_step, STEP_MS)) return;
    ex_object_step(&box);
    box.x = ex_clamp(box.x, 0, EX_W - box.w);
    box.y = ex_clamp(box.y, 0, EX_H - box.h);
    if ((box.vx < 0 && box.x == 0) || (box.vx > 0 && box.x + box.w == EX_W)) {
        box.vx = -box.vx;
        ex_board_beep(880u, 100u);
    }
    if ((box.vy < 0 && box.y == 0) || (box.vy > 0 && box.y + box.h == EX_H)) {
        box.vy = -box.vy;
        ex_board_beep(880u, 100u);
    }
    dirty = 1u;
}

static void app_draw(void)
{
    ex_gfx_rect(box.x, box.y, box.w, box.h, 1u);
}
