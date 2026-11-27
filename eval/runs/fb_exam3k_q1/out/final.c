#include "exam.h"

enum { ST_BOOT, ST_PLAY, ST_WAIT, ST_END };
static int state;
static int best_time;
static int success_cnt;
static int truck_id;
static int truck_x, truck_y;
static int track_sel;
static ExCountdown cd;
static uint32_t t_brake;
static int is_braking;
static int is_waiting;
static int last_result_ok;
static int last_truck_id;
static int elapsed_01s;
static uint32_t t_arrive;
static uint32_t t_wait_ack;
static int ack_received;
static uint32_t t_move;
static uint32_t t_game_start; /* R5.4 記錄遊戲開始時刻（不含煞車） */
static int sound_flag;        /* R6.1 音效防重複觸發旗標 */

/* UART 接收緩衝與助教板重複交貨紀錄 */
static int rx_buf[4];
static int rx_cnt = 0;
static int last_rx_id = 0;   /* R7.1 記錄最近收到的助教板貨號 */
static int last_rx_res = 0;  /* R7.1 記錄最近收到的助教板結果 */
static int id_res[100];      /* R7.1 每貨號獨立紀錄結果，-1=未收過 */

static void start_game(void)
{
    success_cnt = 0;
    truck_id = 1;
    truck_x = 8;
    track_sel = 1;
    truck_y = 22;
    is_braking = 0;
    is_waiting = 0;
    elapsed_01s = 0;
    last_result_ok = 0;
    last_truck_id = 0;
    ack_received = 0;
    last_rx_id = 0;   /* R7.1 重置最近收貨欄 */
    last_rx_res = 0;
    sound_flag = 0;   /* R6.1 重置音效旗標 */
    memset(id_res, -1, sizeof(id_res)); /* R7.1 本局重置所有貨號紀錄 */
    timer_reset(&t_move);
    t_game_start = game_ms(); /* R5.4 記錄開始時間 */
    cd_start(&cd, 20000);
    state = ST_PLAY;
}

void app_init(void)
{
    uart_begin(0, 115200);
    /* R1.2 讀取 EEPROM 最佳紀錄，地址改為 235，失敗或無紀錄視為 0 */
    best_time = eeprom_read_int(235, 0);
    state = ST_BOOT;
    led_mask(0);
    seg_text("----");
}

void app_pb15(void)
{
    if (state == ST_BOOT) {
        start_game();
    } else if (state == ST_END) {
        state = ST_BOOT;
        /* R1.2 重新讀取 EEPROM */
        best_time = eeprom_read_int(235, 0);
        led_mask(0);
        seg_text("----");
        beep_stop(); /* 確保結束音效停止 */
    }
}

void app_key(int k)
{
    if (state == ST_BOOT || state == ST_END) return;
    /* R3.1 R3.3 煞車：僅在遊戲中且未等待時觸發 */
    if (state == ST_PLAY && k == 5 && !is_braking && !is_waiting) {
        is_braking = 1;
        t_brake = now_ms();
        game_pause(1);
        beep_stop();
    }
}

void app_tick(void)
{
    if (state == ST_BOOT) return;

    /* UART 接收（煞車與等待時仍須處理） */
    while (uart_available() > 0) {
        int c = uart_getc();
        if (rx_cnt == 0 && c != 'D' && c != 'A') continue;
        rx_buf[rx_cnt++] = c;
        if (rx_cnt == 4) {
            if (rx_buf[0] == 'D') {
                /* R4.3 R4.4 R7.1 收到助教板交貨，回覆 A */
                int id = (rx_buf[1] - '0') * 10 + (rx_buf[2] - '0');
                int ta_track = rx_buf[3] - '0';
                int res;
                if (id_res[id] != -1) {
                    res = id_res[id]; /* R7.1 重複貨號回覆原結果 */
                } else {
                    res = (ta_track == track_sel) ? 1 : 0;
                    id_res[id] = res;
                    last_rx_id = id;   /* R7.1 更新最近收貨欄（僅首次） */
                    last_rx_res = res;
                }
                char pkt[24];
                sprintf(pkt, "A%02d%d", id, res);
                uart_print(pkt);
            } else if (rx_buf[0] == 'A') {
                /* R4.2 收到收貨結果 */
                int id = (rx_buf[1] - '0') * 10 + (rx_buf[2] - '0');
                int res = rx_buf[3] - '0';
                if (id == last_truck_id && !ack_received) {
                    last_result_ok = res;
                    ack_received = 1;
                    /* R6.1 收到結果播放音效，新事件取代舊音 */
                    beep_stop();
                    if (res) beep(880, 100);
                    else beep(220, 160);
                    sound_flag = 1;
                }
            }
            rx_cnt = 0;
        }
    }

    /* R3.1 R3.3 煞車處理：位置、換軌、倒數暫停，UART 照常 */
    if (is_braking) {
        if (now_ms() - t_brake >= 1200) {
            is_braking = 0;
            game_pause(0);
        }
        return;
    }

    /* 倒數結束 */
    if (cd_done(&cd)) {
        state = ST_END;
        elapsed_01s = (game_ms() - t_game_start) / 100;
        beep_stop();
        return;
    }

    /* R2.2 R2.3 R2.4 換軌與貨車移動 */
    if (!is_waiting) {
        int vr = vr_read();
        if (vr <= 1364) track_sel = 1;
        else if (vr <= 2729) track_sel = 2;
        else track_sel = 3;
        truck_y = 22 + (track_sel - 1) * 14;
    }

    if (state == ST_PLAY) {
        if (every(&t_move, 25)) {
            truck_x++;
            if (truck_x + 6 >= 92) { /* R2.3 右緣碰掃描線 */
                truck_x = 86;
                state = ST_WAIT;
                is_waiting = 1;
                t_arrive = game_ms();
                t_wait_ack = game_ms();
                ack_received = 0;
                last_truck_id = truck_id;
                last_result_ok = 0;
                sound_flag = 0;       /* R6.1 重置音效旗標 */
                char pkt[24];
                sprintf(pkt, "D%02d%d", truck_id, track_sel);
                uart_print(pkt);
                /* R6.1 到站播放 440Hz 60ms */
                beep_stop();
                beep(440, 60);
                sound_flag = 1;
            }
        }
    }

    /* 等待收貨結果 */
    if (state == ST_WAIT) {
        if (ack_received) {
            if (last_result_ok) success_cnt++;
            truck_id++;
            if (success_cnt >= 3) {
                state = ST_END;
                elapsed_01s = (game_ms() - t_game_start) / 100;
                /* R6.1 僅完成 3 件且時間優於紀錄（或無紀錄）才寫入 EEPROM */
                if (best_time == 0 || elapsed_01s < best_time) {
                    best_time = elapsed_01s;
                    eeprom_write_int(235, best_time);
                }
                beep_stop();
                return;
            }
            if (cd_left_ms(&cd) > 0) {
                state = ST_PLAY;
                is_waiting = 0;
                truck_x = 8;
            } else {
                state = ST_END;
                elapsed_01s = (game_ms() - t_game_start) / 100;
                beep_stop();
                return;
            }
        } else {
            /* R6.1 逾時 1.2 秒未收到結果，播放失敗音效 */
            if (since(t_wait_ack) >= 1200 && !sound_flag) {
                last_result_ok = 0;
                ack_received = 1;
                beep_stop();
                beep(220, 160);
                sound_flag = 1;
            }
        }
    }

    /* R5.4 累計本局經過時間（不含煞車，直接由遊戲時鐘計算） */
    if (state == ST_PLAY || state == ST_WAIT) {
        elapsed_01s = (game_ms() - t_game_start) / 100;
    }
}

void app_draw(void)
{
    char buf[32];
    if (state == ST_BOOT) {
        print_line_center(0, "Rail Relay");
        print_line_center(2, "PB15 TO START");
        /* R1.2 顯示 EEPROM 紀錄或 ---- */
        if (best_time == 0) seg_text("----");
        else seg_show_zero(best_time);
        led_mask(0);
        return;
    }

    /* 軌道與掃描線 */
    draw_line(8, 27, 91, 27, 1);
    draw_line(8, 41, 91, 41, 1);
    draw_line(8, 55, 91, 55, 1);
    draw_line(92, 20, 92, 56, 1);

    /* 貨車 */
    fill_rect(truck_x, truck_y, 6, 4, 1);

    /* HUD 狀態字 */
    if (is_braking) {
        print_line(0, "BRAKE");
        if ((now_ms() - t_brake) % 400 < 200) fill_rect(121, 2, 3, 3, 1);
    } else if (state == ST_WAIT) {
        print_line(0, "WAIT ACK");
    } else {
        print_line(0, "RAIL");
    }

    /* R7.1 底線收貨狀態：顯示最近收到的助教板交貨結果 */
    if (last_rx_id == 0) draw_text_small(0, 56, "RX --");
    else {
        sprintf(buf, "RX %02d %s", last_rx_id, last_rx_res ? "OK" : "NO");
        draw_text_small(0, 56, buf);
    }

    /* 七段與 LED */
    if (is_braking) {
        seg_text("BRAKE");
    } else if (state == ST_PLAY || state == ST_WAIT) {
        uint32_t left = cd_left_ms(&cd);
        int sec = (left + 999) / 1000;
        if (sec < 0) sec = 0;
        seg_pair(success_cnt, sec);
    }
    led_count(success_cnt);

    if (state == ST_END) {
        if (success_cnt >= 3) print_line_center(0, "COMPLETE");
        else print_line_center(0, "FAILED");
        sprintf(buf, "Sent:%d", success_cnt);
        print_line_center(2, buf);
        seg_show_zero(elapsed_01s);
    }
}
