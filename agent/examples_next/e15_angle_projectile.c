/* 機制範例 E15 角度瞄準與拋物線（關鍵字：角度 瞄準 砲 砲管 力道 拋物線 重力 發射 軌跡 sin cos）
 * 大砲在左下 (8,56)。2/8 調角度 15~75 度（每次 5 度），4/6 調力道 1~9，PB15 發射。
 * 砲管長 10px 依角度畫線；力道用長條顯示。砲彈每 30ms 依整數速度移動，垂直速度每次 +1（重力）。
 * 碰到目標 +1 分；落地或出界結束這一發。 */
#include "exam.h"

#define GX 8
#define GY 56
static int angle = 45, power = 5, flying, bx, by, bvx, bvy, score, tx;
static uint32_t t_fly;

void app_init(void) { tx = rand_int(90, 110); }

void app_key(int k)
{
    if (flying) return;
    if (k == KEY_UP)    angle = clamp(angle + 5, 15, 75);
    if (k == KEY_DOWN)  angle = clamp(angle - 5, 15, 75);
    if (k == KEY_RIGHT) power = clamp(power + 1, 1, 9);
    if (k == KEY_LEFT)  power = clamp(power - 1, 1, 9);
}

void app_pb15(void)
{
    if (flying) return;
    flying = 1; bx = GX; by = GY;
    bvx = icos(angle) * power * 2 / 1024;      /* 往右為正（力道 x2 讓射程夠遠） */
    bvy = -isin(angle) * power * 2 / 1024;     /* 往上為負 */
    timer_reset(&t_fly); beep(800, 50);
}

void app_tick(void)
{
    if (flying && every(&t_fly, 30)) {
        bx += bvx; by += bvy; bvy += 1;
        if (rect_overlap(bx - 1, by - 1, 3, 3, tx, 50, 10, 6)) { score++; flying = 0; beep(1500, 120); tx = rand_int(90, 110); }
        else if (by >= GY || bx >= LCD_W) { flying = 0; beep(300, 120); }
    }
    seg_show(score);
}

void app_draw(void)
{
    char buf[12];
    draw_line(0, GY + 1, LCD_W - 1, GY + 1, 1);                          /* 地面 */
    fill_rect(GX - 3, GY - 2, 7, 3, 1);                                   /* 砲台 */
    draw_line(GX, GY - 2, GX + icos(angle) * 10 / 1024, GY - 2 - isin(angle) * 10 / 1024, 1);   /* 砲管 */
    fill_rect(tx, 50, 10, 6, 1);                                          /* 目標 */
    if (flying) fill_circle(bx, by, 1, 1);
    draw_bar(LCD_W - 40, 0, 40, 6, power, 9);
    sprintf(buf, "%d", angle); draw_text(0, 0, buf);
}
