/* 機制範例 E05 重力跳躍與捲動障礙（關鍵字：跳 跳躍 重力 下墜 落地 障礙 柱 往左移動 恐龍 小鳥 存活 計分）
 * 角色 10x12 站在地面 y=56 上，x=10。PB15 或 2 跳躍（只有在地面才能跳）。
 * 每 40ms 更新整數速度：vy += 1（重力），y += vy；起跳 vy = -6。
 * 障礙 6x10 每 30ms 左移 2px，離開左邊後從右邊重新出現。碰到障礙 Game Over。存活每 100ms +1 分。5 重開。 */
#include "exam.h"

#define GROUND 56
#define CW 10
#define CH 12
#define OW 6
#define OH 10

enum { ST_PLAY, ST_OVER };
static int state, cy, vy, ox, score, best;
static uint32_t t_phys, t_obs, t_score, t_start;

static void start_game(void)
{
    cy = GROUND - CH; vy = 0; ox = LCD_W; score = 0;
    timer_reset(&t_phys); timer_reset(&t_obs); timer_reset(&t_score);
    t_start = game_ms();
    state = ST_PLAY;
}
static int on_ground(void) { return cy >= GROUND - CH; }
static void jump(void) { if (state == ST_PLAY && on_ground()) { vy = -6; beep(1000, 40); } }

void app_init(void) { best = 0; start_game(); }
void app_key(int k) { if (k == KEY_UP) jump(); if (k == KEY_5 && state == ST_OVER) start_game(); }
void app_pb15(void) { jump(); }

void app_tick(void)
{
    if (state == ST_PLAY) {
        if (every(&t_phys, 40)) {
            vy += 1; cy += vy;
            if (cy >= GROUND - CH) { cy = GROUND - CH; vy = 0; }       /* 落地 */
        }
        if (every(&t_obs, 30)) {
            ox -= 2;
            if (ox + OW < 0) ox = LCD_W + rand_int(0, 40);           /* 從右邊重新出現 */
        }
        if (every(&t_score, 100)) score++;
        if (rect_overlap(10, cy, CW, CH, ox, GROUND - OH, OW, OH)) {
            state = ST_OVER;
            if (score > best) best = score;
            beep(200, 500);
        }
    }
    seg_show(score);
}

void app_draw(void)
{
    char buf[20];
    draw_line(0, GROUND, LCD_W - 1, GROUND, 1);
    fill_rect(ox, GROUND - OH, OW, OH, 1);
    draw_rect(10, cy, CW, CH, 1);
    if (state == ST_OVER) {
        print_line_center(0, "GAME OVER");
        sprintf(buf, "BEST %d", best); print_line_center(1, buf);
    }
}
