/* LCD 繪圖示範：外框、文字、線、圓、實心方塊，最後做一個進度條動畫 */
#include "nuc140_hal.h"

int main(void)
{
    hal_init();
    lcd_clear();
    lcd_rect(0, 0, LCD_W, LCD_H);
    lcd_text(1, 3, "NU-LB-NUC140");
    lcd_line(4, 20, 123, 20);
    lcd_circle(24, 40, 12);
    lcd_fill_rect(50, 30, 20, 20, 1);
    lcd_rect(80, 30, 30, 20);
    lcd_update();

    for (int p = 0; p <= 100; p++) {          /* 進度條放在最下面 */
        lcd_fill_rect(10, 55, 108, 5, 0);
        lcd_rect(10, 55, 108, 5);
        lcd_fill_rect(10, 55, p * 108 / 100, 5, 1);
        lcd_update();
        seg7_show(p);
        delay_ms(30);
    }
    for (;;);
}
