/* 第三次上機考模擬題 I【Code Duel】參考解 */
#include "exam.h"
enum { S_TITLE, S_PLAY, S_WIN, S_LOSE };
static int state, limit_s, tries, best, opp_a;
static char sec[5], sent[5], res[5];
static ExDigits in;
static ExTextLog hist;
static ExCountdown turn;
static uint32_t t_blink, t_tick;
static int blink_on, last_left;
static const int doremi[] = {523, 659, 784};

void app_init(void)
{
    uart_begin(0, 115200);
    best = eeprom_read_int(0, 0);
    sound_use_pwm(1);
    state = S_TITLE; led_mask(0);
}
static void new_turn(void) { cd_start(&turn, (uint32_t)limit_s * 1000u); digits_clear(&in); last_left = limit_s; blink_on = 1; }
static void start_game(void)
{
    limit_s = 10 * (vr_zone(3) + 1);
    ab_secret(sec, 4); digits_init(&in, 4, 1); textlog_clear(&hist);
    tries = 0; opp_a = 0; sent[0] = 0; led_mask(0);
    new_turn(); state = S_PLAY;
}
static void finish(int win)
{
    state = win ? S_WIN : S_LOSE; led_mask(0);
    if (win) { melody_notes(doremi, 3, 150, 20); if (best == 0 || tries < best) { best = tries; eeprom_write_int(0, best); } }
    else pwm_beep(200, 500);
}
void app_key(int k) { if (state == S_PLAY) digits_key(&in, k); }
void app_pb15(void)
{
    if (state == S_TITLE) { start_game(); return; }
    if (state == S_WIN || state == S_LOSE) { state = S_TITLE; led_mask(0); return; }
    if (!digits_full(&in)) return;
    uart_print(in.s); strcpy(sent, in.s); tries++;
    pwm_beep(1000, 30);
    new_turn();
}
void app_tick(void)
{
    char rx[5], t[24]; int a, b, left;
    if (state != S_PLAY) return;
    while (state == S_PLAY && uart_read_frame(rx, 4)) {
        if (rx[1] == 'A') {
            a = rx[0] - '0';
            if (sent[0]) { sprintf(t, "%s %s", sent, rx); textlog_add(&hist, t); }
            if (rx[0] == '4') { finish(1); return; }
            pwm_beep(400 + 200 * a, 100);
        } else if (str_digits_unique(rx, 4)) {
            ab_score(sec, rx, &a, &b);
            sprintf(t, "%dA%dB", a, b); uart_print(t);
            opp_a = a; led_count(a);
            if (a == 4) { finish(0); return; }
        }
    }
    if (cd_done(&turn)) { tries++; pwm_beep(200, 300); new_turn(); }
    left = cd_left_s(&turn);
    if (left <= 5) {
        if (every(&t_blink, 250)) blink_on = !blink_on;
        if (left != last_left) { last_left = left; pwm_beep(2000, 30); }
    } else { blink_on = 1; last_left = left; }
}
void app_draw(void)
{
    char b[24];
    if (state == S_TITLE) {
        print_line(0, "Code Duel");
        sprintf(b, "Time:%d", 10 * (vr_zone(3) + 1)); print_line(2, b);
        if (best) seg_show(best); else seg_text("----");
        return;
    }
    if (state != S_PLAY) {
        print_line(0, state == S_WIN ? "WIN" : "LOSE");
        sprintf(b, "Tries:%d", tries); print_line(2, b);
        seg_show(tries);
        return;
    }
    textlog_draw(&hist, 0, 0, 3, 0);
    draw_text5x7(104, 0, sec);
    sprintf(b, "Input:%s", in.s); print_line(3, b);
    if (blink_on) seg_show(cd_left_s(&turn)); else seg_clear();
}
