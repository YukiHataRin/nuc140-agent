#include "exam.h"

/* ---------- 狀態 ---------- */
enum { ST_INIT, ST_COUNTDOWN, ST_PLAY };
static int state;

/* ---------- 计时器 ---------- */
static ExCountdown cd;          /* 倒數計時 */
static uint32_t t_move;         /* 20 ms 步進計時器 */
static uint32_t t_uart;         /* 100 ms UART 送訊號 */

/* ---------- 球、板、分數等 ---------- */
static ExBall ball;             /* 球 8×8 位置 60,28 */
static int upper_x = 56, upper_y = 0;   /* 上擋板位置 */
static int lower_x, lower_y = 56;        /* 下擋板位置，會在每次 tick 讀 VR1 */
static int score_upper = 0, score_lower = 0;  /* 分數 */

/* ---------- 初始化 ---------- */
void app_init(void)
{
    state = ST_INIT;                /* R1.5 進入開機畫面 */
    seg_clear();                    /* R1.3 七段全暗 */
    led_mask(0);                    /* R1.4 LED 全暗 */
    timer_reset(&t_move);           /* 供後續使用 */
    timer_reset(&t_uart);           /* UART 送訊號 */
    rand_seed_hw();                 /* R3.5 亂數種子不同 */
    uart_begin(0, 115200);          /* R7.1 UART 送 Bx\n 位置下擋板 */
}

/* ---------- 按鍵處理 ---------- */
void app_key(int k)
{
    /* 只在開機畫面時響應 1~9 任意鍵 */
    if (state == ST_INIT && k >= KEY_1 && k <= KEY_9) {
        rand_seed(now_ms());         /* R3.5 方向由按鍵時間種子 */
        state = ST_COUNTDOWN;       /* R1.5 進入倒數畫面 */
        seg_show_zero(0);           /* R2.3 七段 0000 */
        cd_start(&cd, 3000);        /* R2.4 3 秒倒數 */
        timer_reset(&t_move);
        return;
    }
    /* 進入遊戲後，按鍵不影響球或擋板 */
}

/* ---------- 其他中斷（未使用） ---------- */
void app_pb15(void) {}

/* ---------- 每 1 ms 迴圈 ---------- */
void app_tick(void)
{
    /* 進入遊戲中 */
    if (state == ST_COUNTDOWN && cd_done(&cd)) {
        state = ST_PLAY;           /* R2.4 3 秒後進入遊戲 */
        /* 球初始化：R3.1、R3.4 */
        ball_init(&ball, 60, 28, 8, 8, 0, 0, 127, 63, 20);
        /* 隨機方向：R3.2、R3.5 */
        int dir = rand_int(0, 3);
        switch (dir) {
            case 0: ball.dx =  1; ball.dy =  1; break;
            case 1: ball.dx =  1; ball.dy = -1; break;
            case 2: ball.dx = -1; ball.dy =  1; break;
            case 3: ball.dx = -1; ball.dy = -1; break;
        }
        /* 重新設定球位置，確保在 60,28 */
        ball.x = 60; ball.y = 28;
        return;
    }

    if (state == ST_PLAY) {
        /* 每 20 ms 移動一次：R3.3 */
        if (every(&t_move, 20)) {
            /* 球移動 */
            ball_move(&ball);

            /* 讀取 VR1 取得下擋板位置：R4.1–R4.3 */
            lower_x = vr_pos(16);   /* 0~112 */

            /* 擋板碰撞：R5.1 */
            int hit_upper = ball_paddle(&ball, upper_x, upper_y, 16, 8);
            int hit_lower = ball_paddle(&ball, lower_x, lower_y, 16, 8);

            /* 牆壁碰撞：R5.2–R5.3 */
            int wall = ball_walls(&ball);

            /* 分數計算：R6.1–R6.4 */
            if (hit_upper) {
                score_upper++;
                pwm_beep(459, 96);   /* R8.2 擋板得分音 */
            }
            if (hit_lower) {
                score_lower++;
                pwm_beep(459, 96);
            }
            if (wall & BALL_TOP) {
                score_upper--;
                pwm_beep(490, 257);  /* R8.3 上邊扣分音 */
            }
            if (wall & BALL_BOTTOM) {
                score_lower--;
                pwm_beep(490, 257);
            }
            /* 左右牆音：R8.1 */
            if (wall & (BALL_LEFT | BALL_RIGHT)) {
                pwm_beep(226, 16);
            }
        }

        /* UART 送下擋板位置：R7.1 */
        if (every(&t_uart, 100)) {
            uart_printf("B%d\n", lower_x);
        }

        /* UART 讀取上擋板位置：R7.2–R7.3 */
        char buf[16];
        if (uart_read_line(buf, sizeof(buf)) >= 0 && buf[0] == 'B') {
            int val = atoi(&buf[1]);          /* 取得數字 */
            if (val < 0) val = 0;
            if (val > 112) val = 112;
            upper_x = 112 - val;              /* R7.5 兩板互相鏡像 */
        }
    }
}

/* ---------- 畫面 ---------- */
void app_draw(void)
{
    /* 開機畫面 */
    if (state == ST_INIT) {
        print_line(1, "Press any key");   /* R1.1 */
        print_line(2, "to start");        /* R1.2 */
        return;
    }

    /* 倒數畫面（R2.1–R2.5） */
    if (state == ST_COUNTDOWN) {
        /* 擋板 */
        fill_rect(56, 0, 16, 8, 1);       /* 上方擋板 56,0 16×8 */
        fill_rect(56, 56, 16, 8, 1);      /* 下方擋板 56,56 16×8 */

        /* 倒數數字 3/2/1 */
        int sec = cd_left_s(&cd);         /* 以秒為單位，向上取整 */
        if (sec > 0) {
            char buf[24];
            sprintf(buf, "%d", sec);
            draw_text(60, 24, buf);      /* 8×16 字型顯示 3/2/1 */
        }
        return;
    }

    /* 遊戲中畫面（R3.1–R3.5） */
    if (state == ST_PLAY) {
        /* 擋板 */
        fill_rect(upper_x, upper_y, 16, 8, 1);
        fill_rect(lower_x, lower_y, 16, 8, 1);

        /* 球 */
        ball_draw(&ball);                /* R3.1 球 8×8 實心 */

        /* 分數顯示（R6.5） */
        seg_pair_signed(score_upper, score_lower);
    }
}
