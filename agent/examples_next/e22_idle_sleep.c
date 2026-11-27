/* 機制範例 E22 LCD 閒置休眠（關鍵字：休眠 睡眠 喚醒 閒置 LCD 保留）
 * 10 秒沒按鍵就關顯示。任一鍵喚醒，喚醒當下保留之前的計數與筆跡。
 * 顯示休眠期間主迴圈仍掃描按鍵，沒有關閉 CPU。 */
#include "exam.h"

static int sleeping, count;

void app_init(void)
{
    sleeping = count = 0;
    ink_rect(16, 20, 24, 12, 1);
}
static void handle_key(int key)
{
    if (sleeping) {
        sleeping = 0;
        lcd_sleep(0);
        return;
    }
    if (key == KEY_5) count = (count + 1) % 10000;
}
void app_key(int key) { handle_key(key); }
void app_pb15(void) { handle_key(0); }
void app_tick(void)
{
    if (!sleeping && key_idle_ms() >= 10000u) {
        sleeping = 1;
        lcd_sleep(1);
    }
}
void app_draw(void)
{
    print_line(0, "IDLE LCD");
    draw_number(48, 20, count);
}
