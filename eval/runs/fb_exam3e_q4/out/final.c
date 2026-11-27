#include "exam.h"

enum { ST_BOOT, ST_PLAY, ST_OVER };
static int state;
static int diff; /* 0=Easy, 1=Normal, 2=Hard */
static int top[3];

/* 遊戲物件與計時器 */
static ExBody p;
static ExObj obs;
static int score;
static uint32_t t_move;
static int base_move_ms;
static int scored_flag; /* 障礙物通過計分旗標 */

static void start_game(void)
{
    state = ST_PLAY;
    score = 0;
    scored_flag = 0;
    body_init(&p, 10, 48, 8, 8);
    body_gravity(&p, 300);
    obs.on = 1; obs.x = 128; obs.y = 48; obs.w = 6; obs.h = 8; obs.vx = -1; obs.vy = 0; obs.img = 0;
    timer_reset(&t_move);
    if (diff == 0) base_move_ms = 20;
    else if (diff == 1) base_move_ms = 15;
    else base_move_ms = 10;
}

void app_init(void)
{
    state = ST_BOOT;
    rank_fill(top, 3, 0);
    eeprom_load(0, top, sizeof top);
    diff = 0;
    led_mask(0);
    uart_begin(0, 115200); /* R4 UART init */
}

void app_key(int k)
{
    if (game_paused()) return; /* R4.2 暫停時按鍵無效 */
    if (state == ST_BOOT) {
        if (k == 5) {
            diff = vr_zone(3);
            start_game();
        }
    } else if (state == ST_PLAY) {
        /* R2.3 跳躍 */
        if (k == 5 && p.grounded) {
            body_jump(&p, 150);
            pwm_beep(880, 50); /* R6.1 */
        }
    } else if (state == ST_OVER) {
        if (k == 9) {
            state = ST_BOOT;
            led_mask(0);
        }
    }
}

void app_tick(void)
{
    if (state == ST_PLAY) {
        /* R2.2 & R7.1 障礙物移動間隔 */
        int cur_ms = base_move_ms - 2 * (score / 5);
        if (cur_ms < 6) cur_ms = 6;
        if (every(&t_move, cur_ms)) {
            obs.x += obs.vx;
            if (obs.x < -6) {
                obs.x = 128;
                scored_flag = 0;
            }
        }

        /* R2.3 物理與落地 */
        body_tick(&p);
        body_land(&p, 56);

        /* R3.1 通過計分 */
        if (obs.x + 5 < 10 && !scored_flag) {
            scored_flag = 1;
            score++;
            link_send('S', score); /* R4.1 傳送分數 */
            pwm_beep(1320, 30); /* R6.1 */
        }

        /* R3.2 碰撞 */
        if (rect_overlap(p.x, p.y, p.w, p.h, obs.x, obs.y, obs.w, obs.h)) {
            state = ST_OVER;
            pwm_beep(220, 300); /* R6.1 */
            /* R5.1 排行榜存檔 */
            if (rank_insert(top, 3, score, 1) >= 0) {
                eeprom_save(0, top, sizeof top);
            }
        }
    }

    /* R4 UART commands */
    char w[16];
    int a[4];
    int n = uart_read_cmd(w, 16, a, 4);
    if (n >= 0) {
        if (str_is(w, "PAUSE")) {
            game_pause(1); /* R4.2 暫停 */
        } else if (str_is(w, "RESUME")) {
            game_pause(0); /* R4.3 恢復 */
        } else if (str_is(w, "BEST")) {
            uart_printf("BEST %d\n", top[0]); /* R4.3 回傳最高分 */
        }
    }
}

void app_draw(void)
{
    char buf[24];
    if (state == ST_BOOT) {
        /* R1.1 */
        print_line(0, "Dino Run");
        /* R1.2 */
        int sel = vr_zone(3);
        print_line(1, "Easy");
        print_line(2, "Normal");
        print_line(3, "Hard");
        print_line_invert(sel + 1, sel == 0 ? "Easy" : sel == 1 ? "Normal" : "Hard");
        /* R1.3 */
        seg_show(top[0]);
        led_mask(0); /* R6.2 */
    } else if (state == ST_PLAY) {
        /* R2.1 地面線 */
        draw_line(0, 56, 127, 56, 1);
        /* R2.1 恐龍實心 */
        body_draw(&p);
        /* R2.2 障礙物實心 */
        obj_draw(&obs);
        if (game_paused()) draw_text(44, 16, "PAUSE"); /* R4.2 暫停提示 */
        /* R6.2 LED 亮度 */
        led_bright_all(vr_percent());
        /* R3.1 七段顯示分數 */
        seg_show(score);
    } else if (state == ST_OVER) {
        /* R5.2 */
        print_line(0, "Game Over");
        sprintf(buf, "Score:%d", score);
        draw_text5x7(0, 24, buf);
        sprintf(buf, "1st:%d", top[0]);
        draw_text5x7(0, 40, buf);
        sprintf(buf, "2nd:%d", top[1]);
        draw_text5x7(0, 48, buf);
        sprintf(buf, "3rd:%d", top[2]);
        draw_text5x7(0, 56, buf);
        /* R6.2 */
        led_mask(0);
        /* R3.1 七段停於本局分數 */
        seg_show(score);
    }
}
