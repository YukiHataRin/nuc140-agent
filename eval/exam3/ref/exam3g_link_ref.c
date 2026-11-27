/* 第三次上機考模擬題 G【Link Meter】參考解 */
#include "exam.h"
static int local, remote, thr, alarms, alarm_on, blk, last_sent = -1;
static uint32_t t_send, t_blink, t_beep;

static int linked(void) { return uart_rx_age() <= 2000; }
void app_init(void)
{
    uart_begin(0, 115200);
    thr = eeprom_read_int(0, 80);
    alarms = eeprom_read_int(4, 0);
    led_mask(0);
}
void app_key(int k)
{
    int old = thr;
    if (k == 1) thr -= 5;
    else if (k == 2) thr += 5;
    if (thr < 50) thr = 50;
    if (thr > 95) thr = 95;
    if (thr != old) eeprom_write_int(0, thr);
}
void app_tick(void)
{
    char tag; int v, want;
    local = map_range(vr_read(), 0, 4095, 0, 100);
    while (link_recv(&tag, &v)) if (tag == 'L') remote = v;
    if (last_sent < 0 || every(&t_send, 100)) {
        if (local != last_sent) { link_send('L', local); last_sent = local; }
    }
    if (!linked()) want = 0;
    else if (!alarm_on) want = local > thr && remote > thr;
    else want = !(local < thr - 5 || remote < thr - 5);
    if (want && !alarm_on) {
        alarms++; eeprom_write_int(4, alarms);
        blk = 1; timer_reset(&t_blink); timer_reset(&t_beep); pwm_beep(2000, 100);
    }
    alarm_on = want;
    if (alarm_on) {
        if (every(&t_blink, 250)) blk = !blk;
        if (every(&t_beep, 500)) pwm_beep(2000, 100);
        led_mask(blk ? 0xF : 0);
    } else led_mask(0);
}
void app_draw(void)
{
    char b[16];
    print_line(0, "Link Meter");
    fill_rect(0, 20, local, 8, 1);
    if (linked()) fill_rect(0, 36, remote, 8, 1);
    else draw_text5x7(88, 56, "NoLink");
    sprintf(b, "T:%d", thr); draw_text5x7(0, 56, b);
    sprintf(b, "A:%d", alarms); draw_text5x7(40, 56, b);
    seg_show(local);
}
