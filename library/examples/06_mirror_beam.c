#include "template_loop.h"
#include <string.h>

#define WIDTH 6
#define HEIGHT 4
#define LOOP_DEMO 0 /* 1 selects the four-mirror validation layout. */
#define MAX_STATES (WIDTH * HEIGHT * 4)
enum { RIGHT, DOWN, LEFT, UP };
enum { NO_SHOT, BLOCKED, LINK_OK, LOOP, CANCELLED };
typedef struct { uint8_t x, y; } Point;
static const int dx[] = {1, 0, -1, 0};
static const int dy[] = {0, 1, 0, -1};
static char map[HEIGHT][WIDTH + 1];
static Point path[MAX_STATES];
static uint8_t length, shown, result, tracing;
static int cursor_x, cursor_y;
static uint32_t frame_at;

static void app_init(uint32_t now)
{
    static const char normal[HEIGHT][WIDTH + 1] = {"......","S./#..","../..G","......"};
    static const char loop_demo[HEIGHT][WIDTH + 1] = {"......","./SB..","......",".B./.."};
    memcpy(map, LOOP_DEMO ? loop_demo : normal, sizeof map);
    frame_at = now;
}

static void trace(uint32_t now)
{
    static const uint8_t slash[] = {UP, LEFT, DOWN, RIGHT};
    static const uint8_t backslash[] = {DOWN, RIGHT, UP, LEFT};
    uint8_t seen[HEIGHT][WIDTH] = {{0}};
    int x = LOOP_DEMO ? 2 : 0;
    int y = 1;
    uint8_t dir = RIGHT;
    char tile;
    length = shown = 0u;
    result = BLOCKED;
    for (;;) {
        if (x < 0 || x >= WIDTH || y < 0 || y >= HEIGHT || map[y][x] == '#') break;
        if (seen[y][x] & (1u << dir)) {
            result = LOOP;
            break;
        }
        seen[y][x] |= (uint8_t)(1u << dir);
        path[length].x = (uint8_t)x;
        path[length++].y = (uint8_t)y;
        tile = map[y][x];
        if (tile == 'G') {
            result = LINK_OK;
            break;
        }
        if (tile == '/') dir = slash[dir];
        if (tile == 'B') dir = backslash[dir];
        x += dx[dir];
        y += dy[dir];
    }
    shown = 1u;
    tracing = 1u;
    frame_at = now;
    dirty = 1u;
}

static void app_tick(uint32_t now, uint8_t key, uint8_t pb15, uint8_t repeat)
{
    int mx, my;
    char *tile = &map[cursor_y][cursor_x];
    (void)pb15;
    (void)repeat;
    if (key == EX_KEY_9) {
        trace(now);
        return;
    }
    if (key == EX_KEY_7 && tracing) {
        tracing = 0u;
        result = CANCELLED;
        dirty = 1u;
        return;
    }
    if (tracing && ex_timer_due(now, &frame_at, 100u)) {
        if (shown < length) ++shown;
        if (shown == length) {
            tracing = 0u;
            if (result == LINK_OK) ex_board_beep(880u, 100u);
        }
        dirty = 1u;
    }
    direction(key, &mx, &my);
    if (mx || my) {
        cursor_x = ex_clamp(cursor_x + mx, 0, WIDTH - 1);
        cursor_y = ex_clamp(cursor_y + my, 0, HEIGHT - 1);
        dirty = 1u;
    }
    if (key == EX_KEY_CENTER && !tracing && (*tile == '/' || *tile == 'B')) {
        *tile = *tile == '/' ? 'B' : '/';
        shown = result = 0u;
        dirty = 1u;
    }
}

static void app_draw(void)
{
    static const char *const messages[] = {"PRESS 9", "BLOCKED", "LINK OK", "LOOP", "STOPPED"};
    int x, y, left, top;
    unsigned i;
    char label[2] = {0, 0};
    for (i = 1u; i < shown; ++i) {
        ex_gfx_line(5 + 11*path[i - 1u].x, 5 + 11*path[i - 1u].y,
                    5 + 11*path[i].x, 5 + 11*path[i].y, 1u);
    }
    for (y = 0; y < HEIGHT; ++y) {
        for (x = 0; x < WIDTH; ++x) {
            left = 11*x;
            top = 11*y;
            ex_gfx_rect(left, top, 12, 12, 1u);
            label[0] = map[y][x];
            if (label[0] == '#') ex_gfx_fillrect(left + 2, top + 2, 8, 8, 1u);
            else if (label[0] == 'B') ex_gfx_line(left + 2, top + 2, left + 8, top + 8, 1u);
            else if (label[0] == '/') ex_gfx_line(left + 2, top + 8, left + 8, top + 2, 1u);
            else if (label[0] != '.') ex_gfx_text(left + 3, top + 2, label, 1u);
        }
    }
    ex_gfx_rect(11*cursor_x + 1, 11*cursor_y + 1, 10, 10, 1u);
    ex_gfx_text(70, 0, tracing ? "TRACING" : messages[result], 1u);
    ex_board_7seg(shown, 0u);
}
