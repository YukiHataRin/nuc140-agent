#include "template_loop.h"

#define TOP 10
#define RADIUS 3
#define PADDLE_H 16
#define LEFT_FACE 6
#define RIGHT_FACE 121
#define WIN_SCORE 5u
static int left_y, right_y, x, y, vx, vy;
static uint8_t points[2], finished;
static uint32_t ball_at, ai_at;

static void serve(uint32_t now, int dx)
{
    x = EX_W/2;
    y = (TOP + EX_H)/2;
    vx = dx;
    vy = 2;
    ball_at = now;
    dirty = 1u;
}

static void app_init(uint32_t now)
{
    points[0] = points[1] = finished = 0u;
    left_y = right_y = 27;
    ai_at = now;
    serve(now, -2);
}

static uint8_t paddle_hit(int ny, int paddle_y)
{
    return ny + RADIUS >= paddle_y && ny - RADIUS < paddle_y + PADDLE_H;
}

static void ball_step(uint32_t now)
{
    int nx = x + vx;
    int ny = y + vy;
    uint8_t hit = 0u, player;
    if (ny <= TOP + RADIUS || ny >= EX_H - 1 - RADIUS) {
        ny = ex_clamp(ny, TOP + RADIUS, EX_H - 1 - RADIUS);
        vy = -vy;
        hit = 1u;
    }
    if (vx < 0 && x - RADIUS >= LEFT_FACE && nx - RADIUS <= LEFT_FACE && paddle_hit(ny, left_y)) {
        nx = LEFT_FACE + RADIUS;
        vx = -vx;
        hit = 1u;
    } else if (vx > 0 && x + RADIUS <= RIGHT_FACE && nx + RADIUS >= RIGHT_FACE &&
               paddle_hit(ny, right_y)) {
        nx = RIGHT_FACE - RADIUS;
        vx = -vx;
        hit = 1u;
    }
    if (hit) ex_board_beep(880u, 60u);
    if (nx < -RADIUS || nx >= EX_W + RADIUS) {
        player = nx < 0 ? 1u : 0u;
        finished = ++points[player] >= WIN_SCORE;
        serve(now, player == 0u ? 2 : -2);
        return;
    }
    x = nx;
    y = ny;
    dirty = 1u;
}

static void app_tick(uint32_t now, uint8_t key, uint8_t pb15, uint8_t repeat)
{
    int delta;
    (void)key;
    if (pb15) {
        app_init(now);
        return;
    }
    if (finished) return;
    if (repeat == EX_KEY_UP || repeat == EX_KEY_DOWN) {
        left_y = ex_clamp(left_y + (repeat == EX_KEY_UP ? -3 : 3), TOP, EX_H - PADDLE_H);
        dirty = 1u;
    }
    if (ex_timer_due(now, &ai_at, 160u)) {
        delta = y - (right_y + PADDLE_H/2);
        right_y = ex_clamp(right_y + ex_clamp(delta, -3, 3), TOP, EX_H - PADDLE_H);
        dirty = 1u;
    }
    if (ex_timer_due(now, &ball_at, 70u)) ball_step(now);
}

static void app_draw(void)
{
    ex_gfx_text(0, 0, finished ? (points[0] >= WIN_SCORE ? "LEFT WINS" : "RIGHT WINS") : "PONG", 1u);
    ex_gfx_line(0, TOP - 1, 127, TOP - 1, 1u);
    ex_gfx_fillrect(3, left_y, 3, PADDLE_H, 1u);
    ex_gfx_fillrect(RIGHT_FACE + 1, right_y, 3, PADDLE_H, 1u);
    ex_gfx_fillcircle(x, y, RADIUS, 1u);
    ex_board_7seg((uint16_t)(100u*points[0] + points[1]), 1u);
}
