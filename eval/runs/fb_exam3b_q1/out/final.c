#include "exam.h"
#include "assets/piano_logo.h"

enum { ST_BOOT, ST_PLAY, ST_RESULT, ST_FAILED };
static int state;
static int difficulty, score, hp, combo, max_combo;
static int fever_active;
static uint32_t t_fever;
static int spawned_count;
static int notes_x[30], notes_y[30];
static uint32_t t_spawn, t_move;
static int last_key;

void app_init(void)
{
    state = ST_BOOT;
    seg_clear();
    led_count(0);
    timer_reset(&t_spawn);
    timer_reset(&t_move);
    last_key = 0;
}

void app_key(int k)
{
    if (state == ST_BOOT) {
        if (k == 9) {
            rand_seed(now_ms()); /* R1.5 */
            state = ST_PLAY;
            difficulty = vr_map(1, 5);
            score = 0; hp = 4; combo = 0; max_combo = 0;
            fever_active = 0; t_fever = 0;
            spawned_count = 0;
            timer_reset(&t_spawn);
            timer_reset(&t_move);
            for (int i = 0; i < 30; i++) notes_x[i] = notes_y[i] = -1;
            seg_show(0);
            led_count(4);
            rgb_led(0, 0, 0);
        }
        return;
    }
    if (state == ST_RESULT || state == ST_FAILED) {
        if (k == 9) {
            state = ST_BOOT;
            seg_clear();
            led_count(0);
            melody_stop();
        }
        return;
    }
    if (state == ST_PLAY && k >= 1 && k <= 7) {
        int track = k - 1;
        int best_idx = -1, best_y = -1;
        for (int i = 0; i < 30; i++) {
            if (notes_x[i] != -1 && notes_x[i] == track * 18 + 1 && notes_y[i] > best_y) {
                best_y = notes_y[i];
                best_idx = i;
            }
        }
        if (best_idx >= 0 && best_y + 3 >= 52 && best_y + 3 <= 60) {
            /* R3.3 R3.4 打中判定 */
            notes_x[best_idx] = -1; notes_y[best_idx] = -1; /* 移除 */
            int pts = 10;
            if (best_y + 3 >= 55 && best_y + 3 <= 57) pts = 20; /* R7.1 Perfect */
            if (fever_active) pts *= 2; /* R5.5 */
            score += pts;
            combo++;
            if (combo > max_combo) max_combo = combo;
            if (combo == 10 || combo == 20 || combo == 30) { /* R5.1 */
                fever_active = 1;
                t_fever = game_ms();
                rgb_led(0, 1, 0);
            }
        }
        /* R3.1 發聲 */
        int freqs[] = {523, 587, 659, 698, 784, 880, 988};
        pwm_tone(freqs[k - 1]);
        last_key = k;
    }
}

void app_tick(void)
{
    /* PWM 發聲與關閉 */
    if (state == ST_PLAY) {
        int k = key_any_held();
        if (k >= 1 && k <= 7) {
            int freqs[] = {523, 587, 659, 698, 784, 880, 988};
            pwm_tone(freqs[k - 1]);
            last_key = k;
        } else if (last_key != 0) {
            pwm_off();
            last_key = 0;
        }

        /* R2.3 生成音符 */
        if (every(&t_spawn, 800) && spawned_count < 30) {
            int track = rand_int(0, 6);
            for (int i = 0; i < 30; i++) {
                if (notes_x[i] == -1) {
                    notes_x[i] = track * 18 + 1;
                    notes_y[i] = 8;
                    spawned_count++;
                    break;
                }
            }
        }

        /* R2.4 掉落速度 */
        int move_period = 60 - 10 * difficulty;
        if (move_period < 10) move_period = 10;
        if (every(&t_move, move_period)) {
            for (int i = 0; i < 30; i++) {
                if (notes_x[i] == -1) continue;
                notes_y[i]++;
                /* R4.1 漏拍判定 */
                if (notes_y[i] > 60) {
                    notes_x[i] = -1; notes_y[i] = -1;
                    hp--; combo = 0; /* R4.2 */
                    if (hp <= 0) { /* R4.4 */
                        state = ST_FAILED;
                        seg_show(score);
                        led_count(0);
                        rgb_led(0, 0, 0);
                        melody_stop();
                        return;
                    }
                }
            }
        }

        /* R5.2 R5.6 Fever 計時 */
        if (fever_active) {
            if (since(t_fever) >= 5000) {
                fever_active = 0;
                rgb_led(0, 0, 0);
            }
        }

        /* R2.6 R2.7 輸出更新 */
        seg_show(score);
        led_count(hp);

        /* R6.1 檢查 30 個音符全部結束 */
        int active = 0;
        for (int i = 0; i < 30; i++) if (notes_x[i] != -1) active = 1;
        if (spawned_count >= 30 && !active && hp > 0) {
            state = ST_RESULT;
            seg_show(score);
            led_count(hp);
            rgb_led(0, 0, 0);
            static const int song[] = {523, 659, 784, 1046};
            melody_notes(song, 4, 150, 20); /* R6.4 */
            return;
        }
    }
}

void app_draw(void)
{
    char buf[24];
    if (state == ST_BOOT) {
        draw_bitmap(0, 0, &img_piano_logo); /* R1.1 */
        print_line(2, "Piano Hero");         /* R1.2 */
        sprintf(buf, "Speed:%d", vr_map(1, 5)); /* R1.3 */
        print_line(3, buf);
        seg_clear(); led_count(0);           /* R1.4 */
        return;
    }
    if (state == ST_PLAY) {
        sprintf(buf, "Combo:%d", combo);
        draw_text5x7(0, 0, buf);             /* R2.1 */
        draw_line(0, 56, 127, 56, 1);        /* R2.2 */
        if (fever_active) draw_text5x7(98, 0, "FEVER"); /* R5.4 */
        for (int i = 0; i < 30; i++) {
            if (notes_x[i] != -1)
                fill_rect(notes_x[i], notes_y[i], 16, 4, 1); /* R2.3 */
        }
        return;
    }
    if (state == ST_RESULT || state == ST_FAILED) {
        fill_rect(0, 0, 128, 64, 0);         /* R6.1 清空 */
        print_line(1, state == ST_RESULT ? "Result" : "Failed"); /* R6.2 */
        sprintf(buf, "Score:%d", score);
        draw_text5x7(0, 48, buf);            /* R6.3 */
        sprintf(buf, "MaxCombo:%d", max_combo);
        draw_text5x7(0, 56, buf);
        seg_show(score);
        led_count(state == ST_RESULT ? hp : 0);
        rgb_led(0, 0, 0);
        return;
    }
}
