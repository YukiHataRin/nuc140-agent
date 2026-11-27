/* 第三次上機考模擬題 E【Dino Run】參考解 */
#include "exam.h"
enum { S_TITLE, S_PLAY, S_OVER };
static const char *const items[] = {"Easy", "Normal", "Hard"};
static const int base_ms[3] = {20, 15, 10};
static ExMenu menu;
static ExBody dino;
static int state, level, score, ox, counted, top[3];
static uint32_t t_step;

static int step_ms(void) { int ms = base_ms[level] - 2 * (score / 5); return ms < 6 ? 6 : ms; }
void app_init(void)
{
    uart_begin(0, 115200);
    rank_fill(top, 3, 0);
    eeprom_load(0, top, sizeof top);
    menu_init(&menu, items, 3);
    state = S_TITLE; led_mask(0);
}
static void start_game(void)
{
    level = menu.sel; score = 0; ox = 128; counted = 0;
    body_init(&dino, 10, 48, 8, 8); body_gravity(&dino, 300);
    timer_reset(&t_step);
    state = S_PLAY;
}
static void game_over(void)
{
    pwm_beep(220, 300);
    if (rank_insert(top, 3, score, 1) >= 0) eeprom_save(0, top, sizeof top);
    game_pause(0);
    led_mask(0);
    state = S_OVER;
}
void app_key(int k)
{
    if (state == S_TITLE && k == 5) start_game();
    else if (state == S_PLAY && k == 5 && dino.grounded && !game_paused()) { body_jump(&dino, 150); pwm_beep(880, 50); }
    else if (state == S_OVER && k == 9) { state = S_TITLE; led_mask(0); }
}
void app_tick(void)
{
    char w[16]; int a[2];
    if (uart_read_cmd(w, 16, a, 2) >= 0) {
        if (str_is(w, "BEST")) uart_printf("BEST %d\n", top[0]);
        else if (state == S_PLAY && str_is(w, "PAUSE")) game_pause(1);
        else if (state == S_PLAY && str_is(w, "RESUME")) game_pause(0);
    }
    if (state == S_TITLE) { menu_vr(&menu); return; }
    if (state != S_PLAY) return;
    led_bright_all(vr_percent());
    body_tick(&dino); body_land(&dino, 56);
    if (every(&t_step, (uint32_t)step_ms())) {
        ox--;
        if (ox < -6) { ox = 128; counted = 0; }
    }
    if (!counted && ox + 5 < 10) { counted = 1; score++; link_send('S', score); pwm_beep(1320, 30); }
    if (rect_overlap(dino.x, dino.y, 8, 8, ox, 48, 6, 8)) game_over();
}
void app_draw(void)
{
    if (state == S_TITLE) { print_line(0, "Dino Run"); menu_draw(&menu, 1, 3); seg_show(top[0]); return; }
    seg_show(score);
    if (state == S_OVER) {
        print_line(0, "Game Over");
        { char b[24];
          sprintf(b, "Score:%d", score); draw_text5x7(0, 24, b);
          sprintf(b, "1st:%d", top[0]); draw_text5x7(0, 40, b);
          sprintf(b, "2nd:%d", top[1]); draw_text5x7(0, 48, b);
          sprintf(b, "3rd:%d", top[2]); draw_text5x7(0, 56, b); }
        return;
    }
    draw_line(0, 56, 127, 56, 1);
    fill_rect(dino.x, dino.y, 8, 8, 1);
    fill_rect(ox, 48, 6, 8, 1);
    if (game_paused()) draw_text(44, 16, "PAUSE");
}
