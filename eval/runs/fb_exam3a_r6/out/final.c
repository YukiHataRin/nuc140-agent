#include "exam.h"
#include "assets/brick_logo.h"

/* ---------------  state --------------- */
enum { ST_INIT, ST_PLAY, ST_WIN, ST_LOSE };
static int state;

/* ---------------  game data --------------- */
static int paddle_x;          /* 擋板左上角 x */
static int score;             /* 分數 */
static int life;              /* 生命 (0~3) */
static int bricks[3][8];      /* 0=消失 1=存在 */

/* ---------------  ball data --------------- */
static int ball_x, ball_y;    /* 球左上角 */
static int ball_dx, ball_dy;  /* 方向 */
static int ball_fired;        /* 0=等待發射 1=已發射 */
static uint32_t t_ball;       /* 球移動計時器 */
static uint32_t ball_period;  /* 每步間隔 ms (R7.1/7.2) */
static int bricks_destroyed;  /* 已破磚數 */

/* ---------------  sound data --------------- */
static uint32_t t_sound;      /* 音效計時器 */
static int sound_len;         /* 音效剩餘長度 ms */

/* ---------------  pause flag --------------- */
static int paused;            /* 0=遊戲中 1=暫停 */

/* ---------------  win flag --------------- */
static int win_played;        /* 只播放一次音樂 */

/* ---------------  init --------------- */
void app_init(void)
{
    state = ST_INIT;
    seg_clear();          /* R1.4: 7‑segment all dark */
    led_mask(0);          /* R1.5: LED all dark */
    timer_reset(&t_ball);
    timer_reset(&t_sound);
    sound_len = 0;
    paused = 0;
    win_played = 0;
}

/* ---------------  key handling --------------- */
void app_key(int k)
{
    /* 開機 → 遊戲 */
    if (state == ST_INIT && k >= KEY_1 && k <= KEY_9) {
        srand(now_ms());   /* R1.1‑5: set random seed */

        /* 初始化遊戲資料 */
        paddle_x = vr_map(0, 112);   /* 擋板位置 (R2.2) */
        score = 0;                   /* 分數 */
        life = 3;                    /* 生命 */
        seg_show(score);             /* R2.3: 分數右對齊 0 */
        led_mask(0xE);               /* R2.4: LED 1110 */

        /* 生成磚塊 (R2.1) */
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 8; ++c)
                bricks[r][c] = 1;    /* 1=存在 */

        /* 球初始位置 */
        ball_x = paddle_x + 7;
        ball_y = 58;
        ball_fired = 0;
        timer_reset(&t_ball);
        ball_period = 25;            /* 初始速度 25 ms */
        bricks_destroyed = 0;

        state = ST_PLAY;
        return;
    }

    /* 發射球 (R3.2) */
    if (state == ST_PLAY && k == KEY_5 && !ball_fired) {
        ball_dx = 1;
        ball_dy = -1;
        ball_fired = 1;
        timer_reset(&t_ball);
    }

    /* 重新開始 (從勝利/失敗畫面) */
    if ((state == ST_WIN || state == ST_LOSE) && k >= KEY_1 && k <= KEY_9) {
        /* 重新進入開機畫面 */
        state = ST_INIT;
        seg_clear();
        led_mask(0);
        win_played = 0;
    }
}

/* ---------------  PB15 (pause) --------------- */
void app_pb15(void)
{
    if (!paused) {                     /* 進入暫停 */
        game_pause(1);
        pwm_off();                     /* 停止任何音效 */
        paused = 1;
    } else {                           /* 取消暫停 */
        game_pause(0);
        paused = 0;
    }
}

/* ---------------  tick --------------- */
void app_tick(void)
{
    if (state != ST_PLAY) return;

    /* 若暫停則不更新遊戲邏輯 */
    if (paused) return;

    /* 擋板跟隨 VR1 (R2.2) */
    paddle_x = vr_map(0, 112);

    /* 球待發射時跟隨擋板 */
    if (!ball_fired) {
        ball_x = paddle_x + 7;
        ball_y = 58;
    } else if (every(&t_ball, ball_period)) {          /* R3.3: 每步間隔 */
        /* 先判斷牆 (R3.4) */
        int nx = ball_x + ball_dx;
        int ny = ball_y + ball_dy;
        if (nx < 0 || nx > 126) ball_dx = -ball_dx;
        if (ny < 0) ball_dy = -ball_dy;

        /* 移動 */
        ball_x += ball_dx;
        ball_y += ball_dy;

        /* 擋板碰撞 (R3.5) */
        if (ball_dy == 1 && ball_y == 58 &&
            ball_x + 1 >= paddle_x && ball_x <= paddle_x + 15) {
            ball_dy = -1;
            if (ball_x + 1 <= paddle_x + 7) ball_dx = -1;
            else ball_dx = 1;
            /* R4.1 擋板碰音 523Hz 80ms */
            pwm_tone(523);
            timer_reset(&t_sound);
            sound_len = 80;
        }

        /* 磚塊碰撞 (R3.6) */
        int hit = 0;
        for (int r = 0; r < 3 && !hit; ++r) {
            for (int c = 0; c < 8 && !hit; ++c) {
                if (bricks[r][c] &&
                    rect_overlap(ball_x, ball_y, 2, 2,
                                 1 + 16 * c, 2 + 6 * r, 14, 4)) {
                    bricks[r][c] = 0;          /* 消失 */
                    ball_dy = -ball_dy;        /* 反彈 */
                    /* 分數 (R3.7) */
                    if (r == 0) score += 30;
                    else if (r == 1) score += 20;
                    else score += 10;
                    seg_show(score);
                    hit = 1;
                    bricks_destroyed++;        /* R7.1/7.2 破磚計數 */

                    /* 更新速度 (R7.1/7.2) */
                    if (bricks_destroyed == 8) ball_period = 20;
                    else if (bricks_destroyed == 16) ball_period = 15;

                    /* R4.2/4.3/4.4 磚塊碰音 */
                    if (r == 0) pwm_tone(1046);
                    else if (r == 1) pwm_tone(784);
                    else pwm_tone(659);
                    timer_reset(&t_sound);
                    sound_len = 80;
                }
            }
        }

        /* 漏接判定 (R5.1) */
        if (ball_y > 61) {
            life--;
            led_count(life);          /* R5.2: LED 1110→1100… */
            ball_fired = 0;
            ball_x = paddle_x + 7;
            ball_y = 58;
            /* R4.5 漏接音 262Hz 300ms */
            pwm_tone(262);
            timer_reset(&t_sound);
            sound_len = 300;
        }
    }

    /* 音效結束處理 */
    if (sound_len > 0 && every(&t_sound, sound_len)) {
        pwm_off();
        sound_len = 0;
    }

    /* 檢查勝負 (R6.1‑R6.2) */
    int remaining = 0;
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 8; ++c)
            if (bricks[r][c]) remaining++;
    if (remaining == 0) {
        state = ST_WIN;
        win_played = 0;          /* 允許播放音樂一次 */
    } else if (life <= 0) {
        state = ST_LOSE;
    }

    /* 播放勝利音樂一次 (R6.3) */
    if (state == ST_WIN && !win_played) {
        static const int song[] = {1319,1245,1319,1245,1319,988,1175,1047,880};
        melody_notes(song, 9, 200, 20);
        win_played = 1;
    }
}

/* ---------------  draw --------------- */
void app_draw(void)
{
    /* ---------------  pause display --------------- */
    if (paused) {
        /* R5.4/5.5: PAUSE centered on line 2 */
        print_line_center(2, "PAUSE");
    }

    if (state == ST_INIT) {
        /* R1.1: logo 128×24 at (0,0) */
        draw_bitmap(0, 0, &img_brick_logo);
        /* R1.2: "Brick Breaker" on line 2 (y=32) */
        print_line(2, "Brick Breaker");
        /* R1.3: "Press any key" on line 3 (y=48) */
        print_line(3, "Press any key");
    } else if (state == ST_PLAY) {
        /* R2.1: draw bricks */
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 8; ++c) {
                if (bricks[r][c]) {
                    int x = 1 + 16 * c;
                    int y = 2 + 6 * r;
                    fill_rect(x, y, 14, 4, 1);   /* 14×4 實心方塊 */
                }
            }
        }
        /* R2.2: draw paddle */
        fill_rect(paddle_x, 60, 16, 2, 1);   /* 擋板 16×2 實心 */
        /* 球 (R3.1) */
        fill_rect(ball_x, ball_y, 2, 2, 1);
    } else if (state == ST_WIN) {
        /* R6.1: 大字 Clear! */
        print_line(1, "Clear!");
        /* R6.4: Score:xxx */
        char buf[20];
        sprintf(buf, "Score:%d", score);
        draw_text_small(0, 48, buf);
    } else if (state == ST_LOSE) {
        /* R6.2: 大字 Game Over */
        print_line(1, "Game Over");
        /* R6.4: Score:xxx */
        char buf[20];
        sprintf(buf, "Score:%d", score);
        draw_text_small(0, 48, buf);
    }
}
