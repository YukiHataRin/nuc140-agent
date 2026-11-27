/* 機制範例 E13 貪食蛇（關鍵字：貪食蛇 蛇 身體 長度 食物 不能反向 撞自己 變長）
 * 每格 4x4，32 欄 x 14 列，從 y=8 開始。蛇身用陣列存格子座標（0 = 頭）。每 200ms 前進一格。
 * 方向鍵改方向，不能直接反向。吃到食物長一節、+1，食物重生在空格。撞牆或撞自己 = Game Over，5 重開。 */
#include "exam.h"

#define COLS 32
#define ROWS 14
#define MAXLEN 100
static int sx[MAXLEN], sy[MAXLEN], len, dx, dy, ndx, ndy, fx, fy, score, over;
static uint32_t t_step;

static int on_snake(int c, int r) { int i; for (i = 0; i < len; i++) if (sx[i] == c && sy[i] == r) return 1; return 0; }
static void place_food(void) { do { fx = rand_int(0, COLS - 1); fy = rand_int(0, ROWS - 1); } while (on_snake(fx, fy)); }

void app_init(void)
{
    int i;
    len = 3; for (i = 0; i < len; i++) { sx[i] = 16 - i; sy[i] = 7; }
    dx = ndx = 1; dy = ndy = 0; score = 0; over = 0;
    place_food(); timer_reset(&t_step);
}

void app_key(int k)
{
    if (k == KEY_5 && over) { app_init(); return; }
    if (k == KEY_UP && dy != 1)     { ndx = 0; ndy = -1; }   /* 不能直接反向：和「目前方向」比 */
    if (k == KEY_DOWN && dy != -1)  { ndx = 0; ndy = 1; }
    if (k == KEY_LEFT && dx != 1)   { ndx = -1; ndy = 0; }
    if (k == KEY_RIGHT && dx != -1) { ndx = 1; ndy = 0; }
}
void app_pb15(void) { game_pause_toggle(); }

void app_tick(void)
{
    int i, hx, hy, grow;
    if (!over && every(&t_step, 200)) {
        dx = ndx; dy = ndy;
        hx = sx[0] + dx; hy = sy[0] + dy;
        grow = (hx == fx && hy == fy);
        if (hx < 0 || hy < 0 || hx >= COLS || hy >= ROWS || on_snake(hx, hy)) { over = 1; beep(200, 600); return; }
        if (grow && len < MAXLEN) len++;                     /* 先加長，尾巴就不會被丟掉 */
        for (i = len - 1; i > 0; i--) { sx[i] = sx[i - 1]; sy[i] = sy[i - 1]; }
        sx[0] = hx; sy[0] = hy;
        if (grow) { score++; beep(1200, 50); place_food(); }
    }
    seg_show(len);
}

void app_draw(void)
{
    int i;
    draw_rect(0, 7, LCD_W, LCD_H - 7, 1);   /* 遊戲區邊框（在格子外圍） */
    for (i = 0; i < len; i++) fill_rect(sx[i] * 4, 8 + sy[i] * 4, 3, 3, 1);
    draw_rect(fx * 4, 8 + fy * 4, 4, 4, 1);
    if (over) print_line_center(1, "GAME OVER");
}
