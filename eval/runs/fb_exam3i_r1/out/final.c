/* answer.c – Code Duel 密碼對決
 * 依照題目與設計書，完成所有功能
 * 只修改與報告問題直接相關的程式碼
 */

#include "exam.h"

/* ----------  R2  ---------- */
static char pwd_str[24];          /* R2.2 5×7 顯示 */
static char res[24];             /* R4.3 回傳結果 */

/* ----------  R4  ---------- */
static struct { int guess[4]; int a; int b; } recent[3];   /* 最近 3 筆 */
static int recent_cnt;                                 /* 0~3 */

/* ----------  R2.1 ---------- */
static int pwd[4];               /* 4 位密碼 */

/* ----------  其他全域變數 ---------- */
enum { ST_READY, ST_GAME, ST_WIN, ST_LOSE };      /* 狀態 */
static int state = ST_READY;     /* 初始狀態 */

static int time_sec = 10;        /* 目前選擇的時間 (10/20/30) */
static int remaining_sec;       /* 本回合剩餘秒數 */

static uint32_t t_vr;            /* VR1 1 秒更新 */
static uint32_t t_count;         /* 回合倒數 1 秒 */
static uint32_t t_flash;         /* 七段閃爍 500 ms */
static uint32_t t_tone;          /* 每秒提示音 1 秒 */
static int flash_on = 0;         /* R7.1 */

static int best_score = -1;      /* EEPROM 儲存的最佳紀錄 */

static int total_guesses = 0;    /* 送出的猜測次數（含作廢） */

/* ----------  輸入相關 ---------- */
static int input[4];
static int input_len = 0;

/* ----------  函式原型 ---------- */
static void gen_pwd(void);
static void clear_input(void);
static void set_time_from_vr(void);

/* ----------  R2.1 ---------- */
static void gen_pwd(void)
{
    int i, v;
    for (i = 0; i < 4; ++i) {
        do { v = rand_int(1, 9); } while (arr_find(pwd, i, v) >= 0);
        pwd[i] = v;
    }
    sprintf(pwd_str, "%d%d%d%d", pwd[0], pwd[1], pwd[2], pwd[3]); /* R2.2 */
}

/* ----------  清空輸入 ---------- */
static void clear_input(void)
{
    input_len = 0;
}

/* ----------  讀取 VR1 取得時間 ---------- */
static void set_time_from_vr(void)
{
    int pos = vr_map(0, 112);   /* 0~112 位置 */
    if (pos < 40) time_sec = 10;
    else if (pos < 80) time_sec = 20;
    else time_sec = 30;
}

/* ----------  app_init  ---------- */
void app_init(void)
{
    best_score = eeprom_read_int(0, -1);

    state = ST_READY;
    timer_reset(&t_vr);
    timer_reset(&t_count);
    timer_reset(&t_flash);
    timer_reset(&t_tone);
    seg_show(-1);
    led_mask(0);

    sound_use_pwm(1);      /* R6.1‑R6.4 需要 PWM 音效 */
}

/* ----------  app_pb15  ---------- */
void app_pb15(void)
{
    if (state == ST_READY) {
        state = ST_GAME;
        seg_show(time_sec);
        gen_pwd();
        clear_input();
        remaining_sec = time_sec;
        timer_reset(&t_count);
        timer_reset(&t_flash);
        timer_reset(&t_tone);
        flash_on = 0;
        total_guesses = 0;
        recent_cnt = 0;
        return;
    }

    if (state == ST_GAME && input_len == 4) {
        int val = input[0]*1000 + input[1]*100 + input[2]*10 + input[3];
        uart_putc('0' + input[0]);
        uart_putc('0' + input[1]);
        uart_putc('0' + input[2]);
        uart_putc('0' + input[3]);

        /* R6.1 送猜時短嗶 400Hz 50ms */
        static const int beep_note[] = {400};
        melody_notes(beep_note, 1, 50, 0);

        clear_input();
        remaining_sec = time_sec;
        timer_reset(&t_count);
        timer_reset(&t_flash);
        timer_reset(&t_tone);
        flash_on = 0;
        total_guesses++;
        return;
    }

    if (state == ST_WIN || state == ST_LOSE) {
        state = ST_READY;
        seg_show(-1);
        led_mask(0);
        total_guesses = 0;
        recent_cnt = 0;
        return;
    }
}

/* ----------  app_key  ---------- */
void app_key(int k)
{
    if (state != ST_GAME) return;
    if (k < 1 || k > 9) return;
    if (input_len >= 4) return;
    for (int i = 0; i < input_len; ++i) if (input[i] == k) return;
    input[input_len++] = k;
}

/* ----------  app_tick  ---------- */
void app_tick(void)
{
    if (every(&t_vr, 1000)) {
        set_time_from_vr();
    }

    if (state == ST_GAME) {
        if (every(&t_count, 1000)) {
            if (remaining_sec > 0) {
                remaining_sec--;
            }
            if (remaining_sec == 0 && input_len < 4) {
                /* R3.4 提示音 400Hz 200ms */
                static const int tone_note[] = {400};
                melody_notes(tone_note, 1, 200, 0);

                remaining_sec = time_sec;
                timer_reset(&t_count);
                timer_reset(&t_flash);
                timer_reset(&t_tone);
                flash_on = 0;
                total_guesses++;
            }
        }

        /* R7.1：剩 5 秒時七段閃爍 */
        if (remaining_sec <= 5) {
            if (every(&t_flash, 500)) {
                flash_on = !flash_on;
            }
            /* R7.2：每秒 400Hz 提示音（不在 0 秒） */
            if (remaining_sec > 0 && remaining_sec <= 5 && every(&t_tone, 1000)) {
                static const int tone_note[] = {400};
                melody_notes(tone_note, 1, 200, 0);
            }
        }
    }

    if (state == ST_GAME) {
        if (uart_available() >= 4) {
            char buf[5];
            if (uart_read_frame(buf, 4)) {
                buf[4] = '\0';
                if (buf[1] == 'A' && buf[3] == 'B') {
                    int a = buf[0] - '0';
                    int b = buf[2] - '0';
                    if (recent_cnt < 3) {
                        recent[recent_cnt].a = a;
                        recent[recent_cnt].b = b;
                        recent_cnt++;
                    } else {
                        recent[0] = recent[1];
                        recent[1] = recent[2];
                        recent[2].a = a;
                        recent[2].b = b;
                    }
                    if (a == 4 && b == 0) {
                        state = ST_WIN;
                        if (best_score == -1 || total_guesses < best_score) {
                            best_score = total_guesses;
                            eeprom_write_int(0, best_score);
                        }
                    }
                } else {
                    int guess[4];
                    for (int i = 0; i < 4; ++i) guess[i] = buf[i] - '0';
                    int a = 0, b = 0;
                    for (int i = 0; i < 4; ++i) {
                        if (guess[i] == pwd[i]) a++;
                        else if (arr_find(pwd, 4, guess[i]) >= 0) b++;
                    }
                    led_count(a);
                    sprintf(res, "%dA%dB", a, b);
                    uart_putc(res[0]);
                    uart_putc(res[1]);
                    uart_putc(res[2]);
                    uart_putc(res[3]);

                    /* R6.2 送回結果時音高隨 A */
                    int freq = 400 + 200 * a;
                    int tone_notes[1];
                    tone_notes[0] = freq;
                    melody_notes(tone_notes, 1, 200, 0);

                    if (a == 4 && b == 0) {
                        state = ST_LOSE;
                        seg_show(total_guesses);
                        led_mask(0);
                        static const int lose_note[] = {400};
                        melody_notes(lose_note, 1, 500, 0);
                    }
                }
            }
        }
    }

    if (state == ST_WIN) {
        static int win_played = 0;
        if (!win_played) {
            static const int win_notes[] = {523, 659, 784};
            melody_notes(win_notes, 3, 200, 0);
            win_played = 1;
        }
    }
}

/* ----------  app_draw  ---------- */
void app_draw(void)
{
    if (state == ST_READY) {
        print_line(0, "Code Duel");
        char buf[24];
        sprintf(buf, "Time:%d", time_sec);
        print_line(2, buf);
        char num[24];
        sprintf(num, "%d", time_sec);
        draw_text5x7(104, 0, num);
    }
    else if (state == ST_GAME) {
        draw_text5x7(104, 0, pwd_str);
        if (input_len == 0)
            print_line(3, "Input:");
        else {
            char inbuf[24];
            sprintf(inbuf, "%d%d%d%d", input[0], input[1], input[2], input[3]);
            print_line(3, inbuf);
        }
        for (int i = 0; i < recent_cnt; ++i) {
            char line[24];
            sprintf(line, "%dA%dB", recent[i].a, recent[i].b);
            print_line(i, line);
        }
    }
    else if (state == ST_WIN) {
        print_line(0, "WIN");
        char buf[24];
        sprintf(buf, "Tries:%d", total_guesses);
        print_line(2, buf);
    }
    else if (state == ST_LOSE) {
        print_line(0, "LOSE");
        char buf[24];
        sprintf(buf, "Tries:%d", total_guesses);
        print_line(2, buf);
    }

    if (state == ST_READY) {
        if (best_score < 0) {
            seg_text("----");
        } else {
            seg_show(best_score);
        }
    }
    else if (state == ST_GAME) {
        if (remaining_sec <= 5) {
            if (flash_on) seg_show(remaining_sec);
            else seg_clear();
        } else {
            seg_show(remaining_sec);
        }
    }
    else if (state == ST_WIN || state == ST_LOSE) {
        seg_show(total_guesses);
    }

    if (state == ST_READY) {
        led_mask(0);
    }
    else if (state == ST_WIN || state == ST_LOSE) {
        led_mask(0);
    }
}
