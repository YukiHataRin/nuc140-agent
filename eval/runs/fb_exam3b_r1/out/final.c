/* answer.c – Piano Hero – NUC140 – Keil ARM Compiler 5 (C99) */
#include "exam.h"
#include "assets/piano_logo.h"

/* ------------------------------------------------------------------ */
/* ---------------  全局變數  --------------------------------------- */
/* ------------------------------------------------------------------ */
enum { ST_BOOT, ST_PLAY, ST_FAIL, ST_RESULT };
static int state = ST_BOOT;

/* 參數 */
static int difficulty;   /* 1~5 由 VR1 決定 */
static int score;        /* 分數 */
static int combo;        /* 連擊 */
static int max_combo;    /* 最高連擊 */
static int hp;           /* 生命 0~4 */

/* 物件池 – 30 個音符 */
typedef struct { int on; int x, y; int w, h; } Note;
static Note notes[30];
static int note_cnt;     /* 目前已產生的音符數 */
static int gen_total;    /* 已產生總數 */

/* 時間器 */
static uint32_t t_gen;    /* 產生音符 800ms */
static uint32_t t_drop;   /* 下落速度 */
static uint32_t t_fever;  /* Fever 5s */
static int fever;         /* 0/1 */

/* 其他 */
static const int freq[8] = {0,523,587,659,698,784,880,988};

/* ------------------------------------------------------------------ */
/* ---------------  初始化  ---------------------------------------- */
/* ------------------------------------------------------------------ */
static void reset_game(void)
{
    difficulty = vr_map(1,5);
    score = 0;
    combo = 0;
    max_combo = 0;
    hp = 4;
    note_cnt = 0;
    gen_total = 0;
    for (int i=0;i<30;i++) notes[i].on = 0;
    timer_reset(&t_gen);
    timer_reset(&t_drop);
    timer_reset(&t_fever);
    fever = 0;
    led_count(4);          /* LED 1111 */
    seg_clear();
    rgb_led(0,0,0);
}

/* ------------------------------------------------------------------ */
/* ---------------  事件處理  -------------------------------------- */
/* ------------------------------------------------------------------ */
void app_init(void)
{
    state = ST_BOOT;
    reset_game();
}

void app_key(int k)
{
    /* 只在開機/失敗/結算時允許按 9 重新開始/回到開機 */
    if ((state == ST_BOOT || state == ST_FAIL) && k == 9) {
        state = ST_PLAY;          /* 進入遊戲 */
        reset_game();             /* 重新設定所有變數 */
        srand(now_ms());          /* 亂數種子 */
        return;
    }
    if (state == ST_RESULT && k == 9) {
        state = ST_BOOT;          /* 回到開機畫面 */
        reset_game();             /* 重新設定所有變數 */
        srand(now_ms());          /* 亂數種子 */
        return;
    }

    if (state != ST_PLAY) return;

    /* 1~7：PWM 音階 */
    if (k >= 1 && k <= 7) {
        pwm_tone(freq[k]);

        /* 判定 */
        int lane = k-1;
        int target = -1, ty = -1;
        for (int i=0;i<30;i++) if (notes[i].on && notes[i].x == 1+18*lane) {
            if (notes[i].y > ty) { ty = notes[i].y; target = i; }
        }
        if (target >= 0) {
            int bottom = notes[target].y + 3;
            if (bottom >= 52 && bottom <= 60) {
                /* 成功 */
                notes[target].on = 0;
                note_cnt--;
                /* R7.1 / R7.2 */
                int add;
                if (bottom >= 55 && bottom <= 57) { /* Perfect */
                    add = fever ? 40 : 20;
                } else { /* Normal hit */
                    add = fever ? 20 : 10;
                }
                score += add;
                combo++;
                if (combo > max_combo) max_combo = combo;
                if (combo % 10 == 0 && combo <= 30) { /* Fever 5s */
                    fever = 1;
                    timer_reset(&t_fever);
                    rgb_led(0,1,0);
                }
            }
        }
    }
}

void app_key_up(int k, uint32_t held_ms)
{
    if (k >= 1 && k <= 7) pwm_off();
}

/* ------------------------------------------------------------------ */
/* ---------------  每毫秒更新  ----------------------------------- */
/* ------------------------------------------------------------------ */
static int result_played = 0;

void app_tick(void)
{
    if (state != ST_PLAY) {
        if (state == ST_BOOT || state == ST_FAIL) result_played = 0;
        return;
    }

    /* 產生音符 800ms */
    if (every(&t_gen, 800)) {
        if (gen_total < 30) {
            int lane = rand_int(0,6);
            int idx = -1;
            for (int i=0;i<30;i++) if (!notes[i].on) { idx = i; break; }
            if (idx >= 0) {
                notes[idx].on = 1;
                notes[idx].x = 1+18*lane;
                notes[idx].y = 8;
                notes[idx].w = 16;
                notes[idx].h = 4;
                note_cnt++;
                gen_total++;
            }
        }
    }

    /* 下落速度 */
    uint32_t drop_ms = 60 - 10*difficulty;
    if (every(&t_drop, drop_ms)) {
        for (int i=0;i<30;i++) if (notes[i].on) {
            notes[i].y += 1;
            if (notes[i].y > 60) {          /* 漏拍 */
                notes[i].on = 0;
                note_cnt--;
                hp--;
                combo = 0;
                led_count(hp);
                if (hp <= 0) state = ST_FAIL;
            }
        }
    }

    /* Fever 結束 */
    if (fever && every(&t_fever, 5000)) {
        fever = 0;
        rgb_led(0,0,0);
    }

    /* 結算判斷 */
    if (gen_total == 30 && note_cnt == 0) {
        state = ST_RESULT;
    }

    /* 播放勝利音樂（只一次） */
    if (state == ST_RESULT && !result_played) {
        int notes_arr[] = {523,659,784,1046};
        melody_play(notes_arr, 4, 20);
        result_played = 1;
    }
}

void app_draw(void)
{
    /* 先畫背景（已由庫清空） */
    if (state == ST_BOOT) {
        /* piano_logo 128x24 */
        draw_bitmap(0,0,&img_piano_logo);
        print_line(2,"Piano Hero");
        char buf[8];
        sprintf(buf,"Speed:%d",vr_map(1,5));
        print_line(3,buf);
        seg_clear();
        led_mask(0);          /* LED 全暗 */
        return;
    }

    if (state == ST_FAIL || state == ST_RESULT) {
        /* 清空 LCD（庫已清空） */
        if (state == ST_RESULT) print_line(1,"Result");
        else print_line(1,"Failed");
        /* Score 在第 3 行 (y=48) */
        char buf[16];
        sprintf(buf,"Score:%d",score);
        print_line(3,buf);
        /* MaxCombo 在 (0,56) 5×7 小字 */
        sprintf(buf,"MaxCombo:%d",max_combo);
        draw_text5x7(0,56,buf);
        seg_show(score);
        led_count(hp);
        rgb_led(0,0,0);
        return;
    }

    /* ST_PLAY */
    /* Combo 5x7 */
    char buf[16];
    sprintf(buf,"Combo:%d",combo);
    draw_text5x7(0,0,buf);

    /* FEVER 文字 */
    if (fever) draw_text5x7(98,0,"FEVER");

    /* 判定線 */
    draw_line(0,56,127,56,1);

    /* 音符 */
    for (int i=0;i<30;i++) if (notes[i].on)
        fill_rect(notes[i].x,notes[i].y,notes[i].w,notes[i].h,1);

    /* 七段分數 */
    seg_show(score);
    /* LED HP */
    led_count(hp);
}

void app_pb15(void) { /* 未使用 */ }
