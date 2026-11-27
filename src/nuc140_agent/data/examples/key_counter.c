/* 按鍵計數：按 1 加一、按 2 減一、按 3 歸零；數字顯示在七段，按鍵編號顯示在 LCD */
#include "nuc140_hal.h"

int main(void)
{
    int count = 0;
    hal_init();
    lcd_clear();
    lcd_text(0, 0, "KEY COUNTER");
    lcd_text(2, 0, "1:+1  2:-1  3:RESET");
    lcd_update();
    seg7_show(count);

    for (;;) {
        int k = key_get();                 /* 非阻塞，每次按下只回傳一次 */
        if (k == 0) continue;
        if (k == 1 && count < 9999) count++;
        else if (k == 2 && count > 0) count--;
        else if (k == 3) count = 0;
        seg7_show(count);
        lcd_printf(4, 0, "KEY %d  COUNT %4d", k, count);
        lcd_update();                      /* 畫完一定要 lcd_update() 才會顯示 */
    }
}
