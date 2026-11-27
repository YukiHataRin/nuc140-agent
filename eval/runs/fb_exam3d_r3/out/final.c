#include "exam.h"

/* ---------------  變數  --------------- */
static int state;
                     /* 0:init, 1:countdown, 2:play */
static uint32_t t_countdown;
          /* 只用於倒數計時 */
static int countdown;
                 /* 倒數剩餘秒數 */

static ExBall ball;
                   /* R3.1 R3.2 R3.3 */
static int paddle_up_x, paddle_up_y;
  /* 上擋板位置 (56,0) */
static int paddle_down_x, paddle_down_y;
 /* 下擋板位置 (vr_pos(16),56) */

static int score_up, score_down;
      /* R6.1-6.4 */

/* UART 送出計時器 */
static uint32_t t_uart_tx;

/* UART 接收緩衝 */
static char uart_buf[16];
static int uart_idx = 0;

/* ---------------  初始化  --------------- */
void app_init(void)
{
    state = 0;                        /* R1.1 開機畫面 */
    seg_clear();                      /* R1.2 七段全暗 */
    led_count(0);                     /* R1.3 LED 0000 */
    timer_reset(&t_countdown);         /* 重新設定倒數計時 */
    countdown = 3;                    /* R2.2 初始倒數 3 秒 */
    score_up = score_down = 0;         /* 初始分數 0 */
    paddle_up_x = 56; paddle_up_y = 0; /* 上擋板固定位置 */
    paddle_down_x = vr_pos(16); paddle_down_y = 56; /* 下擋板初始位置 */
    ball_init(&ball, 60, 28, 8, 8, 0, 0, 127, 63, 20); /* R3.1 R3.2 R3.3 */
    ball_stop(&ball);                 /* 先停止，倒數期間不動 */

    /* UART 初始化 */
    uart_begin(0, 115200);            /* R7.1 送出下方擋板 x 每 100 ms */
    timer_reset(&t_uart_tx);          /* 送出計時器 */

    /* PWM 音效啟用，使用 pwm_beep() 直接控制 */
    sound_use_pwm(1);                 /* R8.1‑R8.3 使 pwm_beep 可用 */
}

/* ---------------  按鍵處理  --------------- */
void app_key(int k)
{
    /* 只在開機畫面時接受 1~9 進入倒數 */
    if (state == 0 && k >= KEY_1 && k <= KEY_9)
    {
        state = 1;                    /* R1.4 進入倒數 */
        timer_reset(&t_countdown);     /* 重新開始倒數計時 */
    }
}

/* ---------------  其他  --------------- */
void app_pb15(void) {}

void app_tick(void)
{
    /* 倒數倒計時 */
    if (state == 1 && every(&t_countdown, 1000))
    {
        countdown--;
        if (countdown <= 0)
        {
            state = 2;                /* R2.4 3 秒後進入遊戲 */
            /* 初始化球方向 */
            int dir = rand_int(0, 3); /* R3.3 */
            switch (dir) {
                case 0: ball.dx =  1; ball.dy =  1; break;
                case 1: ball.dx =  1; ball.dy = -1; break;
                case 2: ball.dx = -1; ball.dy =  1; break;
                case 3: ball.dx = -1; ball.dy = -1; break;
            }
            ball_go(&ball);           /* 開始移動 */
        }
    }

    /* 球移動 */
    if (state == 2 && ball_move(&ball))
    {
        /* 先判斷擋板碰撞 */
        if (ball_paddle(&ball, paddle_up_x, paddle_up_y, 16, 8))
        {
            score_up++;               /* R6.1 */
            pwm_beep(459, 96);        /* R8.2 */
            ball.dy = -ball.dy;       /* R5.1 */
        }
        else if (ball_paddle(&ball, paddle_down_x, paddle_down_y, 16, 8))
        {
            score_down++;             /* R6.2 */
            pwm_beep(459, 96);        /* R8.2 */
            ball.dy = -ball.dy;       /* R5.1 */
        }
        else
        {
            /* 牆壁碰撞 */
            int hit = ball_walls(&ball); /* 內部已將球推回畫面內 */
            if (hit & BALL_LEFT || hit & BALL_RIGHT)
            {
                ball.dx = -ball.dx;    /* R5.2 */
                pwm_beep(226, 16);     /* R8.1 */
            }
            if (hit & BALL_TOP)
            {
                ball.dy = -ball.dy;    /* R5.3 */
                score_up--;            /* R6.3 */
                pwm_beep(490, 257);    /* R8.3 */
            }
            if (hit & BALL_BOTTOM)
            {
                ball.dy = -ball.dy;    /* R5.3 */
                score_down--;          /* R6.4 */
                pwm_beep(490, 257);    /* R8.3 */
            }
        }
    }

    /* 每 100 ms 送出下擋板位置 */
    if (state == 2 && every(&t_uart_tx, 100))
    {
        link_send('B', paddle_down_x); /* R7.1 */
    }

    /* 接收 UART 指令更新上擋板 */
    if (state == 2) /* R7.2-7.3 只在遊戲中處理 UART */
    {
        int c = uart_getc();
        if (c >= 0)
        {
            if (c == '\n')
            {
                uart_buf[uart_idx] = 0;
                if (uart_buf[0] == 'B')
                {
                    int val = atoi(uart_buf + 1);
                    if (val < 0) val = 0;
                    if (val > 112) val = 112;
                    paddle_up_x = 112 - val; /* R7.2 */
                }
                uart_idx = 0;
            }
            else
            {
                if (uart_idx < 15) uart_buf[uart_idx++] = c;
            }
        }
    }

    /* 更新下擋板位置根據 VR1 */
    if (state == 2)
    {
        paddle_down_x = vr_pos(16); /* R4.1 R4.2 */
    }
}

void app_draw(void)
{
    char buf[24];

    /* 開機畫面 */
    if (state == 0)
    {
        print_line(1, "Press any key");
        print_line(2, "to start");
        return;
    }

    /* 倒數畫面 */
    if (state == 1)
    {
        /* 兩個擋板固定在 (56,0) 與 (56,56)  R2.1 */
        fill_rect(56, 0, 16, 8, 1);   /* R2.1 solid paddle */
        fill_rect(56, 56, 16, 8, 1);  /* R2.1 solid paddle */

        /* 倒數文字「3」→「2」→「1」於 (60,24)  R2.2 */
        sprintf(buf, "%d", countdown);
        draw_text(60, 24, buf);

        /* 七段顯示 0000  R2.3 */
        seg_show_zero(0);
        return;
    }

    /* 遊戲畫面（簡化） */
    if (state == 2)
    {
        /* 擋板位置 */
        fill_rect(paddle_up_x, paddle_up_y, 16, 8, 1);   /* 上擋板 */
        fill_rect(paddle_down_x, paddle_down_y, 16, 8, 1); /* 下擋板 */

        /* 球 */
        ball_draw(&ball); /* R3.1 */

        /* 七段顯示分數 */
        seg_pair_signed(score_up, score_down);      /* R6.5 */
    }
}
