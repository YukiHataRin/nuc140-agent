/* answer.c – Link Meter – 完整實作 R4.1‑R4.3 及 EEPROM、PWM、LED、警報 */
#include "exam.h"

/* ---------- 全局變數 ---------- */
static int local_val;          /* 本機 0~100 */
static int remote_val;         /* 對方 0~100，-1 表示未收到 */
static int threshold;          /* 門檻，預設 80 */
static int alert_cnt;          /* 警報次數 */
static int alert_active;       /* 目前是否警報 */
static int prev_alert;         /* 前一次警報狀態，用於計數 */
static uint32_t t_vr;          /* 讀取 VR1 的計時器（每 100 ms） */
static uint32_t t_send;        /* 送出 L 的計時器（每 100 ms） */
static uint32_t t_beep;        /* 警報蜂鳴器計時器（每 500 ms） */
static int last_sent;          /* 上一次送出的本機值 */

/* ---------- 初始化 ---------- */
void app_init(void)
{
    uart_begin(0, 115200);          /* UART0 115200 */

    /* 讀取 EEPROM，若未寫入則使用預設值 */
    threshold  = eeprom_read_int(0, 80);   /* R5.2 */
    alert_cnt  = eeprom_read_int(4, 0);    /* R5.2 */

    local_val  = map_range(vr_read(), 0, 4095, 0, 100);
    remote_val = -1;
    alert_active = 0;
    prev_alert   = 0;
    last_sent    = local_val;        /* R2.2：開機即送一次，避免重複 */

    timer_reset(&t_vr);
    timer_reset(&t_send);
    timer_reset(&t_beep);

    link_send('L', local_val);       /* R2.2 */
}

/* ---------- 按鍵處理 ---------- */
void app_key(int k)
{
    /* R4.1：門檻調整 */
    if (k == KEY_1) {                     /* 減 5 */
        threshold -= 5;
        if (threshold < 50) threshold = 50;
        eeprom_write_int(0, threshold);    /* 儲存門檻 R5.1 */
    }
    if (k == KEY_2) {                     /* 加 5 */
        threshold += 5;
        if (threshold > 95) threshold = 95;
        eeprom_write_int(0, threshold);    /* 儲存門檻 R5.1 */
    }
}

/* ---------- PB15 處理 ---------- */
void app_pb15(void) { }

/* ---------- 每 1 ms 迴圈 ---------- */
void app_tick(void)
{
    /* 1. 讀取 VR1（R2.1） */
    if (every(&t_vr, 100)) {
        int val = map_range(vr_read(), 0, 4095, 0, 100);
        if (val != local_val) {
            local_val = val;
            link_send('L', local_val);     /* R2.2 */
            last_sent = local_val;
            timer_reset(&t_send);
        }
    }

    /* 2. 送出 L（R2.2） */
    if (every(&t_send, 100)) {
        if (local_val != last_sent) {
            link_send('L', local_val);
            last_sent = local_val;
        }
    }

    /* 3. 接收對方資料（R3.1） */
    char tag;
    int val;
    int got = 0;
    while (link_recv(&tag, &val)) {
        if (tag == 'L') {
            remote_val = val;    /* 更新對方值 */
            got = 1;
        }
    }

    /* 4. 斷線判斷（R3.2） */
    if (got) {
        /* 只要收到資料就不顯示 NoLink */
    } else {
        /* 若 2000 ms 沒收到任何資料，顯示 NoLink */
        if (uart_rx_age() > 2000) {
            remote_val = -1;
        }
    }

    /* ---------- 警報判斷 ---------- */
    /* R4.2：本機>門檻 且 對方>門檻 且 有連線 → 警報 */
    int new_alert = 0;
    if (remote_val >= 0 &&
        local_val > threshold &&
        remote_val > threshold) {
        new_alert = 1;
    }
    /* R7.1：警報解除需本機或對方值 < 門檻‑5 */
    if (alert_active && !new_alert) {
        if (local_val < threshold - 5 || remote_val < threshold - 5) {
            new_alert = 0;
        } else {
            new_alert = 1; /* 仍保持警報 */
        }
    }
    alert_active = new_alert;

    /* R4.3：LED 4 顆 250 ms 全亮／全暗交替 */
    if (alert_active) {
        if (blink(250)) led_mask(0xF);   /* 全亮 */
        else            led_mask(0x0);   /* 全暗 */
    } else {
        led_mask(0x0);                   /* 非警報時 LED 全暗 */
    }

    /* ---------- 警報次數計數 ---------- */
    if (alert_active && !prev_alert) {    /* 進入警報 */
        alert_cnt++;
        eeprom_write_int(4, alert_cnt);   /* 儲存警報次數 R5.1 */
        /* R6.1：進入警報時立即發聲 */
        pwm_beep(2000, 100);
    }
    prev_alert = alert_active;

    /* ---------- 警報蜂鳴器 ---------- */
    if (alert_active && every(&t_beep, 500)) {
        pwm_beep(2000, 100);              /* 2000Hz 100ms */
    }
}

/* ---------- 畫面 ---------- */
void app_draw(void)
{
    /* LCD Line 0 左側顯示 "Link Meter" */
    print_line(0, "Link Meter");

    /* 本機長條 (0,20) 高 8 寬 = local_val */
    fill_rect(0, 20, local_val, 8, 1);

    /* 對方長條 (0,36) 高 8 寬 = remote_val（若已連線） */
    if (remote_val >= 0) {
        fill_rect(0, 36, remote_val, 8, 1);
    }

    /* 5×7 小字 T:門檻 (0,56) */
    char buf[16];
    sprintf(buf, "T:%d", threshold);
    draw_text5x7(0, 56, buf);

    /* 5×7 小字 A:次數 (40,56) */
    sprintf(buf, "A:%d", alert_cnt);
    draw_text5x7(40, 56, buf);

    /* 5×7 小字 NoLink (88,56) 只在斷線時顯示 */
    if (remote_val < 0) {
        draw_text5x7(88, 56, "NoLink");
    }

    /* 七段顯示本機值（右對齊） */
    seg_show(local_val);
}
