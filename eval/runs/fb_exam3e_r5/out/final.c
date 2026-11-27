#include "exam.h"

/* ---------- 變數 ---------- */
enum { ST_INIT, ST_PLAY, ST_OVER };
static int state;              /* 目前畫面：0=開機、1=遊戲中、2=結算 */
static int top[3];             /* 排行榜前三名 */
static int sel;                /* VR1 選單 0:Easy 1:Normal 2:Hard */

/* ---------- 物件 ---------- */
static ExBody p;               /* 恐龍 */
static int obs_x;              /* 障礙左上 x */
static uint32_t t_move;        /* 障礙移動計時器 */
static int score;              /* 本局分數 */
static int scored_flag;        /* 1 = 本障礙已計分 */

/* ---------- 暫停開始時間 ---------- */
static uint32_t t_pause_start; /* R6.4 */

/* ---------- 進入遊戲時的初始化 ---------- */
static void start_game(void)
{
    /* 恐龍初始位置 */
    body_init(&p, 10, 48, 8, 8);   /* R2.2 */
    body_gravity(&p, 300);         /* R2.9 */
    body_land(&p, 56);             /* R2.10 */

    /* 障礙初始位置 */
    obs_x = 128;                   /* R2.3 */
    timer_reset(&t_move);

    /* 分數 */
    score = 0;                     /* R3.2 */
    seg_show(score);                /* R3.2 */

    scored_flag = 0;                /* R3.1 */

    state = ST_PLAY;
}

/* ---------- 結算畫面初始化 ---------- */
static void end_game(void)
{
    /* 先把分數放進排行榜 */
    int r = rank_insert(top, 3, score, 1);   /* R5.1 */
    if (r >= 0) eeprom_save(0, top, sizeof top);   /* R5.2 */

    state = ST_OVER;
    seg_show(score);                /* R3.2 */
}

/* ---------- 入口函式 ---------- */
void app_init(void)
{
    /* 先把排行榜清零，然後讀取 EEPROM */
    rank_fill(top, 3, 0);           /* R5.3 */
    eeprom_load(0, top, sizeof top);/* R5.3 */

    /* 顯示最高分（右對齊） */
    seg_show(top[0]);              /* R1.4 */

    /* LED 全暗 */
    led_mask(0);

    /* UART 初始化 */
    uart_begin(0, 115200);          /* R4.1 */

    /* 初始畫面為開機 */
    state = ST_INIT;

    /* 初始選單位置 */
    sel = vr_zone(3);
}

/* ---------- 按鍵 ---------- */
void app_key(int k)
{
    /* 只在開機畫面按 5 進入遊戲 */
    if (state == ST_INIT && k == 5) {
        start_game();              /* R1.5 */
        return;
    }

    /* 遊戲中按 5 跳躍（只能在地面上） */
    if (state == ST_PLAY && k == 5 && p.grounded) {
        body_jump(&p, 150);        /* R2.8 */
        body_gravity(&p, 300);     /* R2.9 */
        body_land(&p, 56);         /* R2.10 */
        pwm_beep(880, 50);         /* R6.1 */
    }

    /* 結算畫面按 9 回到開機 */
    if (state == ST_OVER && k == 9) {
        state = ST_INIT;
        seg_show(top[0]);          /* R1.4 */
        led_mask(0);
    }
}

void app_pb15(void) { }

/* ---------- 週期邏輯 ---------- */
void app_tick(void)
{
    /* VR1 讀取並即時更新選單 */
    int zone = vr_zone(3);          /* 0:Easy 1:Normal 2:Hard */
    if (zone != sel) {
        sel = zone;
        /* 只改變畫面，顯示會在 app_draw 中更新 */
    }

    /* UART 指令處理（無論是否暫停） */
    char cmd[16];
    int args[4];
    int n = uart_read_cmd(cmd, 16, args, 4);
    if (n >= 0) {
        if (str_is(cmd, "PAUSE")) {          /* R4.2 */
            game_pause(1);
            t_pause_start = now_ms();         /* R6.4 */
        } else if (str_is(cmd, "RESUME")) {  /* R4.3 */
            game_pause(0);
        } else if (str_is(cmd, "BEST")) {    /* R4.4 */
            uart_printf("BEST %d\n", top[0]);
        }
    }

    /* 時停自動恢復：1500 ms 後恢復 */
    if (game_paused() && now_ms() - t_pause_start >= 1500) {
        game_pause(0);
    }

    /* 遊戲中邏輯（若暫停則不執行） */
    if (state == ST_PLAY && !game_paused()) {
        /* ---------- R7.1 R7.2 ---------- */
        int base_period = (sel == 0) ? 20 : (sel == 1 ? 15 : 10); /* R2.5-2.7 */
        int period = base_period - 2 * (score / 5);               /* R7.1 */
        if (period < 6) period = 6;                               /* R7.2 */
        /* ---------- R7.1 R7.2 ---------- */

        if (every(&t_move, period)) {
            obs_x--;
            /* R3.1：障礙右邊 <10 時分+1 */
            if (!scored_flag && (obs_x + 5) < 10) {
                score++;
                seg_show(score);            /* R3.2 */
                scored_flag = 1;
                /* 送分數給電腦 */
                link_send('S', score);      /* R4.1 */
                pwm_beep(1320, 30);         /* R6.2 */
            }
            /* 若障礙完全離開畫面，重置位置並清除已計分旗標 */
            if (obs_x < -6) {
                obs_x = 128;
                scored_flag = 0;
            }
        }

        /* 恐龍位置更新 */
        body_tick(&p);
        body_land(&p, 56);                 /* 確保落地 */

        /* LED 亮度 */
        led_bright_all(vr_percent());      /* R6.4 */

        /* R3.3：碰撞即結束 */
        if (rect_overlap(p.x, p.y, 8, 8, obs_x, 48, 6, 8)) {
            pwm_beep(220, 300);             /* R6.3 */
            end_game();
        }
    } else {
        /* 開機或結算時 LED 全暗 */
        led_mask(0);
    }
}

/* ---------- 畫面繪製 ---------- */
void app_draw(void)
{
    /* 只在開機畫面畫選單 */
    if (state == ST_INIT) {
        /* 開機畫面：第 0 行文字 */
        print_line(0, "Dino Run");       /* R1.1 */

        /* 第 1~3 行選單 */
        print_line(1, "Easy");           /* R1.2 */
        print_line(2, "Normal");
        print_line(3, "Hard");

        /* 反白顯示目前選取項目 */
        if (sel == 0) print_line_invert(1, "Easy");
        if (sel == 1) print_line_invert(2, "Normal");
        if (sel == 2) print_line_invert(3, "Hard");
    }

    /* 遊戲畫面 */
    if (state == ST_PLAY) {
        /* 地面線 */
        draw_line(0, 56, 127, 56, 1);    /* R2.1 */

        /* 障礙 */
        fill_rect(obs_x, 48, 6, 8, 1);    /* R2.3 */

        /* 恐龍 */
        fill_rect(p.x, p.y, 8, 8, 1);    /* R2.2 */
    }

    /* 結算畫面 */
    if (state == ST_OVER) {
        /* 文字 */
        print_line(0, "Game Over");      /* R3.3 */
        /* 5×7 小字 */
        draw_text5x7(0, 24, "Score:");
        char buf[8];
        sprintf(buf, "%d", score);
        draw_text5x7(48, 24, buf);
        draw_text5x7(0, 40, "1st:");
        draw_text5x7(48, 40, buf); /* 最高分已在 seg_show */
        draw_text5x7(0, 48, "2nd:");
        sprintf(buf, "%d", top[1]);
        draw_text5x7(48, 48, buf);
        draw_text5x7(0, 56, "3rd:");
        sprintf(buf, "%d", top[2]);
        draw_text5x7(48, 56, buf);
    }

    /* 暫停文字（只在遊戲中且暫停時） */
    if (state == ST_PLAY && game_paused()) {
        print_line_center(1, "PAUSE");   /* R4.2 */
    }
}

/* ---------- 其他可空函式 ---------- */
void app_key_up(int k, uint32_t held_ms) { (void)k; (void)held_ms; }
