#include "exam.h"

#define GROUND_Y 56
#define DINO_X 10
#define DINO_W 8
#define DINO_H 8
#define OBS_W 6
#define OBS_H 8

enum { ST_BOOT, ST_PLAY, ST_OVER };
static int state, difficulty, score, top[3];
static ExBody p;
static ExObj obs;
static uint32_t t_obs, t_uart;
static int base_interval;
static char cmd_buf[20];

static void load_scores(void) {
    rank_fill(top, 3, 0);
    eeprom_load(0, top, sizeof top);
}
static void save_scores(void) {
    eeprom_save(0, top, sizeof top);
}

static void start_game(void) {
    score = 0;
    body_init(&p, DINO_X, GROUND_Y - DINO_H, DINO_W, DINO_H); /* R2.1 恐龍位置 */
    body_gravity(&p, 300); /* R2.4 重力 */
    obs.on = 1; obs.x = 128; obs.y = GROUND_Y - OBS_H; obs.w = OBS_W; obs.h = OBS_H; /* R2.1 障礙物位置 */
    obs.vx = -1; obs.vy = 0; obs.kind = 1; /* 1 = 可計分 */
    obs.img = 0; /* 實心方塊 */
    timer_reset(&t_obs);
    t_uart = 0;
    base_interval = (difficulty == 0) ? 20 : (difficulty == 1) ? 15 : 10; /* R2.2 基礎間隔 */
    state = ST_PLAY;
    seg_clear();
    led_mask(0);
}

static void end_game(void) {
    state = ST_OVER;
    pwm_beep(220, 300); /* R6.1 碰撞音效 */
    if (rank_insert(top, 3, score, 1) >= 0) save_scores(); /* R5.1 有進榜才存 EEPROM */
    seg_show(score);
    led_mask(0);
}

void app_init(void) {
    load_scores();
    state = ST_BOOT;
    difficulty = vr_zone(3);
    seg_show(top[0]);
    led_mask(0);
}

void app_key(int k) {
    if (state == ST_BOOT) {
        if (k == 5) start_game(); /* R1.5 */
    } else if (state == ST_PLAY) {
        if (k == 5 && p.grounded) {
            body_jump(&p, 150); /* R2.4 跳躍 */
            pwm_beep(880, 50);  /* R6.1 跳躍音效 */
        }
    } else if (state == ST_OVER) {
        if (k == 9) {
            state = ST_BOOT;
            difficulty = vr_zone(3);
            seg_show(top[0]);
            led_mask(0);
        }
    }
}

void app_pb15(void) {}

void app_tick(void) {
    if (state == ST_BOOT) {
        difficulty = vr_zone(3); /* R1.3 */
        seg_show(top[0]);        /* R1.4 */
        led_mask(0);             /* R6.2 */
        return;
    }

    /* UART 指令處理 */
    int n = uart_read_cmd(cmd_buf, 20, NULL, 0);
    if (n >= 0) {
        if (str_is(cmd_buf, "PAUSE")) game_pause(1); /* R4.2 */
        else if (str_is(cmd_buf, "RESUME")) game_pause(0); /* R4.3 */
        else if (str_is(cmd_buf, "BEST")) {
            char out[20]; sprintf(out, "BEST %d\n", top[0]); uart_print(out); /* R4.4 */
        }
    }

    if (state == ST_OVER) {
        seg_show(score);
        led_mask(0);
        return;
    }

    /* 遊戲中邏輯 */
    if (!game_paused()) {
        /* 障礙物移動與計分 */
        int cur_interval = base_interval - 2 * (score / 5);
        if (cur_interval < 6) cur_interval = 6; /* R7.1 */
        if (every(&t_obs, cur_interval)) {
            obs.x += obs.vx;
            if (obs.x < -6) { /* R2.3 移出左邊 */
                obs.x = 128;
                obs.kind = 1;
            }
            /* R3.1 障礙物右邊(x+5)第一次小於恐龍左邊(x=10) */
            if (obs.kind && obs.x + 5 < DINO_X) {
                score++;
                obs.kind = 0;
                pwm_beep(1320, 30); /* R6.1 得分音效 */
                link_send('S', score); /* R4.1 */
            }
        }

        /* 恐龍物理 */
        body_tick(&p);
        body_land(&p, GROUND_Y); /* R2.3 */

        /* 碰撞檢測 */
        if (rect_overlap(p.x, p.y, p.w, p.h, obs.x, obs.y, obs.w, obs.h)) {
            end_game();
            return;
        }

        /* R6.2 遊戲中 LED 亮度隨 VR1 變化 */
        led_bright_all(vr_percent());
    }

    seg_show(score); /* R3.2 */
}

void app_draw(void) {
    char buf[20];
    if (state == ST_BOOT) {
        print_line(0, "Dino Run"); /* R1.1 */
        const char *diffs[] = {"Easy", "Normal", "Hard"};
        int i;
        for (i = 0; i < 3; i++) {
            if (i == difficulty) print_line_invert(i + 1, diffs[i]); /* R1.2 */
            else print_line(i + 1, diffs[i]);
        }
        return;
    }

    if (state == ST_PLAY) {
        draw_line(0, GROUND_Y, 127, GROUND_Y, 1); /* R2.1 地面線 */
        obj_draw(&obs);
        body_draw(&p);
        if (game_paused()) {
            print_line_center(1, "PAUSE"); /* R4.2 */
        }
        return;
    }

    if (state == ST_OVER) {
        print_line(0, "Game Over"); /* R5.2 */
        sprintf(buf, "Score:%d", score); draw_text5x7(0, 24, buf);
        sprintf(buf, "1st:%d", top[0]); draw_text5x7(0, 40, buf);
        sprintf(buf, "2nd:%d", top[1]); draw_text5x7(0, 48, buf);
        sprintf(buf, "3rd:%d", top[2]); draw_text5x7(0, 56, buf);
    }
}
