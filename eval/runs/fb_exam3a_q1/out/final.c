#include "exam.h"
#include "assets/brick_logo.h"

enum { ST_TITLE, ST_PLAY, ST_PAUSE, ST_WIN, ST_LOSE };
static int state;
static int score, hp, bricks_destroyed;
static int ball_x, ball_y, ball_dx, ball_dy, ball_active;
static int paddle_x;
static int brick_alive[3][8];
static uint32_t t_ball, t_pwm;
static int pwm_ms;
static int melody_started;
static const int alice[] = {1319, 1245, 1319, 1245, 1319, 988, 1175, 1047, 880};

static int get_ball_period(void) {
    if (bricks_destroyed >= 16) return 15; /* R7.1 */
    if (bricks_destroyed >= 8) return 20;  /* R7.1 */
    return 25;                            /* R7.1 */
}

void app_init(void) {
    state = ST_TITLE;
    score = 0; hp = 3; bricks_destroyed = 0;
    ball_active = 0;
    paddle_x = 56;
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 8; c++)
            brick_alive[r][c] = 1;
    timer_reset(&t_ball);
    timer_reset(&t_pwm);
    pwm_ms = 0;
    melody_started = 0;
    seg_clear();
    led_count(0);
}

void app_key(int k) {
    if (k < 1 || k > 9) return;
    if (state == ST_TITLE) {
        rand_seed(now_ms()); /* R1.5 */
        state = ST_PLAY;
        score = 0; hp = 3; bricks_destroyed = 0;
        ball_active = 0;
        paddle_x = 56;
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 8; c++)
                brick_alive[r][c] = 1;
        timer_reset(&t_ball);
        timer_reset(&t_pwm);
        pwm_ms = 0;
        seg_show(0);
        led_count(3);
        melody_started = 0;
        return;
    }
    if ((state == ST_WIN || state == ST_LOSE) && k >= 1 && k <= 9) {
        state = ST_TITLE;
        seg_clear();
        led_count(0);
        melody_started = 0;
        return;
    }
    if (state == ST_PLAY && k == 5 && !ball_active) {
        ball_active = 1;
        ball_dx = 1; ball_dy = -1; /* R3.2 */
        return;
    }
}

void app_pb15(void) {
    if (state == ST_PLAY) {
        game_pause(1); /* R5.3 */
        pwm_off();
        pwm_ms = 0;
        state = ST_PAUSE;
    } else if (state == ST_PAUSE) {
        game_pause(0); /* R5.5 */
        state = ST_PLAY;
    }
}

void app_tick(void) {
    if (state != ST_PLAY) {
        if (state == ST_WIN && !melody_started) {
            melody_notes(alice, 9, 200, 20); /* R6.1 */
            melody_started = 1;
        }
        return;
    }

    paddle_x = vr_map(0, 112); /* R2.3 */

    if (pwm_ms > 0) {
        if (every(&t_pwm, 1)) {
            pwm_ms--;
            if (pwm_ms == 0) pwm_off();
        }
    }

    if (ball_active) {
        if (every(&t_ball, get_ball_period())) { /* R3.3, R7.1 */
            /* R3.3 先判斷牆，再移動 */
            if (ball_x + ball_dx < 0 || ball_x + ball_dx > 126) ball_dx = -ball_dx;
            if (ball_y + ball_dy < 0) ball_dy = -ball_dy;
            ball_x += ball_dx;
            ball_y += ball_dy;

            /* R3.4, R3.5 擋板反彈 */
            if (ball_dy == 1 && ball_y == 58 &&
                ball_x + 1 >= paddle_x && ball_x <= paddle_x + 15) {
                ball_dy = -1;
                if (ball_x + 1 <= paddle_x + 7) ball_dx = -1;
                else ball_dx = 1;
                pwm_tone(523); pwm_ms = 80; /* R4.1 */
            }

            /* R3.6, R3.7 磚塊碰撞 */
            for (int r = 0; r < 3; r++) {
                for (int c = 0; c < 8; c++) {
                    if (!brick_alive[r][c]) continue;
                    int bx = 1 + 16 * c;
                    int by = 2 + 6 * r;
                    if (rect_overlap(ball_x, ball_y, 2, 2, bx, by, 14, 4)) {
                        brick_alive[r][c] = 0;
                        ball_dy = -ball_dy; /* R3.6 */
                        bricks_destroyed++;
                        if (r == 0) score += 30; /* R3.7 */
                        else if (r == 1) score += 20;
                        else score += 10;
                        seg_show(score);
                        if (r == 0) { pwm_tone(1046); pwm_ms = 80; } /* R4.2 */
                        else if (r == 1) { pwm_tone(784); pwm_ms = 80; } /* R4.3 */
                        else { pwm_tone(659); pwm_ms = 80; } /* R4.4 */
                        goto brick_done;
                    }
                }
            }
            brick_done:;

            /* R5.1 漏接判定 */
            if (ball_y > 61) {
                hp--;
                led_count(hp);
                pwm_tone(262); pwm_ms = 300;
                ball_active = 0;
                ball_x = paddle_x + 7;
                ball_y = 58;
                if (hp <= 0) {
                    state = ST_LOSE;
                    seg_show(score);
                    led_count(0);
                }
            }
        }
    } else {
        ball_x = paddle_x + 7; /* R3.1 */
        ball_y = 58;
    }

    if (bricks_destroyed >= 24) {
        state = ST_WIN;
        seg_show(score);
        led_count(hp);
    }
}

void app_draw(void) {
    char buf[24];
    if (state == ST_TITLE) {
        draw_bitmap(0, 0, &img_brick_logo); /* R1.1 */
        print_line(2, "Brick Breaker"); /* R1.2 */
        print_line(3, "Press any key"); /* R1.3 */
        seg_clear(); /* R1.4 */
        led_count(0); /* R1.4 */
        return;
    }
    if (state == ST_PLAY || state == ST_PAUSE) {
        for (int r = 0; r < 3; r++) {
            for (int c = 0; c < 8; c++) {
                if (brick_alive[r][c]) {
                    fill_rect(1 + 16 * c, 2 + 6 * r, 14, 4, 1); /* R2.1, R2.2 */
                }
            }
        }
        fill_rect(paddle_x, 60, 16, 2, 1); /* R2.3 */
        fill_rect(ball_x, ball_y, 2, 2, 1); /* R3.1 */
        seg_show(score); /* R2.4 */
        led_count(hp); /* R2.5 */
        if (state == ST_PAUSE) {
            draw_text(44, 32, "PAUSE"); /* R5.4 */
        }
        return;
    }
    if (state == ST_WIN) {
        fill_rect(0, 0, 128, 64, 0);
        print_line(1, "Clear!"); /* R6.1 */
        sprintf(buf, "Score:%d", score);
        draw_text5x7(0, 48, buf); /* R6.1 */
        seg_show(score);
        led_count(hp);
        return;
    }
    if (state == ST_LOSE) {
        fill_rect(0, 0, 128, 64, 0);
        print_line(1, "Game Over"); /* R6.1 */
        sprintf(buf, "Score:%d", score);
        draw_text5x7(0, 48, buf); /* R6.1 */
        seg_show(score);
        led_count(0);
        return;
    }
}
