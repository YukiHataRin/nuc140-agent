/* 碼錶：按 1 開始/暫停，按 2 歸零；七段顯示 秒.十分之一秒（例如 12.3），LCD 顯示狀態 */
#include "nuc140_hal.h"

int main(void)
{
    uint32_t elapsed = 0;                  /* 累計毫秒 */
    uint32_t last = 0;
    int running = 0;
    hal_init();
    lcd_text(0, 0, "STOPWATCH");
    lcd_text(2, 0, "1:START/STOP 2:RESET");
    lcd_text(4, 0, "STOPPED");
    lcd_update();

    for (;;) {
        int k = key_get();
        if (k == 1) {
            running = !running;
            last = millis();
            lcd_fill_rect(0, 32, 128, 8, 0);
            lcd_text(4, 0, running ? "RUNNING" : "STOPPED");
            lcd_update();
        } else if (k == 2) {
            elapsed = 0;
        }
        if (running) {
            uint32_t now = millis();
            elapsed += now - last;
            last = now;
        }
        seg7_show_fixed((int)(elapsed / 100 % 10000), 1);   /* 單位 0.1 秒，小數點在個位前 */
    }
}
