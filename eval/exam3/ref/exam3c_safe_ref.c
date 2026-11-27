/* 參考解：第三次上機考模擬題 C【Safe Cracker】 */
#include "exam.h"
#include "assets/safe_logo.h"

enum { ST_BOOT, ST_PLAY, ST_WIN, ST_LOSE };
static int state, code[3], solved, left_s, dial, last_sample, alarm_on, hint_on;
static uint32_t t_sec, t_sample, t_same, t_alarm, t_hint;
static const int WIN[] = {784, 150, 988, 150, 1175, 150, 1568, 150};

void app_init(void) { state = ST_BOOT; seg_clear(); led_mask(0); rgb_led(0, 0, 0); pwm_off(); }
static void finish(int win)
{
    state = win ? ST_WIN : ST_LOSE; pwm_off(); rgb_led(0, 0, 0); alarm_on = hint_on = 0;
    seg_show(left_s);
    if (win) melody_play(WIN, 4, 20);
}
void app_key(int k)
{
    (void)k;
    if (state == ST_BOOT) {
        int i; srand(now_ms());
        for (i = 0; i < 3; i++) code[i] = rand() % 100;
        solved = 0; left_s = 60; alarm_on = hint_on = 0;
        dial = vr_map(0, 99); last_sample = dial;
        timer_reset(&t_sec); timer_reset(&t_sample); t_same = game_ms();
        seg_show(60); led_count(0); state = ST_PLAY; return;
    }
    if (state == ST_WIN || state == ST_LOSE) { melody_stop(); app_init(); }
}
static void lose_time(int s) { left_s -= s; if (left_s < 0) left_s = 0; }
void app_pb15(void)
{
    if (state != ST_PLAY) return;
    lose_time(5); hint_on = 1; t_hint = game_ms();
}
void app_tick(void)
{
    int dist;
    if (state != ST_PLAY) return;
    dial = vr_map(0, 99);
    if (every(&t_sec, 1000)) lose_time(1);
    if (every(&t_sample, 200)) {
        if (!alarm_on && iabs(dial - last_sample) >= 30) { alarm_on = 1; t_alarm = game_ms(); rgb_led(1, 0, 0); lose_time(5); }
        last_sample = dial;
    }
    if (alarm_on && since(t_alarm) >= 1000) { alarm_on = 0; rgb_led(0, 0, 0); }
    if (hint_on && since(t_hint) >= 2000) hint_on = 0;
    if (left_s <= 0) { left_s = 0; finish(0); return; }
    if (dial != code[solved]) t_same = game_ms();
    else if (since(t_same) >= 1000) {
        solved++; led_count(solved); t_same = game_ms();
        if (solved == 3) { finish(1); return; }
    }
    dist = iabs(dial - code[solved]);
    pwm_tone(1500 - 12 * dist);
    if (left_s <= 10 && !blink(500)) seg_clear(); else seg_show(left_s);
}
void app_draw(void)
{
    char buf[32]; int i, w;
    if (state == ST_BOOT) {
        draw_bitmap(0, 0, &img_safe_logo);
        print_line(2, "Safe Cracker");
        print_line(3, "Press any key");
        return;
    }
    if (state == ST_WIN) {
        print_line(1, "Unlocked!");
        sprintf(buf, "Time left:%d", left_s); draw_text5x7(0, 48, buf);
        return;
    }
    if (state == ST_LOSE) {
        print_line(1, "Caught!");
        sprintf(buf, "Code:%02d %02d %02d", code[0], code[1], code[2]); draw_text5x7(0, 48, buf);
        return;
    }
    sprintf(buf, "Dial:%02d", dial); print_line(0, buf);
    strcpy(buf, "Code:");
    for (i = 0; i < 3; i++) {
        char p[4];
        if (i < solved) sprintf(p, "%02d", code[i]); else strcpy(p, "--");
        strcat(buf, p); if (i < 2) strcat(buf, " ");
    }
    print_line(1, buf);
    if (alarm_on) print_line(2, "ALARM!");
    else if (hint_on) { sprintf(buf, "Hint:%d?", code[solved] / 10); print_line(2, buf); }
    w = 128 - 4 * iabs(dial - code[solved]);
    if (w > 0) fill_rect(0, 60, w, 4, 1);
}
