#include "exam.h"
#include "assets/brick_logo.h"

enum { ST_BOOT, ST_PLAY, ST_WIN, ST_OVER };
static int state;
static int score, hp;
static int bricks[3][8];
static int ball_x, ball_y, ball_dx, ball_dy;
static int ball_state; /* 0=waiting, 1=moving */
static int paddle_x;
static uint32_t t_move, t_sound;
static int sound_ms;
static int bricks_left;
static const int win_song[] = {1319, 1245, 1319, 1245, 1319, 988, 1175, 1047, 880};
static int melody_started;

static void reset_game(void)
{
    score = 0; hp = 3; bricks_left = 24;
    ball_state = 0; ball_dx = 0; ball_dy = 0;
    t_move = 0; t_sound = 0; sound_ms = 0;
    melody_started = 0;
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 8; c++)
            bricks[r][c] = 1;
    seg_clear(); led_mask(0);
}

static void start_game(void)
{
    reset_game();
    state = ST_PLAY;
}

void app_init(void)
{
    state = ST_BOOT;
    reset_game();
}

void app_key(int k)
{
    if (state == ST_BOOT) {
        rand_seed(now_ms()); /* R1.2 */
        start_game();
        return;
    }
    if (state == ST_WIN || state == ST_OVER) {
        state = ST_BOOT; /* R6.3 結算畫面按 1~9 回開機 */
        reset_game();
        return;
    }
    if (state == ST_PLAY && k == 5 && ball_state == 0) {
        ball_dx = 1; ball_dy = -1; ball_state = 1;
        timer_reset(&t_move);
    }
}

void app_pb15(void)
{
    if (state == ST_PLAY) {
        if (game_paused()) {
            game_pause(0);
            pwm_off();
        } else {
            game_pause(1);
            pwm_off();
        }
    }
}

void app_tick(void)
{
    if (state == ST_PLAY) {
        if (game_paused()) return;

        /* R2.1 擋板位置更新 */
        paddle_x = vr_map(0, 112);

        /* R3.1 球等待時跟隨擋板 */
        if (ball_state == 0) {
            ball_x = paddle_x + 7;
            ball_y = 58;
        }

        /* R7.1 球速 */
        int period = (bricks_left <= 8) ? 15 : (bricks_left <= 16) ? 20 : 25;

        if (ball_state == 1 && every(&t_move, period)) {
            /* R3.2 牆壁反彈 (先判斷下一步，考慮球寬 2px) */
            if (ball_x + ball_dx < 0 || ball_x + ball_dx + 1 > 127) ball_dx = -ball_dx;
            if (ball_y + ball_dy < 0) ball_dy = -ball_dy;

            /* 移動 */
            ball_x += ball_dx;
            ball_y += ball_dy;

            /* R3.1/3.2 擋板反彈 (移動後判斷是否貼上擋板) */
            if (ball_dy == 1 && ball_y == 59 && ball_x + 1 >= paddle_x && ball_x <= paddle_x + 15) {
                ball_dy = -1;
                if (ball_x + 1 <= paddle_x + 7) ball_dx = -1;
                else ball_dx = 1;
                pwm_tone(523); t_sound = game_ms(); sound_ms = 80; /* R4.1 */
            }

            /* R3.2 磚塊碰撞 (移動後判斷) */
            int hit = 0;
            for (int r = 0; r < 3 && !hit; r++) {
                for (int c = 0; c < 8 && !hit; c++) {
                    if (bricks[r][c]) {
                        int bx = 1 + 16 * c, by = 2 + 6 * r;
                        /* R3.2 實際邊緣碰撞判斷：2x2 球 vs 14x4 磚 */
                        if (ball_x < bx + 14 && ball_x + 1 >= bx && ball_y < by + 4 && ball_y + 1 >= by) {
                            bricks[r][c] = 0; bricks_left--;
                            ball_dy = -ball_dy;
                            score += (r == 0 ? 30 : r == 1 ? 20 : 10);
                            pwm_tone(r == 0 ? 1046 : r == 1 ? 784 : 659); t_sound = game_ms(); sound_ms = 80; /* R4.1 */
                            if (bricks_left == 0) {
                                state = ST_WIN; melody_started = 0; pwm_off();
                            }
                            hit = 1;
                        }
                    }
                }
            }

            /* R5.1 漏接 */
            if (!hit && ball_y > 61) {
                hp--; led_count(hp);
                pwm_tone(262); t_sound = game_ms(); sound_ms = 300; /* R4.2 */
                ball_state = 0; ball_x = paddle_x + 7; ball_y = 58; ball_dx = 0; ball_dy = 0;
                if (hp <= 0) state = ST_OVER;
            }
        }

        /* R4.2 音效計時：到期自動關閉，不卡程式 */
        if (t_sound && since(t_sound) >= sound_ms) {
            pwm_off();
            t_sound = 0;
        }
    }

    /* R6.1 勝利旋律 */
    if (state == ST_WIN && !melody_started) {
        melody_notes(win_song, 9, 200, 20);
        melody_started = 1;
    }
}

void app_draw(void)
{
    char buf[24];

    if (state == ST_BOOT) {
        draw_bitmap(0, 0, &img_brick_logo); /* R1.1 */
        print_line(2, "Brick Breaker"); /* R1.1 */
        print_line(3, "Press any key"); /* R1.1 */
        seg_clear(); led_mask(0); /* R1.1 */
        return;
    }

    if (state == ST_PLAY) {
        seg_show(score); /* R2.2 */
        led_count(hp); /* R2.2 */

        /* R2.1 磚塊 */
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 8; c++)
                if (bricks[r][c])
                    fill_rect(1 + 16 * c, 2 + 6 * r, 14, 4, 1);

        /* R2.1 擋板 */
        fill_rect(paddle_x, 60, 16, 2, 1);

        /* R3.1 球 */
        fill_rect(ball_x, ball_y, 2, 2, 1);

        /* R5.2 暫停 */
        if (game_paused())
            draw_text_center(32, "PAUSE");
        return;
    }

    if (state == ST_WIN) {
        fill_rect(0, 0, 128, 64, 0); /* R6.1 清空 */
        print_line(1, "Clear!"); /* R6.1 */
        sprintf(buf, "Score:%d", score);
        draw_text5x7(0, 48, buf); /* R6.1 */
        seg_show(score); led_count(hp); /* R6.1 */
        return;
    }

    if (state == ST_OVER) {
        fill_rect(0, 0, 128, 64, 0); /* R6.2 清空 */
        print_line(1, "Game Over"); /* R6.2 */
        sprintf(buf, "Score:%d", score);
        draw_text5x7(0, 48, buf); /* R6.2 */
        seg_show(score); led_count(hp); /* R6.2 */
        return;
    }
}
