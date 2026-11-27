/* 機制範例 E04 持續移動、反彈、旋轉（關鍵字：反彈 碰撞 邊界 障礙 旋轉 長方形 持續移動 放開繼續 碰撞次數）
 * 16x8 空心長方形從中央出發。按一下方向鍵改變方向，放開後持續移動；每 200ms 移動 1px。
 * 碰到四邊或障礙：該方向反向（反彈），蜂鳴器響一次、碰撞次數 +1（每次碰撞只算一次）。
 * 中鍵 5 旋轉 90 度（16x8 <-> 8x16），保持中心，靠邊時修正位置不出界。PB15 暫停。七段顯示碰撞次數。 */
#include "exam.h"

static int x, y, w, h, dx, dy, bumps;
static uint32_t t_move;
static const int obs[2][4] = { { 30, 10, 12, 12 }, { 86, 40, 12, 12 } };   /* 障礙 x,y,w,h */

static int hit_obstacle(int nx, int ny)
{
    int i;
    for (i = 0; i < 2; i++) if (rect_overlap(nx, ny, w, h, obs[i][0], obs[i][1], obs[i][2], obs[i][3])) return 1;
    return 0;
}

void app_init(void)
{
    w = 16; h = 8; x = (LCD_W - w) / 2; y = (LCD_H - h) / 2;
    dx = 0; dy = 0; bumps = 0;
    timer_reset(&t_move);
}

void app_key(int k)
{
    int cx, cy, t;
    if (game_paused()) return;
    if (k == KEY_UP)    { dx = 0; dy = -1; }
    if (k == KEY_DOWN)  { dx = 0; dy = 1; }
    if (k == KEY_LEFT)  { dx = -1; dy = 0; }
    if (k == KEY_RIGHT) { dx = 1; dy = 0; }
    if (k == KEY_5) {                       /* 旋轉：保持中心，再修正出界 */
        cx = x + w / 2; cy = y + h / 2;
        t = w; w = h; h = t;
        x = clamp(cx - w / 2, 0, LCD_W - w);
        y = clamp(cy - h / 2, 0, LCD_H - h);
    }
}

void app_pb15(void) { game_pause_toggle(); }

void app_tick(void)
{
    int nx, ny, bounced = 0;
    if (every(&t_move, 200) && (dx || dy)) {
        nx = x + dx; ny = y + dy;
        /* 先判斷下一步會不會出界或撞障礙；會的話反向，不移動進去 */
        if (nx < 0 || nx > LCD_W - w || hit_obstacle(nx, y)) { dx = -dx; bounced = 1; nx = x; }
        if (ny < 0 || ny > LCD_H - h || hit_obstacle(x, ny)) { dy = -dy; bounced = 1; ny = y; }
        x = nx; y = ny;
        if (bounced) { bumps++; beep(880, 100); }   /* 一次碰撞只計一次 */
    }
    seg_show(bumps);
}

void app_draw(void)
{
    int i;
    for (i = 0; i < 2; i++) fill_rect(obs[i][0], obs[i][1], obs[i][2], obs[i][3], 1);   /* 背景：障礙 */
    draw_rect(x, y, w, h, 1);                                                          /* 移動物件 */
    if (game_paused()) print_line_center(3, "PAUSE");
}
