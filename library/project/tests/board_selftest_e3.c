/* 第三次上機考新函式庫：實機自我測試（燒進板子看每一項有沒有動）
 * LCD 第 0 行：VR1 原始值、轉成 0~127
 * LCD 第 1 行：EEPROM 開機次數（每次重開機 +1 → 證明 I2C 讀寫都正常；顯示 E:ERR 表示 I2C 不通）
 * LCD 第 2 行：UART0 收到幾個 byte、最後一行內容（電腦終端機 115200 打字＋Enter，板子會回 "echo:..."）
 * LCD 第 3 行：Timer3 每 500ms +1 的計數、Timer2 計數
 * 下方小方塊：跟著 VR1 左右走（vr_pos(16)，轉到底要剛好貼邊）
 * 七段：seg_pair_signed(-3, VR1 0~99)
 * 按鍵：1 = pwm_beep 226Hz 16ms、2 = 459Hz 96ms、3 = 490Hz 257ms、4 = beep（Timer1）、5 = sound_use_pwm 切換後播 melody、
 *       6 = UART 送 "B<vr>\n"、7 = I2C 掃描（第 2 行顯示有回應的位址數和第幾次掃描，板上 EEPROM 0x50 應該有 → 1）
 *       8 = LED／RGB 亮度跟著 VR1（軟體 PWM，再按一次恢復）、9 = soft_reset 重開機（E:boot 會 +1）
 * 每秒自動從 UART0 送出 "VR=<值>\n"（電腦終端機看得到 = TX 正常） */
#include "exam.h"
static int boots = -1, t3n, t2n, scan = -1, scans, pwm_mode, dim;
static char last[17] = "-";
static uint32_t t_tx;
void app_init(void)
{
    int b;
    uart_begin(0, 115200);
    b = eeprom_read_int(0, 0);
    if (b < 0 || b > 100000) b = 0;
    if (eeprom_write_int(0, b + 1)) boots = b + 1; else boots = -1;
    hwtimer3_start(500);
    hwtimer_start(1000);
    uart_print("selftest start\n");
}
void app_key(int k)
{
    if (k == 1) pwm_beep(226, 16);
    if (k == 2) pwm_beep(459, 96);
    if (k == 3) pwm_beep(490, 257);
    if (k == 4) beep(1000, 200);
    if (k == 5) { static const int s[] = {523, 587, 659, 698, 784}; pwm_mode = !pwm_mode; sound_use_pwm(pwm_mode); melody_notes(s, 5, 150, 30); }
    if (k == 6) link_send('B', vr_pos(16));
    if (k == 7) { int a; scan = 0; for (a = 8; a < 120; a++) if (i2c_probe(a)) scan++; scans++; }
    if (k == 8) { dim = !dim; if (!dim) { led_mask(0); rgb_led(0, 0, 0); } }
    if (k == 9) soft_reset();
}
void app_tick(void)
{
    char buf[40];
    if (uart_read_line(buf, sizeof buf) >= 0) { strncpy(last, buf, 16); last[16] = 0; uart_printf("echo:%s\n", buf); }
    t3n += hwtimer3_take();
    t2n += hwtimer_take();
    if (every_real(&t_tx, 1000)) uart_printf("VR=%d\n", vr_read());
    if (dim) { led_bright_all(vr_percent()); rgb_bright(0, 0, vr_percent()); }
}
void app_draw(void)
{
    lcd_printf(0, "VR%4d x%3d", vr_read(), vr_map(0, 127));
    if (boots >= 0) lcd_printf(1, "E:boot %d", boots); else print_line(1, "E:ERR (I2C)");
    if (scan >= 0) lcd_printf(2, "I2C:%d  #%d", scan, scans);      /* 按 7：找到幾個 I2C 裝置、第幾次掃描 */
    else lcd_printf(2, "U%d %s", uart_rx_count(), last);
    draw_printf(0, 48, "T3:%d T2:%d %s", t3n, t2n, pwm_mode ? "PWM" : "TMR");
    fill_rect(vr_pos(16), 62, 16, 2, 1);
    seg_pair_signed(-3, vr_map(0, 99));
}
