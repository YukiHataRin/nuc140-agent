/* answer.c – Safe Cracker – P1 + P2 + P3 + P4 + P5 + P6 + R7.1 implementation (R1.1‑R6.5 + R7.1) */
#include "exam.h"
#include "assets/safe_logo.h"

/* ---------- state ---------- */
enum { ST_READY, ST_PLAY, ST_WIN, ST_LOSE };
static int state;

/* ---------- game data ---------- */
static int code[3];          /* 3‑digit codes 0‑99 */
static int code_idx;         /* next code to solve (also solved count) */
static int remaining_sec;    /* countdown from 60 */
static uint32_t t_sec;       /* 1‑s timer */

/* ---------- match timer ---------- */
static uint32_t t_match;     /* 1‑s timer for matching */
static int match_started;    /* 1 = waiting for 1 s match */

/* ---------- hint / alarm ---------- */
static ExTimed t_hint;       /* hint timer 2000 ms */
static ExTimed t_alarm;      /* alarm timer 1000 ms */
static int hint_active;      /* 1 = hint showing */
static int alarm_active;     /* 1 = alarm showing */
static int last_d;          /* last sampled dial value for alarm detection */
static uint32_t t_sample;    /* 200 ms sample timer */

/* ---------- win music ---------- */
static int win_music_played; /* 0 = not yet played */

/* ---------- helpers ---------- */
static void enter_ready(void)
{
    state = ST_READY;
    seg_clear();          /* R1.4 */
    led_mask(0);          /* R1.5 */
    timer_reset(&t_sec);
    remaining_sec = 60;
    pwm_off();            /* R3.3: stop any sound when ready */
    hint_active = 0;
    alarm_active = 0;
    timed_stop(&t_hint);
    timed_stop(&t_alarm);
    timer_reset(&t_sample);
    last_d = vr_map(0, 99);
    win_music_played = 0;
}

static void enter_play(void)
{
    state = ST_PLAY;
    seg_clear();          /* keep seg off until countdown starts */
    led_mask(0);
    timer_reset(&t_sec);
    remaining_sec = 60;
    pwm_off();            /* R3.3: stop any sound when play starts */
    match_started = 0;    /* R4.1 */
    hint_active = 0;
    alarm_active = 0;
    timed_stop(&t_hint);
    timed_stop(&t_alarm);
    timer_reset(&t_sample);
    last_d = vr_map(0, 99);
    win_music_played = 0;
}

static void enter_win(void)
{
    state = ST_WIN;
    pwm_off();            /* R3.3: stop any sound when win */
    seg_show(remaining_sec); /* keep final time on seg */
    led_count(3);         /* R4.3: all 3 LEDs on */
    hint_active = 0;
    alarm_active = 0;
    timed_stop(&t_hint);
    timed_stop(&t_alarm);
    rgb_led(0, 0, 0);     /* turn off RGB */
    win_music_played = 0;  /* allow music to play once */
}

static void enter_lose(void)
{
    state = ST_LOSE;
    pwm_off();            /* R3.3: stop any sound when lose */
    seg_show(remaining_sec); /* keep final time on seg */
    led_count(code_idx);  /* LED stays as solved count */
    hint_active = 0;
    alarm_active = 0;
    timed_stop(&t_hint);
    timed_stop(&t_alarm);
    rgb_led(0, 0, 0);     /* turn off RGB */
}

/* ---------- API ---------- */
void app_init(void)
{
    enter_ready();        /* R1.1‑R1.5 */
}

void app_key(int k)
{
    if (state == ST_READY && k >= 1 && k <= 9) {   /* R1.6 */
        srand(now_ms());                          /* seed with time */
        for (int i = 0; i < 3; ++i) code[i] = rand() % 100;
        code_idx = 0;
        enter_play();                             /* R1.7 */
        return;
    }
    if ((state == ST_WIN || state == ST_LOSE) && k >= 1 && k <= 9) {    /* R6.1‑R6.4 restart */
        enter_ready();
        return;
    }
    /* other keys ignored in this phase */
}

void app_pb15(void) /* R5.1‑R5.2 */
{
    if (state != ST_PLAY) return;
    /* PB15 gives hint */
    if (!alarm_active) { /* hint suppressed during alarm */
        remaining_sec = remaining_sec > 5 ? remaining_sec - 5 : 0; /* R5.2 */
        hint_active = 1;
        timed_start(&t_hint, 2000); /* R5.1 */
    }
}

void app_tick(void)
{
    if (state == ST_PLAY) {
        /* countdown – will be used in later phases */
        if (every(&t_sec, 1000)) {                /* R2.5 */
            if (remaining_sec > 0) remaining_sec--;
            /* seg_show handled below with blinking logic */
        }

        /* ---------- R3.1‑R3.3 ---------- */
        int dial = vr_map(0, 99);                 /* VR1 0~99 */
        int dist = abs(dial - code[code_idx]);     /* distance to current code */
        int freq = 1500 - 12 * dist;              /* R3.1 */
        if (freq < 312) freq = 312;               /* clamp to min 312 Hz */
        pwm_tone(freq);                           /* R3.3: continuous tone */

        /* ---------- R4.1‑R4.4 ---------- */
        if (dist == 0) {                          /* R4.1 */
            if (!match_started) {                 /* start 1‑s timer */
                timer_reset(&t_match);
                match_started = 1;
            }
        } else {                                  /* reset if not matching */
            match_started = 0;
        }
        if (match_started && every(&t_match, 1000)) { /* 1 s matched */
            code_idx++;                           /* R4.4 */
            match_started = 0;                    /* reset for next code */
            if (code_idx >= 3) {                  /* R4.5 */
                enter_win();
            }
        }

        /* ---------- R5.3‑R5.5 ---------- */
        /* 200 ms sample for alarm detection */
        if (every_real(&t_sample, 200)) {
            int d = vr_map(0, 99);
            if (!alarm_active && abs(d - last_d) >= 30) {
                alarm_active = 1;
                remaining_sec = remaining_sec > 5 ? remaining_sec - 5 : 0; /* R5.5 */
                timed_start(&t_alarm, 1000); /* R5.4 */
                rgb_led(1, 0, 0);           /* red LED on */
            }
            last_d = d;
        }

        /* Handle hint timer expiry */
        if (hint_active && !timed_on(&t_hint)) hint_active = 0;

        /* Handle alarm timer expiry */
        if (alarm_active && !timed_on(&t_alarm)) {
            alarm_active = 0;
            rgb_led(0, 0, 0);           /* turn off red LED */
        }

        /* Check for time out */
        if (remaining_sec == 0) {
            enter_lose();
        }

        /* ---------- R7.1 ---------- */
        /* Seven‑segment blinking when remaining_sec ≤ 10 */
        if (remaining_sec <= 10) {
            if (blink(500)) {
                seg_show(remaining_sec);
            } else {
                seg_clear();
            }
        } else {
            seg_show(remaining_sec);
        }
    } else if (state == ST_WIN && !win_music_played) {
        /* play win music once */
        static const int notes[] = {784, 988, 1175, 1568};
        melody_play(notes, 4, 20);
        win_music_played = 1;
    }
}

void app_draw(void)
{
    if (state == ST_READY) {                     /* R1.1‑R1.3 */
        draw_bitmap(0, 0, &img_safe_logo);       /* safe_logo 128×24 */
        print_line(2, "Safe Cracker");
        print_line(3, "Press any key");
        /* seg_clear() and led_mask(0) already done in enter_ready() */
    } else if (state == ST_PLAY) {
        /* R2.1: Dial:NN from VR1 */
        int dial = vr_map(0, 99);                /* VR1 0~99 */
        char buf[24];
        sprintf(buf, "Dial:%02d", dial);
        print_line(0, buf);

        /* R2.2: Code:XX XX XX with solved/unsolved */
        buf[0] = '\0';
        strcat(buf, "Code:");
        for (int i = 0; i < 3; ++i) {
            if (i < code_idx) {
                char tmp[8];
                sprintf(tmp, " %02d", code[i]);
                strcat(buf, tmp);
            } else {
                strcat(buf, " --");
            }
        }
        print_line(1, buf);

        /* R2.3: seven‑segment shows remaining seconds (right‑aligned) */
        /* handled in app_tick with blinking logic */

        /* R2.4: LED shows number of solved codes */
        led_count(code_idx);

        /* ---------- R3.2: draw bar ---------- */
        int dist = abs(dial - code[code_idx]);     /* distance to current code */
        int width = 128 - 4 * dist;               /* R3.2 */
        if (width > 0) {
            fill_rect(0, 60, width, 4, 1);         /* y=60‑63 */
        }

        /* ---------- R5.1‑R5.4: hint / alarm display ---------- */
        if (alarm_active && timed_on(&t_alarm)) {
            print_line(2, "ALARM!");              /* R5.4 */
        } else if (hint_active && timed_on(&t_hint)) {
            int tens = code[code_idx] / 10;        /* tens digit of current code */
            char hint[16];
            sprintf(hint, "Hint:%d?", tens);      /* R5.1 */
            print_line(2, hint);
        } else {
            print_line(2, "");                    /* clear line 2 */
        }
    } else if (state == ST_WIN) {
        /* Victory screen – minimal implementation for P4 */
        print_line(1, "Unlocked!");
        /* small text: Time left:SS */
        char buf[24];
        sprintf(buf, "Time left:%02d", remaining_sec);
        draw_text_small(0, 48, buf);
        /* seg_show already set in enter_win() */
    } else if (state == ST_LOSE) {
        /* Failure screen */
        print_line(1, "Caught!");
        /* small text: Code:AA BB CC */
        char buf[24];
        sprintf(buf, "Code:%02d %02d %02d", code[0], code[1], code[2]);
        draw_text_small(0, 48, buf);
        /* seg_show already set in enter_lose() */
    }
}
