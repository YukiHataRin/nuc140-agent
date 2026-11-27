/* answer.c – Pong 雙人乒乓（修正開機/倒數畫面行號與 UART 接收上方擋板位置計算） */
#include "exam.h"

/* ---------- 參數 ---------- */
#define BALL_W 8
#define BALL_H 8
#define PADDLE_W 16
#define PADDLE_H 8
#define PADDLE_Y_TOP 0
#define PADDLE_Y_BOT 56
#define BALL_START_X 60
#define BALL_START_Y 28
#define COUNTDOWN_SECONDS 3
#define MOVE_PERIOD_MS 20
#define UART_PERIOD_MS 100
#define SOUND_WALL_HZ 226
#define SOUND_WALL_MS 16
#define SOUND_PADDLE_HZ 459
#define SOUND_PADDLE_MS 96
#define SOUND_EDGE_HZ 490
#define SOUND_EDGE_MS 257

/* ---------- 狀態 ---------- */
enum { ST_BOOT, ST_COUNTDOWN, ST_PLAY };
static int state;

/* ---------- 變數 ---------- */
static ExBall ball;                     /* 球 */
static int paddle_top_x;                /* 上方擋板 x */
static int paddle_bot_x;                /* 下方擋板 x */
static int score_top;                   /* 上方分數 */
static int score_bot;                   /* 下方分數 */
static int countdown_sec;               /* 倒數剩餘秒 */

/* ---------- 時間器 ---------- */
static uint32_t t_move;                  /* 球移動 */
static uint32_t t_countdown;             /* 倒數 */
static uint32_t t_uart;                  /* UART 位置傳送 */

/* ---------- 內部函式 ---------- */
static void enter_boot(void)
{
    state = ST_BOOT;
    timer_reset(&t_move);
    timer_reset(&t_countdown);
    timer_reset(&t_uart);
    seg_clear();          /* R1.3 */
    led_mask(0);          /* R1.4 */
    score_top = score_bot = 0;
    paddle_top_x = 56;    /* 初始位置，會在倒數時固定 */
    paddle_bot_x = 56;
}

static void enter_countdown(void)
{
    state = ST_COUNTDOWN;
    timer_reset(&t_countdown);
    timer_reset(&t_move);
    timer_reset(&t_uart);
    seg_show_zero(0);     /* R2.6 */
    led_mask(0);
    paddle_top_x = 56;    /* R2.3 */
    paddle_bot_x = 56;    /* R2.4 */
    countdown_sec = COUNTDOWN_SECONDS;
}

static void enter_play(void)
{
    state = ST_PLAY;
    timer_reset(&t_move);
    timer_reset(&t_uart);
    /* 球隨機方向 */
    int dir = rand_int(0, 3);
    ball.dx = (dir & 1) ? 1 : -1;          /* R3.2 */
    ball.dy = (dir & 2) ? 1 : -1;
    ball.x = BALL_START_X;                 /* R3.1 */
    ball.y = BALL_START_Y;
    ball.w = BALL_W;
    ball.h = BALL_H;
    /* 只要碰到邊界就反彈，邊界設定為 x≤0 或 x≥120、y≤0 或 y≥56 */
    ball.x0 = 0; ball.y0 = 0; ball.x1 = 120; ball.y1 = 56;
    ball.period = MOVE_PERIOD_MS;
    ball.run = 1;
    seg_pair_signed(score_top, score_bot);  /* R6.5 */
    led_mask(0);
}

/* ---------- 入口 ---------- */
void app_init(void)
{
    uart_begin(0, 115200);   /* UART 0, 115200 */
    enter_boot();
}

void app_key(int k)
{
    if (state == ST_BOOT) {
        if (k >= KEY_1 && k <= KEY_9) {
            enter_countdown();            /* R1.5 */
        }
    } else if (state == ST_COUNTDOWN) {
        /* 任何鍵不影響倒數 */
    } else if (state == ST_PLAY) {
        /* 目前無按鍵功能 */
    }
}

void app_pb15(void) { /* 未使用 */ }

/* ---------- 主要邏輯 ---------- */
void app_tick(void)
{
    if (state == ST_COUNTDOWN) {
        if (every(&t_countdown, 1000)) {
            if (countdown_sec > 0) {
                countdown_sec--;
            }
            if (countdown_sec == 0) {
                enter_play(); /* R2.7 */
            }
        }
    } else if (state == ST_PLAY) {
        /* 球移動 */
        if (every(&t_move, MOVE_PERIOD_MS)) {          /* R3.3 */
            /* R4.1-4.3：每 20 ms 重新讀取 VR1，更新下方擋板位置 */
            paddle_bot_x = vr_pos(PADDLE_W);          /* R4.1-4.3 */

            ball_move(&ball);                         /* R3.3 */

            /* 擋板碰撞（先檢查上方，再檢查下方） */
            if (ball_paddle(&ball, paddle_top_x, PADDLE_Y_TOP, PADDLE_W, PADDLE_H)) { /* R5.1 */
                score_top++;                         /* R6.1 */
                seg_pair_signed(score_top, score_bot);
                pwm_beep(SOUND_PADDLE_HZ, SOUND_PADDLE_MS); /* R8.2 */
            } else if (ball_paddle(&ball, paddle_bot_x, PADDLE_Y_BOT, PADDLE_W, PADDLE_H)) { /* R5.2 */
                score_bot++;                         /* R6.2 */
                seg_pair_signed(score_top, score_bot);
                pwm_beep(SOUND_PADDLE_HZ, SOUND_PADDLE_MS); /* R8.2 */
            }

            /* 牆碰撞 */
            int walls = ball_walls(&ball);            /* R5.3-5.4 */
            if (walls & BALL_LEFT || walls & BALL_RIGHT) {          /* R5.5 */
                pwm_beep(SOUND_WALL_HZ, SOUND_WALL_MS); /* R8.1 */
            }
            if (walls & BALL_TOP) {                          /* R5.3 */
                score_top--;                                 /* R6.3 */
                seg_pair_signed(score_top, score_bot);
                pwm_beep(SOUND_EDGE_HZ, SOUND_EDGE_MS); /* R8.3 */
            }
            if (walls & BALL_BOTTOM) {                       /* R5.4 */
                score_bot--;                                 /* R6.4 */
                seg_pair_signed(score_top, score_bot);
                pwm_beep(SOUND_EDGE_HZ, SOUND_EDGE_MS); /* R8.3 */
            }
        }

        /* UART 位置傳送 – R7.1 */
        if (every(&t_uart, UART_PERIOD_MS)) {
            link_send('B', paddle_bot_x);
        }

        /* UART 接收 – R7.2, R7.3 */
        char tag;
        int val;
        while (link_recv(&tag, &val)) {
            if (tag == 'B') {
                if (val < 0) val = 0;
                if (val > 112) val = 112;
                paddle_top_x = 112 - val;              /* R7.3 */
            }
        }
    }
}

/* ---------- 畫面 ---------- */
void app_draw(void)
{
    if (state == ST_BOOT) {
        print_line(1, "Press any key");   /* R1.1 (行號 1) */
        print_line(2, "to start");        /* R1.2 (行號 2) */
    } else if (state == ST_COUNTDOWN) {
        print_line(1, "Press any key");   /* R2.1 (行號 1) */
        print_line(2, "to start");        /* R2.2 (行號 2) */
        /* 擋板固定 */
        fill_rect(paddle_top_x, PADDLE_Y_TOP, PADDLE_W, PADDLE_H, 1); /* R2.3 */
        fill_rect(paddle_bot_x, PADDLE_Y_BOT, PADDLE_W, PADDLE_H, 1); /* R2.4 */
        /* 倒數文字 */
        if (countdown_sec > 0) {
            char buf[2];
            buf[0] = '0' + countdown_sec;
            buf[1] = 0;
            draw_text(60, 24, buf);
        }
    } else if (state == ST_PLAY) {
        /* 擋板 */
        fill_rect(paddle_top_x, PADDLE_Y_TOP, PADDLE_W, PADDLE_H, 1); /* R3.4 */
        fill_rect(paddle_bot_x, PADDLE_Y_BOT, PADDLE_W, PADDLE_H, 1); /* R3.4 */
        /* 球 */
        fill_rect(ball.x, ball.y, ball.w, ball.h, 1);                 /* R3.1 */
    }
}
