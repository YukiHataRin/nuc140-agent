#include "exam.h"
#include "assets/safe_logo.h"

enum { ST_BOOT, ST_PLAY, ST_WIN, ST_LOSE };
static int state;
static int passwords[3];
static int solved_count;
static int remaining_time;
static int current_pw_idx;
static uint32_t t_count;
static uint32_t t_match;
static uint32_t t_alarm;
static uint32_t t_hint;
static uint32_t t_sample;
static uint32_t t_blink;
static int last_d;
static int alarm_active;
static int hint_active;
static int alarm_triggered;

void app_init(void) {
    state = ST_BOOT;
}

void app_key(int k) {
    if (state == ST_BOOT) {
        srand(0); /* R1.3 */
        for (int i = 0; i < 3; i++) passwords[i] = rand() % 100;
        solved_count = 0;
        remaining_time = 60;
        current_pw_idx = 0;
        timer_reset(&t_count);
        timer_reset(&t_sample); /* R5.2 重置警報取樣計時器 */
        t_match = 0;
        t_alarm = 0;
        t_hint = 0;
        alarm_active = 0;
        hint_active = 0;
        alarm_triggered = 0;
        last_d = -1;
        state = ST_PLAY;
        return;
    }
    if (state == ST_WIN || state == ST_LOSE) {
        if (k >= 1 && k <= 9) {
            state = ST_BOOT;
            seg_clear();
            led_count(0);
            rgb_led(0, 0, 0);
            pwm_off();
            return;
        }
    }
}

void app_pb15(void) {
    if (state == ST_PLAY && remaining_time > 0) {
        remaining_time = (remaining_time >= 5) ? remaining_time - 5 : 0;
        hint_active = 1;
        t_hint = game_ms();
    }
}

void app_tick(void) {
    if (state == ST_PLAY) {
        int d = vr_map(0, 99);
        
        /* R2.2 Countdown */
        if (every(&t_count, 1000)) {
            if (remaining_time > 0) {
                remaining_time--;
                if (remaining_time == 0) {
                    state = ST_LOSE;
                    pwm_off();
                    rgb_led(0, 0, 0);
                    return;
                }
            }
        }

        /* R5.2 Alarm Sampling */
        if (every(&t_sample, 200)) {
            if (!alarm_active && remaining_time > 0) {
                if (last_d != -1 && abs(d - last_d) >= 30) {
                    alarm_active = 1;
                    t_alarm = game_ms();
                    alarm_triggered = 0;
                    hint_active = 0; /* R5.3 警報優先 */
                    remaining_time = (remaining_time >= 5) ? remaining_time - 5 : 0;
                }
                last_d = d;
            }
        }

        /* R5.3 Alarm Duration */
        if (alarm_active && since(t_alarm) >= 1000) {
            alarm_active = 0;
        }

        /* R5.1 Hint Duration */
        if (hint_active && since(t_hint) >= 2000) {
            hint_active = 0;
        }

        /* R4.1 Match Logic */
        if (remaining_time > 0 && current_pw_idx < 3) {
            int n = passwords[current_pw_idx];
            if (d == n) {
                if (t_match == 0) t_match = game_ms();
                else if (since(t_match) >= 1000) {
                    solved_count++;
                    current_pw_idx++;
                    t_match = 0;
                    if (solved_count == 3) {
                        state = ST_WIN;
                        pwm_off();
                        rgb_led(0, 0, 0);
                        static const int notes[] = {784, 988, 1175, 1568};
                        melody_notes(notes, 4, 150, 20);
                    }
                }
            } else {
                t_match = 0;
            }
        }
    }
}

void app_draw(void) {
    char buf[32];
    int d = vr_map(0, 99);
    int n = (state == ST_PLAY && current_pw_idx < 3) ? passwords[current_pw_idx] : -1;
    int dist = (state == ST_PLAY && current_pw_idx < 3) ? abs(d - n) : 100;
    
    if (state == ST_BOOT) {
        draw_bitmap(0, 0, &img_safe_logo); /* R1.1 */
        print_line(2, "Safe Cracker");     /* R1.2 */
        print_line(3, "Press any key");    /* R1.2 */
        seg_clear();                       /* R1.3 */
        led_count(0);                      /* R1.3 */
        return;
    }

    if (state == ST_PLAY) {
        /* R2.1 Dial */
        sprintf(buf, "Dial:%02d", d);
        print_line(0, buf);

        /* R2.3 Code */
        char code_str[20] = "Code:";
        for (int i = 0; i < 3; i++) {
            if (i > 0) strcat(code_str, " ");
            if (i < solved_count) {
                sprintf(code_str + strlen(code_str), "%02d", passwords[i]);
            } else {
                strcat(code_str, "--");
            }
        }
        print_line(1, code_str);

        /* R2.2 7-segment & R7.1 Blink */
        if (remaining_time <= 10) {
            if (blink(500)) seg_show(remaining_time);
            else seg_clear();
        } else {
            seg_show(remaining_time);
        }

        /* R2.4 LED */
        led_count(solved_count);

        /* R5.3 RGB */
        if (alarm_active) rgb_led(1, 0, 0);
        else rgb_led(0, 0, 0);

        /* R5.1/R5.3 Line 2 */
        if (alarm_active) {
            print_line(2, "ALARM!");
        } else if (hint_active) {
            sprintf(buf, "Hint:%d?", n / 10);
            print_line(2, buf);
        } else {
            print_line(2, "                "); /* Clear */
        }

        /* R3.2 Bar */
        int bar_w = 128 - 4 * dist;
        if (bar_w > 0) fill_rect(0, 60, bar_w, 4, 1);

        /* R3.1 PWM */
        int freq = 1500 - 12 * dist;
        if (freq < 100) freq = 100;
        pwm_tone(freq);
    }

    if (state == ST_WIN) {
        fill_rect(0, 0, 128, 64, 0); /* Clear */
        print_line(1, "Unlocked!");
        sprintf(buf, "Time left:%d", remaining_time);
        draw_text5x7(0, 48, buf);
        seg_show(remaining_time);
        led_count(3);
    }

    if (state == ST_LOSE) {
        fill_rect(0, 0, 128, 64, 0); /* Clear */
        print_line(1, "Caught!");
        char code_str[20] = "Code:";
        for (int i = 0; i < 3; i++) {
            if (i > 0) strcat(code_str, " ");
            sprintf(code_str + strlen(code_str), "%02d", passwords[i]);
        }
        draw_text5x7(0, 48, code_str);
        seg_show(0);
        led_count(solved_count);
    }
}
