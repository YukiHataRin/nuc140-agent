/* answer.c – Brick Breaker – 完成 R3.1‑R3.5 + R4.1‑R4.5 + R5.1‑R5.5 + R6.1‑R6.5 + R7.1 */
#include "exam.h"
#include "assets/brick_logo.h"

/* ------------------------------------------------------------ */
/*  狀態定義  */
enum { ST_INIT, ST_PLAY, ST_PAUSE, ST_CLEAR, ST_OVER };
static int state;

/* ------------------------------------------------------------ */
/*  其他全域變數  */
static int ball_x, ball_y;          /* 球座標 */
static int paddle_x;                /* 擋板座標 */
static int score;                   /* 分數  */
static int bricks[3][8];            /* 0=消失 1=存在 */
static int bricks_destroyed;        /* 已破磚數 */
static int life;                    /* 生命 0~3 */

/* 球狀態 */
static int ball_fired;              /* 0=等待發射 1=已發射 */
static int dx, dy;                  /* 方向 (+1/-1) */
static uint32_t t_ball;             /* 球移動計時器 */
static int ball_speed_ms;           /* 目前速度 */

/* ------------------------------------------------------------ */
/*  音效控制  */
static uint32_t t_snd;              /* 音效開始時間 */
static int snd_ms;                  /* 音效持續時間 */
static int snd_active;              /* 0=無音 1=有音 */

/* ------------------------------------------------------------ */
/*  進入遊戲時重設參數 */
static void init_game(void)
{
    paddle_x = vr_map(0, 112);    /* R2.2 */
    ball_x   = paddle_x + 7;      /* R2.5 */
    ball_y   = 58;
    ball_fired = 0;               /* R3.1 只在按 5 時發射 */

    score = 0;                    /* R2.3 */
    seg_show(score);
    led_count(3);                 /* R2.4 1110 */

    life = 3;                     /* R5.2 */

    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 8; c++)
            bricks[r][c] = 1;
    bricks_destroyed = 0;

    ball_speed_ms = 25;           /* R3.2 初始 25 ms */
    timer_reset(&t_ball);

    snd_active = 0;
}

/* ------------------------------------------------------------ */
/*  開機時執行一次  */
void app_init(void)
{
    state = ST_INIT;            /* R1.5 進入開機狀態 */

    seg_clear();                /* R1.4 七段全暗 */
    led_mask(0);                /* R1.4 LED 全暗 */
    ink_clear();                /* 清除任何 ink，確保畫面乾淨 */
}

/* ------------------------------------------------------------ */
/*  按鍵處理  */
void app_key(int k)
{
    /* 先忽略所有鍵，除非未暫停 */
    if (game_paused()) return;

    /* 進入遊戲 */
    if (state == ST_INIT) {
        if (k >= KEY_1 && k <= KEY_9) {   /* 任意鍵 1~9 進入遊戲 */
            state = ST_PLAY;              /* R1.5 */
            srand((unsigned)now_ms());    /* 產生亂數種子，待實作 */

            init_game();                  /* 初始化遊戲參數 */
            return;
        }
        return;
    }

    /* 重新開始（失敗/勝利） */
    if (state == ST_OVER || state == ST_CLEAR) {
        if (k >= KEY_1 && k <= KEY_9) {
            state = ST_INIT;
            seg_clear();
            led_mask(0);
            ink_clear();
            return;
        }
    }

    /* 只在遊戲中處理按鍵 5 發射球 */
    if (state == ST_PLAY && k == KEY_5 && !ball_fired) {
        ball_fired = 1;                   /* R3.1 只在等待時有效 */
        dx = 1; dy = -1;                  /* R3.1 方向 dx=+1,dy=-1 */
        timer_reset(&t_ball);              /* 重新計時 */
        return;
    }
}

/* ------------------------------------------------------------ */
/*  PB15 事件：暫停/恢復  */
void app_pb15(void)
{
    /* 直接切換暫停狀態，並立即停止音效 */
    if (!game_paused()) {
        game_pause(1);                    /* R5.4 暫停 */
        state = ST_PAUSE;
        pwm_off();                         /* 立即停止 PWM */
    } else {
        game_pause(0);                    /* R5.5 解除暫停 */
        state = ST_PLAY;
    }
}

/* ------------------------------------------------------------ */
/*  每 1 ms 呼叫  */
void app_tick(void)
{
    /* ---------- 暫停時停止所有動作 ---------- */
    if (game_paused()) {
        pwm_off();          /* R4.5 任何音效停止 */
        snd_active = 0;
        return;
    }

    /* ---------- 音效時長處理 ---------- */
    if (snd_active && now_ms() - t_snd >= snd_ms) {
        pwm_off();          /* R4.1‑R4.5 音效結束 */
        snd_active = 0;
    }

    if (state != ST_PLAY) return;

    /* 重新讀取 VR1 以更新擋板位置 */
    paddle_x = vr_map(0, 112);    /* R2.2 */

    /* 球在擋板上等待發射（位置已在 app_tick 設定） */
    if (!ball_fired) {
        ball_x = paddle_x + 7;    /* R2.5 */
        ball_y = 58;
    } else {
        /* 球移動 */
        if (every(&t_ball, ball_speed_ms)) {
            /* 先判斷牆壁反彈 */
            int next_x = ball_x + dx;
            int next_y = ball_y + dy;
            if (next_x < 0 || next_x > 126) dx = -dx;   /* R3.3 左右牆 */
            if (next_y < 0) dy = -dy;                  /* R3.3 上牆 */

            /* 更新位置 */
            ball_x += dx;
            ball_y += dy;

            /* 擋板反彈 */
            if (dy == 1 && ball_y == 58 &&
                ball_x + 1 >= paddle_x && ball_x <= paddle_x + 15) {
                dy = -1;                               /* R3.4 反彈 */
                if (ball_x + 1 <= paddle_x + 7) dx = -1;/* R3.4 左半 */
                else dx = 1;                            /* R3.4 右半 */

                /* 擋板碰撞音 523Hz 80ms  R4.1 */
                if (!snd_active) {
                    pwm_tone(523);
                    t_snd = now_ms();
                    snd_ms = 80;
                    snd_active = 1;
                }
            }

            /* 磚塊碰撞 */
            for (int r = 0; r < 3; r++) {
                for (int c = 0; c < 8; c++) {
                    if (!bricks[r][c]) continue;
                    int bx = 1 + 16 * c;
                    int by = 2 + 6 * r;
                    if (rect_overlap(ball_x, ball_y, 2, 2, bx, by, 14, 4)) {
                        bricks[r][c] = 0;                 /* 消失 */
                        dy = -dy;                         /* R3.5 反彈 */

                        /* 加分 */
                        if (r == 0) score += 30;
                        else if (r == 1) score += 20;
                        else score += 10;
                        seg_show(score);                  /* R2.3 更新分數 */

                        bricks_destroyed++;               /* R3.2 速度變化 */

                        /* 速度調整 R7.1 */
                        if (bricks_destroyed <= 7) ball_speed_ms = 25;      /* 0‑7 */
                        else if (bricks_destroyed <= 15) ball_speed_ms = 20; /* 8‑15 */
                        else ball_speed_ms = 15;                            /* 16+ */
                        timer_reset(&t_ball);              /* 重新計時 */

                        /* 磚塊碰撞音 80ms  R4.2‑R4.4 */
                        if (!snd_active) {
                            int freq = 0;
                            if (r == 0) freq = 1046;   /* 上排 */
                            else if (r == 1) freq = 784;/* 中排 */
                            else freq = 659;           /* 下排 */
                            pwm_tone(freq);
                            t_snd = now_ms();
                            snd_ms = 80;
                            snd_active = 1;
                        }

                        goto after_brick;                  /* 只碰到一塊 */
                    }
                }
            }
            after_brick: ;
        }
    }

    /* ---------- 漏接判定 ---------- */
    if (ball_y > 61) {
        /* 漏接音 262Hz 300ms  R4.5 */
        if (!snd_active) {
            pwm_tone(262);
            t_snd = now_ms();
            snd_ms = 300;
            snd_active = 1;
        }

        /* 生命減 1，LED 1110→1100→1000→0000  R5.2 */
        life--;
        if (life < 0) life = 0;
        led_count(life);

        /* 球重置  R5.3 */
        ball_fired = 0;
        ball_x = paddle_x + 7;
        ball_y = 58;

        /* 生命為 0 → 失敗  R5.1 */
        if (life == 0) {
            state = ST_OVER;
            pwm_off();
            snd_active = 0;
        }
    }

    /* ---------- 全部磚塊消除 → 勝利  R6.1  R7.1 */
    static int cleared_played = 0;   /* 只播放一次旋律 */
    if (bricks_destroyed == 24 && state == ST_PLAY) {
        state = ST_CLEAR;
        /* 播放《給愛麗絲》前 9 音  R6.4 */
        if (!cleared_played) {
            static const int alice[] = {1319,1245,1319,1245,1319,988,1175,1047,880};
            melody_notes(alice, 9, 200, 20);
            cleared_played = 1;
        }
    }
}

/* ------------------------------------------------------------ */
/*  每 20 ms 呼叫  */
void app_draw(void)
{
    char buf[32];

    if (state == ST_INIT) {
        /* R1.1 画布图像 */
        draw_bitmap(0, 0, &img_brick_logo);

        /* R1.2 文字 “Brick Breaker” */
        print_line(2, "Brick Breaker");

        /* R1.3 文字 “Press any key” */
        print_line(3, "Press any key");
        return;
    }

    if (state == ST_PAUSE) {
        /* 置中顯示 PAUSE (x=44, y=32)  R5.4 */
        draw_text(44, 32, "PAUSE");
        return;
    }

    if (state == ST_OVER) {
        /* 失敗畫面  R6.2 */
        print_line(1, "Game Over");
        sprintf(buf, "Score:%d", score);
        draw_text5x7(0, 48, buf);
        return;
    }

    if (state == ST_CLEAR) {
        /* 勝利畫面  R6.1 */
        print_line(1, "Clear!");
        sprintf(buf, "Score:%d", score);
        draw_text5x7(0, 48, buf);
        return;
    }

    /* ---------- 遊戲中 ---------- */
    /* 球在擋板上等待發射（位置已在 app_tick 設定） */

    /* 畫磚塊 3 排 8 列 14×4 實心方塊 */
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 8; c++) {
            if (bricks[r][c]) {
                int x = 1 + 16 * c;   /* R2.1 */
                int y = 2 + 6 * r;
                fill_rect(x, y, 14, 4, 1);   /* 14×4 實心 */
            }
        }
    }

    /* 畫擋板 16×2 實心 */
    fill_rect(paddle_x, 60, 16, 2, 1);   /* R2.2 */

    /* 畫球 2×2 實心 */
    fill_rect(ball_x, ball_y, 2, 2, 1);   /* R2.5 */
}
