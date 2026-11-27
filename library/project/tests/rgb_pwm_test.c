/* RGB LED 硬體 PWM 測試：按 1 紅、2 綠、3 藍、4 轉 VR1 變色、5 綠色呼吸、6 rgb_led 只亮紅（確認切回一般模式） */
#include "exam.h"
static int m;
void app_key(int k) { m = k; if (k == 6) rgb_led(1, 0, 0); }
void app_tick(void)
{
    if (m == 1) rgb_pwm(255, 0, 0);
    else if (m == 2) rgb_pwm(0, 255, 0);
    else if (m == 3) rgb_pwm(0, 0, 255);
    else if (m == 4) rgb_hue(vr_hue());
    else if (m == 5) rgb_hsv(120, 255, (int)(now_ms() / 4 % 256));
}
void app_draw(void)
{
    char b[20];
    print_line(0, "1R 2G 3B 4VR");
    print_line(1, "5breath 6led");
    sprintf(b, "mode %d hue %d", m, vr_hue()); print_line(3, b);
}
