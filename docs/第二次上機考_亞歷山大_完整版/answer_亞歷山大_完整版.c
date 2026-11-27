/* answer.c – 第二次上機考【亞歷山大】完整版（verified_5 + 攻擊間隔修正）
 * 時停間隔 T = 5~7 秒（從開局或上一次攻擊結束算起）：前 T-3 秒正常遊戲，最後 3 秒畫審判預告，T 到了進入時停。 */
#include "exam.h"
#include "assets/alexander.h"

/* ---------- 狀態 ---------- */
enum { ST_INIT, ST_PLAY, ST_PREVIEW, ST_PAUSE, ST_ATTACK, ST_OVER };
static int state;

/* ---------- 玩家、血量、LED、七段 ---------- */
static int px, py;          /* 玩家左上角座標 */
static int hp;              /* 亞歷山大血量（128~0） */
static int lives;           /* 玩家生命（3~0） */
static int dir;             /* 方向 0=停 2=上 4=左 6=右 8=下 */

/* ---------- 子彈 ---------- */
static ExObj bullet;        /* 只允許一發子彈 */

/* ---------- 時間器 ---------- */
static uint32_t t_move;     /* 50 ms 走路 */
static uint32_t t_seg;      /* 100 ms 7段更新 */
static uint32_t t_bullet;   /* 25 ms 子彈移動 */
static uint32_t t_cd;       /* 500 ms CD */
static uint32_t t_rand;     /* 下一預告間隔 */
static uint32_t t_pre;      /* 預告持續 3 s */
static uint32_t t_pause_start; /* 時停開始 */
static uint32_t t_black_start;  /* 塗黑開始 */
static uint32_t t_seg_time;/* 0.1 秒計數 */
static uint32_t rand_interval; /* 5~7 秒間隔 */

/* ---------- 審判 ---------- */
static int attack_type;     /* 0=縱向 1=橫向 */
static int a, b;           /* 位置參數 */
static int hit_done;       /* 只判斷一次 */

/* ---------- 進入遊戲的初始化 ---------- */
static void start_game(void)
{
    px = (LCD_W - 2) / 2;
    py = (24 + 58) / 2;
    hp = 128;
    lives = 3;
    dir = 0;
    t_seg_time = 0;
    timer_reset(&t_move);
    timer_reset(&t_seg);
    timer_reset(&t_bullet);
    timer_reset(&t_cd);
    timer_reset(&t_rand);
    rand_interval = rand_int(5000, 7000);
    timer_reset(&t_rand);
    bullet.on = 0;
    seg_show_dp(t_seg_time, 1);
    led_count(lives);
    state = ST_PLAY;
}

/* ---------- 入口函式 ---------- */
void app_init(void)
{
    state = ST_INIT;
    seg_clear();
    led_mask(0);
    game_pause(0);
}

void app_key(int k)
{
    if (state == ST_INIT) {
        srand(now_ms());
        start_game();
        return;
    }
    if (state != ST_PLAY && state != ST_PREVIEW) return;

    if (k == KEY_2) dir = 2;
    else if (k == KEY_4) dir = 4;
    else if (k == KEY_6) dir = 6;
    else if (k == KEY_8) dir = 8;
    else if (k == KEY_5) dir = 0;

    if (k == KEY_3) {
        if (!bullet.on && cooldown(&t_cd, 500)) {
            bullet.on = 1;
            bullet.x = px;
            bullet.y = py - 2;
            bullet.w = 2;
            bullet.h = 2;
            bullet.vx = 0;
            bullet.vy = -1;
            bullet.img = 0;
        }
    }
}

void app_pb15(void) {}

/* ---------- 每 1 ms 呼叫 ---------- */
void app_tick(void)
{
    /* ---------- 7段時間 ---------- */
    if ((state == ST_PLAY || state == ST_PREVIEW) && every(&t_seg, 100)) {
        t_seg_time++;
        seg_show_dp(t_seg_time, 1);
    }

    /* ---------- 玩家移動 ---------- */
    if ((state == ST_PLAY || state == ST_PREVIEW) && every(&t_move, 50)) {
        if (dir == 2) py--;
        else if (dir == 8) py++;
        else if (dir == 4) px--;
        else if (dir == 6) px++;
        px = clamp(px, 0, LCD_W - 2);
        py = clamp(py, 24, 58);
    }

    /* ---------- 子彈移動 ---------- */
    if ((state == ST_PLAY || state == ST_PREVIEW) && bullet.on && every(&t_bullet, 25)) {
        bullet.y += bullet.vy;
        if (bullet.y <= 23) {
            bullet.on = 0;
            hp -= 3;
            if (hp < 0) hp = 0;
        }
    }

    /* ---------- LED 生命顯示 ---------- */
    led_count(lives);

    /* ---------- 審判流程 ---------- */
    if (state == ST_PLAY) {
        if (every(&t_rand, rand_interval - 3000)) {   /* T-3 秒後開始預告，預告 3 秒後剛好是第 T 秒時停 */
            attack_type = rand_int(0, 1);
            if (attack_type == 0) a = rand_int(0, 107);
            else b = rand_int(24, 50);
            timer_reset(&t_pre);
            state = ST_PREVIEW;
        }
    } else if (state == ST_PREVIEW) {
        if (every(&t_pre, 3000)) {
            t_pause_start = now_ms();
            game_pause(1);
            state = ST_PAUSE;
        }
    } else if (state == ST_PAUSE) {
        if (now_ms() - t_pause_start >= 1500) {
            hit_done = 0;
            t_black_start = now_ms();
            state = ST_ATTACK;
        }
    } else if (state == ST_ATTACK) {
        if (!hit_done) {
            if (attack_type == 0) { /* 縱向 */
                /* 修正判斷式 */
                if (px <= a || px + 1 >= a + 20) {
                    lives--;
                    led_count(lives);
                    beep(1000, 100);
                }
            } else { /* 橫向 */
                /* 修正判斷式 */
                if (py <= b || py + 1 >= b + 10) {
                    lives--;
                    led_count(lives);
                    beep(1000, 100);
                }
            }
            hit_done = 1;
        }
        if (now_ms() - t_black_start >= 500) {
            timer_reset(&t_rand);
            rand_interval = rand_int(5000, 7000);
            timer_reset(&t_rand);
            game_pause(0);
            state = ST_PLAY;
        }
    }

    /* ---------- 結算判斷 ---------- */
    if (state == ST_PLAY) {
        if (hp <= 0 || lives <= 0) {
            state = ST_OVER;
            seg_show_dp(t_seg_time, 1);
        }
    }
}

/* ---------- 畫面 ---------- */
void app_draw(void)
{
    if (state == ST_INIT) {
        draw_bitmap(0, 0, &img_alexander);
        draw_line(0, 23, LCD_W - 1, 23, 1);
        print_line(2, "The Epic of");
        print_line(3, "Alexander");
    } else {
        draw_bitmap(0, 0, &img_alexander);
        draw_line(0, 23, LCD_W - 1, 23, 1);
        fill_rect(0, 61, hp, 3, 1);
        draw_rect(px, py, 2, 2, 1);
        if (bullet.on) draw_rect(bullet.x, bullet.y, 2, 2, 1);

        if (state == ST_PREVIEW || state == ST_PAUSE || state == ST_ATTACK) {
            if (attack_type == 0) {
                draw_line(a, 24, a, 60, 1);
                draw_line(a + 20, 24, a + 20, 60, 1);
            } else {
                draw_line(0, b, 127, b, 1);
                draw_line(0, b + 10, 127, b + 10, 1);
            }
        }
        if (state == ST_ATTACK) {
            if (attack_type == 0) {
                fill_rect(0, 24, a, 37, 1);
                fill_rect(a + 20, 24, 128 - (a + 20), 37, 1);
            } else {
                fill_rect(0, 24, 128, b - 24 + 1, 1);
                fill_rect(0, b + 10, 128, 60 - (b + 10) + 1, 1);
            }
        }

        if (state == ST_OVER) {
            if (hp <= 0) {
                print_line(1, "Complete");
                draw_text5x7(1, 40, "Sins of the Creator I");
            } else {
                print_line(1, "Failed");
                char buf[20];
                sprintf(buf, "Alexander HP:%d", hp);
                print_line(2, buf);
            }
        }
    }
}
