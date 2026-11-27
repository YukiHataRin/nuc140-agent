#include "exam.h"

static int local_val = 0, remote_val = 0;
static int threshold = 80, alarm_count = 0;
static int connected = 0;
static int is_alarm = 0;
static int last_sent = -1;
static uint32_t t_send, t_led, t_beep;
static int led_state = 0;
static char buf[24];

void app_init(void)
{
    /* R5.2 開機讀 EEPROM，未存過用預設值 */
    threshold = eeprom_read_int(0, 80);
    alarm_count = eeprom_read_int(4, 0); /* 修正：警報次數依題目存於位址 4 */
    if (threshold < 50) threshold = 50;
    if (threshold > 95) threshold = 95;

    local_val = map_range(vr_read(), 0, 4095, 0, 100);
    remote_val = 0;
    connected = 0;
    is_alarm = 0;
    last_sent = -1;
    led_state = 0;

    timer_reset(&t_send);
    timer_reset(&t_led);
    timer_reset(&t_beep);

    /* R2.2 開機立即送一次 */
    link_send('L', local_val);
    last_sent = local_val;

    seg_show(local_val);
    led_mask(0x0);
}

void app_key(int k)
{
    /* R4.1 按鍵 1 門檻 -5，按鍵 2 門檻 +5，範圍 50~95 */
    if (k == 1) {
        threshold -= 5;
        if (threshold < 50) threshold = 50;
        eeprom_write_int(0, threshold); /* R5.1 */
    } else if (k == 2) {
        threshold += 5;
        if (threshold > 95) threshold = 95;
        eeprom_write_int(0, threshold); /* R5.1 */
    }
}

void app_tick(void)
{
    /* R1.2 VR1 轉 0~100，七段即時更新 */
    local_val = map_range(vr_read(), 0, 4095, 0, 100);
    seg_show(local_val);

    /* R2.1 每 100 ms 檢查，數值不同才送 */
    if (every(&t_send, 100)) {
        if (local_val != last_sent) {
            link_send('L', local_val);
            last_sent = local_val;
        }
    }

    /* R3.1 接收對方數值 */
    char tag;
    int v;
    if (link_recv(&tag, &v) && tag == 'L') {
        remote_val = v;
        connected = 1;
    }
    /* R3.2 超過 2000 ms 沒收到視為斷線 */
    if (uart_rx_age() > 2000) {
        connected = 0;
    }

    /* R4.3 / R7.1 警報邏輯（含遲滯） */
    int was_alarm = is_alarm;
    if (connected && local_val > threshold && remote_val > threshold) {
        is_alarm = 1;
    } else if (!connected || local_val <= threshold - 5 || remote_val <= threshold - 5) {
        is_alarm = 0;
    }

    /* R4.3 警報次數 +1 並寫入 EEPROM（僅在狀態切換時寫一次） */
    if (is_alarm && !was_alarm) {
        alarm_count++;
        eeprom_write_int(4, alarm_count); /* R5.1 修正：警報次數存於位址 4 */
        t_beep = 0; /* 進入警報立刻響第一聲 */
    }

    /* R4.4 警報時 4 顆 LED 每 250 ms 全亮／全暗交替 */
    if (is_alarm && every(&t_led, 250)) {
        led_state = !led_state;
        led_mask(led_state ? 0xF : 0x0);
    } else if (!is_alarm) {
        led_mask(0x0);
    }

    /* R6.1 警報中每 500 ms 響一次 */
    if (is_alarm && every(&t_beep, 500)) {
        pwm_beep(2000, 100);
    }
}

void app_draw(void)
{
    /* R1.1 第 0 行靠左顯示 */
    print_line(0, "Link Meter");

    /* R1.3 本機長條 */
    fill_rect(0, 20, local_val, 8, 1);

    /* R3.1 對方長條（斷線不畫） */
    if (connected) {
        fill_rect(0, 36, remote_val, 8, 1);
    }

    /* R4.2 門檻與次數提示 */
    sprintf(buf, "T:%d", threshold);
    draw_text5x7(0, 56, buf);

    sprintf(buf, "A:%d", alarm_count);
    draw_text5x7(40, 56, buf);

    /* R3.2 斷線顯示 NoLink */
    if (!connected) {
        draw_text5x7(88, 56, "NoLink");
    }
}
