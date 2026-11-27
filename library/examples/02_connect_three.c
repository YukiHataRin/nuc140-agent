#include "template_loop.h"
#include <string.h>

#define SIZE 4
#define WIN_LENGTH 3
typedef struct { uint8_t x, y; } Move;
static Move history[SIZE * SIZE];
static uint8_t cells[SIZE][SIZE], turns, player, cursor, result, full, blink, visible;
static uint32_t blink_at;

static void app_init(uint32_t now)
{
    memset(cells, 0, sizeof cells);
    turns = cursor = result = full = blink = 0u;
    player = visible = 1u;
    blink_at = now;
    dirty = 1u;
}

static int count_ray(int x, int y, int dx, int dy)
{
    int total = 0;
    x += dx;
    y += dy;
    while (x >= 0 && x < SIZE && y >= 0 && y < SIZE && cells[y][x] == player) {
        ++total;
        x += dx;
        y += dy;
    }
    return total;
}

static void drop_piece(void)
{
    static const int dx[] = {1, 0, 1, 1};
    static const int dy[] = {0, 1, 1, -1};
    int y, i;
    for (y = SIZE - 1; y >= 0 && cells[y][cursor] != 0u; --y) {}
    full = (y < 0);
    if (full) return;
    cells[y][cursor] = player;
    history[turns].x = cursor;
    history[turns++].y = (uint8_t)y;
    for (i = 0; i < 4; ++i) {
        if (1 + count_ray(cursor, y, dx[i], dy[i]) +
                count_ray(cursor, y, -dx[i], -dy[i]) >= WIN_LENGTH)
            result = player;
    }
    if (!result && turns == SIZE * SIZE) result = 3u;
    if (result) ex_board_beep(880u, 100u);
    else player = 3u - player;
}

static void app_tick(uint32_t now, uint8_t key, uint8_t pb15, uint8_t repeat)
{
    Move last;
    (void)pb15;
    (void)repeat;
    if (key == EX_KEY_9) {
        app_init(now);
        return;
    }
    if (result) return;
    if (key == EX_KEY_LEFT || key == EX_KEY_RIGHT) {
        cursor = (uint8_t)ex_clamp(cursor + (key == EX_KEY_LEFT ? -1 : 1), 0, SIZE - 1);
        full = 0u;
        dirty = 1u;
    }
    if (key == EX_KEY_CENTER) {
        drop_piece();
        dirty = 1u;
    }
    if (key == EX_KEY_7 && turns) {
        last = history[--turns];
        cursor = last.x;
        player = cells[last.y][last.x];
        cells[last.y][last.x] = 0u;
        full = 0u;
        dirty = 1u;
    }
    if (key == EX_KEY_DOWN) {
        blink = !blink;
        visible = 1u;
        blink_at = now;
        dirty = 1u;
    }
    if (blink && ex_timer_due(now, &blink_at, 250u)) {
        visible = !visible;
        dirty = 1u;
    }
}

static void app_draw(void)
{
    int x, y;
    for (y = 0; y < SIZE; ++y) {
        for (x = 0; x < SIZE; ++x) {
            ex_gfx_rect(x * 11, 12 + y * 11, 12, 12, 1u);
            if (cells[y][x]) ex_gfx_text(3 + x * 11, 14 + y * 11,
                                        cells[y][x] == 1u ? "X" : "O", 1u);
        }
    }
    if (visible || result) ex_gfx_fillrect(cursor * 11 + 2, 8, 8, 2, 1u);
    ex_gfx_text(54, 12, result == 1u ? "X WIN" : result == 2u ? "O WIN" :
                result == 3u ? "DRAW" : player == 1u ? "X TURN" : "O TURN", 1u);
    if (full) ex_gfx_text(54, 24, "FULL", 1u);
    ex_board_7seg(turns, 0u);
    ex_board_leds(player == 1u ? 1u : 8u);
}
