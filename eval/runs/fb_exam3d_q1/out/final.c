#include "exam.h"

enum { ST_BOOT, ST_COUNTDOWN, ST_PLAY };
static int state;
static int score_top, score_bot;
static int top_x, bot_x;
static ExBall ball;
static ExCountdown cd;
static uint32_t t_ball, t_uart_send, t_uart_recv;
static int flag_top, flag_bot, flag_wall_l, flag_wall_r, flag_edge_top, flag_edge_bot;

void app_init(void)
{
    state = ST_BOOT;
    score_top = 0; score_bot = 0;
    top_x = 56; bot_x = 56;
    timer_reset(&t_ball);
    timer_reset(&t_uart_send);
    timer_reset(&t_uart_recv);
    uart_begin(0, 115200);
    seg_clear();
    led_mask(0);
}

void app_key(int k)
{
    if (state == ST_BOOT && k >= 1 && k <= 9) {
        state = ST_COUNTDOWN;
        cd_start(&cd, 3000);
        timer_reset(&t_ball);
        timer_reset(&t_uart_send);
        timer_reset(&t_uart_recv);
        score_top = 0; score_bot = 0;
        top_x = 56; bot_x = 56;
        ball_init(&ball, 60, 28, 8, 8, 0, 0, 127, 63, 20);
        ball_launch_random4(&ball, 1);
        flag_top = 0; flag_bot = 0; flag_wall_l = 0; flag_wall_r = 0; flag_edge_top = 0; flag_edge_bot = 0;
    }
}

void app_tick(void)
{
    if (state == ST_COUNTDOWN) {
        if (cd_done(&cd)) {
            state = ST_PLAY;
            flag_top = 0; flag_bot = 0; flag_wall_l = 0; flag_wall_r = 0; flag_edge_top = 0; flag_edge_bot = 0;
        }
        return;
    }

    if (state == ST_PLAY) {
        if (every(&t_ball, 20)) {
            ball_move(&ball);
            int hit_top = ball_paddle(&ball, top_x, 0, 16, 8);
            int hit_bot = ball_paddle(&ball, bot_x, 56, 16, 8);
            int walls = ball_walls(&ball);

            if (once(&flag_top, hit_top)) {
                score_top++; /* R6.1 撞上擋板上方+1 */
                pwm_beep(459, 96); /* R8.1 撞擋板 */
            }
            if (once(&flag_bot, hit_bot)) {
                score_bot++; /* R6.1 撞下擋板下方+1 */
                pwm_beep(459, 96); /* R8.1 撞擋板 */
            }
            if (once(&flag_wall_l, walls & BALL_LEFT)) {
                pwm_beep(226, 16); /* R8.1 撞左牆 */
            }
            if (once(&flag_wall_r, walls & BALL_RIGHT)) {
                pwm_beep(226, 16); /* R8.1 撞右牆 */
            }
            if (once(&flag_edge_top, walls & BALL_TOP)) {
                score_top--; /* R6.1 撞上下邊界各扣1分 */
                pwm_beep(490, 257); /* R8.1 撞上邊界 */
            }
            if (once(&flag_edge_bot, walls & BALL_BOTTOM)) {
                score_bot--; /* R6.1 撞上下邊界各扣1分 */
                pwm_beep(490, 257); /* R8.1 撞下邊界 */
            }
        }

        bot_x = vr_pos(16); /* R4.1 VR1 控制下擋板 */

        if (every(&t_uart_send, 100)) {
            link_send('B', bot_x); /* R7.1 UART 送出下擋板位置 */
        }
        if (every(&t_uart_recv, 10)) {
            char tag; int val;
            if (link_recv(&tag, &val) > 0 && tag == 'B') {
                top_x = 112 - val; /* R7.2 上方擋板 x = 112 - 收到值 */
                if (top_x < 0) top_x = 0;
                if (top_x > 112) top_x = 112;
            }
        }
    }
}

void app_draw(void)
{
    char buf[24];
    if (state == ST_BOOT) {
        print_line(1, "Press any key"); /* R1.1 */
        print_line(2, "to start");      /* R1.1 */
        seg_clear();                   /* R1.2 */
        led_mask(0);                   /* R1.2 */
        return;
    }
    if (state == ST_COUNTDOWN) {
        fill_rect(56, 0, 16, 8, 1); /* R2.1 固定擋板 */
        fill_rect(56, 56, 16, 8, 1);
        sprintf(buf, "%d", cd_left_s(&cd)); /* R2.2 倒數數字 */
        draw_text(60, 24, buf);
        seg_show_zero(0); /* R2.1 倒數顯示 0000 */
        led_mask(0);
        return;
    }
    if (state == ST_PLAY) {
        fill_rect(top_x, 0, 16, 8, 1);
        fill_rect(bot_x, 56, 16, 8, 1);
        ball_draw(&ball);
        seg_pair_signed(score_top, score_bot); /* R6.2 七段顯示分數 */
        led_mask(0);
    }
}
