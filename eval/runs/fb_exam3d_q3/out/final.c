#include "exam.h"

enum { ST_BOOT, ST_COUNTDOWN, ST_PLAY };
static int state;
static ExBall b;
static ExCountdown cd;
static int score_up = 0, score_down = 0;
static int upper_x = 56, lower_x = 56;
static int uart_recv = 0;
static uint32_t t_uart_send, t_uart_recv;

void app_init(void)
{
    state = ST_BOOT;
    score_up = 0; score_down = 0;
    upper_x = 56; lower_x = 56;
    uart_recv = 0;
    timer_reset(&t_uart_send);
    timer_reset(&t_uart_recv);
    seg_clear();
    led_count(0);
    uart_begin(0, 115200);
}

void app_key(int k)
{
    if (state == ST_BOOT) {
        state = ST_COUNTDOWN; /* R1.2 */
        cd_start(&cd, 3000);
        return;
    }
    if (state == ST_PLAY) {
        /* 遊戲中按 1~9 重新開始 */
        state = ST_COUNTDOWN;
        cd_start(&cd, 3000);
        score_up = 0; score_down = 0;
        upper_x = 56; lower_x = 56;
        timer_reset(&t_uart_send);
        timer_reset(&t_uart_recv);
        return;
    }
}

void app_pb15(void) { }

void app_tick(void)
{
    if (state == ST_COUNTDOWN) {
        if (cd_done(&cd)) {
            state = ST_PLAY;
            /* R3.1 隨機發球方向 */
            int dir = rand_int(0, 3);
            int dx = (dir == 0 || dir == 1) ? 1 : -1;
            int dy = (dir == 0 || dir == 2) ? 1 : -1;
            ball_init(&b, 60, 28, 8, 8, 0, 0, 127, 63, 20);
            ball_launch(&b, dx, dy);
        }
    }

    if (state == ST_PLAY) {
        /* R3.2 球每 20ms 移動 1px */
        if (ball_move(&b)) {
            int hit_paddle = 0;
            /* 先判斷擋板 */
            if (ball_paddle(&b, upper_x, 0, 16, 8)) {
                score_up++; /* R6.1 */
                hit_paddle = 1;
            }
            if (ball_paddle(&b, lower_x, 56, 16, 8)) {
                score_down++; /* R6.1 */
                hit_paddle = 1;
            }
            if (hit_paddle) {
                pwm_beep(459, 96); /* R8.1 撞擋板音效 */
            }

            /* 再判斷牆 */
            int walls = ball_walls(&b);
            if (walls & BALL_BOTTOM) {
                score_down--; /* R6.2 */
                pwm_beep(490, 257); /* R8.2 */
            } else if (walls & BALL_TOP) {
                score_up--; /* R6.2 */
                pwm_beep(490, 257); /* R8.2 */
            } else if (walls & (BALL_LEFT | BALL_RIGHT)) {
                pwm_beep(226, 16); /* R8.1 */
            }
        }

        /* 下方擋板 VR1 */
        lower_x = vr_pos(16); /* R4.1 */

        /* UART 發送 */
        if (every(&t_uart_send, 100)) {
            link_send('B', lower_x); /* R7.1 */
        }
        /* UART 接收 */
        if (every(&t_uart_recv, 10)) {
            char tag;
            if (link_recv(&tag, &uart_recv) >= 0) {
                upper_x = 112 - uart_recv;
                if (upper_x < 0) upper_x = 0;
                if (upper_x > 112) upper_x = 112; /* R7.2 */
            }
        }
    }
}

void app_draw(void)
{
    char buf[8];
    if (state == ST_BOOT) {
        print_line(1, "Press any key"); /* R1.1 */
        print_line(2, "to start");     /* R1.1 */
        seg_clear();                   /* R1.2 */
        led_count(0);
        return;
    }

    if (state == ST_COUNTDOWN) {
        /* 固定擋板 */
        fill_rect(56, 0, 16, 8, 1);
        fill_rect(56, 56, 16, 8, 1);
        /* 倒數數字 */
        sprintf(buf, "%d", cd_left_s(&cd));
        draw_text(60, 24, buf); /* R2.2 */
        seg_pair(0, 0);         /* R2.3 */
        led_count(0);
        return;
    }

    if (state == ST_PLAY) {
        /* 畫擋板 */
        fill_rect(upper_x, 0, 16, 8, 1);
        fill_rect(lower_x, 56, 16, 8, 1);
        /* 畫球 */
        ball_draw(&b);
        /* 七段分數 */
        seg_pair_signed(score_up, score_down); /* R6.3 */
        led_count(0);
    }
}
