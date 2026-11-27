/* 機制範例 E06 定時狀態循環與緊急中斷（關鍵字：紅綠燈 號誌 小綠人 綠燈 紅燈 倒數 秒數 循環 緊急 動畫 幀）
 * 綠燈 9 秒 → 紅燈 5 秒 → 綠燈 …；剛進入時顯示完整秒數（9 或 5）。
 * 七段只在最右邊一位顯示剩餘秒數，其他位不亮。綠燈時人物每 250ms 換幀（3 幀），紅燈時站立。
 * PB15：立刻切紅燈並重新開始完整 5 秒、短音（按住不會連續重置，因為 app_pb15 每按一次只來一次）。
 * LED：綠燈亮左邊第 1 顆，紅燈亮左邊第 4 顆（互斥）。 */
#include "exam.h"

#define GREEN_MS 9000u
#define RED_MS   5000u
enum { GREEN, RED };
static int light;
static ExCountdown cd;
static uint32_t t_anim;

static void go(int which)
{
    light = which;
    cd_start(&cd, which == GREEN ? GREEN_MS : RED_MS);
    t_anim = game_ms();
}

void app_init(void) { go(GREEN); }
void app_pb15(void) { go(RED); beep(1000, 100); }

void app_tick(void)
{
    if (cd_done(&cd)) go(light == GREEN ? RED : GREEN);
    seg_clear();
    seg_digit(3, cd_left_s(&cd));            /* 只亮最右一位 */
    led_mask(light == GREEN ? 0x8 : 0x1);
}

void app_draw(void)
{
    int f, x = 56, y = 24;
    print_line(0, light == GREEN ? "GREEN" : "RED");
    if (light == GREEN) {
        f = anim_frame(t_anim, 250, 3);      /* 0,1,2 */
        draw_circle(x + 6, y + 3, 3, 1);                     /* 頭 */
        draw_line(x + 6, y + 6, x + 6, y + 16, 1);           /* 身體 */
        draw_line(x + 6, y + 16, x + 2 + f * 4, y + 26, 1);   /* 腳：三種角度 */
        draw_line(x + 6, y + 16, x + 10 - f * 4, y + 26, 1);
    } else {
        draw_circle(x + 6, y + 3, 3, 1);
        draw_line(x + 6, y + 6, x + 6, y + 16, 1);
        draw_line(x + 6, y + 16, x + 4, y + 26, 1);
        draw_line(x + 6, y + 16, x + 8, y + 26, 1);
    }
}
