#include "template_loop.h"

#define TOP 9
#define STEP_MS 200u
static const ExRect obstacles[] = {{22,18,10,30},{94,20,12,26}};
static ExRect box;
static int dx, dy;
static uint8_t paused;
static uint16_t collisions;
static uint32_t step_at, pause_at;

static uint8_t fits(ExRect r)
{
    unsigned i;
    if (r.x < 0 || r.y < TOP || r.x+r.w > EX_W || r.y+r.h > EX_H) return 0u;
    for (i = 0u; i < sizeof obstacles / sizeof obstacles[0]; ++i)
        if (ex_rect_overlap(r, obstacles[i])) return 0u;
    return 1u;
}

static void app_init(uint32_t now)
{
    box.w = 16;
    box.h = 8;
    box.x = 56;
    box.y = 28;
    dx = dy = 0;
    collisions = paused = 0u;
    step_at = now;
}

static void rotate(void)
{
    ExRect turned = box;
    turned.w = box.h;
    turned.h = box.w;
    turned.x = ex_clamp(box.x + box.w/2 - turned.w/2, 0, EX_W - turned.w);
    turned.y = ex_clamp(box.y + box.h/2 - turned.h/2, TOP, EX_H - turned.h);
    if (fits(turned)) box = turned;
}

static void app_tick(uint32_t now, uint8_t key, uint8_t pb15, uint8_t repeat)
{
    int nx, ny;
    ExRect next;
    (void)repeat;
    if (pb15) {
        if (paused) step_at += now - pause_at;
        else pause_at = now;
        paused = !paused;
        dirty = 1u;
        return;
    }
    if (paused) return;
    if (key == EX_KEY_CENTER) {
        rotate();
        dirty = 1u;
    }
    direction(key, &nx, &ny);
    if (nx || ny) {
        dx = nx;
        dy = ny;
    }
    if (!(dx || dy) || !ex_timer_due(now, &step_at, STEP_MS)) return;
    next = box;
    next.x += dx;
    next.y += dy;
    if (fits(next)) box = next;
    else {
        dx = -dx;
        dy = -dy;
        if (collisions < 9999u) ++collisions;
        ex_board_beep(880u, 100u);
    }
    dirty = 1u;
}

static void app_draw(void)
{
    unsigned i;
    ex_gfx_text(0, 0, paused ? "PAUSE" : "BOUNCE", 1u);
    number_at(36, 0, collisions);
    ex_gfx_line(0, TOP - 1, 127, TOP - 1, 1u);
    for (i = 0u; i < sizeof obstacles / sizeof obstacles[0]; ++i)
        ex_gfx_fillrect(obstacles[i].x, obstacles[i].y, obstacles[i].w, obstacles[i].h, 1u);
    ex_gfx_rect(box.x, box.y, box.w, box.h, 1u);
    ex_board_7seg(collisions, 0u);
}
