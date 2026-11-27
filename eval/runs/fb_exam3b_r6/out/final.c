/* answer.c – Piano Hero – 完成 Perfect 判定與 Fever 兩倍分數 */
#include "exam.h"
#include "assets/piano_logo.h"

/* ---------- 全局變數 ---------- */
static int state;          /* 0: 開機, 1: 遊戲中, 2: 結算/失敗 */
static int difficulty;     /* 1~5 由 VR1 決定 */

/* 玩法變數 */
static int combo, max_combo, score, hp;
static int notes_created;  /* 已產生音符數 */
static int note_count;     /* 現在在場音符數 */

/* 物件池：音符 30 個 */
static ExObj notes[30];

/* 時間控制 */
static ExSpawner sp;       /* 產生器 */
static uint32_t t_drop;    /* 下落計時 */

/* Fever 控制 */
static int fever;          /* 0: 無, 1: 有 */
static uint32_t t_fever;   /* Fever 開始時間 */

/* 結算控制 */
static int result_flag;    /* 1: 結果畫面已顯示音樂 */
static int melody_played;  /* 1: 已播放勝利旋律 */

/* ---------- 初始化 ---------- */
/* R1.1 開機畫面顯示 piano_logo 128×24 */
void app_init(void)
{
    state = 0;                     /* R1.1 */
    difficulty = vr_map(1, 5);      /* R1.3 初始值，會在 app_draw 重新讀取 */
    seg_clear();                   /* R1.4 七段全暗 */
    led_mask(0);                   /* R1.4 LED 全暗 */
    spawn_init(&sp, 800, 800);     /* R2.3 產生器 */
    timer_reset(&t_drop);          /* R2.4 下落計時器 */
    sound_use_pwm(1);              /* 允許 PWM 音效 */
    fever = 0;                     /* R5.1 */
    result_flag = 0;               /* R6.1 */
    melody_played = 0;             /* R6.6 */
}

/* ---------- 按鍵處理 ---------- */
/* R1.5 按 9 產生 srand，切換至遊戲中 */
void app_key(int k)
{
    /* 進入遊戲 */
    if (state == 0 && k == KEY_9) {
        srand(now_ms());           /* 產生隨機種子 */
        difficulty = vr_map(1, 5); /* 取得本局難度 */
        /* 初始化遊戲變數 */
        combo = 0; max_combo = 0; score = 0; hp = 4;
        notes_created = 0; note_count = 0;
        for (int i = 0; i < 30; ++i) notes[i].on = 0;
        spawn_init(&sp, 800, 800); /* R2.3 產生器 */
        timer_reset(&t_drop);      /* R2.4 下落計時器 */
        led_count(4);              /* R2.7 LED 1111 */
        seg_show(0);               /* R2.6 分數 0 */
        fever = 0;                 /* R5.1 */
        result_flag = 0;
        melody_played = 0;
        state = 1;                 /* 進入遊戲中 */
        return;
    }

    /* 重新回到開機畫面 */
    if (state == 2 && k == KEY_9) {
        app_init();                /* 重新初始化 */
        return;
    }

    /* R3.1 按 1~7 產生對應音階 PWM，放開停止 */
    if (state == 1 && k >= KEY_1 && k <= KEY_7) {
        int freq[] = {523,587,659,698,784,880,988};
        pwm_tone(freq[k-1]);       /* 按下即響 */
        /* R3.2 按鍵時判斷該軌道最下方方塊，若底部 52‑60 判中，消失、分數 +10、Combo+1 */
        int lane = k-1;
        int target_y = -1;
        int idx = -1;
        for (int i = 0; i < 30; ++i) {
            if (!notes[i].on) continue;
            if (notes[i].x >= 1+18*lane && notes[i].x <= 16+18*lane) {
                if (notes[i].y > target_y) {
                    target_y = notes[i].y;
                    idx = i;
                }
            }
        }
        if (idx >= 0) {
            int bottom = notes[idx].y + 3;
            if (bottom >= 52 && bottom <= 60) { /* 判中 */
                notes[idx].on = 0; note_count--;
                /* R7.1/7.2：Perfect 55‑57 20，其他 52‑54、58‑60 10 */
                int add = (bottom >= 55 && bottom <= 57) ? 20 : 10;
                if (fever) add *= 2;          /* R5.3 */
                score += add;
                combo++;
                if (combo > max_combo) max_combo = combo;
                /* R5.1: Fever 進入判斷 */
                if (!fever && (combo==10 || combo==20 || combo==30)) {
                    fever = 1;
                    timer_reset(&t_fever);   /* R5.1 */
                    rgb_led(0,1,0);         /* R5.2 */
                }
            }
        }
    }
}

/* R3.1 放開停止音 */
void app_key_up(int k, uint32_t held_ms)
{
    if (k >= KEY_1 && k <= KEY_7) pwm_off();
}

/* ---------- PB15 處理 ---------- */
void app_pb15(void) {}

/* ---------- 每 1 ms 處理 ---------- */
void app_tick(void)
{
    if (state != 1) return;

    /* R2.3 產生音符 */
    if (notes_created < 30 && spawn_due(&sp)) {
        int lane = rand() % 7;
        int idx = -1;
        for (int i = 0; i < 30; ++i) if (!notes[i].on) { idx = i; break; }
        if (idx >= 0) {
            notes[idx].on = 1;
            notes[idx].x = 1 + 18*lane;
            notes[idx].y = 8;
            notes[idx].w = 16; notes[idx].h = 4;
            notes[idx].vx = 0; notes[idx].vy = 1;
            notes[idx].img = 0;
            notes[idx].flip = 0;
            notes_created++; note_count++;
        }
        timer_reset(&t_drop); /* reset drop timer each spawn */
    }

    /* R2.4 下落 */
    if (every(&t_drop, 60 - 10*difficulty)) {
        for (int i = 0; i < 30; ++i) {
            if (!notes[i].on) continue;
            notes[i].y += 1;
            /* R4.1 漏拍判定：上緣 y>60 */
            if (notes[i].y > 60) {
                notes[i].on = 0; note_count--;
                hp--; combo = 0;          /* R4.1 */
                led_count(hp);            /* R4.2: LED 1111→0111→1100→1000→0000 */
                if (hp <= 0) state = 2;   /* 失敗畫面 */
            }
        }
    }

    /* R2.6 分數更新 */
    seg_show(score);

    /* R5.4: Fever 結束判斷 */
    if (fever && since(t_fever) >= 5000) {
        fever = 0;
        rgb_led(0,0,0);                 /* R5.4 */
    }

    /* R6.1: 所有 30 個音符結束時進入結果畫面 */
    if (notes_created == 30 && note_count == 0 && state == 1) {
        state = 2;                      /* 結果/失敗畫面 */
        result_flag = 1;
    }

    /* R6.6: Result 播 523、659、784、1046 Hz */
    if (result_flag && !melody_played) {
        static const int song[] = {523, 659, 784, 1046};
        /* 只在音樂未結束時呼叫，直到結束才標記已播放 */
        if (!melody_busy()) {
            melody_notes(song, 4, 150, 20);
            if (!melody_busy()) melody_played = 1;
        }
    }
}

/* ---------- 畫面繪製 ---------- */
void app_draw(void)
{
    char buf[20];   /* 用於 sprintf */

    /* ---------- 開機畫面 ---------- */
    if (state == 0) {
        draw_bitmap(0, 0, &img_piano_logo);          /* R1.1 */
        print_line(2, "Piano Hero");                 /* R1.2 */
        int n = vr_map(1, 5);                        /* R1.3 */
        sprintf(buf, "Speed:%d", n);
        print_line(3, buf);
        return;
    }

    /* ---------- 遊戲中畫面 ---------- */
    if (state == 1) {
        /* R2.1 Combo 顯示於 (0,0) 5×7 */
        draw_text5x7(0, 0, "Combo:");
        sprintf(buf, "%d", combo);
        draw_text5x7(42, 0, buf);   /* 0 + 6*7 = 42 */

        /* R2.2 判定線 y=56 */
        draw_line(0, 56, 127, 56, 1);

        /* R2.3 R2.4 R2.5 音符 */
        for (int i = 0; i < 30; ++i) {
            if (!notes[i].on) continue;
            fill_rect(notes[i].x, notes[i].y, notes[i].w, notes[i].h, 1);
        }

        /* R5.2: Fever 文字 */
        if (fever) draw_text5x7(98, 0, "FEVER");
        return;
    }

    /* ---------- 結算/失敗畫面 ---------- */
    if (state == 2) {
        /* 清空 LCD */
        print_line(0, "");
        print_line(1, "");
        print_line(2, "");
        print_line(3, "");

        /* R6.1: Result / Failed */
        if (hp > 0) {
            print_line(1, "Result");
        } else {
            print_line(1, "Failed");
        }

        /* R6.2: Score */
        sprintf(buf, "Score:%d", score);
        draw_text5x7(0, 48, buf);

        /* R6.3: MaxCombo */
        sprintf(buf, "MaxCombo:%d", max_combo);
        draw_text5x7(0, 56, buf);

        /* R6.4: 七段停在最後分數 (已在 seg_show(score) 內) */
        seg_show(score);

        /* R6.5: LED 依 HP (已在漏拍處更新) */
        led_count(hp);

        /* RGB 0 */
        rgb_led(0,0,0);
    }
}
