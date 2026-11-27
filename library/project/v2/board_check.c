/* 新版函式庫上板檢查（Keil 目標：Check_v2） */
#include "exam.h"
#include "exam_hw.h"

static int pb_count, last_key, led_pos;
static uint32_t t_led;

void app_init(void)
{
    seg_digit(0, 1); seg_digit(1, 2); seg_digit(2, 3); seg_digit(3, 4);   /* 應該從左到右顯示 1 2 3 4 */
}
void app_key(int k) { last_key = k; beep(1000, 100); }
void app_pb15(void) { pb_count++; beep(2000, 60); }
void app_tick(void)
{
    if (every_real(&t_led, 700)) {
        led_pos = (led_pos + 1) % 4;
        led_mask(8 >> led_pos);       /* 依序亮：最左 -> 最右 */
    }
}
void app_draw(void)
{
    char buf[24];
    sprintf(buf, "RAW%d KEY%d", hw_scan_key(), last_key);
    print_line(0, buf);
    sprintf(buf, "PB15:%d %s", pb_count, pb15_held() ? "DOWN" : "UP");
    print_line(1, buf);
    sprintf(buf, "LED %d of 4", led_pos + 1);
    print_line(2, buf);
    fill_rect(0, 48, 6, 6, 1);                  /* 左下角的小黑方塊 */
    draw_text_small(8, 49, "BOTTOM LEFT");
    draw_rect(100, 48, 28, 16, 1);              /* 右下角的框 */
}
