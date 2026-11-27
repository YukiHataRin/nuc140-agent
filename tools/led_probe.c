/* led_probe：確認 4 顆 LED（PC12~PC15）亮的時候腳位到底是低電位還是高電位。
 *
 * 依序對每顆 LED 做兩個階段，各停留 2 秒：
 *   階段 A：只有這一顆輸出 0，其餘三顆輸出 1
 *   階段 B：只有這一顆輸出 1，其餘三顆輸出 0
 * LCD 顯示「LED n = PC(12+n) 輸出 0/1」，七段顯示 L<n>=<輸出值>。
 * 看板子：LED 亮的那一刻 LCD 寫的是 0 還是 1，就是它的極性（亮在 0 → HAL_LED_ACTIVE_LOW = 1）。
 *
 * 只借用 nuc140_hal.h 的 LCD／七段顯示，LED 腳位自己用 BSP 的位元帶位址寫（單一位元寫入，不會和
 * SysTick 中斷內的七段掃描互相覆蓋）。可貼進 Keil 單檔使用（連同 nuc140_hal.h 一起貼）。 */
#include "nuc140_hal.h"

static void drive(int lit, int value)              /* lit 號輸出 value，其餘三顆輸出相反值 */
{
    for (int n = 0; n < 4; n++)
        GPIO_PIN_DATA(2, 12 + n) = (n == lit) ? value : !value;    /* 2 = Port C */
}

int main(void)
{
    hal_init();
    GPIO_SetMode(PC, BIT12 | BIT13 | BIT14 | BIT15, GPIO_PMD_OUTPUT);

    for (;;) {
        for (int n = 0; n < 4; n++) {
            for (int value = 0; value <= 1; value++) {
                drive(n, value);
                lcd_clear();
                lcd_text(0, 0, "LED PROBE");
                lcd_printf(2, 0, "LED %d = PC%d", n, 12 + n);
                lcd_printf(3, 0, "OUTPUT NOW: %d", value);
                lcd_printf(4, 0, "OTHER 3 LEDS: %d", !value);
                lcd_text(6, 0, "LIT AT 0 = ACTIVE LOW");
                lcd_text(7, 0, "LIT AT 1 = ACTIVE HIGH");
                lcd_update();
                char buf[5] = { 'L', (char)('0' + n), '=', (char)('0' + value), 0 };
                seg7_text(buf);
                delay_ms(2000);
            }
        }
    }
}
