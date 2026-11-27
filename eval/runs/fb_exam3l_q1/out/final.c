#include "exam.h"

enum { ST_STANDBY, ST_SAMPLING, ST_HOLD, ST_REPORT };
static int state = ST_STANDBY;
static int target_flow = 30;
static int best_ok = 0, best_target = 0;
static int current_flow = 0;
static int last_sampled_flow = 0; /* R5.1 記錄最後一次取樣的流量 */
static int samples = 0, ok_count = 0;
static uint32_t t_sample;
static uint32_t t_hold;
static uint32_t t_blink;
static uint32_t t_uart;

static void reset_run(void)
{
    samples = 0;
    ok_count = 0;
    last_sampled_flow = 0; /* R5.1 重置最後取樣流量 */
    timer_reset(&t_sample);
    timer_reset(&t_blink);
    led_count(0);
}

void app_init(void)
{
    /* R6.1 讀取 EEPROM 最佳紀錄 */
    best_ok = eeprom_read_int(0, 0);
    best_target = eeprom_read_int(1, 0);
    
    state = ST_STANDBY;
    target_flow = 30;
    reset_run();
    timer_reset(&t_hold);
    timer_reset(&t_uart);
    game_pause(0);
    uart_begin(0, 115200);
    seg_clear();
    led_count(0);
}

void app_key(int k)
{
    if (state == ST_STANDBY) {
        if (k == 1) target_flow = 15;
        else if (k == 2) target_flow = 30;
        else if (k == 3) target_flow = 45;
    } else if (state == ST_SAMPLING && k == 5) { /* R3.3 暫停中再按 5 不延長，故僅在 SAMPLING 觸發 */
        game_pause(1);
        state = ST_HOLD;
        t_hold = now_ms();
    }
}

void app_pb15(void)
{
    if (state == ST_STANDBY) {
        state = ST_SAMPLING;
        reset_run();
        game_pause(0);
    } else if (state == ST_REPORT) {
        state = ST_STANDBY;
        reset_run();
    }
}

void app_tick(void)
{
    /* R2.1 VR1線性換0~60流量四捨五入 */
    current_flow = (vr_read() * 60 + 2048) / 4096;
    if (current_flow > 60) current_flow = 60;

    /* R3.3 暫停計時（用真實時間，暫停不凍結） */
    if (state == ST_HOLD) {
        if (now_ms() - t_hold >= 1500) {
            game_pause(0);
            state = ST_SAMPLING;
        }
    }

    /* R3.1 取樣邏輯 */
    if (state == ST_SAMPLING || state == ST_HOLD) {
        if (every(&t_sample, 500)) {
            samples++;
            int diff = current_flow - target_flow;
            if (diff < 0) diff = -diff;
            
            /* R5.1 記錄最後一次取樣的流量 */
            last_sampled_flow = current_flow;

            if (diff <= 5) {
                ok_count++;
            } else if (samples < 8) {
                /* R5.2 未合格的前七筆各播放 330Hz 80ms */
                pwm_beep(330, 80);
            }
            
            if (samples >= 8) {
                state = ST_REPORT;
                /* R5.2 第 8 筆完成播放報告音 */
                if (ok_count >= 7) {
                    pwm_beep(880, 180);
                } else {
                    pwm_beep(220, 250);
                }
                /* R4.2 第 8 筆完成主動送 R 報告 */
                char report[24];
                sprintf(report, "R%02d%d%d", target_flow, ok_count, ok_count >= 7 ? 1 : 0);
                uart_print(report);
                
                /* R6.1 寫入 EEPROM：通過且合格數大於最佳紀錄（或無紀錄）才寫入 */
                if (ok_count >= 7 && ok_count > best_ok) {
                    best_ok = ok_count;
                    best_target = target_flow;
                    eeprom_write_int(0, best_ok);
                    eeprom_write_int(1, best_target);
                }
            }
        }
    }

    /* R4.1 處理 UART 派工與查詢 */
    if (uart_available() > 0) {
        char buf[24];
        /* R7.1 確保讀取 'S' 時不會影響取樣計時，且忙碌時僅回傳 'B' */
        /* 檢查是否有足夠字元讀取 'S' 派工（3 字元），避免阻塞或誤讀 */
        if (uart_available() >= 3) {
            if (uart_read_frame(buf, 3) == 1 && buf[0] == 'S') {
                int t = (buf[1] - '0') * 10 + (buf[2] - '0');
                if (t == 15 || t == 30 || t == 45) {
                    if (state == ST_STANDBY) {
                        target_flow = t;
                        state = ST_SAMPLING;
                        reset_run();
                        game_pause(0);
                    } else {
                        /* R7.1 校驗或暫停收到派工回 B，不改動原目標、取樣筆數及下次取樣時間 */
                        uart_print("B");
                    }
                }
            }
        } else if (uart_available() >= 1) {
            /* 若不足 3 字元，嘗試讀取 'Q' 查詢（1 字元） */
            if (uart_read_frame(buf, 1) == 1 && buf[0] == 'Q') {
                /* R4.1 查詢回傳 T 狀態 */
                char status_char = (state == ST_STANDBY) ? '0' : (state == ST_HOLD) ? '2' : (state == ST_REPORT) ? '3' : '1';
                char report[24];
                sprintf(report, "T%c%02d%02d%d%d", status_char, target_flow, current_flow, samples, ok_count);
                uart_print(report);
            }
        }
    }
}

void app_draw(void)
{
    char buf[24] = {0};
    if (state == ST_STANDBY || state == ST_SAMPLING || state == ST_HOLD) {
        /* R2.2 七段左2補0流量，右2補0筆數 */
        seg_pair(current_flow, samples);

        if (state == ST_STANDBY) {
            /* R1.2 待機 LED 全暗 */
            led_count(0);
            print_line(0, "Flow Bench");
            sprintf(buf, "Set:%d Now:%d", target_flow, current_flow);
            print_line(1, buf);
            if (best_ok > 0) {
                sprintf(buf, "Best:%d T:%d", best_ok, best_target);
            } else {
                sprintf(buf, "Best:--");
            }
            print_line(2, buf);
        } else {
            /* R2.1 校驗／暫停 LCD 顯示目標、即時流量與合格筆數 */
            draw_text_small(0, 0, state == ST_HOLD ? "HOLD" : "SAMPLING");
            /* 右上角提示點 (121,2) 3x3 */
            int i, j, lit = blink_since(t_blink, 125, 125);
            for (i = 0; i < 3; i++) {
                for (j = 0; j < 3; j++) {
                    draw_circle(121 - j * 4, 2 + i * 4, 1, lit);
                }
            }
            sprintf(buf, "Set:%d Now:%d", target_flow, current_flow);
            print_line(1, buf);
            sprintf(buf, "OK:%d/8", ok_count);
            print_line(2, buf);
            
            /* R3.2 每累積 2 筆合格，從最左邊起多亮一顆 LED */
            led_count(ok_count / 2);
        }
    } else if (state == ST_REPORT) {
        /* R5.1 報告畫面 */
        /* 七段停在最後一次取樣的流量、右兩位為「08」 */
        seg_digit(0, last_sampled_flow / 10);
        seg_digit(1, last_sampled_flow % 10);
        seg_digit(2, 0);
        seg_digit(3, 8);
        
        led_count(ok_count / 2);
        print_line_center(0, ok_count >= 7 ? "PASS" : "FAIL");
        sprintf(buf, "OK:%d/8 T:%d", ok_count, target_flow);
        print_line_center(2, buf);
    }
}
