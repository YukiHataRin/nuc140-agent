/* answer.c – Dino Run (P2 implementation) */
#include "exam.h"

/* ----------  全局變數 ---------- */
enum { ST_INIT, ST_PLAY, ST_OVER };
static int state;          /* 當前狀態 */
static int cur_zone;       /* VR1 目前區域 0:Easy 1:Normal 2:Hard */
static int top[3];         /* 排行榜前三名 */
static uint32_t t_vr;      /* VR1 讀取計時器 */

/* 角色 (恐龍) */
static ExBody dino;        /* 8×8 實心 */
static int score;          /* 本局分數 */

/* 障礙物 */
#define OBW 6
#define OBH 8
static int obs_x;          /* 左上角 x */
static uint32_t t_obs;     /* 障礙移動間隔 */
static int scored_flag;    /* 1 = 已計分，0 = 未計分 */

/* ----------  功能入口 ---------- */
static void start_game(void)
{
    /* 進入遊戲狀態，初始化角色、障礙、計時器 */
    body_init(&dino, 10, 48, 8, 8);          /* R2.2 */
    body_gravity(&dino, 300);                /* R2.10 */
    dino.grounded = 1;                       /* R2.2 初始站地 */
    timer_reset(&t_obs);                     /* R2.4/5/6 */
    obs_x = LCD_W;                           /* R2.3 */
    score = 0;
    scored_flag = 0;                          /* R3.1 */
    seg_show(score);                          /* R3.2 */
    state = ST_PLAY;
}

static void reset_to_init(void)
{
    /* 回到開機畫面 */
    state = ST_INIT;
    led_mask(0);                            /* LED 全暗 */
    seg_show(top[0]);                        /* R1.4 */
    timer_reset(&t_vr);                      /* R1.1/2/3 */
    cur_zone = vr_zone(3);
}

/* ----------  主要回呼 ---------- */
void app_init(void)
{
    /* 讀取排行榜，若 EEPROM 為空則以 0 初始化 */
    rank_fill(top, 3, 0);
    eeprom_load(0, top, sizeof top);
    seg_show(top[0]);                        /* R1.4 */
    led_mask(0);                             /* LED 全暗 */
    timer_reset(&t_vr);                      /* R1.1/2/3 */
    cur_zone = vr_zone(3);
    state = ST_INIT;

    /* UART 初始化（R4.1‑R4.4） */
    uart_begin(0, 115200);                   /* R4.1 */
}

void app_key(int k)
{
    /* 單條 if 條件鏈，避免多重判斷 */
    if (state == ST_INIT && k == KEY_5) {
        start_game();                         /* R1.5 */
    } else if (state == ST_PLAY && k == KEY_5 && dino.grounded) {
        body_jump(&dino, 150);                /* R2.9 */
        pwm_beep(880, 50);                    /* R6.1 */
    } else if (state == ST_PLAY && k == KEY_9) {
        reset_to_init();
    } else if (state == ST_OVER && k == KEY_9) {
        reset_to_init();
    }
}

void app_pb15(void) { /* 無效 */ }

void app_tick(void)
{
    /* ----------  開機畫面 VR1 讀取 ---------- */
    if (state == ST_INIT) {
        if (every(&t_vr, 20)) {               /* R1.1/2/3 */
            int z = vr_zone(3);
            if (z != cur_zone) {
                cur_zone = z;
                /* 變更區域後畫面會在 app_draw 重新繪製 */
            }
        }
        return;
    }

    /* ----------  受暫停影響的處理 ---------- */
    /* 只在暫停時仍要處理 UART 指令 */
    if (game_paused()) {
        /* UART 指令 (R4.2‑R4.4) */
        char cmd[16];
        int args[4];
        int n = uart_read_cmd(cmd, 16, args, 4);
        if (n >= 0) {
            if (str_is(cmd, "PAUSE")) game_pause(1);
            else if (str_is(cmd, "RESUME")) game_pause(0);
            else if (str_is(cmd, "BEST")) uart_printf("BEST %d\n", top[0]); /* R4.4 */
        }
        return; /* 暫停時不做任何遊戲邏輯 */
    }

    /* ----------  遊戲中 ---------- */
    /* LED 亮度 (R6.4) */
    led_bright_all(vr_percent());

    /* 障礙移動 (R2.3,4,5,6,7) */
    int base = (cur_zone == 0) ? 20 : (cur_zone == 1) ? 15 : 10;
    /* R7.1：每 5 分障礙物移動間隔減 2 ms */
    int period = base - 2 * (score / 5);
    /* R7.2：最少 6 ms */
    if (period < 6) period = 6;
    if (every(&t_obs, period)) {
        obs_x -= 1;
        if (obs_x + OBW < 0) {
            obs_x = LCD_W;                 /* R2.7 */
            scored_flag = 0;                /* R3.1 */
        }
    }

    /* 角色物理 (R2.11,12) */
    body_tick(&dino);                     /* 每 1 ms 更新位置 */
    if (body_land(&dino, 56)) {           /* R2.2 */
        dino.vy = 0;
    }

    /* 分數判定 (R3.1,2) */
    if (!scored_flag && obs_x + OBW < dino.x) { /* R3.1 */
        scored_flag = 1;
        score++;
        seg_show(score);                   /* R3.2 */
        pwm_beep(1320, 30);               /* R6.2 */
        link_send('S', score);             /* R4.1 */
    }

    /* 碰撞判定 (R3.3) */
    if (rect_overlap(dino.x, dino.y, dino.w, dino.h,
                    obs_x, 48, OBW, OBH)) {
        state = ST_OVER;
        pwm_beep(220, 300);                /* R6.3 */

        /* ----------  更新排行榜 ---------- */
        if (rank_insert(top, 3, score, 1)) {   /* 進榜 */
            eeprom_save(0, top, sizeof top);   /* R5.2 */
        }
    }

    /* ----------  結算狀態下的顯示維持 ---------- */
    if (state == ST_OVER) {
        seg_show(score);          /* R5.5 */
        led_mask(0);              /* R5.5 */
    }

    /* UART 指令 (R4.2‑R4-4) */
    char cmd[16];
    int args[4];
    int n = uart_read_cmd(cmd, 16, args, 4);
    if (n >= 0) {
        if (str_is(cmd, "PAUSE")) game_pause(1);
        else if (str_is(cmd, "RESUME")) game_pause(0);
        else if (str_is(cmd, "BEST")) uart_printf("BEST %d\n", top[0]); /* R4.4 */
    }
}

void app_draw(void)
{
    /* ----------  開機畫面 ---------- */
    if (state == ST_INIT) {
        print_line(0, "Dino Run");               /* R1.1 */
        print_line(1, "Easy");                   /* R1.2 */
        print_line(2, "Normal");                 /* R1.2 */
        print_line(3, "Hard");                   /* R1.2 */

        /* 反白顯示目前區域 (R1.3) */
        switch (cur_zone) {
            case 0: print_line_invert(1, "Easy"); break;
            case 1: print_line_invert(2, "Normal"); break;
            case 2: print_line_invert(3, "Hard"); break;
        }
        return;
    }

    /* ----------  遊戲中 ---------- */
    if (state == ST_PLAY) {
        /* 地面線 (R2.1) */
        draw_line(0, 56, LCD_W - 1, 56, 1);

        /* 恐龍 (R2.2) */
        fill_rect(dino.x, dino.y, dino.w, dino.h, 1);

        /* 障礙物 (R2.3) */
        fill_rect(obs_x, 48, OBW, OBH, 1);

        /* 暫停顯示 (R4.2) */
        if (game_paused()) print_line_center(1, "PAUSE");
    }

    /* ----------  結算畫面 ---------- */
    if (state == ST_OVER) {
        /* 大字 Game Over (R5.4) */
        print_line(0, "Game Over");

        /* 5×7 小字 (R5.5) */
        char buf[20];
        sprintf(buf, "Score:%d", score);
        draw_text5x7(0, 24, buf);

        sprintf(buf, "1st:%d", top[0]);
        draw_text5x7(0, 40, buf);

        sprintf(buf, "2nd:%d", top[1]);
        draw_text5x7(0, 48, buf);

        sprintf(buf, "3rd:%d", top[2]);
        draw_text5x7(0, 56, buf);
    }
}
