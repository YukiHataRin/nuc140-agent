#include "exam.h"
#include "assets/safe_logo.h"

enum { ST_BOOT, ST_GAME, ST_WIN, ST_LOSE };
static int state = ST_BOOT;
static int passwords[3];
static int solved_count = 0;
static int remaining_time = 60;
static int current_pw_idx = 0;
static uint32_t match_start = 0;
static uint32_t hint_timer = 0;
static uint32_t alarm_timer = 0;
static int last_dial = -1;
static const int win_melody[] = {784, 988, 1175, 1568};
static int melody_played = 0;

void app_init(void) {
    state = ST_BOOT;
    seg_clear();
    led_count(0);
    hint_timer = 0;
    alarm_timer = 0;
    last_dial = -1;
    melody_played = 0;
}

void app_key(int k) {
    if (state == ST_BOOT) {
        srand(k); /* R1.3 */
        for (int i = 0; i < 3; i++) passwords[i] = rand() % 100;
        solved_count = 0;
        remaining_time = 60;
        current_pw_idx = 0;
        match_start = 0;
        hint_timer = 0;
        alarm_timer = 0;
        melody_played = 0;
        state = ST_GAME;
        return;
    }
    if (state == ST_WIN || state == ST_LOSE) {
        seg_clear();
        led_count(0);
        pwm_off();
        rgb_led(0, 0, 0);
        melody_stop();
        hint_timer = 0;
        alarm_timer = 0;
        melody_played = 0;
        state = ST_BOOT;
        return;
    }
}

void app_pb15(void) {
    if (state == ST_GAME) {
        if (remaining_time >= 5) remaining_time -= 5;
        else remaining_time = 0;
        hint_timer = game_ms() + 2000; /* R5.1 */
    }
}

void app_tick(void) {
    if (state == ST_GAME) {
        /* R2.2 倒數計時 */
        static uint32_t t_sec;
        if (every(&t_sec, 1000)) {
            if (remaining_time > 0) remaining_time--;
            if (remaining_time == 0) {
                state = ST_LOSE;
                pwm_off();
                rgb_led(0, 0, 0);
                hint_timer = 0;
                alarm_timer = 0;
            }
        }

        int d = vr_map(0, 99);
        int target = passwords[current_pw_idx];

        /* R4.1 匹配計時 */
        if (d == target) {
            if (match_start == 0) match_start = game_ms();
            if (since(match_start) >= 1000) {
                solved_count++;
                current_pw_idx++;
                match_start = 0;
                if (solved_count >= 3) {
                    state = ST_WIN;
                    pwm_off();
                    rgb_led(0, 0, 0);
                    hint_timer = 0;
                    alarm_timer = 0;
                    melody_played = 0;
                }
            }
        } else {
            match_start = 0;
        }

        /* R5.2 警報取樣 */
        static uint32_t t_alarm_sample;
        if (every(&t_alarm_sample, 200)) {
            if (alarm_timer == 0) {
                int diff = d - last_dial;
                if (diff < 0) diff = -diff;
                if (diff >= 30) {
                    alarm_timer = game_ms() + 1000;
                    if (remaining_time >= 5) remaining_time -= 5;
                    else remaining_time = 0;
                    rgb_led(1, 0, 0);
                }
            }
            last_dial = d;
        }

        /* R5.3 警報計時 */
        if (alarm_timer > 0 && game_ms() >= alarm_timer) {
            alarm_timer = 0;
            rgb_led(0, 0, 0);
        }
    }
    else if (state == ST_WIN) {
        if (!melody_played) {
            melody_notes(win_melody, 4, 150, 20);
            melody_played = 1;
        }
    }
}

void app_draw(void) {
    char buf[32];
    if (state == ST_BOOT) {
        draw_bitmap(0, 0, &img_safe_logo); /* R1.1 */
        print_line(2, "Safe Cracker");     /* R1.2 */
        print_line(3, "Press any key");     /* R1.2 */
        seg_clear();                        /* R1.2 */
        led_count(0);                       /* R1.2 */
        return;
    }
    if (state == ST_GAME) {
        int d = vr_map(0, 99);
        sprintf(buf, "Dial:%02d", d);
        print_line(0, buf);                 /* R2.1 */

        sprintf(buf, "Code:");
        for (int i = 0; i < 3; i++) {
            if (i < solved_count) {
                sprintf(buf + strlen(buf), "%02d ", passwords[i]);
            } else {
                sprintf(buf + strlen(buf), "-- ");
            }
        }
        print_line(1, buf);                 /* R2.3 */

        if (alarm_timer > 0) {
            print_line(2, "ALARM!");
        } else if (hint_timer > 0 && game_ms() < hint_timer) {
            int tens = passwords[current_pw_idx] / 10;
            sprintf(buf, "Hint:%d?", tens);
            print_line(2, buf);
        } else {
            print_line(2, "               ");
        }

        int dist = d - passwords[current_pw_idx];
        if (dist < 0) dist = -dist;
        int bar_w = 128 - 4 * dist;
        if (bar_w < 0) bar_w = 0;
        fill_rect(0, 60, bar_w, 4, 1);      /* R3.2 */

        /* R7.1 七段閃爍 */
        if (remaining_time <= 10) {
            if (blink(1000)) seg_show(remaining_time);
            else seg_clear();
        } else {
            seg_show(remaining_time);
        }
        led_count(solved_count);            /* R2.4 */

        int freq = 1500 - 12 * dist;
        if (freq < 312) freq = 312;
        pwm_tone(freq);                     /* R3.1 */
        return;
    }
    if (state == ST_WIN) {
        fill_rect(0, 0, 128, 64, 0);
        print_line(1, "Unlocked!");         /* R6.1 */
        sprintf(buf, "Time left:%d", remaining_time);
        draw_text5x7(0, 48, buf);           /* R6.2 */
        seg_show(remaining_time);
        led_count(3);
        return;
    }
    if (state == ST_LOSE) {
        fill_rect(0, 0, 128, 64, 0);
        print_line(1, "Caught!");           /* R6.3 */
        sprintf(buf, "Code:%02d %02d %02d", passwords[0], passwords[1], passwords[2]);
        draw_text5x7(0, 48, buf);           /* R6.3 */
        seg_show(0);
        led_count(solved_count);
        return;
    }
}
