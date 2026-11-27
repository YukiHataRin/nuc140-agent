/* answer.c – Safe Cracker – 完整實作（含結算畫面） */
#include "exam.h"
#include "assets/safe_logo.h"

/* ---------- 變數 ---------- */
enum { ST_READY, ST_PLAY, ST_WIN, ST_LOSE };
static int state;

/* 產生的三組密碼 */
static int code[3];
/* 已解開組數 (0,1,2) */
static int solved[3];

/* 進行倒數計時 */
static ExCountdown cd;

/* 連續對齊計時器（R4.1） */
static uint32_t t_solve;
static int solving_flag;

/* 進入勝利畫面一次性音樂（R4.2） */
static int win_started;

/* ---------- PB15 相關 ---------- */
static int hint_active;          /* R5.1 */
static uint32_t t_hint_start;
static int hint_digit;           /* N/10 */

/* ---------- 警報 ---------- */
static int alarm_active;         /* R5.2 */
static uint32_t t_alarm_start;
static uint32_t t_alarm_check;   /* 每 200 ms 檢查差距 */
static int last_D;               /* 上一次 D */

/* ---------- 結算時記錄剩餘秒數 ---------- */
static int win_rem;              /* R6.3 */

/* ---------- 入口 ---------- */
void app_init(void)
{
    state = ST_READY;
    seg_clear();          /* R1.4 七段全暗 */
    led_mask(0);          /* R1.5 LED 全暗 */
    pwm_off();            /* R3.1 先關閉 PWM */
    timer_reset(&t_solve);
    solving_flag = 0;
    win_started = 0;

    hint_active = 0;
    alarm_active = 0;
    t_alarm_check = 0;
    last_D = 0;
}

/* ---------- 按鍵 ---------- */
void app_key(int k)
{
    if (state == ST_READY) {
        srand(0);
        for (int i = 0; i < 3; ++i) code[i] = rand() % 100;
        for (int i = 0; i < 3; ++i) solved[i] = 0;
        cd_start(&cd, 60000);
        state = ST_PLAY;
        timer_reset(&t_alarm_check);
        last_D = vr_map(0, 99);
        return;
    }
    if ((state == ST_WIN || state == ST_LOSE) && k >= KEY_1 && k <= KEY_9) {
        state = ST_READY;
        seg_clear();
        led_mask(0);
        pwm_off();
        rgb_led(0,0,0);
        win_started = 0;
        timer_reset(&t_solve);
        solving_flag = 0;
        for (int i = 0; i < 3; ++i) solved[i] = 0;
        hint_active = 0;
        alarm_active = 0;
    }
}

/* ---------- PB15 ---------- */
void app_pb15(void)
{
    if (state != ST_PLAY) return;
    int new_ms = cd_left_ms(&cd) - 5000;
    if (new_ms < 0) new_ms = 0;
    cd_start(&cd, new_ms);
    if (alarm_active) return;
    if (!hint_active) {
        hint_active = 1;
        t_hint_start = game_ms();
        int solved_cnt = solved[0] + solved[1] + solved[2];
        hint_digit = code[solved_cnt] / 10;
    }
}

/* ---------- 週期邏輯 ---------- */
static void reduce_cd(int ms)
{
    int new_ms = cd_left_ms(&cd) - ms;
    if (new_ms < 0) new_ms = 0;
    cd_start(&cd, new_ms);
}

void app_tick(void)
{
    if (state == ST_PLAY) {
        int D = vr_map(0, 99);
        int N = code[solved[0] + solved[1] + solved[2]];

        /* R4.1 連續對齊判斷 */
        if (D == N) {
            if (!solving_flag) {
                solving_flag = 1;
                timer_reset(&t_solve);
            } else if (every(&t_solve, 1000)) {
                int idx = solved[0] + solved[1] + solved[2];
                solved[idx] = 1;
                solving_flag = 0;
                if (idx + 1 == 3) {
                    state = ST_WIN;
                    win_rem = cd_left_s(&cd);   /* R6.3 */
                    if (!win_started) {
                        win_started = 1;
                        static const int song[] = {784, 988, 1175, 1568};
                        melody_notes(song, 4, 150, 20);
                    }
                }
            }
        } else {
            solving_flag = 0;
        }

        /* R5.2 警報檢查 */
        if (!alarm_active) {
            if (every(&t_alarm_check, 200)) {
                int diff = D - last_D;
                if (diff < 0) diff = -diff;
                if (diff >= 30) {
                    alarm_active = 1;
                    t_alarm_start = game_ms();
                    hint_active = 0;
                    reduce_cd(5000);
                    rgb_led(1,0,0);
                }
            }
        }

        /* R5.2 警報結束 */
        if (alarm_active && game_ms() - t_alarm_start >= 1000) {
            alarm_active = 0;
            hint_active = 0;
            rgb_led(0,0,0);
        }

        /* R5.1 提示結束 */
        if (hint_active && game_ms() - t_hint_start >= 2000) {
            hint_active = 0;
        }

        /* R2.5 時間到失敗 */
        if (cd_done(&cd)) {
            state = ST_LOSE;
            win_rem = 0;          /* R6.3 */
            pwm_off();
            rgb_led(0,0,0);
        }

        last_D = D;
    }
}

/* ---------- 畫面 ---------- */
void app_draw(void)
{
    char buf[32];
    if (state == ST_READY) {
        draw_bitmap(0, 0, &img_safe_logo);
        print_line(2, "Safe Cracker");
        print_line(3, "Press any key");
    } else if (state == ST_PLAY) {
        int D = vr_map(0, 99);
        sprintf(buf, "Dial:%02d", D);
        print_line(0, buf);

        int solved_cnt = solved[0] + solved[1] + solved[2];
        sprintf(buf, "Code:%02d %02d %02d",
                solved[0] ? code[0] : -1,
                solved[1] ? code[1] : -1,
                solved[2] ? code[2] : -1);
        for (int i = 0; i < 3; ++i) {
            if (!solved[i]) {
                int pos = 6 + i * 3;
                buf[pos] = '-';
                buf[pos + 1] = '-';
            }
        }
        print_line(1, buf);

        led_count(solved_cnt);

        int N = code[solved_cnt];
        int dist = D > N ? D - N : N - D;
        int freq = 1500 - 12 * dist;
        if (freq < 312) freq = 312;
        pwm_tone(freq);

        int bar_w = 128 - 4 * dist;
        if (bar_w > 0) fill_rect(0, 60, bar_w, 4, 1);

        int rem = cd_left_s(&cd);
        /* R7.1 7段閃爍：剩餘秒 ≤10 時，每 500 ms 在顯示與全暗交替 */
        if (rem <= 10 && blink(500))
            seg_clear();
        else
            seg_show(rem);

        if (alarm_active) {
            print_line(2, "ALARM!");
        } else if (hint_active) {
            sprintf(buf, "Hint:%d?", hint_digit);
            print_line(2, buf);
        } else {
            print_line(2, "");
        }
    } else if (state == ST_WIN) {
        pwm_off();
        rgb_led(0,0,0);
        print_line(1, "Unlocked!");
        int rem = win_rem;   /* R6.3 */
        sprintf(buf, "Time left:%02d", rem);
        draw_text_small(0, 48, buf);
        led_count(solved[0] + solved[1] + solved[2]);
        seg_show(rem);
    } else if (state == ST_LOSE) {
        pwm_off();
        rgb_led(0,0,0);
        print_line(1, "Caught!");
        sprintf(buf, "Code:%02d %02d %02d",
                code[0], code[1], code[2]);
        draw_text_small(0, 48, buf);
        led_count(solved[0] + solved[1] + solved[2]);
        seg_show(0);
    }
}
