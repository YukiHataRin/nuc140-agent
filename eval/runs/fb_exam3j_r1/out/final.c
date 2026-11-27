/* answer.c – Hue Master – 修正 LED 亮起數量與方向、最佳分數寫入 EEPROM、鎖定音效與最後 1 秒嗶聲、目標色呼吸燈 */
#include "exam.h"

/* 狀態定義 */
enum { ST_INIT, ST_READY, ST_TARGET, ST_OFF, ST_ADJUST, ST_LOCK, ST_RESULT };
static int state;                 /* 目前狀態 */
static int best_score;            /* EEPROM 最高分 */

/* 目標顏色 */
static int target_hue;            /* 0~359 */

/* 計分 */
static int rounds;                /* 已完成回合數 */
static int total_score;           /* 累計分數 */
static int last_diff;             /* 最後鎖定差距 */
static int last_pts;              /* 最後鎖定得分 */

/* 時間計時器 */
static uint32_t t_target;         /* 目標顯示 2 秒 */
static uint32_t t_breath;         /* 目標色呼吸 2 秒 */
static uint32_t t_off;            /* RGB 熄 0.5 秒 */
static uint32_t t_adjust;         /* 調色 5 秒 */
static uint32_t t_lock;           /* 鎖定結果顯示 1.5 秒 */
static uint32_t t_buzz;           /* 最後 1 秒嗶聲 */

/* 只更新一次最佳分數 */
static int best_updated;          /* R5.2 */

/* 鎖定音效已播放 */
static int lock_sound_played;     /* R6.1-6.4 */

/* ---------- 1. 開機 ---------- */
void app_init(void)
{
    best_score = eeprom_read_int(0, 0);      /* R1.4 */
    seg_show(best_score);                    /* R1.4 */
    led_mask(0);                             /* R1.5 */
    pwm_off(); beep_stop(); melody_stop();
    state = ST_READY;
    rounds = 0;
    total_score = 0;
    best_updated = 0;
}

/* ---------- 2. 按鍵 ---------- */
void app_key(int k)
{
    /* 開機 → 開始 */
    if (k == KEY_5 && state == ST_READY) {          /* R1.5 */
        state = ST_TARGET;
        target_hue = (rand_int(0, 5)) * 60;         /* R2.1 */
        t_target = game_ms();
        timer_reset(&t_breath);                     /* R7.1 */
        return;
    }

    /* 調色 → 鎖定 */
    if (state == ST_ADJUST && k == KEY_5) {          /* R3.3 */
        int cur_hue = vr_hue();
        int diff = target_hue - cur_hue;
        if (diff < 0) diff = -diff;
        if (diff > 180) diff = 360 - diff;
        last_diff = diff;

        int pts = 0;
        if (diff <= 15) pts = 3;                    /* R3.5 */
        else if (diff <= 30) pts = 2;                /* R3.6 */
        else if (diff <= 60) pts = 1;                /* R3.7 */
        last_pts = pts;

        total_score += pts;
        seg_show(total_score);                      /* R4.5 */

        state = ST_LOCK;
        t_lock = game_ms();
        lock_sound_played = 0;                      /* R6.1-6.4 */
        t_buzz = game_ms();                         /* R6.5 */
        return;
    }

    /* 結算 → 開機 */
    if (state == ST_RESULT && k == KEY_5) {          /* R5.3 */
        /* reset for next play */
        rounds = 0;
        total_score = 0;
        state = ST_READY;
        seg_show(best_score);                       /* R1.4 */
        led_mask(0);
        best_updated = 0;
        return;
    }
}

/* ---------- 3. PB15 ---------- */
void app_pb15(void) {}

/* ---------- 4. 每 1 ms ---------- */
void app_tick(void)
{
    /* 目標階段 */
    if (state == ST_TARGET) {
        /* 呼吸燈：亮度隨時間變化 */
        uint32_t elapsed = since(t_breath);
        int brightness;
        if (elapsed < 1000)
            brightness = 255 * elapsed / 1000;       /* 0→255 */
        else
            brightness = 255 * (2000 - elapsed) / 1000; /* 255→0 */
        rgb_hsv(target_hue, 255, brightness);       /* R7.1 */

        if (since(t_target) >= 2000) {              /* R2.2 */
            state = ST_OFF;
            t_off = game_ms();
            rgb_led(0, 0, 0);
        }
    }

    /* 熄燈 0.5 秒後進入調色階段 */
    if (state == ST_OFF) {
        if (since(t_off) >= 500) {
            state = ST_ADJUST;
            t_adjust = game_ms();
        }
    }

    /* 調色階段 */
    if (state == ST_ADJUST) {
        int hue = vr_hue();
        rgb_hue(hue);
        if (since(t_adjust) >= 5000) {              /* R3.1 */
            int cur_hue = vr_hue();
            int diff = target_hue - cur_hue;
            if (diff < 0) diff = -diff;
            if (diff > 180) diff = 360 - diff;
            last_diff = diff;

            int pts = 0;
            if (diff <= 15) pts = 3;
            else if (diff <= 30) pts = 2;
            else if (diff <= 60) pts = 1;
            last_pts = pts;

            total_score += pts;
            seg_show(total_score);                  /* R4.5 */

            state = ST_LOCK;
            t_lock = game_ms();
            lock_sound_played = 0;                  /* R6.1-6.4 */
            t_buzz = game_ms();                     /* R6.5 */
        }

        int rem = 5 - (int)(since(t_adjust) / 1000);
        if (rem < 0) rem = 0;
        seg_show(rem);                              /* R3.2 */
    }

    /* 鎖定結果顯示 1.5 秒後進入下一回合或結算 */
    if (state == ST_LOCK) {
        /* 鎖定音效一次 */
        if (!lock_sound_played) {
            switch (last_pts) {
                case 3: beep(1568, 1000); break;   /* R6.1 */
                case 2: beep(1047, 1000); break;   /* R6.2 */
                case 1: beep(784,  1000); break;   /* R6.3 */
                case 0: beep(262,  1000); break;   /* R6.4 */
            }
            lock_sound_played = 1;
        }

        /* 最後 1 秒 0.2 秒嗶 2000Hz */
        if (since(t_lock) >= 500 && since(t_lock) <= 1500) {
            if (every(&t_buzz, 200)) beep(2000, 50);
        }

        if (since(t_lock) >= 1500) {                /* R4.4 */
            rounds++;
            if (rounds < 4) {
                state = ST_TARGET;
                target_hue = (rand_int(0, 5)) * 60;
                t_target = game_ms();
                timer_reset(&t_breath);             /* R7.1 */
            } else {
                state = ST_RESULT;
            }
        }
    }

    /* 開機畫面 RGB 依 VR1 變色 */
    if (state == ST_READY) {
        rgb_hue(vr_hue());
    }

    /* LED 亮剩回合數，減少時左至右熄 (R4.2, R4.3) */
    if (state == ST_TARGET || state == ST_ADJUST || state == ST_LOCK) {
        int remaining = 4 - rounds;
        if (remaining < 0) remaining = 0;
        led_count(remaining);                       /* R4.2, R4.3 */
    } else if (state == ST_RESULT) {
        led_mask(0);
    }

    /* ---------- 5. 更新最佳分數 ---------- */
    if (state == ST_RESULT) {
        if (!best_updated) {
            if (total_score > best_score) {
                best_score = total_score;
                eeprom_write_int(0, best_score);
            }
            seg_show(best_score);                  /* R5.2 */
            best_updated = 1;
        }
    } else {
        best_updated = 0;
    }
}

/* ---------- 6. 每 20 ms 畫面 ---------- */
void app_draw(void)
{
    if (state == ST_READY) {
        print_line(0, "Hue Master");              /* R1.1 */
        print_line(2, "Press 5");                  /* R1.2 */
        return;
    }

    if (state == ST_TARGET) {
        print_line(1, "Watch");                    /* R2.5 */
        return;
    }

    if (state == ST_ADJUST) {
        print_line(1, "Turn & Press 5");           /* R3.3 */
        return;
    }

    if (state == ST_LOCK) {
        char buf[16];
        sprintf(buf, "Diff:%d", last_diff);        /* R4.1 */
        print_line(1, buf);
        sprintf(buf, "+%d", last_pts);
        print_line(2, buf);
        return;
    }

    if (state == ST_RESULT) {
        print_line(0, "Game Over");                /* R5.1 */
        char buf[16];
        sprintf(buf, "Total:%d", total_score);     /* R5.1 */
        print_line(2, buf);
        return;
    }
}
