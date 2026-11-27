/* answer.c – Brick Breaker – P1~P6 (開機、遊戲、球移動、音效、暫停、漏接、結算) */
#include "exam.h"
#include "assets/brick_logo.h"

/* ---------- 參數 ---------- */
enum { ST_READY, ST_PLAY, ST_PAUSE, ST_CLEAR, ST_OVER };
static int state;

/* ---------- 變數 ---------- */
static int paddle_x;          /* 擋板左上 x */
static int ball_x, ball_y;    /* 球左上 x,y */
static int ball_dx, ball_dy;  /* 球方向 */
static int ball_fired;        /* 0=等待 1=發射中 */
static int bricks[3][8];      /* 0=消失 1=存在 */
static int bricks_destroyed;  /* 已破磚數 */
static int score;             /* 分數 */
static int life;              /* 生命 */

/* ---------- 時間器 ---------- */
static uint32_t t_ball;       /* 球移動間隔 */
static uint32_t t_snd;        /* 音效開始時間 */
static int snd_dur;           /* 音效持續時間(ms) */
static int snd_active;        /* 音效是否正在播放 */

/* ---------- 內部函式 ---------- */

/* R1.1 開機顯示 brick_logo 128×24 */
static void draw_ready(void)
{
    draw_bitmap(0, 0, &img_brick_logo);        /* R1.1 */
    print_line(2, "Brick Breaker");            /* R1.1 */
    print_line(3, "Press any key");            /* R1.1 */
    seg_clear();                               /* R1.1: 七段全暗 */
    led_mask(0);                               /* R1.1: LED 全暗 */
}

/* R1.2 按 1‑9 任意鍵進入遊戲，設定 srand */
static void enter_play(void)
{
    state = ST_PLAY;
    /* 初始分數、生命、LED */
    score = 0;            /* R2.3: 只亮最右一位 */
    life = 3;             /* R2.3: LED 1110 */
    seg_show(score);
    led_count(life);
    /* 球初始位置（擋板上方） */
    paddle_x = vr_map(0, 112);
    ball_x = paddle_x + 7;
    ball_y = 58;
    ball_fired = 0;
    /* 初始化磚塊 */
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 8; c++)
            bricks[r][c] = 1;   /* R2.1: 3 排 8 塊 */
    bricks_destroyed = 0;
    /* 時間器重設 */
    timer_reset(&t_ball);
    snd_active = 0;
}

/* ---------- 入口函式 ---------- */

void app_init(void)
{
    state = ST_READY;
    seg_clear();
    led_mask(0);
    timer_reset(&t_ball);
    snd_active = 0;
}

void app_key(int k)
{
    /* 只在開機畫面處理按鍵，避免其他狀態誤觸 */
    if (state == ST_READY) {
        if (k >= KEY_1 && k <= KEY_9) {
            enter_play();        /* R1.2 */
        }
        return;
    }
    /* 之後的按鍵處理留給遊戲中實作 */
    if (state == ST_PLAY) {
        /* 發射球 */
        if (k == KEY_5 && !ball_fired) {
            ball_fired = 1;
            ball_dx = 1;          /* R3.1 */
            ball_dy = -1;         /* R3.1 */
        }
    }
    /* 結算畫面按任意鍵回開機 */
    if (state == ST_CLEAR || state == ST_OVER) {
        if (k >= KEY_1 && k <= KEY_9) {
            state = ST_READY;
            seg_clear();
            led_mask(0);
            timer_reset(&t_ball);
            snd_active = 0;
        }
    }
}

void app_pb15(void)
{
    /* PB15 只在遊戲中使用，切換暫停 */
    if (state == ST_PLAY) {
        game_pause_toggle();          /* R5.2 */
        if (game_paused()) {
            /* 暫停時停止音效 */
            pwm_off();
            snd_active = 0;
        }
    }
}

void app_tick(void)
{
    /* ---------- 音效結束判斷 ---------- */
    if (snd_active && now_ms() - t_snd >= snd_dur) {
        pwm_off();
        snd_active = 0;
    }

    /* ---------- 暫停時不做任何遊戲邏輯 ---------- */
    if (game_paused()) return;

    if (state == ST_PLAY) {
        /* 擋板跟隨 VR1 */
        paddle_x = vr_map(0, 112);          /* R2.2 */

        /* 球在擋板上方等待發射 */
        if (!ball_fired) {
            ball_x = paddle_x + 7;
            ball_y = 58;
        } else {
            /* 球移動間隔決定 */
            uint32_t period = 25;
            if (bricks_destroyed >= 16) period = 15;
            else if (bricks_destroyed >= 8) period = 20;
            if (every(&t_ball, period)) {
                /* 牆壁反彈 */
                int nx = ball_x + ball_dx;
                int ny = ball_y + ball_dy;
                if (nx < 0 || nx > 126) ball_dx = -ball_dx;
                if (ny < 0) ball_dy = -ball_dy;
                ball_x += ball_dx;
                ball_y += ball_dy;

                /* 擋板反彈 */
                if (ball_dy == 1 && ball_y == 58 &&
                    ball_x + 1 >= paddle_x && ball_x <= paddle_x + 15) {
                    ball_dy = -1;
                    if (ball_x + 1 <= paddle_x + 7) ball_dx = -1;
                    else ball_dx = 1;
                    /* 擋板音效 */
                    pwm_tone(523);          /* R4.1 */
                    t_snd = now_ms();
                    snd_dur = 80;
                    snd_active = 1;
                }

                /* 磚塊碰撞 */
                int hit = 0;
                for (int r = 0; r < 3 && !hit; r++) {
                    for (int c = 0; c < 8 && !hit; c++) {
                        if (bricks[r][c]) {
                            int bx = 1 + 16 * c;
                            int by = 2 + 6 * r;
                            if (rect_overlap(ball_x, ball_y, 2, 2,
                                             bx, by, 14, 4)) {
                                bricks[r][c] = 0;
                                bricks_destroyed++;
                                /* 分數 */
                                if (r == 0) score += 30;
                                else if (r == 1) score += 20;
                                else score += 10;
                                /* 球反彈 */
                                ball_dy = -ball_dy;
                                /* 磚塊音效 */
                                if (r == 0) pwm_tone(1046);
                                else if (r == 1) pwm_tone(784);
                                else pwm_tone(659);
                                t_snd = now_ms();
                                snd_dur = 80;
                                snd_active = 1;
                                hit = 1;
                            }
                        }
                    }
                }

                /* 漏接判定 */
                if (ball_y > 61) {
                    life--;
                    led_count(life);          /* R5.1: LED 1110→1100→1000→0000 */
                    pwm_tone(262);          /* R5.1 */
                    t_snd = now_ms();
                    snd_dur = 300;
                    snd_active = 1;
                    ball_fired = 0;
                    ball_x = paddle_x + 7;
                    ball_y = 58;
                    if (life <= 0) state = ST_OVER;
                }
            }
        }

        /* 更新顯示 */
        seg_show(score);          /* R2.3 */
        led_count(life);          /* R2.3 */

        /* 檢查結束條件 */
        if (bricks_destroyed >= 24) {
            state = ST_CLEAR;
            /* 播放《給愛麗絲》前 9 個音符（每個 200 ms，間隔 20 ms） */
            static const int notes[] = {
                1319,200, 1245,200, 1319,200, 1245,200,
                1319,200, 988,200, 1175,200, 1047,200, 880,200
            };
            melody_play(notes, 9, 20);
        }
    }
}

void app_draw(void)
{
    if (state == ST_READY) {
        draw_ready();          /* R1.1 */
        return;
    }

    /* ---------- 遊戲中畫面 ---------- */
    if (state == ST_PLAY) {
        /* 擋板 16×2 */
        fill_rect(paddle_x, 60, 16, 2, 1);
        /* 球 2×2 */
        fill_rect(ball_x, ball_y, 2, 2, 1);
        /* 磚塊 3×8 */
        for (int r = 0; r < 3; r++) {
            for (int c = 0; c < 8; c++) {
                if (bricks[r][c]) {
                    int x = 1 + 16 * c;          /* R2.1 */
                    int y = 2 + 6 * r;
                    fill_rect(x, y, 14, 4, 1);
                }
            }
        }
    }

    /* ---------- 暫停畫面 ---------- */
    if (game_paused()) {
        print_line_center(2, "PAUSE");   /* R5.2: 第 2 行置中 */
    }

    /* ---------- 結算畫面 ---------- */
    if (state == ST_CLEAR || state == ST_OVER) {
        /* 清空 LCD */
        fill_rect(0, 0, LCD_W, LCD_H, 0);
        /* 大字 8×16 */
        if (state == ST_CLEAR) print_line(1, "Clear!");
        else print_line(1, "Game Over");
        /* 小字 5×7 */
        char buf[20];
        sprintf(buf, "Score:%d", score);
        draw_text5x7(0, 48, buf);
    }
}
