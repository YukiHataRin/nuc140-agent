/* 可執行的 API 演示：面板校準進度。此演示的按鍵、週期與畫面依題意更換。 */
#include "exam.h"

#define METER_STEPS 8
#define METER_PERIOD_MS 375u
#define METER_X 18
#define METER_Y 25
#define CELL_W 11

static int level;
static uint32_t t_meter;

void app_init(void)
{
    level = 0;
    timer_reset(&t_meter);
    seg_show(level);
    led_count(0);
    ink_clear();
    ink_rect(METER_X, METER_Y, METER_STEPS * CELL_W + 2, 10, 1);
}

void app_tick(void)
{
    if (every(&t_meter, METER_PERIOD_MS)) {
        level = (level + 1) % (METER_STEPS + 1);
        seg_show(level);
    }
}

void app_draw(void)
{
    /* ink 邊框已在底層。只畫暫態進度和字，不要清整張畫面。 */
    if (level > 0)
        fill_rect(METER_X + 1, METER_Y + 2, level * CELL_W, 6, 1);
    draw_text_small(1, 1, "METER");
}
