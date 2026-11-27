/* 機制範例 E21 按鍵旗標與主迴圈（關鍵字：旗標 flag 中斷 事件 去抖 按鍵 計數）
 * app_key 已收到消抖後的單次事件，只記錄資料。app_tick 取出旗標再做遊戲邏輯。
 * PB15 中斷由函式庫管理，這個範例不新增硬體 ISR。 */
#include "exam.h"

static unsigned pending_presses;
static int pending_reset;
static int presses;

void app_init(void) { seg_show(0); }

void app_key(int key)
{
    if (key == KEY_5) ++pending_presses;
}

void app_pb15(void) { pending_reset = 1; }

void app_tick(void)
{
    unsigned received = pending_presses;
    pending_presses = 0;
    if (pending_reset) {
        pending_reset = 0;
        presses = 0;
        seg_show(presses);
        return;
    }
    if (received) {
        presses = (presses + (int)received) % 10000;
        seg_show(presses);
        beep(660, 80);
    }
}

void app_draw(void)
{
    char text[16];
    sprintf(text, "COUNT %d", presses);
    print_line(0, text);
}
