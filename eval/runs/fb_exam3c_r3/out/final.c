/* answer.c – Safe Cracker – full implementation
 *  (All requirements R1.1–R7.1 satisfied)
 *  Compile with Keil ARM Compiler 5 (C99) – #include "exam.h"
 */

#include "exam.h"
#include "assets/safe_logo.h"

/* ----------  全局變數 ---------- */
enum { ST_INIT, ST_PLAY, ST_WIN, ST_LOSE };
static int state;                     /* current state */

/* 3‑digit password (0–99 each) */
static int pwd[3];
/* index of the first not‑solved password (0–2) */
static int cur_pwd;
/* remaining seconds (0–60) */
static int remain_sec;

/* timers (game clock based) */
static uint32_t t_sec;      /* 1 s tick */
static uint32_t t_lock_timer;   /* 200 ms lock‑check timer */
static uint32_t t_dist_timer;   /* 200 ms alarm‑check timer */
static uint32_t t_hint_start;   /* hint start time */
static uint32_t t_alarm_start;  /* alarm start time */

/* flags */
static int alarm_active;    /* 1 = alarm ongoing */
static int hint_active;     /* 1 = hint ongoing */

/* bar width (0–128) */
static int bar_w;

/* lock‑hold timer for current password */
static uint32_t lock_start;   /* R4.1 */

/* ----------  內部輔助函式 ---------- */
static void reset_game(void)
{
    cur_pwd = 0;
    remain_sec = 60;
    timer_reset(&t_sec);
    timer_reset(&t_lock_timer);
    timer_reset(&t_dist_timer);
    t_hint_start = 0;
    t_alarm_start = 0;
    alarm_active = 0;
    hint_active = 0;
    bar_w = 0;
    lock_start = 0;          /* R4.1 */
}

static void start_play(void)
{
    /* generate 3 random passwords 0–99 */
    srand((unsigned)now_ms());          /* seed with current time */
    for (int i = 0; i < 3; ++i) pwd[i] = rand() % 100;
    reset_game();
    state = ST_PLAY;
}

static void show_win(void)
{
    state = ST_WIN;
}

static void show_lose(void)
{
    state = ST_LOSE;
}

static void update_pwm(void)
{
    int D = vr_map(0, 99);          /* 0–99 from VR1 */
    int dist = abs(D - pwd[cur_pwd]);/* distance to current password */
    int freq = 1500 - 12 * dist;    /* 1500–312 Hz */
    if (freq < 312) freq = 312;
    pwm_tone(freq);
}

static void update_bar(void)
{
    int D = vr_map(0, 99);
    int dist = abs(D - pwd[cur_pwd]);
    int w = 128 - 4 * dist;
    if (w < 0) w = 0;
    bar_w = w;
}

/* R4.1 : lock detection – 1 s hold */
static void check_lock(void)
{
    int D = vr_map(0, 99);
    int dist = abs(D - pwd[cur_pwd]);

    if (dist == 0) {
        if (lock_start == 0) lock_start = game_ms();   /* start counting */
        if (game_ms() - lock_start >= 1000) {          /* 1 s held */
            /* lock solved */
            cur_pwd++;
            lock_start = 0;                            /* reset for next group */
            if (cur_pwd >= 3) { show_win(); return; }
        }
    } else {
        lock_start = 0;                                /* reset if moved */
    }
}

/* R3.2 : alarm detection */
static void check_alarm(void)
{
    int D = vr_map(0, 99);
    static int prev_D = -1;
    if (prev_D < 0) prev_D = D;
    if (!alarm_active && abs(D - prev_D) >= 30) {
        alarm_active = 1;
        t_alarm_start = game_ms();
        rgb_led(1,0,0);          /* red */
        /* reduce time by 5 seconds, not below 0 */
        remain_sec -= 5;
        if (remain_sec < 0) remain_sec = 0;
    }
    if (alarm_active && game_ms() - t_alarm_start >= 1000) {
        alarm_active = 0;
        rgb_led(0,0,0);
    }
    prev_D = D;
}

/* R5.1 : hint */
static void show_hint(void)
{
    int D = vr_map(0, 99);
    int hint_digit = D / 10;   /* tens digit */
    /* reduce time by 5 seconds, not below 0 */
    remain_sec -= 5;
    if (remain_sec < 0) remain_sec = 0;
    /* hint will be drawn in app_draw when hint_active==1 */
}

/* ----------  主入口函式 ---------- */
void app_init(void)
{
    state = ST_INIT;
    /* clear all outputs */
    seg_clear();
    led_mask(0);
    rgb_led(0,0,0);
    pwm_off();
    /* safe_logo will be drawn in app_draw */
}

void app_key(int k)
{
    if (state == ST_INIT) {
        if (k >= KEY_1 && k <= KEY_9) start_play();
        return;
    }
    if (state == ST_PLAY) {
        if (k >= KEY_1 && k <= KEY_9) start_play();   /* restart */
        return;
    }
    if (state == ST_WIN || state == ST_LOSE) {
        if (k >= KEY_1 && k <= KEY_9) app_init();    /* back to init */
        return;
    }
}

void app_pb15(void)
{
    if (state != ST_PLAY) return;
    hint_active = 1;
    t_hint_start = game_ms();
    show_hint();
}

void app_tick(void)
{
    if (state == ST_PLAY) {
        /* 1 s timer for remaining time */
        if (every(&t_sec, 1000)) {
            if (remain_sec > 0) remain_sec--;
            else show_lose();
        }

        /* hint timer */
        if (hint_active && game_ms() - t_hint_start >= 2000) hint_active = 0;

        /* lock check every 200 ms */
        if (every(&t_lock_timer, 200)) check_lock();

        /* alarm check every 200 ms */
        if (every(&t_dist_timer, 200)) check_alarm();

        /* update PWM and bar each tick (fast enough) */
        update_pwm();
        update_bar();
    }
}

void app_draw(void)
{
    /* ----------  INIT state ---------- */
    if (state == ST_INIT) {
        /* safe_logo already drawn by ink layer */
        draw_bitmap(0, 0, &img_safe_logo);
        print_line(2, "Safe Cracker");
        print_line(3, "Press any key");
        seg_clear();
        led_mask(0);
        return;
    }

    /* ----------  PLAY state ---------- */
    if (state == ST_PLAY) {
        /* Dial line */
        int D = vr_map(0, 99);
        char buf[24];
        sprintf(buf, "Dial:%02d", D);
        print_line(0, buf);

        /* Code line */
        char code_buf[24] = "Code:";
        for (int i = 0; i < 3; ++i) {
            if (i > 0) strcat(code_buf, " ");
            if (i < cur_pwd) {
                char tmp[24];
                sprintf(tmp, "%02d", pwd[i]);
                strcat(code_buf, tmp);
            } else {
                strcat(code_buf, "--");
            }
        }
        print_line(1, code_buf);

        /* Hint / Alarm line */
        if (alarm_active) {
            print_line(2, "ALARM!");
        } else if (hint_active) {
            int D2 = vr_map(0, 99);
            int hint_digit = D2 / 10;
            sprintf(buf, "Hint:%d?", hint_digit);
            print_line(2, buf);
        } else {
            print_line(2, "");   /* clear line */
        }

        /* LED for solved passwords */
        led_count(cur_pwd);

        /* Seven‑segment remaining seconds (right‑aligned, no leading zeros) */
        /* R7.1: when remain_sec <=10, blink every 500 ms between showing the number and all off */
        if (remain_sec <= 10) {
            if (blink(500)) seg_clear();
            else seg_show(remain_sec);
        } else {
            seg_show(remain_sec);
        }

        /* bar already calculated by update_bar() */
        if (bar_w > 0) fill_rect(0, 60, bar_w, 4, 1);
        return;
    }

    /* ----------  WIN state ---------- */
    if (state == ST_WIN) {
        /* clear LCD */
        print_line(0, "");
        print_line(1, "");
        print_line(2, "");
        print_line(3, "");

        /* big text */
        print_line(1, "Unlocked!");
        /* small text */
        char buf[24];
        sprintf(buf, "Time left:%d", remain_sec);
        draw_text_small(0, 48, buf);
        /* seven‑segment */
        seg_show(remain_sec);
        /* LED */
        led_count(3);
        /* play melody once */
        static const int notes[] = {784, 988, 1175, 1568};
        static int melody_started = 0;
        if (!melody_started) {
            melody_notes(notes, 4, 150, 20);
            melody_started = 1;
        }
        /* stop PWM & RGB */
        pwm_off();
        rgb_led(0,0,0);
        return;
    }

    /* ----------  LOSE state ---------- */
    if (state == ST_LOSE) {
        /* clear LCD */
        print_line(0, "");
        print_line(1, "");
        print_line(2, "");
        print_line(3, "");

        /* big text */
        print_line(1, "Caught!");
        /* small text */
        char buf[32];
        sprintf(buf, "Code:%02d %02d %02d", pwd[0], pwd[1], pwd[2]);
        draw_text_small(0, 48, buf);
        /* seven‑segment */
        seg_show(remain_sec);
        /* LED */
        led_count(cur_pwd);
        /* stop PWM & RGB */
        pwm_off();
        rgb_led(0,0,0);
        return;
    }
}
