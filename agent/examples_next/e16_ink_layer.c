/* 機制範例 E16 永久圖層：畫筆、橡皮擦、游標不留殘影（關鍵字：畫筆 橡皮擦 筆跡 永久 保留 圖層 ink 游標 擦除 塗鴉）
 * 5x5 游標按住方向鍵每 100ms 走 3px；PB15 切換 畫筆／橡皮擦；5 清空筆跡。
 * 畫筆：從舊位置到新位置用 ink_line 畫線（移動 3px 也不斷線），筆尖在游標右下角。
 * 橡皮擦：只擦游標底部 5x2 範圍內的筆跡。背景框線與文字每次重畫，不會被擦到。 */
#include "exam.h"

static int cx = 60, cy = 30, eraser;
static uint32_t t_move;

void app_init(void) { timer_reset(&t_move); }
void app_pb15(void) { eraser = !eraser; beep(1000, 40); }
void app_key(int k) { if (k == KEY_5) ink_clear(); }

void app_tick(void)
{
    int ox = cx, oy = cy;
    if (every(&t_move, 100)) {
        if (key_held(KEY_LEFT)) cx -= 3;
        if (key_held(KEY_RIGHT)) cx += 3;
        if (key_held(KEY_UP)) cy -= 3;
        if (key_held(KEY_DOWN)) cy += 3;
        cx = clamp(cx, 0, LCD_W - 5); cy = clamp(cy, 16, LCD_H - 5);
        if (cx != ox || cy != oy) {
            if (!eraser) ink_line(ox + 4, oy + 4, cx + 4, cy + 4, 1);     /* 筆尖 = 右下角 */
            else ink_erase(cx, cy + 3, 5, 2);                            /* 只擦底部 */
        }
    }
}

void app_draw(void)
{
    /* ink 已自動在最底層；這裡畫背景框、HUD、游標 */
    draw_rect(0, 15, LCD_W, LCD_H - 15, 1);
    print_line(0, eraser ? "ERASER" : "PEN");
    if (eraser) draw_rect(cx, cy, 5, 5, 1);
    else { draw_rect(cx, cy, 5, 5, 1); draw_pixel(cx + 4, cy + 4, 1); }
}
