/* 參考解：第三次上機考模擬題 B【Piano Hero】 */
#include "exam.h"
#include "assets/piano_logo.h"

enum { ST_BOOT, ST_PLAY, ST_RESULT, ST_FAIL };
#define MAXN 16
static int state, speed, score, combo, maxcombo, hp, spawned, fever, held_key;
static int nl[MAXN], ny[MAXN], non[MAXN];
static uint32_t t_spawn, t_fall, t_fever;
static const int HZ[8] = {0, 523, 587, 659, 698, 784, 880, 988};
static const int WIN[] = {523, 150, 659, 150, 784, 150, 1046, 150};

static int active(void) { int i, n = 0; for (i = 0; i < MAXN; i++) n += non[i]; return n; }
void app_init(void) { state = ST_BOOT; seg_clear(); led_mask(0); rgb_led(0, 0, 0); }
static void end_game(int ok)
{
    state = ok ? ST_RESULT : ST_FAIL; pwm_off(); held_key = 0; fever = 0; rgb_led(0, 0, 0);
    if (ok) melody_play(WIN, 4, 20);
}
void app_key(int k)
{
    int i, best = -1;
    if (state == ST_BOOT) {
        if (k != 9) return;
        srand(now_ms()); speed = vr_map(1, 5);
        score = combo = maxcombo = spawned = fever = 0; hp = 4;
        for (i = 0; i < MAXN; i++) non[i] = 0;
        timer_reset(&t_spawn); timer_reset(&t_fall);
        seg_show(0); led_count(4); state = ST_PLAY; return;
    }
    if (state != ST_PLAY) { if (k == 9) { melody_stop(); app_init(); } return; }
    if (k < 1 || k > 7) return;
    pwm_tone(HZ[k]); held_key = k;
    for (i = 0; i < MAXN; i++) if (non[i] && nl[i] == k - 1 && (best < 0 || ny[i] > ny[best])) best = i;
    if (best >= 0 && ny[best] + 3 >= 52 && ny[best] + 3 <= 60) {
        int pts = (ny[best] + 3 >= 55 && ny[best] + 3 <= 57) ? 20 : 10;
        if (fever) pts *= 2;
        non[best] = 0; score += pts; combo++; if (combo > maxcombo) maxcombo = combo;
        seg_show(score);
        if (combo % 10 == 0) { fever = 1; t_fever = game_ms(); rgb_led(0, 1, 0); }
    }
}
void app_tick(void)
{
    int i;
    if (state != ST_PLAY) return;
    if (held_key && !key_held(held_key)) { pwm_off(); held_key = 0; }
    if (fever && since(t_fever) >= 5000) { fever = 0; rgb_led(0, 0, 0); }
    if (spawned < 30 && every(&t_spawn, 800)) {
        for (i = 0; i < MAXN; i++) if (!non[i]) { non[i] = 1; nl[i] = rand() % 7; ny[i] = 8; spawned++; break; }
    }
    if (every(&t_fall, (uint32_t)(60 - 10 * speed))) {
        for (i = 0; i < MAXN; i++) if (non[i]) {
            ny[i]++;
            if (ny[i] > 60) {
                non[i] = 0; hp--; combo = 0; led_count(hp);
                if (hp <= 0) { end_game(0); return; }
            }
        }
    }
    if (spawned >= 30 && active() == 0) end_game(1);
}
void app_draw(void)
{
    char buf[24]; int i;
    if (state == ST_BOOT) {
        draw_bitmap(0, 0, &img_piano_logo);
        print_line(2, "Piano Hero");
        sprintf(buf, "Speed:%d", vr_map(1, 5)); print_line(3, buf);
        return;
    }
    if (state != ST_PLAY) {
        print_line(1, state == ST_RESULT ? "Result" : "Failed");
        sprintf(buf, "Score:%d", score); draw_text5x7(0, 48, buf);
        sprintf(buf, "MaxCombo:%d", maxcombo); draw_text5x7(0, 56, buf);
        return;
    }
    sprintf(buf, "Combo:%d", combo); draw_text5x7(0, 0, buf);
    if (fever) draw_text5x7(98, 0, "FEVER");
    draw_line(0, 56, 127, 56, 1);
    for (i = 0; i < MAXN; i++) if (non[i]) fill_rect(1 + 18 * nl[i], ny[i], 16, 4, 1);
}
