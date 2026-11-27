#include "exam.h"

/* 狀態定義 */
enum { ST_TITLE, ST_PLAY, ST_OVER };
static int state;

/* 遊戲參數 */
static int score;
static int top[3];
static int difficulty; /* 0=Easy, 1=Normal, 2=Hard */
static int base_interval;
static int paused;

/* 恐龍 */
static ExBody p;

/* 障礙物 */
static int ob_x, ob_y;
static uint32_t t_ob;
static int score_flag; /* 用於 once() 確保每個障礙物只計一次分 */

/* UART 計時器 */
static uint32_t t_uart;

void app_init(void)
{
    state = ST_TITLE;
    score = 0;
    difficulty = 0;
    paused = 0;
    base_interval = 20;
    timer_reset(&t_ob);
    timer_reset(&t_uart);
    score_flag = 0;
    
    /* 排行榜初始化 (R5.1) */
    rank_fill(top, 3, 0);
    eeprom_load(0, top, sizeof top);
    
    /* 顯示最高分 (R1.4) */
    seg_show(top[0]);
    led_mask(0); /* R6.3 */
    
    ink_clear();
    uart_begin(0, 115200); /* 初始化 UART */
}

void app_key(int k)
{
    if (state == ST_TITLE) {
        if (k == 5) {
            /* 進入遊戲 (R1.5) */
            state = ST_PLAY;
            score = 0;
            score_flag = 0;
            ob_x = 128;
            ob_y = 48;
            timer_reset(&t_ob);
            body_init(&p, 10, 48, 8, 8);
            body_gravity(&p, 300);
            body_stop(&p);
            base_interval = (difficulty == 0) ? 20 : (difficulty == 1) ? 15 : 10;
            paused = 0;
            game_pause(0);
        }
    } else if (state == ST_PLAY) {
        if (k == 5 && p.grounded) {
            body_jump(&p, 150);
            pwm_beep(880, 50); /* R6.1 跳躍音效 */
        }
    } else if (state == ST_OVER) {
        if (k == 9) {
            /* R5.2: 結算時才將分數寫入排行榜與 EEPROM */
            if (rank_insert(top, 3, score, 1) >= 0) {
                eeprom_save(0, top, sizeof top);
            }
            
            state = ST_TITLE;
            /* 重新載入 EEPROM 確保顯示最新排行榜 (R5.1) */
            rank_fill(top, 3, 0);
            eeprom_load(0, top, sizeof top);
            seg_show(top[0]);
            led_mask(0); /* R6.3 */
        }
    }
}

void app_tick(void)
{
    /* UART 指令處理 (R4) - 任何畫面都要回應 */
    if (uart_available() && every_real(&t_uart, 10)) {
        char word[16];
        int args[4];
        int n = uart_read_cmd(word, 16, args, 4);
        if (n >= 0) {
            if (str_is(word, "PAUSE")) {
                if (!paused) {
                    paused = 1;
                    game_pause(1); /* R4.2 */
                }
            } else if (str_is(word, "RESUME")) {
                if (paused) {
                    paused = 0;
                    game_pause(0); /* R4.3 */
                }
            } else if (str_is(word, "BEST")) {
                /* R4.4: 任何畫面回應 */
                uart_printf("BEST %d\n", top[0]);
            }
        }
    }

    if (state == ST_PLAY) {
        /* 恐龍物理 (R2.4) */
        body_tick(&p);
        body_land(&p, 56);

        /* 障礙物移動 (R2.2, R7.1) */
        int interval = base_interval - 2 * (score / 5);
        if (interval < 6) interval = 6;
        if (every(&t_ob, interval)) {
            ob_x--;
            /* 移出左邊重生 (R2.3) */
            if (ob_x < -6) {
                ob_x = 128;
                score_flag = 0; /* 重置計分旗標 */
            }
        }

        /* 計分 (R3.1) */
        if (once(&score_flag, ob_x + 5 < 10)) {
            score++;
            link_send('S', score); /* R4.1 */
            pwm_beep(1320, 30);    /* R6.1 得分音效 */
        }

        /* 碰撞檢測 (R3.2) */
        if (rect_overlap(10, p.y, 8, 8, ob_x, 48, 6, 8)) {
            state = ST_OVER;
            /* 狀態切換後立即播放碰撞音效，避免被後續 led_bright_all 干擾 PWM */
            pwm_beep(220, 300); /* R6.1 碰撞音效 */
        }

        /* LED 亮度 (R6.2) */
        led_bright_all(vr_percent());
    }
}

void app_draw(void)
{
    /* 七段與 LED 依狀態統一設定，避免切換瞬間顯示錯誤或閃爍 */
    if (state == ST_TITLE) {
        print_line(0, "Dino Run"); /* R1.1 */
        print_line(1, "Easy");
        print_line(2, "Normal");
        print_line(3, "Hard");
        
        int sel = vr_zone(3); /* R1.3 */
        if (sel == 0) print_line_invert(1, "Easy"); /* R1.2 */
        else if (sel == 1) print_line_invert(2, "Normal");
        else print_line_invert(3, "Hard");
        
        seg_show(top[0]); /* R1.4 */
        led_mask(0);      /* R6.3 */
    } 
    else if (state == ST_PLAY) {
        /* 地面線 (R2.1) */
        draw_line(0, 56, 127, 56, 1);
        
        /* 恐龍 */
        draw_rect(p.x, p.y, 8, 8, 1);
        
        /* 障礙物 */
        draw_rect(ob_x, ob_y, 6, 8, 1);
        
        /* 暫停提示 (R4.2) */
        if (paused) {
            draw_text(44, 16, "PAUSE");
        }
        
        seg_show(score); /* R3.2 */
        /* LED 亮度已在 app_tick 每幀更新 (R6.2) */
    } 
    else if (state == ST_OVER) {
        /* R5.3: 先清背景避免殘影，再依序繪製 */
        fill_rect(0, 0, 128, 64, 0);
        
        print_line(0, "Game Over"); /* R5.3 */
        
        char buf[24];
        sprintf(buf, "Score:%d", score);
        draw_text5x7(0, 24, buf); /* R5.3 */
        
        sprintf(buf, "1st:%d", top[0]);
        draw_text5x7(0, 40, buf);
        sprintf(buf, "2nd:%d", top[1]);
        draw_text5x7(0, 48, buf);
        sprintf(buf, "3rd:%d", top[2]);
        draw_text5x7(0, 56, buf);
        
        seg_show(score); /* R5.4 */
        led_mask(0);     /* R6.3 */
    }
}
