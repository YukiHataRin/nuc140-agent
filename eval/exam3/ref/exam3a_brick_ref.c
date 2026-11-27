/* 參考解：第三次上機考模擬題 A【Brick Breaker】 */
#include "exam.h"
#include "assets/brick_logo.h"

enum { ST_BOOT, ST_PLAY, ST_WIN, ST_LOSE };
static int state;
static int alive[3][8], broken, score, lives;
static int padx, bx, by, dx, dy, waiting, paused;
static uint32_t t_ball, t_snd_off;
static int snd_on;
static const int ROW_PTS[3] = {30, 20, 10};
static const int ROW_HZ[3] = {1046, 784, 659};
static const int FUR[] = {1319, 200, 1245, 200, 1319, 200, 1245, 200, 1319, 200, 988, 200, 1175, 200, 1047, 200, 880, 200};

static void sfx(int hz, int ms) { pwm_tone(hz); snd_on = 1; t_snd_off = now_ms() + (uint32_t)ms; }
static void new_game(void)
{
    int r, c;
    for (r = 0; r < 3; r++) for (c = 0; c < 8; c++) alive[r][c] = 1;
    broken = 0; score = 0; lives = 3; waiting = 1; paused = 0;
    padx = vr_map(0, 112); bx = padx + 7; by = 58;
    game_pause(0); timer_reset(&t_ball);
    seg_show(0); led_count(3);
    state = ST_PLAY;
}
void app_init(void) { state = ST_BOOT; seg_clear(); led_mask(0); }
void app_key(int k)
{
    if (state == ST_BOOT) { srand(now_ms()); new_game(); return; }
    if (state == ST_WIN || state == ST_LOSE) { melody_stop(); pwm_off(); app_init(); return; }
    if (k == 5 && waiting && !paused) { waiting = 0; dx = 1; dy = -1; timer_reset(&t_ball); }
}
void app_pb15(void)
{
    if (state != ST_PLAY) return;
    paused = !paused; game_pause(paused);
    if (paused) { pwm_off(); snd_on = 0; }
}
static int step_ms(void) { return broken >= 16 ? 15 : (broken >= 8 ? 20 : 25); }
static void ball_step(void)
{
    int r, c;
    if (bx + dx < 0 || bx + dx > 126) dx = -dx;
    if (by + dy < 0) dy = -dy;
    bx += dx; by += dy;
    if (dy > 0 && by == 58 && bx + 1 >= padx && bx <= padx + 15) {
        dy = -1; dx = (bx + 1 <= padx + 7) ? -1 : 1; sfx(523, 80);
    }
    for (r = 0; r < 3; r++) for (c = 0; c < 8; c++) {
        if (alive[r][c] && rect_overlap(bx, by, 2, 2, 1 + 16 * c, 2 + 6 * r, 14, 4)) {
            alive[r][c] = 0; broken++; score += ROW_PTS[r]; dy = -dy; sfx(ROW_HZ[r], 80); seg_show(score);
            if (broken == 24) { state = ST_WIN; pwm_off(); snd_on = 0; melody_play(FUR, 9, 20); }
            return;
        }
    }
    if (by > 61) {
        lives--; led_count(lives); sfx(262, 300);
        waiting = 1;
        if (lives <= 0) { state = ST_LOSE; }
    }
}
void app_tick(void)
{
    if (snd_on && (int32_t)(now_ms() - t_snd_off) >= 0) { pwm_off(); snd_on = 0; }
    if (state != ST_PLAY || paused) return;
    padx = vr_map(0, 112);
    if (waiting) { bx = padx + 7; by = 58; timer_reset(&t_ball); return; }
    if (every(&t_ball, (uint32_t)step_ms())) ball_step();
}
void app_draw(void)
{
    char buf[24]; int r, c;
    if (state == ST_BOOT) {
        draw_bitmap(0, 0, &img_brick_logo);
        print_line(2, "Brick Breaker");
        print_line(3, "Press any key");
        return;
    }
    if (state == ST_WIN || state == ST_LOSE) {
        print_line(1, state == ST_WIN ? "Clear!" : "Game Over");
        sprintf(buf, "Score:%d", score); draw_text5x7(0, 48, buf);
        return;
    }
    for (r = 0; r < 3; r++) for (c = 0; c < 8; c++) if (alive[r][c]) fill_rect(1 + 16 * c, 2 + 6 * r, 14, 4, 1);
    fill_rect(padx, 60, 16, 2, 1);
    fill_rect(bx, by, 2, 2, 1);
    if (paused) draw_text(44, 32, "PAUSE");
}
