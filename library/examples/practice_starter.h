/* Practice starter: put application state and rules in these three callbacks. */
#include "template_loop.h"

static int player_x;
static int player_y;

static void app_init(uint32_t now)
{
    (void)now;
    player_x = 40;
    player_y = 28;
    dirty = 1u;
}

static void app_tick(uint32_t now, uint8_t key, uint8_t pb15, uint8_t repeat)
{
    int dx, dy;
    if (key == EX_KEY_CENTER) app_init(now);
    if (pb15) ex_board_beep(880u, 100u);

    direction(repeat, &dx, &dy);
    if (dx || dy) {
        player_x = ex_clamp(player_x + dx, 1, 126);
        player_y = ex_clamp(player_y + dy, 1, 62);
        dirty = 1u;
    }
}

static void app_draw(void)
{
    ex_gfx_pixel(player_x, player_y, 1u);
}
