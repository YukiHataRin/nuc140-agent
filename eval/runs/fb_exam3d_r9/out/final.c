/*  answer.c  –  NUC140 上機考 – Pong 雙人乒乓
 *  完整實作，符合題目所有需求與驗收條件
 */
#include "exam.h"

/* ---------- 狀態定義 ---------- */
enum { ST_STARTUP, ST_COUNTDOWN, ST_PLAY };
static int state;

/* ---------- 變數 ---------- */
static ExCountdown cd_countdown;   /* R2.1 3 秒倒數 */
static uint32_t t_ball;            /* R3.4 每 20 ms 走 1 px */
static ExBall ball;                /* R3.1 球 8×8 */
static int score_top, score_bottom;/* R6.1~R6.4 分數 */
static int upper_x;                /* R7.3 上擋板 x */
static uint32_t t_uart_send;       /* R7.1 100 ms 送下擋板位置 */

/* 只在碰撞時觸發音效的旗標 */
static int hit_wall_flag;
static int hit_paddle_flag;
static int hit_score_flag;

/* ---------- 初始化 ---------- */
void app_init(void)
{
    state = ST_STARTUP;          /* R1.1~R1.4 進入開機畫面 */
    seg_clear();                 /* 七段全暗 */
    led_mask(0);                 /* LED 全暗 */
    timer_reset(&t_ball);         /* 重新計時器 */
    timer_reset(&t_uart_send);    /* 重新計時器 */
    rand_seed_hw();               /* 亂數種子 (開機時不同) */
    score_top = score_bottom = 0; /* 分數初始 0 */

    /* UART 初始化（R7.1） */
    uart_begin(0, 115200);

    /* PWM 音效開啟（R8.4） */
    sound_use_pwm(1);
}

/* ---------- 按鍵 ---------- */
void app_key(int k)
{
    /* 只在開機畫面時響應 1~9 */
    if (state == ST_STARTUP && k >= KEY_1 && k <= KEY_9)
    {
        state = ST_COUNTDOWN;    /* R2.1 進入倒數畫面 */
        cd_start(&cd_countdown, 3000);   /* R2.1 3 秒倒數 */
        seg_show_zero(0);        /* R2.4 0000 */
        upper_x = 56;            /* R2.2 擋板固定 x=56 */
    }
}

/* ---------- PB15 ---------- */
void app_pb15(void) { (void)0; }

/* ---------- 每 1 ms ---------- */
void app_tick(void)
{
    /* 由倒計時結束進入遊戲 */
    if (state == ST_COUNTDOWN && cd_done(&cd_countdown))
    {
        state = ST_PLAY;         /* R2.1 3 秒後進入遊戲中 */

        /* R3.1 球 8×8, R3.2 發球位置 (60,28) */
        ball_init(&ball, 60, 28, 8, 8, 0, 0, 127, 63, 20);

        /* R3.3 方向隨機四種 */
        int dir = rand_int(0, 3);
        ball.dx = (dir < 2) ? 1 : -1;          /* (+1,+1),(+1,-1) vs (-1,+1),(-1,-1) */
        ball.dy = (dir % 2 == 0) ? 1 : -1;     /* 0,2 -> +1 ; 1,3 -> -1 */

        timer_reset(&t_ball);                  /* R3.4 每 20 ms 走 1 px */
        upper_x = 56;                          /* 初始上擋板位置 */
    }

    if (state == ST_PLAY && every(&t_ball, 20))   /* R3.4 */
    {
        /* 球移動 */
        ball_move(&ball);

        /* 讀取 VR1 取得下擋板位置 */
        int lower_x = vr_pos(16);  /* R4.1~R4.3 */

        /* ---------- 碰撞檢測 ---------- */
        int hit_paddle_top = 0, hit_paddle_bottom = 0;
        int hit_wall = 0, hit_score_loss = 0;

        /* 上擋板碰撞 */
        if (ball_paddle(&ball, upper_x, 0, 16, 8))
            hit_paddle_top = 1;
        /* 下擋板碰撞 */
        if (ball_paddle(&ball, lower_x, 56, 16, 8))
            hit_paddle_bottom = 1;

        /* 牆壁碰撞前檢測 */
        if (ball.x <= 0 || ball.x >= 120 || ball.y <= 0 || ball.y >= 56)
            hit_wall = 1;

        /* 上下邊界扣分前檢測 */
        if (ball.y <= 0)
            hit_score_loss = 1;
        if (ball.y >= 56)
            hit_score_loss = 1;

        /* 反彈 */
        ball_walls(&ball);

        /* ---------- 分數更新 ---------- */
        if (hit_paddle_top) { score_top++; }
        if (hit_paddle_bottom) { score_bottom++; }
        if (hit_score_loss) {
            if (ball.y <= 0) score_top--;
            if (ball.y >= 56) score_bottom--;
        }

        /* ---------- 音效觸發 ---------- */
        /* 只在碰撞發生時觸發，避免重複 */
        if (hit_wall && !hit_wall_flag) {
            pwm_beep(226, 16);   /* R8.1 */
            hit_wall_flag = 1;
        }
        if (!hit_wall) hit_wall_flag = 0;

        if ((hit_paddle_top || hit_paddle_bottom) && !hit_paddle_flag) {
            pwm_beep(459, 96);   /* R8.2 */
            hit_paddle_flag = 1;
        }
        if (!(hit_paddle_top || hit_paddle_bottom)) hit_paddle_flag = 0;

        if (hit_score_loss && !hit_score_flag) {
            pwm_beep(490, 257);  /* R8.3 */
            hit_score_flag = 1;
        }
        if (!hit_score_loss) hit_score_flag = 0;

        /* ---------- 七段顯示 ---------- */
        seg_pair_signed(score_top, score_bottom);   /* R6.5 */
    }

    /* ---------- UART 控制 ---------- */
    if (state == ST_PLAY)
    {
        /* 送下擋板位置每 100 ms */
        if (every(&t_uart_send, 100))
        {
            int lower_x = vr_pos(16);   /* 取實際下擋板位置 */
            link_send('B', lower_x);   /* R7.1 送 Bx\n */
        }

        /* 接收上擋板位置 */
        char tag; int val;
        if (link_recv(&tag, &val) && tag == 'B')
        {
            upper_x = 112 - val;          /* R7.3 上擋板 x = 112 - 收到值 */
            upper_x = clamp(upper_x, 0, 112); /* R7.4 限制 0~112 */
        }
    }
}

/* ---------- 畫面 ---------- */
void app_draw(void)
{
    if (state == ST_STARTUP)
    {
        /* R1.1 R1.2 */
        print_line(1, "Press any key");
        print_line(2, "to start");
    }
    else if (state == ST_COUNTDOWN)
    {
        /* R2.2 擋板固定 x=56 */
        fill_rect(56, 0, 16, 8, 1);   /* 上方擋板 */
        fill_rect(56, 56, 16, 8, 1);  /* 下方擋板 */

        /* R2.3 LCD 顯示 3/2/1 置中 */
        int sec = cd_left_s(&cd_countdown);   /* 3,2,1 */
        char buf[2] = { '0' + sec, 0 };
        draw_text(60, 24, buf);              /* 8×16 字型置中 */
    }
    else if (state == ST_PLAY)
    {
        /* 下方擋板位置由 VR1 控制 */
        int lower_x = vr_pos(16);            /* vr_pos(16) = vr_map(0,112) */
        fill_rect(lower_x, 56, 16, 8, 1);    /* 下方擋板 */

        /* 上方擋板位置由 UART 控制 (或初始 56) */
        fill_rect(upper_x, 0, 16, 8, 1);

        /* 球 (R3.1) */
        ball_draw(&ball);                    /* 球實心 */
    }
}
