#include "exam.h"

enum { ST_BOOT, ST_TARGET, ST_OFF, ST_MATCH, ST_RESULT, ST_GAMEOVER };
static int state;
static int high_score;
static int total_score;
static int rounds_left;
static int target_hue;
static uint32_t t_target, t_off, t_match, t_beep, t_result, t_breathe;
static int breathe_bright;
static int locked_diff, locked_pts;

static void lock_color(void) {
    int cur_hue = vr_hue();
    int diff = cur_hue - target_hue;
    if (diff < 0) diff = -diff;
    if (diff > 180) diff = 360 - diff; /* R3.4 圓周距離 */
    locked_diff = diff;

    int pts = 0;
    if (diff <= 15) pts = 3;
    else if (diff <= 30) pts = 2;
    else if (diff <= 60) pts = 1;
    locked_pts = pts; /* R3.3 計分 */

    total_score += pts;
    /* R6.1 R6.2 鎖定音效 */
    if (pts == 3) pwm_beep(1568, 300);
    else if (pts == 2) pwm_beep(1047, 300);
    else if (pts == 1) pwm_beep(784, 300);
    else pwm_beep(262, 300);

    state = ST_RESULT;
    t_result = game_ms();
}

void app_init(void) {
    state = ST_BOOT;
    high_score = eeprom_read_int(0x100, 0); /* R1.3 */
    total_score = 0;
    rounds_left = 4;
    seg_show(high_score); /* R1.3 */
    led_count(0);
    rgb_hue(0);
}

void app_key(int k) {
    if (k == 5) {
        if (state == ST_BOOT) {
            /* R1.4 按下 5 開始遊戲 */
            state = ST_TARGET;
            rounds_left = 4;
            total_score = 0;
            target_hue = rand_int(0, 5) * 60; /* R2.1 隨機目標色 */
            t_target = game_ms();
            t_breathe = game_ms();
            seg_clear();
            led_count(rounds_left);
            return;
        }
        if (state == ST_MATCH) {
            /* R3.2 按 5 鎖定 */
            lock_color();
            return;
        }
        if (state == ST_GAMEOVER) {
            /* R5.4 結算畫面按 5 回開機並重設 */
            state = ST_BOOT;
            total_score = 0;
            rounds_left = 4;
            high_score = eeprom_read_int(0x100, 0);
            seg_show(high_score);
            led_count(0);
            rgb_hue(0);
            return;
        }
    }
}

void app_pb15(void) { (void)pb15_held(); }

void app_tick(void) {
    if (state == ST_BOOT) {
        /* R1.2 RGB LED 顏色隨 VR1 即時改變 */
        rgb_hue(vr_hue());
    } else if (state == ST_TARGET) {
        /* R7.1 呼吸燈：2 秒內由暗變亮再變暗一次 */
        uint32_t bt = since(t_breathe);
        if (bt >= 2000) bt = 2000;
        if (bt < 1000) breathe_bright = bt * 255 / 1000;
        else breathe_bright = 255 - (bt - 1000) * 255 / 1000;
        rgb_hsv(target_hue, 255, breathe_bright);

        if (since(t_target) >= 2000) {
            state = ST_OFF;
            t_off = game_ms();
        }
    } else if (state == ST_OFF) {
        /* R2.2 RGB 熄滅 0.5 秒 */
        rgb_hsv(target_hue, 255, 0);
        if (since(t_off) >= 500) {
            state = ST_MATCH;
            t_match = game_ms();
            t_beep = game_ms();
            seg_clear();
        }
    } else if (state == ST_MATCH) {
        /* R2.3 調色時 RGB 即時顯示 VR1 當前色相 */
        rgb_hue(vr_hue());

        uint32_t elapsed = since(t_match);
        uint32_t left = 5000 - elapsed;
        if (left > 0) {
            /* R6.3 最後 1 秒每 0.2 秒嗶 2000Hz */
            if (left <= 1000 && every(&t_beep, 200)) {
                pwm_beep(2000, 100);
            }
        } else {
            lock_color();
        }
    } else if (state == ST_RESULT) {
        if (since(t_result) >= 1500) {
            rounds_left--;
            if (rounds_left == 0) {
                state = ST_GAMEOVER;
                /* R5.3 總分高於紀錄寫入 EEPROM */
                if (total_score > high_score) {
                    eeprom_write_int(0x100, total_score);
                    high_score = total_score;
                }
                seg_show(total_score); /* R5.2 七段顯示總分 */
                led_count(0); /* R5.3 LED全暗 */
                rgb_hue(0);
            } else {
                state = ST_TARGET;
                target_hue = rand_int(0, 5) * 60;
                t_target = game_ms();
                t_breathe = game_ms();
                seg_clear();
                led_count(rounds_left);
            }
        }
    }
}

void app_draw(void) {
    char buf[24];
    if (state == ST_BOOT) {
        /* R1.1 開機畫面 */
        print_line_center(0, "Hue Master");
        print_line_center(2, "Press 5");
    } else if (state == ST_TARGET) {
        /* R2.1 R2.2 目標顯示 */
        print_line_center(1, "Watch");
    } else if (state == ST_OFF) {
        print_line_center(1, "Watch");
    } else if (state == ST_MATCH) {
        /* R3.1 調色倒數 */
        uint32_t left = 5000 - since(t_match);
        if (left > 5000) left = 0;
        seg_show((int)left / 1000); /* R3.1 七段顯示倒數 */
        print_line_center(1, "Turn & Press 5");
    } else if (state == ST_RESULT) {
        /* R4.1 R4.2 結果顯示 */
        sprintf(buf, "Diff:%d", locked_diff);
        print_line_center(1, buf);
        sprintf(buf, "+%d", locked_pts);
        print_line_center(2, buf);
        seg_show(total_score); /* R4.2 顯示期間七段靠右更新累計分數 */
    } else if (state == ST_GAMEOVER) {
        /* R5.1 R5.2 結算畫面 */
        print_line_center(0, "Game Over");
        sprintf(buf, "Total:%d", total_score);
        print_line_center(2, buf);
        seg_show(total_score); /* R5.2 七段顯示總分 */
    }
    /* R4.3 LED 顯示剩餘回合數 */
    if (state != ST_BOOT && state != ST_GAMEOVER) {
        led_count(rounds_left);
    }
}
