#include "template_loop.h"
#include "assets/orbit_pen.h"
#include "assets/orbit_eraser.h"
#include "assets/orbit_meteor.h"

#define TOOL_STEP 4
static const int meteor_rows[] = {36, 24, 48};
static ExGameState phase;
static int tool_x, tool_y, meteor_x, meteor_y;
static uint8_t erase_mode, meteor_alive, meteor_row, hp;
static unsigned score;
static uint32_t meteor_at, paused_at;

static void spawn_meteor(void)
{
    meteor_x = EX_W - ORBIT_METEOR_W;
    meteor_y = meteor_rows[meteor_row];
    meteor_row = (meteor_row + 1u) % 3u;
    meteor_alive = 1u;
}

static void app_init(uint32_t now)
{
    phase = EX_READY;
    tool_x = 12;
    tool_y = 40;
    hp = 4u;
    score = erase_mode = meteor_row = 0u;
    meteor_at = now;
    spawn_meteor();
    ex_gfx_ink_clear();
    dirty = 1u;
}

static void check_hit(uint32_t now)
{
    int x, px, py;
    if (!erase_mode || !meteor_alive) return;
    py = tool_y + 7 - meteor_y;
    if (py < 0 || py >= ORBIT_METEOR_H) return;
    for (x = 0; x <= 4; ++x) {
        px = tool_x + x - meteor_x;
        if (px >= 0 && px < ORBIT_METEOR_W &&
            (orbit_meteor_pixels[(py/8)*ORBIT_METEOR_W + px] & (1u << (py%8)))) {
            meteor_alive = 0u;
            meteor_at = now;
            score = (unsigned)ex_clamp(score + 5u, 0, 9999);
            ex_board_beep(880u, 100u);
            dirty = 1u;
            return;
        }
    }
}

static void move_tool(uint8_t key)
{
    int dx, dy, x, y, offset;
    direction(key, &dx, &dy);
    x = ex_clamp(tool_x + dx*TOOL_STEP, 0, EX_W - ORBIT_PEN_W);
    y = ex_clamp(tool_y + dy*TOOL_STEP, 16, EX_H - ORBIT_PEN_H);
    if (x == tool_x && y == tool_y) return;
    if (erase_mode) {
        for (offset = 0; offset <= 4; ++offset)
            ex_gfx_ink_line(tool_x + offset, tool_y + 7, x + offset, y + 7, 0u);
    } else {
        ex_gfx_ink_line(tool_x, tool_y + 7, x, y + 7, 1u);
    }
    tool_x = x;
    tool_y = y;
    dirty = 1u;
}

static void app_tick(uint32_t now, uint8_t key, uint8_t pb15, uint8_t repeat)
{
    uint8_t irq = Lab_TakePB15();
    (void)pb15; /* This mock explicitly uses the EINT1 event. */
    (void)repeat;
    if (phase == EX_READY || phase == EX_GAME_OVER) {
        if (key == EX_KEY_9) {
            app_init(now);
            phase = EX_PLAYING;
        }
        return;
    }
    if (irq) {
        if (phase == EX_PLAYING) {
            phase = EX_PAUSED;
            paused_at = now;
        } else {
            phase = EX_PLAYING;
            meteor_at += now - paused_at;
        }
        dirty = 1u;
        return;
    }
    if (phase == EX_PAUSED) return;
    if (key == EX_KEY_CENTER) {
        erase_mode = !erase_mode;
        dirty = 1u;
    }
    move_tool(key);
    check_hit(now);
    if (!ex_timer_due(now, &meteor_at, score >= 10u ? 250u : 400u)) return;
    if (!meteor_alive) {
        spawn_meteor();
    } else if (meteor_x < TOOL_STEP) {
        meteor_alive = 0u;
        if (--hp == 0u) phase = EX_GAME_OVER;
    } else {
        meteor_x -= TOOL_STEP;
    }
    check_hit(now);
    dirty = 1u;
}

static void app_draw(void)
{
    ex_board_7seg((uint16_t)score, 0u);
    ex_board_leds(led_count(hp));
    if (phase == EX_READY) {
        ex_gfx_text(0, 12, "ORBIT REPAIR", 1u);
        ex_gfx_text(0, 24, "9: START", 1u);
        return;
    }
    if (phase == EX_GAME_OVER) {
        ex_gfx_text(0, 12, "GAME OVER", 1u);
        ex_gfx_text(0, 24, "SCORE", 1u);
        number_at(34, 24, score);
        return;
    }
    ex_gfx_ink_composite();
    if (meteor_alive)
        ex_gfx_bitmap(meteor_x, meteor_y, &orbit_meteor, EX_BITMAP_TRANSPARENT);
    ex_gfx_bitmap(tool_x, tool_y, erase_mode ? &orbit_eraser : &orbit_pen, EX_BITMAP_TRANSPARENT);
    ex_gfx_text(0, 0, "HP:", 1u);
    number_at(13, 0, hp);
    ex_gfx_text(25, 0, erase_mode ? "ERASE" : "PEN", 1u);
    if (phase == EX_PAUSED) ex_gfx_text(56, 0, "PAUSE", 1u);
    ex_gfx_line(0, 15, 127, 15, 1u);
}
