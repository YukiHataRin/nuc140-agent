/* answer.c – Dino Run – 完整實作 R1‑R5、R6.1‑R6.4、R7.1 */
#include "exam.h"

/* ---------- 參數 ---------- */
#define MENU_LINES 3
static const char *menu_text[MENU_LINES] = { "Easy", "Normal", "Hard" };

/* ---------- 狀態 ---------- */
enum { ST_MENU, ST_PLAY, ST_OVER };
static int state;

/* ---------- 變數 ---------- */
static int selected_difficulty;          /* 0‑2 依 VR1 */
static int top[3];                      /* 排行榜前3名 */
static uint32_t t_vr;                    /* VR1 讀取計時器（menu） */

static int obstacle_x;                   /* 障礙物左上 x */
static int obstacle_passed;              /* 0=未過 1=已過 */
static int base_interval;                /* 20/15/10 ms */
static uint32_t t_move;                  /* 障礙物移動計時器 */

static int score;                        /* 目前分數 */
static ExBody player;                    /* 恐龍 */

static uint32_t pause_start_ms;           /* 時停開始時間，0=未停 */

/* ---------- 內部函式 ---------- */
static void reset_to_menu(void)
{
    /* 進入開機畫面 */
    state = ST_MENU;
    selected_difficulty = vr_zone(3);
    timer_reset(&t_vr);
    seg_show(top[0]);          /* R1.4 */
    led_mask(0);               /* LED 全暗 */
    pause_start_ms = 0;         /* 解除任何時停 */
}

static void start_game(void)
{
    /* 進入遊戲狀態 */
    state = ST_PLAY;
    obstacle_x = 128;
    obstacle_passed = 0;
    score = 0;
    base_interval = (selected_difficulty == 0) ? 20 :
                    (selected_difficulty == 1) ? 15 : 10;
    timer_reset(&t_move);
    body_init(&player, 10, 48, 8, 8);
    body_gravity(&player, 300);
    seg_show(score);           /* R2.5 */
    /* LED 亮度即時更新於 app_tick */
}

/* ---------- API ---------- */
void app_init(void)
{
    /* 讀取 EEPROM 排行榜 */
    rank_fill(top, 3, 0);
    eeprom_load(0, top, sizeof top);

    reset_to_menu();
}

void app_key(int k)
{
    /* 開機畫面按 5 開始遊戲 */
    if (state == ST_MENU && k == 5) {
        start_game();
        return;
    }

    /* 遊戲中按 5 跳躍 */
    if (state == ST_PLAY && k == 5 && player.grounded) {
        body_jump(&player, 150);          /* R2.5 */
        pwm_beep(880, 50);                /* R6.1 */
        return;
    }

    /* 結束畫面按 9 回到開機 */
    if (state == ST_OVER && k == 9) {
        reset_to_menu();
        return;
    }
}

void app_pb15(void) { /* 未使用 */ }

/* ---------- UART 解析 ---------- */
static void handle_uart(void)
{
    char word[16];
    int args[4];
    int n = uart_read_cmd(word, 16, args, 4);
    if (n <= 0) return;

    if (str_is(word, "PAUSE")) {
        game_pause(1);
        pause_start_ms = now_ms();          /* R4.2 */
    } else if (str_is(word, "RESUME")) {
        game_pause(0);
        pause_start_ms = 0;                 /* R4.3 */
    } else if (str_is(word, "BEST")) {
        uart_printf("BEST %d\n", top[0]);   /* R4.4 */
    }
}

void app_tick(void)
{
    /* 先處理 UART 指令（即使暫停） */
    handle_uart();

    /* 自動恢復時停：1500 ms 後恢復 */
    if (pause_start_ms && now_ms() - pause_start_ms >= 1500) {
        game_pause(0);
        pause_start_ms = 0;
    }

    /* 若已暫停，直接返回（不執行遊戲邏輯） */
    if (game_paused()) {
        return;
    }

    /* VR1 讀取（menu） */
    if (state == ST_MENU) {
        if (every(&t_vr, 20)) {
            int zone = vr_zone(3);
            if (zone != selected_difficulty) {
                selected_difficulty = zone;
                /* 重新計算基礎間隔 */
                base_interval = (selected_difficulty == 0) ? 20 :
                                (selected_difficulty == 1) ? 15 : 10;
            }
        }
        return;
    }

    /* 遊戲中邏輯 */
    if (state == ST_PLAY) {
        /* LED 亮度即時更新（R6.4） */
        led_bright_all(vr_percent());

        /* 障礙物移動（R2.4、R7.1） */
        int interval = base_interval - 2 * (score / 5);   /* R7.1 */
        if (interval < 6) interval = 6;
        if (every(&t_move, interval)) {
            obstacle_x--;
            if (obstacle_x < -6) {
                obstacle_x = 128;
                obstacle_passed = 0;          /* 重新計算過關 */
            }
        }

        /* 分數判斷（R3.1） */
        if (!obstacle_passed && obstacle_x + 5 < 10) {
            obstacle_passed = 1;
            score++;
            seg_show(score);                 /* R3.1 */
            pwm_beep(1320, 30);              /* R6.2 */
            /* R3.2：發送 UART */
            link_send('S', score);            /* R4.1 */
        }

        /* 恐龍跳躍/重力（R2.5） */
        body_tick(&player);                  /* 每 1 ms 內部處理 */
        body_land(&player, 56);              /* R2.2 */

        /* 碰撞判斷（R3.3） */
        if (rect_overlap(10, player.y, 8, 8,
                        obstacle_x, 48, 6, 8)) {
            state = ST_OVER;
            /* R5.1：排行榜插入與 EEPROM 儲存 */
            int r = rank_insert(top, 3, score, 1);
            if (r >= 0) eeprom_save(0, top, sizeof top);
            /* R6.3：撞擊音效 */
            pwm_beep(220, 300);
            led_mask(0);                     /* LED 全暗 */
        }
    }
}

void app_draw(void)
{
    if (state == ST_MENU) {
        /* 顯示標題 */
        print_line(0, "Dino Run");

        /* 顯示選單，選中的行反白 */
        for (int i = 0; i < MENU_LINES; ++i) {
            if (i == selected_difficulty)
                print_line_invert(i + 1, menu_text[i]);   /* R1.2 */
            else
                print_line(i + 1, menu_text[i]);          /* R1.2 */
        }
        return;
    }

    if (state == ST_PLAY) {
        /* 地面線（R2.1） */
        draw_line(0, 56, 127, 56, 1);

        /* 障礙物（R2.3） */
        fill_rect(obstacle_x, 48, 6, 8, 1);

        /* 恐龍（R2.2） */
        fill_rect(10, player.y, 8, 8, 1);

        /* 暫停時顯示文字 */
        if (game_paused()) {
            draw_text(44, 16, "PAUSE");
        }
        return;
    }

    if (state == ST_OVER) {
        /* 結束畫面（簡化） */
        print_line(0, "Game Over");
        /* 小字 5×7 */
        char buf[20];
        sprintf(buf, "Score:%d", score);          /* R5.3 */
        draw_text5x7(0, 24, buf);
        sprintf(buf, "1st:%d", top[0]);           /* R5.3 */
        draw_text5x7(0, 40, buf);
        sprintf(buf, "2nd:%d", top[1]);           /* R5.3 */
        draw_text5x7(0, 48, buf);
        sprintf(buf, "3rd:%d", top[2]);           /* R5.3 */
        draw_text5x7(0, 56, buf);
        /* 七段停在這局分數 */
        seg_show(score);
        return;
    }
}
