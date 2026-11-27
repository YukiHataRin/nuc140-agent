#include "exam.h"

enum { ST_BOOT, ST_PLAY, ST_OVER };
static int state;
static int top[3];

/* 遊戲變數 */
static int difficulty;
static ExBody p;
static int ox;
static int score;
static uint32_t t_obstacle;
static uint32_t t_uart;
static int base_period;

void app_init(void)
{
    state = ST_BOOT;
    uart_begin(0, 115200);
    rank_fill(top, 3, 0);
    eeprom_load(0, top, sizeof(top)); /* R5.3 */
    timer_reset(&t_obstacle);
    timer_reset(&t_uart);
}

void app_key(int k)
{
    if (state == ST_BOOT) {
        if (k == 5) {
            state = ST_PLAY;
            difficulty = vr_zone(3);
            if (difficulty == 0) base_period = 20;
            else if (difficulty == 1) base_period = 15;
            else base_period = 10;

            body_init(&p, 10, 48, 8, 8);
            body_gravity(&p, 300);
            ox = 128;
            score = 0;
            timer_reset(&t_obstacle);
        }
    } else if (state == ST_PLAY) {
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
        int period = base_period - 2 * (score / 5);
        if (period < 6) period = 6; /* R7.1 */

        if (every(&t_obstacle, period)) {
            ox--;
            if (ox + 5 == 9) { /* R3.1 第一次小於恐龍左邊 x=10 */
                score++;
                link_send('S', score); /* R4.1 */
                pwm_beep(1320, 30); /* R6.1 */
            }
            if (ox < -6) {
                ox = 128;
            }
        }

        body_tick(&p);
        body_land(&p, 56);

        if (rect_overlap(10, p.y, 8, 8, ox, 48, 6, 8)) { /* R3.2 */
            state = ST_OVER;
            pwm_beep(220, 300); /* R6.2 */
            /* R5.1: 結算時將分數插入前三名並存 EEPROM */
            if (rank_insert(top, 3, score, 1) > 0) {
                eeprom_save(0, top, sizeof(top));
            }
        }
        
        led_bright_all(vr_percent()); /* R6.2 */
    }

    /* UART 指令處理 (所有狀態皆可回應，使用 every_real 避免暫停時凍結) */
    if (every_real(&t_uart, 10)) {
        char cmd[16];
        int args;
        if (uart_read_cmd(cmd, 16, &args, 1) > 0) {
            if (str_is(cmd, "PAUSE")) {
                game_pause(1);
            } else if (str_is(cmd, "RESUME")) {
                game_pause(0);
            } else if (str_is(cmd, "BEST")) {
                char buf[20];
                sprintf(buf, "BEST %d\n", top[0]);
                uart_print(buf);
            }
        }
    }
}

void app_draw(void)
{
    if (state == ST_BOOT) {
        int sel = vr_zone(3);
        print_line(0, "Dino Run");

        if (sel == 0) print_line_invert(1, "Easy");
        else print_line(1, "Easy");

        if (sel == 1) print_line_invert(2, "Normal");
        else print_line(2, "Normal");

        if (sel == 2) print_line_invert(3, "Hard");
        else print_line(3, "Hard");

        seg_show(top[0]);
        led_mask(0);
    } else if (state == ST_PLAY) {
        draw_line(0, 56, 127, 56, 1); /* R2.1 */
        fill_rect(10, p.y, 8, 8, 1);  /* R2.1 */
        fill_rect(ox, 48, 6, 8, 1);   /* R2.1 */

        if (game_paused()) {
            print_line_center(1, "PAUSE"); /* R4.2 */
        }

        seg_show(score);
    } else if (state == ST_OVER) {
        print_line(0, "Game Over");
        char buf[24];
        sprintf(buf, "Score:%d", score);
        draw_text5x7(0, 24, buf);
        sprintf(buf, "1st:%d", top[0]);
        draw_text5x7(0, 40, buf);
        sprintf(buf, "2nd:%d", top[1]);
        draw_text5x7(0, 48, buf);
        sprintf(buf, "3rd:%d", top[2]);
        draw_text5x7(0, 56, buf);

        seg_show(score);
        led_mask(0);
    }
}
