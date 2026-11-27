#include "exam.h"

enum { ST_TITLE, ST_PLAY, ST_OVER };
static int state;
static int score, hp, best;
static int star_x, star_y;
static int basket_x;
static uint32_t t_drop, t_uart;
static int drop_period;

void app_init(void)
{
    state = ST_TITLE;
    best = eeprom_read_int(0, 0); /* R1.3 / R5.3 */
    seg_show(best);               /* R1.3 */
    led_count(0);                 /* R1.4 */
    t_drop = 0;
    t_uart = 0;
    drop_period = 30;
    uart_begin(0, 115200); /* 初始化 UART */
}

void app_key(int k)
{
    if (state == ST_TITLE) {
        if (k == 5) { /* R1.5 */
            state = ST_PLAY;
            score = 0;
            hp = 3;
            star_y = 0;
            star_x = rand_int(0, 124);
            drop_period = 30;
            timer_reset(&t_drop);
            return;
        }
    } else if (state == ST_PLAY) {
        /* 遊戲中按 5 無效 */
    } else if (state == ST_OVER) {
        if (k == 9) { /* 回開機 */
            state = ST_TITLE;
            seg_show(best);
            led_count(0);
            return;
        }
    }
}

void app_tick(void)
{
    /* R7.1 分數每滿5分籃子寬度減4px，最少8px */
    int basket_w = 16 - 4 * (score / 5);
    if (basket_w < 8) basket_w = 8;
    /* R2.1 藍子 x 隨 VR1 等比例 0~112 */
    basket_x = vr_pos(basket_w);

    if (state == ST_PLAY) {
        /* R2.3 星星每 30ms 下移 1px */
        if (every(&t_drop, drop_period)) {
            star_y++;
            /* R3.1 碰撞檢測 */
            if (rect_overlap(star_x, star_y, 4, 4, basket_x, 58, basket_w, 4)) {
                score++;
                pwm_beep(1000, 40); /* R6.1 */
                uart_printf("C%d\n", score); /* R4.1 */
                star_y = 0;
                star_x = rand_int(0, 124);
            }
            /* R3.2 漏接檢測 */
            else if (star_y > 63) {
                hp--;
                pwm_beep(300, 200); /* R6.2 */
                uart_printf("M%d\n", hp); /* R4.2 */
                star_y = 0;
                star_x = rand_int(0, 124);
                if (hp <= 0) { /* R3.3 */
                    state = ST_OVER;
                    if (score > best) {
                        best = score;
                        eeprom_write_int(0, best); /* R5.1 */
                    }
                }
            }
        }
    }

    /* 持續更新顯示，避免切換狀態瞬間遺漏 */
    if (state == ST_TITLE) {
        seg_show(best);
        led_count(0);
    } else if (state == ST_PLAY) {
        seg_show(score);
        led_count(hp);
    } else if (state == ST_OVER) {
        seg_show(score);
        led_count(0);
    }

    /* R4 UART 輪詢 */
    if (every(&t_uart, 10)) {
        char word[16];
        int args[4];
        int n = uart_read_cmd(word, 16, args, 4);
        if (n >= 0) {
            if (str_is(word, "SPEED")) {
                if (n >= 1 && args[0] >= 1 && args[0] <= 5) {
                    drop_period = 60 - 10 * args[0];
                    uart_printf("OK %d\n", args[0]); /* R4.4 */
                } else {
                    uart_printf("ERR\n"); /* R4.4 */
                }
            } else if (str_is(word, "LIFE")) {
                uart_printf("LIFE %d\n", hp); /* R4.5 */
            }
        }
    }
}

void app_draw(void)
{
    char buf[24];
    if (state == ST_TITLE) {
        print_line(0, "Catch Star"); /* R1.1 */
        print_line(2, "Press 5");    /* R1.2 */
        return;
    }
    if (state == ST_PLAY) {
        int basket_w = 16 - 4 * (score / 5);
        if (basket_w < 8) basket_w = 8;
        /* R2.1 藍子 16x4 實心於 y=58 */
        fill_rect(basket_x, 58, basket_w, 4, 1);
        /* R2.2 星星 4x4 實心 */
        fill_rect(star_x, star_y, 4, 4, 1);
        return;
    }
    if (state == ST_OVER) {
        print_line(0, "Game Over"); /* R5.2 */
        sprintf(buf, "Score:%d", score);
        draw_text5x7(0, 24, buf);   /* R5.2 */
        sprintf(buf, "Best:%d", best);
        draw_text5x7(0, 40, buf);   /* R5.2 */
        return;
    }
}
