#include "exam.h"

enum { ST_BOOT, ST_COUNTDOWN, ST_PLAY };
static int state;
static ExCountdown cd;
static ExBall ball;
static int upper_x = 56, lower_x = 56;
static int score_up = 0, score_down = 0;
static uint32_t t_uart;
static char uart_tag;
static int uart_val;

void app_init(void)
{
    state = ST_BOOT;
    seg_clear();
    led_count(0);
    uart_begin(0, 115200);
}

void app_key(int k)
{
    if (state == ST_BOOT) {
        if (k >= 1 && k <= 9) {
            state = ST_COUNTDOWN;
            upper_x = 56; lower_x = 56;
            score_up = 0; score_down = 0;
            cd_start(&cd, 3000);
            timer_reset(&t_uart);
            seg_show_zero(0); /* R2.3: 倒數七段顯示 0000 */
            led_count(0);
        }
        return;
    }
}

void app_tick(void)
{
    if (state == ST_COUNTDOWN) {
        if (cd_done(&cd)) {
            state = ST_PLAY;
            ball_init(&ball, 60, 28, 8, 8, 0, 0, 127, 63, 20);
            int dir = rand_int(0, 3);
            int dx = (dir == 0 || dir == 1) ? 1 : -1;
            int dy = (dir == 0 || dir == 2) ? 1 : -1;
            ball_launch(&ball, dx, dy); /* R3.1: 4 個斜方向隨機選一 */
            timer_reset(&t_uart);
        }
    } else if (state == ST_PLAY) {
        if (ball_move(&ball)) { /* R3.2: 每 20 ms 移動一步 */
            int hit_up = ball_paddle(&ball, upper_x, 0, 16, 8);
            int hit_down = ball_paddle(&ball, lower_x, 56, 16, 8);
            if (hit_up) { score_up++; pwm_beep(459, 96); } /* R6.1: 撞上擋板上玩家+1, R8.2 */
            if (hit_down) { score_down++; pwm_beep(459, 96); } /* R6.1: 撞下擋板下玩家+1 */

            int w = ball_walls(&ball);
            if (w & (BALL_LEFT | BALL_RIGHT)) { pwm_beep(226, 16); } /* R8.1: 撞左右牆響 226Hz/16ms */
            if (w & BALL_TOP) { score_up--; pwm_beep(490, 257); } /* R6.2: 撞上邊上玩家-1, R8.3 */
            if (w & BALL_BOTTOM) { score_down--; pwm_beep(490, 257); } /* R6.2: 撞下邊下玩家-1 */
        }
        lower_x = vr_pos(16); /* R4.1: 遊戲中下方擋板 x=vr_pos(16)，範圍 0~112 */
        if (every(&t_uart, 100)) { link_send('B', lower_x); } /* R7.1: 每 100ms 送出下擋板座標 */
        if (link_recv(&uart_tag, &uart_val) > 0) { /* R7.2: 收到 UART 資料更新上擋板 */
            if (uart_tag == 'B') {
                upper_x = 112 - uart_val;
                if (upper_x < 0) upper_x = 0;
                if (upper_x > 112) upper_x = 112;
            }
        }
    }
}

void app_draw(void)
{
    char buf[24];
    if (state == ST_BOOT) {
        print_line(1, "Press any key"); /* R1.1: 開機畫面 Line1 */
        print_line(2, "to start");     /* R1.1: 開機畫面 Line2 */
        seg_clear();                   /* R1.2: 開機七段全暗 */
        led_count(0);
        return;
    }
    if (state == ST_COUNTDOWN) {
        fill_rect(56, 0, 16, 8, 1); /* R2.1: 倒數顯示上下擋板固定 x=56 */
        fill_rect(56, 56, 16, 8, 1);
        sprintf(buf, "%d", cd_left_s(&cd)); /* R2.2: 倒數數字 3->2->1 */
        draw_text(60, 24, buf);
        seg_show_zero(0); /* R2.3: 倒數七段顯示 0000 */
        led_count(0);
        return;
    }
    if (state == ST_PLAY) {
        fill_rect(upper_x, 0, 16, 8, 1);
        fill_rect(lower_x, 56, 16, 8, 1);
        fill_rect(ball.x, ball.y, ball.w, ball.h, 1);
        seg_pair_signed(score_up, score_down); /* R6.3: 七段顯示雙方分數 */
        led_count(0);
    }
}
