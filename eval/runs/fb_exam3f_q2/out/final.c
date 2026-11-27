#include "exam.h"

enum { ST_BOOT, ST_PLAY, ST_OVER };
static int state = ST_BOOT;
static int score, lives, best_score;
static int star_x, star_y;
static int basket_x, basket_w;
static uint32_t t_drop, t_uart;
static int drop_period = 30;

void app_init(void)
{
    uart_begin(0, 115200); /* R4.4 */
    best_score = eeprom_read_int(0, 0); /* R5.3 */
    state = ST_BOOT;
    score = 0; lives = 3;
    star_x = 0; star_y = 0;
    basket_x = 0; basket_w = 16;
    drop_period = 30;
    timer_reset(&t_drop);
    timer_reset(&t_uart);
    seg_clear(); /* R1.2 */
    led_count(0); /* R1.2 */
}

void app_key(int k)
{
    if (k == 5 && state == ST_BOOT) { /* R1.3 */
        state = ST_PLAY;
        score = 0; lives = 3;
        drop_period = 30;
        star_y = 0; star_x = rand_int(0, 124);
        timer_reset(&t_drop);
        pwm_off();
        return;
    }
    if (k == 9 && state == ST_OVER) { /* R5.2 */
        state = ST_BOOT;
        seg_clear();
        led_count(0);
        return;
    }
}

void app_tick(void)
{
    /* UART 輪詢與指令處理 */ /* R4.4 */
    if (every(&t_uart, 10)) {
        char cmd[16];
        int args[4];
        int nargs = uart_read_cmd(cmd, 16, args, 4);
        if (nargs >= 0) {
            if (str_is(cmd, "LIFE")) { /* R4.4 */
                uart_printf("LIFE %d\n", lives);
            } else if (str_is(cmd, "SPEED") && nargs >= 1) { /* R4.2, R4.3 */
                int n = args[0];
                if (n >= 1 && n <= 5) {
                    drop_period = 60 - 10 * n;
                    uart_printf("OK %d\n", n);
                } else {
                    uart_printf("ERR\n");
                }
            }
        }
    }

    if (state == ST_PLAY) {
        /* 籃子寬度隨分數縮小 */ /* R7.1 */
        basket_w = 16 - 4 * (score / 5);
        if (basket_w < 8) basket_w = 8;
        
        /* VR1 映射籃子 x */ /* R2.1, R7.2 */
        basket_x = vr_map(0, 128 - basket_w);

        /* 星星下落 */ /* R2.2 */
        if (every(&t_drop, drop_period)) {
            star_y++;
        }

        /* 碰撞檢測：接到星星 */ /* R3.1 */
        if (rect_overlap(star_x, star_y, 4, 4, basket_x, 58, basket_w, 4)) {
            score++;
            star_y = 0; star_x = rand_int(0, 124);
            pwm_beep(1000, 40); /* R6.1 */
            uart_printf("C%d\n", score); /* R4.1 */
        }

        /* 漏接檢測 */ /* R3.2 */
        if (star_y > 63) {
            lives--;
            star_y = 0; star_x = rand_int(0, 124);
            pwm_beep(300, 200); /* R6.1 */
            uart_printf("M%d\n", lives); /* R4.1 */
            if (lives <= 0) { /* R3.3 */
                state = ST_OVER;
                pwm_off();
                if (score > best_score) { /* R5.3 */
                    eeprom_write_int(0, score);
                    best_score = score;
                }
            }
        }
    }
}

void app_draw(void)
{
    char buf[24];
    if (state == ST_BOOT) { /* R1.1 */
        print_line(0, "Catch Star");
        print_line(2, "Press 5");
        seg_show(best_score); /* R1.2 */
        led_count(0);         /* R1.2 */
        return;
    }
    if (state == ST_PLAY) {
        fill_rect(basket_x, 58, basket_w, 4, 1); /* R2.1 */
        fill_rect(star_x, star_y, 4, 4, 1);      /* R2.2 */
        seg_show(score);                         /* R3.1 */
        led_count(lives);                        /* R3.2 */
        return;
    }
    if (state == ST_OVER) { /* R5.1 */
        print_line(0, "Game Over");
        sprintf(buf, "Score:%d", score);
        draw_text5x7(0, 24, buf);
        sprintf(buf, "Best:%d", best_score);
        draw_text5x7(0, 40, buf);
        seg_show(score); /* R5.2 */
        led_count(0);    /* R5.2 */
        return;
    }
}
