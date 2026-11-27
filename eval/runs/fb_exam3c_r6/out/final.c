/* answer.c –  Safe Cracker –  完整實作（修正使用者回報的問題） */
#include "exam.h"
#include "assets/safe_logo.h"

/* ----------  state machine ---------- */
enum {
    ST_INIT,      /* 開機畫面 */
    ST_PLAY,      /* 遊戲中 */
    ST_WIN,       /* 勝利畫面 */
    ST_LOSE       /* 失敗畫面 */
};

static int state;          /* current state */
static int codes[3];       /* 3‑digit codes (0‑99) */
static int cur_code;       /* index of the code currently being solved (0‑2) */
static int remaining;      /* remaining seconds (0‑60) */

/* ----------  timers & flags ---------- */
static uint32_t t_sec;          /* 1 s countdown */
static uint32_t t_lock;         /* 1 s lock‑wait */
static uint32_t t_hint;         /* 2 s hint display */
static uint32_t t_alarm;        /* 1 s alarm display */
static uint32_t t_alarm_check;  /* 200 ms alarm check */
static int lock_active;         /* 1 = waiting for 1 s lock */
static int hint_active;         /* 1 = hint shown */
static int alarm_active;        /* 1 = alarm shown */
static int prev_D;             /* previous D for alarm detection */

/* ----------  helper functions for state transitions ---------- */
static void enter_init(void)
{
    state = ST_INIT;
    cur_code = 0;
    remaining = 60;
    seg_clear();
    led_mask(0);
    timer_reset(&t_sec);
    timer_reset(&t_lock);
    timer_reset(&t_hint);
    timer_reset(&t_alarm);
    timer_reset(&t_alarm_check);
    lock_active = 0;
    hint_active = 0;
    alarm_active = 0;
    prev_D = vr_map(0, 99);   /* init prev_D */
}

static void enter_play(void)
{
    state = ST_PLAY;
    cur_code = 0;
    remaining = 60;
    seg_show(remaining);
    led_count(0);
    timer_reset(&t_sec);
    timer_reset(&t_lock);
    timer_reset(&t_hint);
    timer_reset(&t_alarm);
    timer_reset(&t_alarm_check);
    lock_active = 0;
    hint_active = 0;
    alarm_active = 0;
    prev_D = vr_map(0, 99);
}

static void enter_win(void)
{
    state = ST_WIN;
    seg_show(remaining);          /* keep the last remaining value */
    /* LED stays as it was */
}

static void enter_lose(void)
{
    state = ST_LOSE;
    seg_show(remaining);          /* keep the last remaining value */
    /* LED stays as it was */
}

/* ----------  public API required by the framework ---------- */
void app_init(void)
{
    enter_init();
}

void app_key(int k)
{
    /* start game from the initial screen */
    if (state == ST_INIT && k >= KEY_1 && k <= KEY_9) {
        /* R1.6：產生 3 個 0‑99 密碼 */
        srand(now_ms());
        for (int i = 0; i < 3; ++i) codes[i] = rand() % 100;
        enter_play();
        return;
    }

    /* restart from win/lose screens */
    if ((state == ST_WIN || state == ST_LOSE) && k >= KEY_1 && k <= KEY_9) {
        enter_init();
        return;
    }

    /* in‑game restart (from the play screen) – not required by the spec
     * but kept for completeness */
    if (state == ST_PLAY && k >= KEY_1 && k <= KEY_9) {
        enter_init();
        return;
    }
}

void app_pb15(void)
{
    /* PB15 triggers hint */
    if (state != ST_PLAY) return;
    hint_active = 1;
    t_hint = game_ms();          /* start hint timer */
    /* deduct 5 seconds, not below 0 */
    if (remaining >= 5) remaining -= 5; else remaining = 0;
    /* show hint text immediately – stored in hint_active flag */
}

/* ----------  app_tick ---------- */
void app_tick(void)
{
    if (state != ST_PLAY) return;

    /* 1 s countdown */
    if (every(&t_sec, 1000)) {
        if (remaining > 0) remaining--;
        if (remaining == 0) {
            enter_lose();
            return;
        }
    }

    /* PWM tone based on distance */
    int D = vr_map(0, 99);
    int N = codes[cur_code];
    int dist = abs(D - N);
    int freq = 1500 - 12 * dist;
    if (freq < 0) freq = 0;
    pwm_tone(freq);

    /* lock detection: wait 1 s when D==N */
    if (D == N) {
        if (!lock_active) {
            lock_active = 1;
            t_lock = game_ms();
        } else if (game_ms() - t_lock >= 1000) {
            /* unlock */
            led_count(cur_code + 1);
            cur_code++;
            if (cur_code >= 3) {
                enter_win();
                return;
            }
            /* reset lock timer for next code */
            lock_active = 0;
            t_lock = game_ms();
        }
    } else {
        /* reset lock if moved away */
        lock_active = 0;
    }

    /* hint timer: hide after 2 s */
    if (hint_active && game_ms() - t_hint >= 2000) {
        hint_active = 0;
    }

    /* alarm detection every 200 ms */
    if (!alarm_active && every(&t_alarm_check, 200)) {
        int new_D = vr_map(0, 99);
        if (abs(new_D - prev_D) >= 30) {
            alarm_active = 1;
            t_alarm = game_ms();
            rgb_led(1, 0, 0);
            if (remaining >= 5) remaining -= 5; else remaining = 0;
        }
        prev_D = new_D;
    }

    /* alarm timer: hide after 1 s */
    if (alarm_active && game_ms() - t_alarm >= 1000) {
        alarm_active = 0;
        rgb_led(0, 0, 0);
    }
}

/* ----------  app_draw ---------- */
void app_draw(void)
{
    /* draw the safe logo on the init screen */
    if (state == ST_INIT) {
        draw_bitmap(0, 0, &img_safe_logo);
        print_line(2, "Safe Cracker");
        print_line(3, "Press any key");
        return;
    }

    /* game screen drawing */
    if (state == ST_PLAY) {
        /* Dial line */
        char buf[24];
        int dial = vr_map(0, 99);
        sprintf(buf, "Dial:%02d", dial);
        print_line(0, buf);

        /* Code line */
        sprintf(buf, "Code:");
        for (int i = 0; i < 3; ++i) {
            if (i < cur_code) {
                char tmp[4];
                sprintf(tmp, "%02d", codes[i]);
                strcat(buf, tmp);
            } else {
                strcat(buf, "--");
            }
            if (i < 2) strcat(buf, " ");
        }
        print_line(1, buf);

        /* Hint / Alarm line handled by flags */
        if (alarm_active) {
            print_line(2, "ALARM!");
        } else if (hint_active) {
            int N = codes[cur_code];
            sprintf(buf, "Hint:%d?", N / 10);
            print_line(2, buf);
        } else {
            print_line(2, "");   /* clear line 2 */
        }

        /* progress bar */
        int dist = abs(dial - codes[cur_code]);
        int bar_w = 128 - 4 * dist;
        if (bar_w > 0) {
            fill_rect(0, 60, bar_w, 4, 1);
        }

        /* LED count */
        led_count(cur_code);

        /* Seven‑segment flashing when remaining ≤10 */
        if (remaining <= 10) {
            if (blink(500)) seg_show(remaining);
            else seg_clear();
        } else {
            seg_show(remaining);
        }
    }

    /* win / lose screens */
    if (state == ST_WIN) {
        print_line(1, "Unlocked!");
        char buf[24];
        sprintf(buf, "Time left:%d", remaining);
        draw_text_small(0, 48, buf);
        seg_show(remaining);
    }
    if (state == ST_LOSE) {
        print_line(1, "Caught!");
        char buf[24];
        sprintf(buf, "Code:%02d %02d %02d",
                codes[0], codes[1], codes[2]);
        draw_text_small(0, 48, buf);
        seg_show(remaining);
    }
}
