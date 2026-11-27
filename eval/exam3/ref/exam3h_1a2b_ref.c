/* 第三次上機考模擬題 H【1A2B 雙板對戰】參考解 */
#include "exam.h"
static char sec[5], res[5];
static ExDigits in;
static ExTextLog hist;

static void new_secret(void) { ab_secret(sec, 4); eeprom_save(0, sec, 5); }
void app_init(void)
{
    uart_begin(0, 115200);
    if (!eeprom_load(0, sec, 5) || !str_digits_unique(sec, 4) || strchr(sec, '0')) new_secret();
    digits_init(&in, 4, 1);
    textlog_clear(&hist);
    res[0] = 0;
    led_mask(0);
}
void app_key(int k) { digits_key(&in, k); }
void app_pb15(void)
{
    if (!digits_full(&in)) { pwm_beep(300, 100); return; }
    uart_print(in.s);
    digits_clear(&in);
    res[0] = 0;
}
void app_tick(void)
{
    char rx[5], t[24]; int a, b;
    while (uart_read_frame(rx, 4)) {
        if (rx[1] == 'A') { strcpy(res, rx); continue; }
        if (!str_digits_unique(rx, 4) || strchr(rx, '0')) { uart_print("ERR!"); continue; }
        ab_score(sec, rx, &a, &b);
        sprintf(t, "%dA%dB", a, b);
        uart_print(t);
        if (a == 4) { pwm_beep(2000, 300); textlog_clear(&hist); new_secret(); }
        else { sprintf(t, "%s %dA%dB", rx, a, b); textlog_add(&hist, t); pwm_beep(1000, 50); }
    }
}
void app_draw(void)
{
    char b[24];
    textlog_draw(&hist, 0, 0, 3, 0);
    sprintf(b, "Input:%s", in.s); print_line(3, b);
    if (res[0]) draw_text(88, 48, res);
    seg_text(sec);
}
