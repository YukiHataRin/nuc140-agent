/* 第三次上機考 歷屆題重現【Pong】參考解（A1~A6、B1、B2） */
#include "exam.h"
enum { S_TITLE, S_COUNT, S_PLAY };
#define PW 16
#define PH 8
static int state, bx, tx, s_top, s_bot;
static uint32_t t_send;
static ExCountdown cd;
static ExBall ball;

void app_init(void)
{
    uart_begin(0, 115200);                 /* B1：UART0 115200 */
    state = S_TITLE; s_top = s_bot = 0; bx = tx = 56;
}
void app_key(int k)
{
    (void)k;
    if (state == S_TITLE) { state = S_COUNT; cd_start(&cd, 3000); bx = tx = 56; }   /* A1 → A2 */
}
void app_tick(void)
{
    char tag; int v;
    if (state == S_COUNT && cd_done(&cd)) {                        /* A3：發球 */
        state = S_PLAY;
        ball_init(&ball, 60, 28, 8, 8, 0, 0, 127, 63, 20);
        ball_launch_random4(&ball, 1);
        timer_reset(&t_send);
    }
    if (state != S_PLAY) return;
    bx = vr_pos(PW);                                               /* A4 */
    while (link_recv(&tag, &v)) if (tag == 'B') tx = clamp(112 - v, 0, LCD_W - PW);   /* B1 收 */
    if (every(&t_send, 100)) link_send('B', bx);                   /* B1 送 */
    if (ball_move(&ball)) {                                        /* A5、A6、B2 */
        if (ball_paddle(&ball, bx, LCD_H - PH, PW, PH))      { s_bot++; pwm_beep(459, 96); }
        else if (ball_paddle(&ball, tx, 0, PW, PH))          { s_top++; pwm_beep(459, 96); }
        else {
            int w = ball_walls(&ball);
            if (w & BALL_BOTTOM)      { s_bot--; pwm_beep(490, 257); }
            else if (w & BALL_TOP)    { s_top--; pwm_beep(490, 257); }
            else if (w)               pwm_beep(226, 16);
        }
    }
}
void app_draw(void)
{
    if (state == S_TITLE) { seg_clear(); print_line(1, "Press any key"); print_line(2, "to start"); return; }
    seg_pair_signed(s_top, s_bot);
    fill_rect(tx, 0, PW, PH, 1);
    fill_rect(bx, LCD_H - PH, PW, PH, 1);
    if (state == S_COUNT) draw_printf(60, 24, "%d", cd_left_s(&cd));
    else ball_draw(&ball);
}
