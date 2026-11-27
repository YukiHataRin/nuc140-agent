/* 機制範例 E18 多關卡與過關畫面（關鍵字：關卡 第二關 下一關 過關 CLEAR 闖關 階段 15 秒 切換 最終結果）
 * 3 關，每關 15 秒，各關規則不同（這裡用不同的目標分數示範）。時間到時達標 = 顯示 CLEAR 1.5 秒後進下一關；
 * 未達標 = Game Over。第 3 關過關 = ALL CLEAR。每關開始時把該關的計時器、物件全部重設。5 開始／重開，3 加分（示範）。 */
#include "exam.h"

enum { ST_READY, ST_PLAY, ST_CLEAR, ST_OVER, ST_ALL };
static const int goal[3] = { 3, 5, 7 };
static int state, level, pts, total;
static ExCountdown cd;
static uint32_t t_clear;

static void start_level(int lv) { level = lv; pts = 0; cd_start(&cd, 15000); state = ST_PLAY; }

void app_init(void) { state = ST_READY; }

void app_key(int k)
{
    if (k == KEY_5 && (state == ST_READY || state == ST_OVER || state == ST_ALL)) { total = 0; start_level(0); return; }
    if (state == ST_PLAY && k == KEY_3) { pts++; total++; beep(1200, 40); }
}

void app_tick(void)
{
    if (state == ST_PLAY && cd_done(&cd)) {
        if (pts >= goal[level]) { state = (level == 2) ? ST_ALL : ST_CLEAR; t_clear = game_ms(); beep(1500, 300); }
        else { state = ST_OVER; beep(200, 600); }
    }
    if (state == ST_CLEAR && since(t_clear) >= 1500) start_level(level + 1);
    seg_show(total);
}

void app_draw(void)
{
    char buf[32];
    if (state == ST_READY) { print_line_center(1, "PRESS 5"); return; }
    if (state == ST_CLEAR) { sprintf(buf, "LEVEL %d CLEAR", level + 1); print_line_center(1, buf); return; }
    if (state == ST_OVER) { print_line_center(1, "GAME OVER"); return; }
    if (state == ST_ALL) { print_line_center(1, "ALL CLEAR"); return; }
    sprintf(buf, "LV%d T%d", level + 1, cd_left_s(&cd)); print_line(0, buf);
    sprintf(buf, "%d/%d", pts, goal[level]); print_line(2, buf);
}
