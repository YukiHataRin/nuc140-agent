#include "exam.h"

enum { ST_BOOT, ST_PLAY, ST_SHADE, ST_COOLDOWN, ST_OVER };
static int state = ST_BOOT;
static int probe_x = 64;
static int scan_rad = 6;
static ExCountdown cd;
static int best_time = -1;
static int found_count = 0;
static int beacon_id = 0;
static int beacon_x = 0;
static uint32_t t_shade = 0;
static uint32_t t_cooldown = 0;
static uint32_t t_breath = 0;
static char uart_buf[6];
static int uart_idx = 0;

static void reset_game(void)
{
    probe_x = 64;
    scan_rad = 6;
    found_count = 0;
    beacon_id = 0;
    beacon_x = 0;
    cd_start(&cd, 24000);
    state = ST_PLAY;
    led_count(0);
    rgb_led(0, 0, 0);
    seg_clear();
    game_pause(0);
    uart_idx = 0;
}

void app_init(void)
{
    state = ST_BOOT;
    best_time = eeprom_read_int(0, -1); /* R6.2 讀取最佳紀錄 */
    led_count(0);
    rgb_led(0, 0, 0);
    seg_clear();
    uart_begin(0, 115200);
    t_breath = now_ms(); /* R5.3 呼吸燈起點只設一次，不因狀態切換重設 */
}

void app_key(int k)
{
    if (state == ST_PLAY) {
        if (k == 4) { /* R2.1 探頭左移 4 格 */
            probe_x -= 4;
            if (probe_x < 8) probe_x = 8;
        } else if (k == 6) { /* R2.1 探頭右移 4 格 */
            probe_x += 4;
            if (probe_x > 119) probe_x = 119;
        } else if (k == 8) { /* R3.1 任務中按 8 進入遮蔽 */
            if (state != ST_COOLDOWN) {
                state = ST_SHADE;
                game_pause(1); /* R3.2 凍結任務時間 */
                t_shade = now_ms(); /* 遮蔽時長使用真實時間，避免 game_ms 凍結導致無法解除 */
            }
        }
    }
}

void app_pb15(void)
{
    if (state == ST_BOOT) {
        reset_game();
    } else if (state == ST_PLAY && beacon_id > 0) {
        /* R4.2/R7.2 掃描判定：使用可見範圍（8~119 內的部分） */
        int scan_left = probe_x - scan_rad;
        if (scan_left < 8) scan_left = 8;
        int scan_right = probe_x + scan_rad;
        if (scan_right > 119) scan_right = 119;
        int hit = (beacon_x >= scan_left && beacon_x <= scan_right);
        char tx[4] = "R";
        tx[1] = beacon_id + '0';
        tx[2] = hit ? '1' : '0';
        tx[3] = '\0';
        uart_print(tx); /* R4.3/R4.4 回傳結果 */

        if (hit) {
            found_count++;
            led_count(found_count); /* R4.3 左到右累亮 */
            beep(1000, 100);
            beacon_id = 0;
            if (found_count >= 3) {
                state = ST_OVER;
                game_pause(0);
            }
        } else {
            /* R4.4 失敗冷卻 700ms */
            state = ST_COOLDOWN;
            t_cooldown = now_ms(); /* 冷卻不使用 game_pause，任務時間照常 */
        }
    } else if (state == ST_OVER) {
        /* R6.2 成功且剩餘時間多於紀錄才存入 EEPROM，移到按鍵處理避免重複寫入 */
        if (found_count >= 3) {
            uint32_t rem_ms = cd_left_ms(&cd);
            int rem_01s = (rem_ms + 99) / 100;
            if (rem_01s > 240) rem_01s = 240;
            if (best_time < 0 || rem_01s > best_time) {
                best_time = rem_01s;
                eeprom_write_int(0, best_time); /* R6.2 修正：使用 eeprom_write_int 寫入 int */
            }
        }
        state = ST_BOOT;
        seg_clear();
    }
}

void app_tick(void)
{
    /* UART 接收 T 封包 */
    int c;
    while ((c = uart_getc()) >= 0) {
        if (uart_idx < 5) uart_buf[uart_idx++] = c;
        if (uart_idx == 5) {
            if (uart_buf[0] == 'T') {
                int id = uart_buf[1] - '0';
                int x = (uart_buf[2] - '0') * 100 + (uart_buf[3] - '0') * 10 + (uart_buf[4] - '0');
                if (id >= 1 && id <= 3 && x >= 8 && x <= 119 && beacon_id == 0) {
                    beacon_id = id;
                    beacon_x = x;
                }
            }
            uart_idx = 0;
        }
    }

    /* R2.2 VR1 掃描半徑即時更新 (遮蔽期間凍結，不更新) */
    if (state != ST_SHADE) {
        int vr = vr_read();
        if (vr <= 1023) scan_rad = 6;
        else if (vr <= 3071) scan_rad = 12;
        else scan_rad = 20;
    }

    if (state == ST_PLAY) {
        if (cd_done(&cd)) {
            state = ST_OVER;
        }
    } else if (state == ST_SHADE) {
        /* R3.2 遮蔽期間凍結，1.6 秒後解除 (使用 now_ms 不受 game_pause 影響) */
        if (now_ms() - t_shade >= 1600) {
            state = ST_PLAY;
            game_pause(0); /* R3.3 解除凍結 */
        }
    } else if (state == ST_COOLDOWN) {
        /* R4.4 冷卻 700ms 後恢復 (任務時間照常，不暫停) */
        if (now_ms() - t_cooldown >= 700) {
            state = ST_PLAY;
        }
    }

    /* R5.1~5.3 RGB 呼吸燈 (使用 now_ms 不受暫停影響，週期不因狀態切換重頭開始) */
    uint32_t t = now_ms() - t_breath;
    int t_mod = t % 800;
    int bright;
    if (t_mod < 400) {
        /* 0~400ms: 25% -> 100% */
        bright = t_mod * 191 / 400 + 64;
    } else {
        /* 400~800ms: 100% -> 25% */
        bright = (800 - t_mod) * 191 / 400 + 64;
    }

    if (state == ST_COOLDOWN) {
        rgb_pwm(255, 128, 0); /* R5.2 冷卻 700ms 固定橙色 */
    } else if (state == ST_OVER) {
        if (found_count >= 3) rgb_pwm(0, 255, 0); else rgb_pwm(255, 0, 0); /* R6.1 勝利綠 / 失敗紅 */
    } else {
        /* ST_PLAY 或 ST_SHADE 維持呼吸 */
        int h = (state == ST_SHADE) ? 300 : 240; /* R5.2 遮蔽紫色(300)，任務藍色(240) */
        /* R5.1 使用 rgb_hsv 直接設定色相與亮度，確保 0~255 範圍正確對應 25%~100% 循環 */
        rgb_hsv(h, 255, bright);
    }
}

void app_draw(void)
{
    char buf[24];
    if (state == ST_BOOT) {
        print_line(0, "Beacon Rescue");
        print_line(2, "PB15 TO START");
        if (best_time >= 0) seg_show_zero(best_time);
        else seg_text("----");
        led_count(0);
        rgb_led(0, 0, 0);
        return;
    }
    if (state == ST_PLAY || state == ST_SHADE || state == ST_COOLDOWN) {
        draw_line(8, 18, 119, 18, 1);
        draw_line(8, 57, 119, 57, 1);
        
        /* R7.1 掃描條超出範圍時只顯示 8~119 內的部分 */
        int left = probe_x - scan_rad;
        if (left < 8) left = 8;
        int right = probe_x + scan_rad;
        if (right > 119) right = 119;
        fill_rect(left, 46, right - left + 1, 3, 1);
        
        fill_rect(probe_x - 1, 52, 3, 3, 1);
        
        if (beacon_id > 0) {
            /* R4.2 信標十字 */
            draw_line(beacon_x - 2, 39, beacon_x + 2, 39, 1);
            draw_line(beacon_x, 37, beacon_x, 41, 1);
        }
    }

    if (state == ST_PLAY) {
        if (beacon_id > 0) {
            sprintf(buf, "BEACON %d", beacon_id);
            print_line_center(0, buf);
        } else {
            print_line_center(0, "NO BEACON");
        }
    } else if (state == ST_SHADE) {
        print_line_center(0, "SHADE");
    } else if (state == ST_COOLDOWN) {
        print_line_center(0, "COOLDOWN");
    }

    if (state == ST_PLAY || state == ST_SHADE || state == ST_COOLDOWN) {
        uint32_t rem_ms = cd_left_ms(&cd);
        int rem_01s = (rem_ms + 99) / 100;
        if (rem_01s > 240) rem_01s = 240;
        seg_show_zero(rem_01s);
    }

    if (state == ST_OVER) {
        uint32_t rem_ms = cd_left_ms(&cd);
        int rem_01s = (rem_ms + 99) / 100;
        if (rem_01s > 240) rem_01s = 240;
        seg_show_zero(rem_01s); /* R6.2 七段停止於結算剩餘時間 */
        if (found_count >= 3) {
            print_line_center(0, "RESCUED"); /* R6.1 勝利顯示 */
            sprintf(buf, "Found:%d", found_count);
            print_line(2, buf);
        } else {
            print_line_center(0, "TIME OUT"); /* R6.1 失敗顯示 */
            sprintf(buf, "Found:%d", found_count);
            print_line(2, buf);
        }
        return;
    }
}
