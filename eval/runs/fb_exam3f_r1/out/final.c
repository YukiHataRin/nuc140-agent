/* answer.c – 完整實作，加入 R5.1‑R5.5、R6.1‑R6.2、R7.1‑R7.2 */
#include "exam.h"

/* ---------- 變數 ---------- */
enum { ST_BOOT, ST_PLAY, ST_OVER };
static int state;

static int score;          /* 目前分數（遊戲中） */
static int best;           /* 最高分（EEPROM） */
static int hp;             /* 生命 */

static int basket_w;       /* 籃子寬度 */
static int basket_x;       /* 籃子左上 x */
static int star_x, star_y; /* 星星左上 x,y */

static uint32_t t_star;    /* 星星下落計時器 */
static uint32_t star_interval = 30;   /* 初始下落間隔 30 ms */

/* ---------- 入口：開機 ---------- */
static void enter_boot(void)
{
    state = ST_BOOT;
    best = eeprom_read_int(0, 0);          /* R5.1/5.2: 讀取最高分 */
    seg_show(best);                        /* R1.3: 顯示最高分 */
    led_mask(0);                           /* R1.4: LED 全暗 */
    uart_begin(0, 115200);                 /* R4.3  UART 初始化 */
    sound_use_pwm(1);                      /* R6.1/6.2: 使用 PWM 音效 */
}

/* ---------- 入口：遊戲中 ---------- */
static void enter_play(void)
{
    state = ST_PLAY;
    score = 0;
    hp = 3;
    seg_show(score);        /* R1.5: 顯示分數 */
    led_count(hp);          /* R3.5: 顯示生命 */

    basket_w = 16;          /* 初始寬度 16 (R7.1) */
    basket_x = vr_pos(basket_w); /* R2.1, R7.2 */
    star_x = rand_int(0, 124); /* R2.3 */
    star_y = 0;              /* R2.2 */
    timer_reset(&t_star);    /* R2.5 */
}

/* ---------- 入口：結束 ---------- */
static void enter_over(void)
{
    state = ST_OVER;
    led_mask(0);            /* R3.5: LED 全暗 */

    /* R5.1/5.2: 若本局分數高於最高分，寫入 EEPROM */
    if (score > best) {
        eeprom_write_int(0, score);
        best = score;
    }

    seg_show(score);        /* R5.5: 七段停在本局分數 */
}

/* ---------- 初始化 ---------- */
void app_init(void)
{
    enter_boot();
}

/* ---------- 按鍵處理 ---------- */
void app_key(int k)
{
    if (state == ST_BOOT) {
        if (k == KEY_5) {          /* R1.5 */
            enter_play();
        }
    } else if (state == ST_PLAY) {
        /* 目前遊戲內按鍵未使用 */
    } else if (state == ST_OVER) {
        if (k == KEY_9) {          /* R1.5 重新開機 */
            enter_boot();
        }
    }
}

/* ---------- PB15 處理 ---------- */
void app_pb15(void) { /* 未使用 */ }

/* ---------- 每 1 ms 觸發 ---------- */
void app_tick(void)
{
    /* UART 指令處理 (R4.3‑R4.5) */
    if (state != ST_BOOT) { /* 任何畫面都回應 */
        char w[16];
        int a[4];
        int n = uart_read_cmd(w, 16, a, 4);
        if (n >= 0) {
            if (str_is(w, "SPEED") && n >= 1) {
                int nval = a[0];
                if (nval >= 1 && nval <= 5) {
                    star_interval = 60 - 10 * nval;   /* R4.4 */
                    uart_printf("OK %d\n", nval);     /* R4.5 */
                } else {
                    uart_printf("ERR\n");
                }
            } else if (str_is(w, "LIFE") && n == 0) {
                uart_printf("LIFE %d\n", hp);        /* R4.5 */
            }
        }
    }

    if (state == ST_PLAY) {
        /* 更新籃子位置 (R2.1, R7.2) */
        basket_w = 16 - 4 * (score / 5);   /* R7.1 */
        if (basket_w < 8) basket_w = 8;
        basket_x = vr_pos(basket_w);

        /* 星星下落 (R2.4) */
        if (every(&t_star, star_interval)) {
            star_y++;
            /* 漏接 (R3.4) */
            if (star_y > 63) {
                star_y = 0;
                star_x = rand_int(0, 124);
                hp--;
                led_count(hp);
                uart_printf("M%d\n", hp);          /* R4.2 */
                pwm_beep(300, 200);                /* R6.2: 漏接音效 */
                if (hp <= 0) {
                    enter_over();
                }
            }
        }

        /* 接到星星 (R3.1) */
        if (rect_overlap(star_x, star_y, 4, 4, basket_x, 58, basket_w, 4)) {
            score++;
            seg_show(score);
            star_y = 0;
            star_x = rand_int(0, 124);
            uart_printf("C%d\n", score);          /* R4.1 */
            pwm_beep(1000, 40);                  /* R6.1: 接到星星音效 */
        }
    }
}

/* ---------- 畫面 ---------- */
void app_draw(void)
{
    if (state == ST_BOOT) {
        print_line(0, "Catch Star");
        print_line(2, "Press 5");
    } else if (state == ST_PLAY) {
        fill_rect(basket_x, 58, basket_w, 4, 1);
        fill_rect(star_x, star_y, 4, 4, 1);
    } else if (state == ST_OVER) {
        print_line(0, "Game Over");
        /* 小字 5×7 Score */
        char buf[20];
        sprintf(buf, "Score:%d", score);
        draw_text5x7(0, 24, buf);
        /* 小字 5×7 Best */
        sprintf(buf, "Best:%d", best);
        draw_text5x7(0, 40, buf);
    }
}
