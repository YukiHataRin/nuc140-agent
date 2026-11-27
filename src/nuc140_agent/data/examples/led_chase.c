/* 跑馬燈：4 顆 LED 依序亮，同時七段顯示器顯示目前是第幾次 */
#include "nuc140_hal.h"

int main(void)
{
    int round = 0;
    hal_init();
    for (;;) {
        for (int i = 0; i < 4; i++) {
            led_write(1 << i);
            seg7_show(round);
            delay_ms(200);
        }
        round++;
    }
}
