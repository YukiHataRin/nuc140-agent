#include "template_loop.h"

#define WIDTH 8
#define HEIGHT 6
#define HISTORY 4
static const char level[HEIGHT][WIDTH + 1] = {
    "########", "#S..BG.#", "#......#", "#..B.G.#", "#......#", "########"
};
typedef struct { int x, y; } Point;
typedef struct { Point player, boxes[2]; unsigned steps; } Layout;
static Layout current, undo[HISTORY];
static uint8_t head, count, mirror, cleared;
static unsigned best;

static char terrain(int x, int y)
{
    if (x < 0 || x >= WIDTH || y < 0 || y >= HEIGHT) return '#';
    return level[y][mirror ? WIDTH - 1 - x : x];
}

static int box_at(int x, int y)
{
    int i;
    for (i = 0; i < 2; ++i)
        if (current.boxes[i].x == x && current.boxes[i].y == y) return i;
    return -1;
}

static unsigned placed(void)
{
    return (terrain(current.boxes[0].x, current.boxes[0].y) == 'G') +
           (terrain(current.boxes[1].x, current.boxes[1].y) == 'G');
}

static void reset_layout(void)
{
    int x, y, box = 0;
    for (y = 0; y < HEIGHT; ++y) {
        for (x = 0; x < WIDTH; ++x) {
            if (terrain(x, y) == 'S') {
                current.player.x = x;
                current.player.y = y;
            }
            if (terrain(x, y) == 'B') {
                current.boxes[box].x = x;
                current.boxes[box++].y = y;
            }
        }
    }
    current.steps = head = count = cleared = 0u;
    dirty = 1u;
}

static void try_move(int dx, int dy)
{
    int x = current.player.x + dx;
    int y = current.player.y + dy;
    int box = box_at(x, y);
    if (terrain(x, y) == '#') return;
    if (box >= 0 && (terrain(x + dx, y + dy) == '#' || box_at(x + dx, y + dy) >= 0))
        return;
    undo[head] = current;
    head = (head + 1u) % HISTORY;
    if (count < HISTORY) ++count;
    current.player.x = x;
    current.player.y = y;
    if (box >= 0) {
        current.boxes[box].x += dx;
        current.boxes[box].y += dy;
    }
    ++current.steps;
    if (placed() == 2u) {
        cleared = 1u;
        if (!best || current.steps < best) best = current.steps;
        ex_board_beep(880u, 120u);
    }
    dirty = 1u;
}

static void app_init(uint32_t now)
{
    (void)now;
    reset_layout();
}

static void app_tick(uint32_t now, uint8_t key, uint8_t pb15, uint8_t repeat)
{
    int dx, dy;
    (void)now;
    (void)pb15;
    (void)repeat;
    if (key == EX_KEY_9 || (key == EX_KEY_CENTER && cleared && !mirror)) {
        mirror = (key == EX_KEY_CENTER);
        reset_layout();
        return;
    }
    if (cleared) return;
    if (key == EX_KEY_7 && count) {
        head = (head + HISTORY - 1u) % HISTORY;
        current = undo[head];
        --count;
        dirty = 1u;
    }
    direction(key, &dx, &dy);
    if (dx || dy) try_move(dx, dy);
}

static void app_draw(void)
{
    int x, y, sx, sy;
    for (y = 0; y < HEIGHT; ++y) {
        for (x = 0; x < WIDTH; ++x) {
            sx = 9*x;
            sy = 9*y;
            if (terrain(x,y) == '#') ex_gfx_fillrect(sx, sy, 8, 8, 1u);
            if (terrain(x,y) == 'G') ex_gfx_pixel(sx + 4, sy + 4, 1u);
            if (box_at(x,y) >= 0) ex_gfx_rect(sx + 1, sy + 1, 6, 6, 1u);
            if (x == current.player.x && y == current.player.y)
                ex_gfx_text(sx + 3, sy + 2, "P", 1u);
        }
    }
    ex_gfx_text(76, 1, cleared ? "CLEAR" : "PLACED", 1u);
    number_at(76, 12, placed());
    ex_gfx_text(76, 26, "BEST", 1u);
    number_at(76, 36, best);
    ex_board_7seg((uint16_t)ex_clamp(current.steps, 0, 9999), 0u);
}
