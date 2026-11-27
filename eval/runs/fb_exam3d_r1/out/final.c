/* answer.c – Pong 雙人乒乓（完整功能） */
#include "exam.h"

/* -------------------- 全域變數 -------------------- */
enum { ST_BOOT, ST_COUNTDOWN, ST_PLAY };
static int state;          /* 當前狀態 */
static int score_top;      /* 上方玩家分數 */
static int score_bot;      /* 下方玩家分數 */
static ExCountdown cd;     /* 倒數計時器 */

/* 球、擋板、計時器 */
static ExBall ball;        /* 球 */
static uint32_t t_ball_move; /* 球移動計時器 */
static uint32_t t_uart_send; /* UART 送出計時器 */
static int paddle_top_x;   /* 上擋板左上 x */
static int paddle_bot_x;   /* 下擋板左上 x */

/* -------------------- 進入狀態時執行 -------------------- */
static void enter_state(int s)
{
    state = s;
    /* 進入開機畫面時重設分數、LED、七段 */
    if (s == ST_BOOT) {
        score_top = 0;
        score_bot = 0;
        seg_clear();          /* R1.3 */
        led_mask(0);          /* R1.4 */
    }
    /* 進入倒數畫面時重設倒數、七段 */
    else if (s == ST_COUNTDOWN) {
        cd_start(&cd, 3000);  /* 3 秒倒數 */
        seg_show_zero(0);     /* R2.5：倒數期間七段顯示「0000」 */
    }
    /* 進入遊戲畫面時初始化球、擋板、計時器 */
    else if (s == ST_PLAY) {
        /* 球初始位置 (60,28) */
        ball_init(&ball, 60, 28, 8, 8, 0, 0, 127, 63, 20); /* R3.1 */
        /* 球初始方向隨機四個斜向 */
        int dir = rand_int(0, 3); /* R3.2 */
        int dx = (dir & 1) ? 1 : -1;
        int dy = (dir & 2) ? 1 : -1;
        ball_launch(&ball, dx, dy);
        /* 擋板初始位置 */
        paddle_top_x = 56;          /* 上擋板固定在 x=56 */
        paddle_bot_x = vr_pos(16);   /* R4.1：下擋板左上 x = vr_pos(16) */
        /* 重設球移動計時器 */
        timer_reset(&t_ball_move);
        /* 重設 UART 送出計時器 */
        timer_reset(&t_uart_send);
        /* 七段顯示初始分數 */
        seg_pair_signed(score_top, score_bot);
    }
}

/* -------------------- 初始化 -------------------- */
void app_init(void)
{
    /* 只在開機時執行一次 */
    enter_state(ST_BOOT);     /* R1.1 R1.2 R1.3 R1.4 */
    uart_begin(0, 115200);   /* UART 連線，後續在遊戲中使用 */
    rand_seed_hw();          /* R3.5：每次開機不同亂數種子 */
    sound_use_pwm(1);        /* R8.5：使用 PWM 產生音效，確保不阻塞 */
}

/* -------------------- 按鍵處理 -------------------- */
void app_key(int k)
{
    /* 只在開機畫面時響應 1~9 任意鍵 */
    if (state == ST_BOOT) {
        if (k >= KEY_1 && k <= KEY_9) {
            /* 進入倒數畫面 */
            enter_state(ST_COUNTDOWN);   /* R1.5 */
        }
    }
    /* 其他狀態下不處理按鍵（此題不需要） */
}

/* -------------------- 其他中斷（未使用） -------------------- */
void app_pb15(void) { }
void app_key_up(int k, uint32_t held_ms) { }

/* -------------------- 每 1 ms 迴圈 -------------------- */
void app_tick(void)
{
    /* 倒數結束後進入遊戲畫面 */
    if (state == ST_COUNTDOWN && cd_done(&cd)) {
        enter_state(ST_PLAY);   /* 進入遊戲中（後續實作） */
    }

    /* 遊戲中球移動、碰撞、計分、音效、七段更新 */
    if (state == ST_PLAY) {
        /* 每 20 ms 移動球 */
        if (every(&t_ball_move, 20)) { /* R3.3 */
            /* 讀取 VR1 以更新下擋板位置 (R4.4) */
            paddle_bot_x = vr_pos(16); /* R4.1 R4-4 */

            /* UART 送出下擋板位置 (R7.1) */
            if (every(&t_uart_send, 100)) {
                uart_printf("B%d\n", paddle_bot_x);
            }

            /* UART 接收上擋板位置 (R7.2) */
            char buf[32];
            if (uart_read_line(buf, sizeof(buf)) >= 0) {
                if (buf[0] == 'B') {
                    int val = atoi(buf + 1);
                    if (val < 0) val = 0;
                    if (val > 112) val = 112;
                    paddle_top_x = 112 - val; /* R7.2 */
                }
            }

            /* 若未收到 UART，則上擋板跟下擋板反向 (R7.3) */
            if (paddle_top_x == 56) { /* 初始值，表示未收到 UART */
                paddle_top_x = 128 - paddle_bot_x - 16; /* R7.3 */
            }

            /* 球移動 */
            ball_move(&ball);          /* R3.4 */
            /* 擋板碰撞（R5.1、R5.4） */
            if (ball_paddle(&ball, paddle_top_x, 0, 16, 8)) { /* 上擋板 */
                score_top++;                     /* R6.1 */
                pwm_beep(459, 96);               /* R8.2 */
            } else if (ball_paddle(&ball, paddle_bot_x, 56, 16, 8)) { /* 下擋板 */
                score_bot++;                     /* R6.2 */
                pwm_beep(459, 96);               /* R8.2 */
            } else {
                /* 牆壁碰撞（R5.2、R5.3、R5.5） */
                int w = ball_walls(&ball);
                if (w & BALL_LEFT || w & BALL_RIGHT) { /* 左右牆 */
                    pwm_beep(226, 16);               /* R8.1 */
                }
                if (w & BALL_TOP) {                 /* 上邊 */
                    score_top--;                     /* R6.3 */
                    pwm_beep(490, 257);               /* R8.3 */
                }
                if (w & BALL_BOTTOM) {              /* 下邊 */
                    score_bot--;                     /* R6.4 */
                    pwm_beep(490, 257);               /* R8.3 */
                }
            }
            /* 七段更新 */
            seg_pair_signed(score_top, score_bot); /* R6.5 */
        }
    }
}

/* -------------------- 畫面繪製 -------------------- */
void app_draw(void)
{
    /* 開機畫面 */
    if (state == ST_BOOT) {
        /* R1.1 R1.2 */
        print_line(1, "Press any key");
        print_line(2, "to start");
        /* 七段已在 enter_state 設為全暗，LED 亦已全暗 */
        return;
    }

    /* 倒數畫面 */
    if (state == ST_COUNTDOWN) {
        /* 擋板固定在 x = 56 */
        fill_rect(56, 0, 16, 8, 1);   /* 上擋板 */
        fill_rect(56, 56, 16, 8, 1);  /* 下擋板 */

        /* 顯示倒數數字 (3,2,1) */
        char buf[24];
        int sec = cd_left_s(&cd);     /* 3,2,1 */
        sprintf(buf, "%d", sec);
        draw_text(60, 24, buf);       /* 8×16 字型 */

        /* 七段已在 enter_state 設為 0000 */
        return;
    }

    /* 遊戲畫面 */
    if (state == ST_PLAY) {
        /* 擋板 */
        fill_rect(paddle_top_x, 0, 16, 8, 1);
        fill_rect(paddle_bot_x, 56, 16, 8, 1);
        /* 球 */
        ball_draw(&ball);
        /* 其他文字或 LED 可在此處加 */
        return;
    }
}
