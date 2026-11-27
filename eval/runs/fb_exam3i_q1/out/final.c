#include "exam.h"

enum { ST_BOOT, ST_GAME, ST_WIN, ST_LOSE };
static int state;
static int time_limit;
static int best_record;
static uint32_t t_boot;

/* Game variables */
static char secret_str[24];
static int input[4];
static int in_len = 0;
static int tries = 0;
static ExCountdown cd;
static uint32_t t_blink, t_beep;
static int flash_state = 0; /* For 7-segment flashing */

/* History for LCD display (R4.3) */
static char history[3][24];
static int hist_count = 0;
static char last_guess[24];

static void enter_boot(void) { /* R1.1 R1.2 R1.3 */
    state = ST_BOOT;
    best_record = eeprom_read_int(0, 0);
    timer_reset(&t_boot);
    seg_dot_clear();
    if (best_record == 0) seg_text("----");
    else seg_show(best_record);
    led_count(0);
    pwm_off();
    melody_stop();
    beep_stop();
}

static void enter_game(void) { /* R2.1 R2.2 R3.1 */
    state = ST_GAME;
    ab_secret(secret_str, 4);
    in_len = 0;
    tries = 0;
    hist_count = 0;
    memset(history, 0, sizeof(history));
    memset(last_guess, 0, sizeof(last_guess));
    cd_start(&cd, time_limit * 1000);
    timer_reset(&t_blink);
    timer_reset(&t_beep);
    seg_dot_clear();
    flash_state = 0;
    pwm_off();
    melody_stop();
    beep_stop();
}

void app_init(void) {
    uart_begin(0, 115200);
    sound_use_pwm(1); /* PWM：使用 PWM 讓蜂鳴器(PB11)發出不同的音效 */
    enter_boot();
}

void app_key(int k) {
    if (state != ST_GAME) return;
    if (k < KEY_1 || k > KEY_9) return;
    if (in_len < 4) {
        int is_dup = 0;
        for (int i = 0; i < in_len; i++) {
            if (input[i] == k) { is_dup = 1; break; }
        }
        if (!is_dup) input[in_len++] = k;
    }
}

void app_pb15(void) {
    if (state == ST_BOOT) { enter_game(); return; }
    if (state == ST_GAME) {
        if (in_len == 4) { /* R2.3 */
            tries++; /* R5.1: 每次送出猜測（包含作廢）都計為一次嘗試 */
            char tx[24];
            for (int i = 0; i < 4; i++) tx[i] = input[i] + '0';
            tx[4] = '\0';
            uart_write((uint8_t*)tx, 4);
            strcpy(last_guess, tx);
            cd_start(&cd, time_limit * 1000); /* R3.2 */
            in_len = 0;
            pwm_off();
            pwm_beep(1000, 100); /* R6.1 送出猜測時PWM短嗶100ms */
        }
        return;
    }
    if (state == ST_WIN || state == ST_LOSE) {
        enter_boot(); /* R5.4 */
        return;
    }
}

static void add_history(const char *guess, const char *result) {
    /* R4.3 歷史紀錄：最新在最下面 (Line 2)，最多 3 筆 */
    if (hist_count < 3) hist_count++;
    if (hist_count > 1) strcpy(history[2], history[1]);
    if (hist_count > 2) strcpy(history[1], history[0]);
    sprintf(history[0], "%s %s", guess, result);
}

void app_tick(void) {
    if (state == ST_BOOT) {
        int zone = vr_zone(3);
        static const int times[] = {10, 20, 30};
        time_limit = times[zone];
        seg_dot_clear();
        if (best_record == 0) seg_text("----");
        else seg_show(best_record);
    } else if (state == ST_GAME) {
        /* R3.3 時間到作廢計1次，發提示音並重設倒數 */
        if (cd_done(&cd)) {
            tries++;
            beep(800, 200);
            cd_start(&cd, time_limit * 1000);
            in_len = 0;
        }

        /* R3.1 七段顯示回合倒數秒數 */
        int left_s = cd_left_s(&cd);

        /* R7.1 & R7.2 倒數<=5秒閃爍與提示音 */
        if (left_s <= 5 && left_s > 0) {
            if (since(t_blink) >= 500) {
                if (flash_state) {
                    seg_show(left_s);
                } else {
                    seg_clear();
                }
                t_blink = game_ms();
                flash_state = !flash_state;
            }
            if (since(t_beep) >= 1000) {
                beep(1000, 100);
                t_beep = game_ms();
            }
        } else {
            seg_dot_clear();
            seg_show(left_s);
            flash_state = 1; /* Ensure it's on when not flashing */
        }

        /* UART 接收處理 (R4.1, R4.3, R5.1, R5.3) */
        static int snd_played = 0;
        if (uart_available() < 4) snd_played = 0;

        if (uart_available() >= 4) {
            char buf[24];
            if (uart_read_frame(buf, 4)) {
                buf[4] = '\0';
                /* 判斷收到的內容是對方的猜測 (4位數字) 還是結果 (xAyB) */
                int is_result = (buf[3] == 'A' && buf[4] == 'B');
                
                if (is_result) {
                    /* 收到我方猜測的結果 */
                    int a = 0, b = 0;
                    sscanf(buf, "%dA%dB", &a, &b);
                    add_history(last_guess, buf);
                    
                    /* R6.2 結果音高隨A數變：0A=400Hz，每多1A加200Hz */
                    if (!snd_played) {
                        pwm_beep(400 + a * 200, 300);
                        if (a == 4) {
                            /* R5.1 我方猜中 -> WIN */
                            state = ST_WIN;
                            static const int win_song[] = {NOTE_DO, NOTE_MI, NOTE_SO};
                            melody_notes(win_song, 3, 200, 50); /* R6.3 勝利時PWM播放Do-Mi-Sol */
                            if (best_record == 0 || tries < best_record) {
                                eeprom_write_int(0, tries);
                                best_record = tries; /* Update local variable immediately */
                            }
                        }
                        snd_played = 1;
                    }
                } else {
                    /* 收到對方的猜測 (R4.1) */
                    int a = 0, b = 0;
                    ab_score(secret_str, buf, &a, &b);
                    led_count(a); /* R4.2 */
                    char resp[24];
                    sprintf(resp, "%dA%dB", a, b);
                    uart_write((uint8_t*)resp, 4);
                    
                    if (!snd_played) {
                        if (a == 4) {
                            /* R5.3 對方猜中我們的密碼 -> LOSE */
                            state = ST_LOSE;
                            pwm_beep(NOTE_DO_L, 500); /* R6.4 失敗時PWM播放長低音(262Hz) */
                            snd_played = 1;
                            return;
                        }
                    }
                }
            }
        }
    }
}

void app_draw(void) {
    char buf[24];
    if (state == ST_BOOT) {
        print_line_center(0, "Code Duel");
        sprintf(buf, "Time:%d", time_limit);
        print_line(2, buf);
        led_count(0);
    } else if (state == ST_GAME) {
        /* R2.1 右上角5x7小字顯示密碼 */
        draw_text5x7(128 - 4 * 6, 0, secret_str);
        
        /* R4.3 顯示歷史紀錄 (Line 0-2) */
        print_line(0, "");
        print_line(1, "");
        print_line(2, "");
        if (hist_count >= 3) print_line(0, history[2]);
        if (hist_count >= 2) print_line(1, history[1]);
        if (hist_count >= 1) print_line(2, history[0]);

        /* R2.2 Line3顯示Input與輸入中數字 */
        sprintf(buf, "Input:");
        for (int i = 0; i < in_len; i++) buf[6 + i] = input[i] + '0';
        buf[6 + in_len] = '_';
        buf[6 + in_len + 1] = '\0';
        print_line(3, buf);
        
        if (hist_count == 0) led_count(0);
    } else if (state == ST_WIN) {
        print_line_center(0, "WIN");
        sprintf(buf, "Tries:%d", tries);
        print_line(2, buf);
        seg_show(tries); /* R5.1 顯示總次數 */
        led_count(0);
    } else if (state == ST_LOSE) {
        print_line_center(0, "LOSE");
        sprintf(buf, "Tries:%d", tries);
        print_line(2, buf);
        seg_show(tries); /* R5.3 顯示總次數 */
        led_count(0);
    }
}
