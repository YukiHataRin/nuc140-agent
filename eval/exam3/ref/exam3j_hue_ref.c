/* 第三次上機考模擬題 J【Hue Master】參考解 */
#include "exam.h"
enum { S_TITLE, S_WATCH, S_DARK, S_ADJ, S_SHOW, S_OVER };
static const int hues[6] = {0, 60, 120, 180, 240, 300};
static const int tone_of[4] = {262, 784, 1047, 1568};
static int state, round_no, target, total, best, diff, got, last_beep_slot;
static uint32_t t_phase;

static int hue_diff(int a, int b) { int d = a - b; if (d < 0) d = -d; d %= 360; return d > 180 ? 360 - d : d; }
void app_init(void) { best = eeprom_read_int(0, 0); state = S_TITLE; led_mask(0); }
static void new_round(void) { target = hues[rand_int(0, 5)]; state = S_WATCH; t_phase = now_ms(); led_count(4 - round_no); }
static void lock(void)
{
    diff = hue_diff(vr_hue(), target);
    got = diff <= 15 ? 3 : diff <= 30 ? 2 : diff <= 60 ? 1 : 0;
    total += got; pwm_beep(tone_of[got], 200);
    state = S_SHOW; t_phase = now_ms(); rgb_pwm(0, 0, 0);
}
void app_key(int k)
{
    if (k != 5) return;
    if (state == S_TITLE) { round_no = 0; total = 0; new_round(); }
    else if (state == S_ADJ) lock();
    else if (state == S_OVER) { state = S_TITLE; led_mask(0); }
}
void app_tick(void)
{
    uint32_t el = now_ms() - t_phase;
    if (state == S_TITLE) { rgb_hue(vr_hue()); return; }
    if (state == S_WATCH) {
        int v = el < 1000 ? (int)(el * 255 / 1000) : (int)((2000 - el) * 255 / 1000);
        rgb_hsv(target, 255, v < 0 ? 0 : v);
        if (el >= 2000) { state = S_DARK; t_phase = now_ms(); rgb_pwm(0, 0, 0); }
    } else if (state == S_DARK) {
        if (el >= 500) { state = S_ADJ; t_phase = now_ms(); last_beep_slot = -1; }
    } else if (state == S_ADJ) {
        rgb_hue(vr_hue());
        if (el >= 4000 && el < 5000) { int slot = (int)((el - 4000) / 200); if (slot != last_beep_slot) { last_beep_slot = slot; pwm_beep(2000, 50); } }
        if (el >= 5000) lock();
    } else if (state == S_SHOW) {
        if (el >= 1500) {
            round_no++;
            if (round_no >= 4) { state = S_OVER; led_mask(0); rgb_pwm_off(); if (total > best) { best = total; eeprom_write_int(0, best); } }
            else new_round();
        }
    }
}
void app_draw(void)
{
    char b[24];
    if (state == S_TITLE) { print_line(0, "Hue Master"); print_line(2, "Press 5"); seg_show(best); return; }
    if (state == S_OVER) { print_line(0, "Game Over"); sprintf(b, "Total:%d", total); print_line(2, b); seg_show(total); return; }
    if (state == S_WATCH) print_line(1, "Watch");
    if (state == S_ADJ) { print_line(1, "Turn & Press 5"); seg_show((int)((5000 - (now_ms() - t_phase) + 999) / 1000)); return; }
    if (state == S_SHOW) { sprintf(b, "Diff:%d", diff); print_line(1, b); sprintf(b, "+%d", got); print_line(2, b); }
    seg_show(total);
}
