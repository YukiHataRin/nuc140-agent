/* answer.c – 完成球的初始化與移動、碰撞、分數、七段顯示、UART 控制上方擋板、下方擋板位置同步
   以及 PWM 音效（R8.1‑R8.3） */

#include "exam.h"

/* --------------------------------------------------------------------- */
/* 1. 狀態定義與全域變數                                         */
/* --------------------------------------------------------------------- */
enum { STATE_INIT, STATE_COUNTDOWN, STATE_GAME };   /* 之後的狀態保留 */

static int state;                /* 目前遊戲狀態 */
static uint32_t t_countdown;     /* 倒數計時器 (未實作倒數邏輯，僅保留) */
static ExCountdown cd_countdown; /* R2.3 3 秒倒數 */

/* 球物件（R3.1、R3.2） */
static ExBall b;                 /* 球 */

/* 分數（R6.1‑R6.4） */
static int score_up;             /* 上方玩家分數 */
static int score_down;           /* 下方玩家分數 */

/* UART 相關（R7.1‑R7.3） */
static uint32_t t_uart;          /* 每 100 ms 送出下方擋板位置 */
static int upper_x;              /* 上方擋板 x，從 UART 讀取 */

/* --------------------------------------------------------------------- */
/* 2. 開機時執行一次的初始化                                 */
/* --------------------------------------------------------------------- */
void app_init(void)
{
    /* 初始狀態為開機畫面 */
    state = STATE_INIT;

    /* 重新設定倒數計時器 (後續倒數時會用到) */
    timer_reset(&t_countdown);

    /* 7段全暗、LED 全熄 */
    seg_clear();
    led_count(0);

    /* UART 開啟 115200 (R7.1) */
    uart_begin(0, 115200);

    /* 亂數種子：每次開機不同 */
    rand_seed_hw();

    /* UART 送出計時器 */
    timer_reset(&t_uart);

    /* 上方擋板初始位置（倒數時固定） */
    upper_x = 56;

    /* 使 PWM 以非阻塞方式播放音效 (R8.1‑R8.3) */
    sound_use_pwm(1);
}

/* --------------------------------------------------------------------- */
/* 3. 按鍵處理：1~9 任意鍵開始倒數                                 */
/* --------------------------------------------------------------------- */
void app_key(int k)
{
    /* 只在開機畫面時響應 1~9 任意鍵 */
    if (state == STATE_INIT && k >= KEY_1 && k <= KEY_9)
    {
        /* 進入倒數狀態（後續功能會實作倒數） */
        state = STATE_COUNTDOWN;

        /* 重新設定倒數計時器 */
        timer_reset(&t_countdown);

        /* R2.3 開始 3 秒倒數 */
        cd_start(&cd_countdown, 3000);

        /* 重設分數 */
        score_up = score_down = 0;

        /* 上方擋板固定在 56 */
        upper_x = 56;
        return;
    }

    /* 進入遊戲中時，按 1 重新開始（R8.1） */
    if (state == STATE_GAME && k == KEY_1)
    {
        /* 重新進入倒數，重設所有變數 */
        state = STATE_COUNTDOWN;
        timer_reset(&t_countdown);
        cd_start(&cd_countdown, 3000);

        /* 重設分數 */
        score_up = score_down = 0;

        /* 上方擋板固定在 56 */
        upper_x = 56;
        return;
    }
}

/* --------------------------------------------------------------------- */
/* 4. PB15 事件（此功能尚未使用，保持空實作）                         */
/* --------------------------------------------------------------------- */
void app_pb15(void)
{
    /* 本項不需要任何操作 */
}

/* --------------------------------------------------------------------- */
/* 5. 每 1ms 呼叫一次的邏輯（新增球的移動與碰撞、UART 送/收）       */
/* --------------------------------------------------------------------- */
void app_tick(void)
{
    /* 只在倒數期間處理倒數結束，並阻止遊戲邏輯（如 VR1/UART 擋板更新） */
    if (state == STATE_COUNTDOWN)
    {
        /* R2.3 倒數結束 → 進入遊戲中 */
        if (cd_done(&cd_countdown))
        {
            /* 進入遊戲中，初始化球（R3.1、R3.2） */
            state = STATE_GAME;

            /* 球初始位置 (60,28) */
            ball_init(&b, 60, 28, 8, 8, 0, 0, 127, 63, 20);

            /* 隨機選擇四個斜方向之一 */
            int dir = rand_int(0, 3);
            int dx = (dir & 1) ? 1 : -1;      /* 0,2 → -1 ; 1,3 → +1 */
            int dy = (dir & 2) ? 1 : -1;      /* 0,1 → -1 ; 2,3 → +1 */
            ball_launch(&b, dx, dy);
        }
        return;   /* 阻止其他遊戲邏輯（如 VR1/UART 擋板更新） */
    }

    /* UART 送出下方擋板位置（R7.1） */
    if (state == STATE_GAME && every(&t_uart, 100))
    {
        int lower_x = vr_pos(16);          /* VR1 0~4095 → 0~112 */
        link_send('B', lower_x);
    }

    /* UART 讀取上方擋板位置（R7.2、R7.3） */
    if (state == STATE_GAME)
    {
        char tag;
        int val;
        while (link_recv(&tag, &val))
        {
            if (tag == 'B')
            {
                /* 上方擋板 x = 112 - 收到的數字，並限制 0~112 */
                int tmp = 112 - val;
                if (tmp < 0) tmp = 0;
                if (tmp > 112) tmp = 112;
                upper_x = tmp;               /* R7.3 */
            }
        }
    }

    /* 其餘遊戲邏輯（球移動、碰撞、分數計算等） */
    if (state == STATE_GAME)
    {
        /* 球每 20 ms 移動一次 */
        if (ball_move(&b))
        {
            /* 擋板位置：上方由 UART 控制，下方由 VR1 控制 */
            int lower_x = vr_pos(16);   /* VR1 0~4095 → 0~112 */
            /* upper_x 已由 UART 讀取 */

            /* 先判斷擋板碰撞，再判斷牆壁（R5.1‑R5.3） */
            int hit;
            hit = ball_paddle(&b, upper_x, 0, 16, 8);
            if (hit)
            {
                score_up++;                     /* R6.1 */
                pwm_beep(459, 96);              /* R8.2 */
            }
            hit = ball_paddle(&b, lower_x, 56, 16, 8);
            if (hit)
            {
                score_down++;                   /* R6.2 */
                pwm_beep(459, 96);              /* R8.2 */
            }

            int wall = ball_walls(&b);
            if (wall & BALL_LEFT || wall & BALL_RIGHT)
            {
                pwm_beep(226, 16);              /* R8.1 */
            }
            if (wall & BALL_TOP)
            {
                score_up--;                     /* R6.3 */
                pwm_beep(490, 257);             /* R8.3 */
            }
            if (wall & BALL_BOTTOM)
            {
                score_down--;                   /* R6.4 */
                pwm_beep(490, 257);             /* R8.3 */
            }

            /* 更新七段顯示（R6.5） */
            seg_pair_signed(score_up, score_down);
        }
    }
}

/* --------------------------------------------------------------------- */
/* 6. 畫面更新：根據目前狀態畫出相應內容                           */
/* --------------------------------------------------------------------- */
void app_draw(void)
{
    /* 開機畫面：顯示文字、關閉 7段、LED 全熄 */
    if (state == STATE_INIT)
    {
        /* LCD 文字（8×16 字型） */
        print_line(1, "Press any key");
        print_line(2, "to start");

        /* 7段全暗 */
        seg_clear();

        /* LED 全熄（4 顆） */
        led_count(0);
    }

    /* 倒數畫面：顯示雙方擋板、倒數文字、7段全暗 */
    if (state == STATE_COUNTDOWN)
    {
        /* R2.1 上方擋板 (56,0) 16×8 */
        fill_rect(56, 0, 16, 8, 1);
        /* R2.2 下方擋板 (56,56) 16×8 */
        fill_rect(56, 56, 16, 8, 1);

        /* R2.3 倒數 3 秒，顯示 3、2、1 */
        char buf[24];
        sprintf(buf, "%d", cd_left_s(&cd_countdown));
        draw_text(60, 24, buf);

        /* R2.5 倒數期間 7段 “0000” */
        seg_show_zero(0);
    }

    /* 遊戲中畫面（R3.1、R3.2） */
    if (state == STATE_GAME)
    {
        /* 擋板位置：上方由 UART 控制，下方由 VR1 控制 */
        int lower_x = vr_pos(16);   /* VR1 0~4095 → 0~112 */
        /* upper_x 已由 UART 讀取 */

        /* 畫上方擋板 */
        fill_rect(upper_x, 0, 16, 8, 1);
        /* 畫下方擋板 */
        fill_rect(lower_x, 56, 16, 8, 1);

        /* 畫球 */
        ball_draw(&b);
    }
}
