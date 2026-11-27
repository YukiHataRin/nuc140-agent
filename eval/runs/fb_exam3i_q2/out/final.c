#include "exam.h"

enum { ST_BOOT, ST_GAME, ST_WIN, ST_LOSE };
static int state;
static int time_limit;
static int best_score;
static int secret[4];
static int guess[4];
static int input_len;
static ExCountdown cd;
static uint32_t t_blink, t_beep_warn;
static int tries;
static int seg_blink_state;
static int win_sfx_done;
static char history[3][5];
static int history_n;

static void gen_secret(void) {
    int arr[9] = {1,2,3,4,5,6,7,8,9};
    int i, j, tmp;
    for (i = 8; i > 0; i--) {
        j = rand_int(0, i);
        tmp = arr[i]; arr[i] = arr[j]; arr[j] = tmp;
    }
    memcpy(secret, arr, 4);
}

static void reset_game(void) {
    state = ST_BOOT;
    best_score = eeprom_read_int(0, 0);
    if (best_score < 0) best_score = 0;
    timer_reset(&t_blink);
    timer_reset(&t_beep_warn);
    seg_clear();
    led_count(0);
    seg_blink_state = 1;
    tries = 0;
    input_len = 0;
    history_n = 0;
    cd_stop(&cd);
    uart_flush_rx();
    pwm_off();
    beep_stop();
    sound_use_pwm(1);
    win_sfx_done = 0;
}

void app_init(void) {
    reset_game();
}

void app_key(int k) {
    if (state != ST_GAME) return;
    if (input_len >= 4) return;
    if (k < 1 || k > 9) return;
    for (int i = 0; i < input_len; i++) if (guess[i] == k) return;
    guess[input_len++] = k;
}

void app_pb15(void) {
    if (state == ST_BOOT) {
        state = ST_GAME;
        gen_secret();
        input_len = 0;
        tries = 0;
        history_n = 0;
        cd_start(&cd, time_limit * 1000u); /* R3.1 */
        timer_reset(&t_blink);
        timer_reset(&t_beep_warn);
        seg_blink_state = 1;
        uart_flush_rx();
        return;
    }
    if (state == ST_GAME) {
        if (input_len == 4) {
            char tx[5];
            tx[0] = guess[0] + '0'; tx[1] = guess[1] + '0';
            tx[2] = guess[2] + '0'; tx[3] = guess[3] + '0'; tx[4] = '\0';
            uart_print(tx); /* R2.5 */
            tries++;
            cd_start(&cd, time_limit * 1000u); /* R3.3 */
            input_len = 0;
            pwm_beep(1000, 100); /* R6.1 */
        }
        return;
    }
    if (state == ST_WIN || state == ST_LOSE) {
        reset_game(); /* R5.9 */
    }
}

void app_tick(void) {
    if (state == ST_BOOT) {
        time_limit = (vr_zone(3) + 1) * 10; /* R1.4 */
    }
    if (state == ST_GAME) {
        /* UART Receive Handling */
        char rx[5];
        if (uart_read_frame(rx, 4)) {
            if (str_is(rx, "4A0B")) {
                state = ST_WIN;
                pwm_off();
                beep_stop();
                if (!win_sfx_done) { /* R6.3 */
                    melody_notes((const int[]){NOTE_DO, NOTE_MI, NOTE_SO}, 3, 200, 50);
                    win_sfx_done = 1;
                }
            } else {
                /* R4.1 R4.2 收到結果 */
                int a = rx[0] - '0';
                
                /* R6.2 收到結果時 PWM 音效 */
                pwm_beep(400 + a * 200, 150);
                
                /* R4.3 LED 顯示 A 數 */
                led_count(a);
                
                /* R4.4 R4.5 顯示紀錄 */
                for (int i = 2; i > 0; i--) {
                    strcpy(history[i], history[i-1]);
                }
                strcpy(history[0], rx);
                history_n++;
                if (history_n > 3) history_n = 3;
                
                if (a == 4) {
                    state = ST_LOSE;
                    pwm_off();
                    beep_stop();
                    pwm_beep(NOTE_DO_L, 500); /* R6.4 */
                }
            }
        }

        /* R3.4 R3.5 時間到作廢、計次、響提示音、重計時、清空輸入 */
        if (cd_done(&cd)) {
            tries++;
            beep(600, 200); /* R3.4 提示音 */
            cd_start(&cd, time_limit * 1000u); /* R3.5 */
            input_len = 0;
        }
        
        /* R7.1 R7.2 倒數<=5秒閃爍與每秒提示音 */
        int left_s = cd_left_s(&cd);
        if (left_s <= 5 && left_s > 0) {
            if (every_real(&t_blink, 500)) seg_blink_state = !seg_blink_state; /* R7.1 */
            if (every_real(&t_beep_warn, 1000)) beep(800, 50);               /* R7.2 */
        } else {
            seg_blink_state = 1;
        }
    }
}

void app_draw(void) {
    char buf[24];
    if (state == ST_BOOT) {
        print_line_center(0, "Code Duel"); /* R1.1 */
        sprintf(buf, "Time:%d", time_limit);
        print_line_center(2, buf);         /* R1.2 */
        if (best_score > 0) seg_show(best_score); /* R1.3 */
        else seg_text("----");
        return;
    }
    if (state == ST_GAME) {
        if (!cd_done(&cd)) {
            if (seg_blink_state) seg_show(cd_left_s(&cd));
            else seg_clear();
        } else {
            seg_clear();
        }
        
        /* R4.4 R4.5 顯示歷史紀錄 */
        for (int i = 0; i < history_n; i++) {
            print_line(i, history[i]);
        }
        
        print_line(3, "Input:");
        if (input_len > 0) {
            sprintf(buf, "%d%d%d%d", guess[0], guess[1], guess[2], guess[3]);
            draw_text(48, 48, buf);
        }
        sprintf(buf, "%d%d%d%d", secret[0], secret[1], secret[2], secret[3]);
        draw_text5x7(104, 0, buf);
        return;
    }
    if (state == ST_WIN) {
        print_line_center(0, "WIN"); /* R5.2 */
        sprintf(buf, "Tries:%d", tries);
        print_line_center(2, buf);   /* R5.2 */
        seg_show(tries);             /* R5.3 */
        led_count(0);                /* R5.4 */
        return;
    }
    if (state == ST_LOSE) {
        print_line_center(0, "LOSE"); /* R5.7 */
        sprintf(buf, "Tries:%d", tries);
        print_line_center(2, buf);    /* R5.7 */
        seg_show(tries);              /* R5.8 */
        led_count(0);                 /* R5.4 */
        return;
    }
}
