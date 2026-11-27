/* 機制範例 E14 追蹤與能量模式（關鍵字：追 追蹤 跟著 鬼 敵人 逃 能量 無敵 反相 閃爍 吃豆）
 * 玩家 7x7 按住方向鍵每 70ms 移動 2px；敵人 9x9 每 120ms 朝玩家靠近 1px（先走差距較大的軸）。
 * 撿到能量球後 5 秒內敵人反相顯示、最後 1 秒閃爍，此時碰到敵人 +50 並把敵人送回角落；
 * 平常碰到敵人扣 1 命、玩家回起點。 */
#include "exam.h"

#define PS 7
#define ES 9
static int px, py, ex, ey, lives, score, power, pellet_on;
static uint32_t t_move, t_enemy, t_power;
static int hit_once;

static void reset_positions(void) { px = 10; py = 50; ex = LCD_W - ES; ey = 8; }
void app_init(void) { lives = 3; score = 0; power = 0; pellet_on = 1; reset_positions(); timer_reset(&t_move); timer_reset(&t_enemy); }
void app_pb15(void) { game_pause_toggle(); }

void app_tick(void)
{
    int ddx, ddy;
    if (lives <= 0) return;
    if (every(&t_move, 70)) {
        if (key_held(KEY_LEFT)) px -= 2;
        if (key_held(KEY_RIGHT)) px += 2;
        if (key_held(KEY_UP)) py -= 2;
        if (key_held(KEY_DOWN)) py += 2;
        px = clamp(px, 0, LCD_W - PS); py = clamp(py, 8, LCD_H - PS);
    }
    if (every(&t_enemy, 120)) {
        ddx = px - ex; ddy = py - ey;
        if (iabs(ddx) >= iabs(ddy)) ex += sign(ddx); else ey += sign(ddy);
    }
    if (pellet_on && rect_overlap(px, py, PS, PS, 60, 30, 4, 4)) { pellet_on = 0; power = 1; t_power = game_ms(); beep(1500, 100); }
    if (power && since(t_power) >= 5000) power = 0;
    if (once(&hit_once, rect_overlap(px, py, PS, PS, ex, ey, ES, ES))) {   /* 碰撞只處理一次 */
        if (power) { score += 50; ex = LCD_W - ES; ey = 8; beep(1800, 80); }
        else { lives--; beep(300, 300); reset_positions(); }
    }
    seg_show(score); led_count(lives);
}

void app_draw(void)
{
    int blinking = power && since(t_power) >= 4000;
    if (pellet_on) fill_circle(62, 32, 2, 1);
    fill_rect(px, py, PS, PS, 1);
    if (power) { if (!blinking || blink(100)) fill_rect(ex, ey, ES, ES, 2); }   /* 反相（XOR）顯示 */
    else draw_rect(ex, ey, ES, ES, 1);
    if (lives <= 0) print_line_center(1, "GAME OVER");
}
