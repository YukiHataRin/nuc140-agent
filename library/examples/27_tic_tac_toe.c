#include "template_loop.h"
#include <string.h>

enum { EMPTY, O, X, DRAW };
static uint8_t grid[9], player, cursor, moves, result, visible;
static uint32_t blink_at;

static void app_init(uint32_t now)
{
    memset(grid, 0, sizeof grid);
    cursor = moves = result = 0u;
    player = O;
    visible = 1u;
    blink_at = now;
    dirty = 1u;
}

static void place(void)
{
    static const uint8_t line[8][3] = {{0,1,2},{3,4,5},{6,7,8},{0,3,6},
                                      {1,4,7},{2,5,8},{0,4,8},{2,4,6}};
    unsigned i;
    if (grid[cursor]) return;
    grid[cursor] = player;
    ++moves;
    for (i = 0; i < 8u; ++i) {
        if (grid[line[i][0]] == player && grid[line[i][1]] == player && grid[line[i][2]] == player)
            result = player;
    }
    if (!result && moves == 9u) result = DRAW;
    if (result) ex_board_beep(880u, 120u);
    else player = 3u - player;
    dirty = 1u;
}

static void app_tick(uint32_t now, uint8_t key, uint8_t pb15, uint8_t repeat)
{
    int dx, dy;
    (void)repeat;
    if (pb15) {
        app_init(now);
        return;
    }
    if (result) return;
    direction(key, &dx, &dy);
    if (dx || dy) {
        cursor = (uint8_t)(ex_clamp(cursor%3 + dx, 0, 2) + 3*ex_clamp(cursor/3 + dy, 0, 2));
        visible = 1u;
        blink_at = now;
        dirty = 1u;
    }
    if (key == EX_KEY_CENTER) place();
    if (ex_timer_due(now, &blink_at, 500u)) {
        visible = !visible;
        dirty = 1u;
    }
}

static void app_draw(void)
{
    int i, x, y;
    for (i = 0; i < 9; ++i) {
        x = 18*(i%3);
        y = 6 + 18*(i/3);
        ex_gfx_rect(x, y, 19, 19, 1u);
        if (grid[i] == O) ex_gfx_circle(x + 9, y + 9, 5, 1u);
        if (grid[i] == X) {
            ex_gfx_line(x + 5, y + 5, x + 13, y + 13, 1u);
            ex_gfx_line(x + 5, y + 13, x + 13, y + 5, 1u);
        }
        if (i == cursor && visible && !result) ex_gfx_rect(x + 2, y + 2, 15, 15, 1u);
    }
    ex_gfx_text(62, 9, result == O ? "O WIN" : result == X ? "X WIN" :
                result == DRAW ? "DRAW" : player == O ? "O TURN" : "X TURN", 1u);
    ex_board_7seg(moves, 0u);
    ex_board_leds(player == O ? 1u : 8u);
}
