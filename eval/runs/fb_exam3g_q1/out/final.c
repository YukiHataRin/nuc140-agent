#include "exam.h"

static int local_val = 0;
static int last_sent = -1;
static int remote_val = 0; /* R3.1 */
static int threshold = 80; /* R4.1 */
static int is_alarm = 0;   /* R4.2 */
static int alarm_count = 0; /* R5.1 */
static uint32_t t_vr;
static uint32_t t_uart;
static uint32_t t_alarm_beep; /* R6.1 */

void app_init(void)
{
    local_val = 0;
    remote_val = 0;
    threshold = eeprom_read_int(0, 80); /* R5.2 */
    alarm_count = eeprom_read_int(4, 0); /* R5.2 */
    is_alarm = 0;
    timer_reset(&t_vr);
    timer_reset(&t_uart);
    timer_reset(&t_alarm_beep);
    seg_show(local_val);
    led_mask(0x00);
    uart_begin(0, 115200); /* R2.2 */
    link_send('L', local_val); /* R2.2 */
    last_sent = local_val;
}

void app_tick(void)
{
    if (every(&t_vr, 20)) {
        local_val = map_range(vr_read(), 0, 4095, 0, 100);
    }
    if (every(&t_uart, 100)) { /* R2.1 */
        if (local_val != last_sent) {
            last_sent = local_val;
            link_send('L', local_val);
        }
    }
    /* R3.1 */
    {
        char tag;
        int v;
        if (link_recv(&tag, &v) > 0 && tag == 'L') {
            remote_val = v;
        }
    }

    /* R4.2, R4.4, R7.1: 警報判斷與斷線解除，含遲滯 */
    int connected = (uart_rx_age() <= 2000);
    int enter_cond = connected && local_val > threshold && remote_val > threshold;
    int exit_cond = !connected || local_val < threshold - 5 || remote_val < threshold - 5;

    if (enter_cond && !is_alarm) {
        is_alarm = 1;
        alarm_count++; /* R5.1 */
        eeprom_write_int(4, alarm_count); /* R5.2 */
        pwm_beep(2000, 100); /* R6.1 進入警報立刻響 */
    } else if (exit_cond) {
        is_alarm = 0;
    }

    /* R6.1: 警報中每 500 ms 響一次 */
    if (is_alarm && every(&t_alarm_beep, 500)) {
        pwm_beep(2000, 100);
    }
}

void app_draw(void)
{
    print_line(0, "Link Meter"); /* R1.1 */
    fill_rect(0, 20, local_val, 8, 1); /* R1.3 */
    seg_show(local_val); /* R1.2 */

    /* R3.2, R3.3, R3.4 */
    int connected = (uart_rx_age() <= 2000);
    if (!connected) {
        draw_text5x7(88, 56, "NoLink"); /* R3.3 */
    } else {
        draw_text5x7(88, 56, "    "); /* R3.4 清除 NoLink */
        fill_rect(0, 36, remote_val, 8, 1); /* R3.2 */
    }

    /* R4.2: 顯示門檻 */
    char buf[16];
    sprintf(buf, "T:%d", threshold);
    draw_text5x7(0, 56, buf); /* R4.2 */

    /* R5.1: 顯示警報次數 */
    sprintf(buf, "A:%d", alarm_count);
    draw_text5x7(40, 56, buf);

    /* R4.3: 警報 LED 每 250ms 亮暗交替 */
    if (is_alarm) {
        if (blink_on_off(250, 250)) led_mask(0xF); else led_mask(0x00);
    } else {
        led_mask(0x00);
    }
}

void app_key(int k)
{
    if (k == 1) { /* R4.1 */
        threshold -= 5;
        if (threshold < 50) threshold = 50;
        eeprom_write_int(0, threshold); /* R5.2 */
    } else if (k == 2) {
        threshold += 5;
        if (threshold > 95) threshold = 95;
        eeprom_write_int(0, threshold); /* R5.2 */
    }
}

void app_pb15(void) {}
