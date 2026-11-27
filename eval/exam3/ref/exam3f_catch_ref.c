/* 第三次上機考模擬題 F【Catch Star】參考解 */
#include "exam.h"
enum { S_TITLE, S_PLAY, S_OVER };
static int state, score, lives, best, sx, sy, speed;
static uint32_t t_fall;

static int bw(void) { int w = 16 - 4 * (score / 5); return w < 8 ? 8 : w; }
static void new_star(void) { sx = rand_int(0, 124); sy = 0; }
void app_init(void)
{
    uart_begin(0, 115200);
    best = eeprom_read_int(0, 0);
    state = S_TITLE; led_mask(0); speed = 3;
}
static void start_game(void)
{
    score = 0; lives = 3; speed = 3; new_star(); timer_reset(&t_fall);
    led_count(lives); state = S_PLAY;
}
static void game_over(void)
{
    if (score > best) { best = score; eeprom_write_int(0, best); }
    led_mask(0); state = S_OVER;
}
void app_key(int k)
{
    if (state == S_TITLE && k == 5) start_game();
    else if (state == S_OVER && k == 9) { state = S_TITLE; led_mask(0); }
}
void app_tick(void)
{
    char w[16]; int a[2]; int n = uart_read_cmd(w, 16, a, 2);
    if (n >= 0) {
        if (str_is(w, "SPEED")) {
            if (n >= 1 && a[0] >= 1 && a[0] <= 5) { speed = a[0]; uart_printf("OK %d\n", speed); }
            else uart_printf("ERR\n");
        } else if (str_is(w, "LIFE")) uart_printf("LIFE %d\n", lives);
    }
    if (state != S_PLAY) return;
    if (every(&t_fall, (uint32_t)(60 - 10 * speed))) {
        int x = vr_pos(bw());
        sy++;
        if (rect_overlap(sx, sy, 4, 4, x, 58, bw(), 4)) {
            score++; link_send('C', score); pwm_beep(1000, 40); new_star();
        } else if (sy > 63) {
            lives--; link_send('M', lives); pwm_beep(300, 200); new_star();
            led_count(lives);
            if (lives <= 0) game_over();
        }
    }
}
void app_draw(void)
{
    if (state == S_TITLE) { print_line(0, "Catch Star"); print_line(2, "Press 5"); seg_show(best); return; }
    seg_show(score);
    if (state == S_OVER) {
        char b[24];
        print_line(0, "Game Over");
        sprintf(b, "Score:%d", score); draw_text5x7(0, 24, b);
        sprintf(b, "Best:%d", best); draw_text5x7(0, 40, b);
        return;
    }
    fill_rect(vr_pos(bw()), 58, bw(), 4, 1);
    fill_rect(sx, sy, 4, 4, 1);
}
