#include "exam.h"
#include "assets/piano_logo.h"

enum { ST_TITLE, ST_PLAY, ST_RESULT, ST_FAILED };
static int state;
static int difficulty;
static int score, hp, combo, max_combo;
static int nnotes_spawned;
static int active_notes;
static uint32_t t_spawn, t_drop, t_fever;
static int drop_ms;
static int fever_active;

#define MAX_NOTES 30
static int note_x[MAX_NOTES], note_y[MAX_NOTES], note_on[MAX_NOTES];

static const int victory_notes[] = {523, 659, 784, 1046};

void app_init(void)
{
    state = ST_TITLE;
    seg_clear();
    led_count(0);
    rgb_led(0, 0, 0);
    melody_stop();
    pwm_off();
}

void app_key(int k)
{
    if (state == ST_TITLE) {
        if (k == 9) {
            /* R1.3 按9開始遊戲，讀取難度 */
            difficulty = vr_map(1, 5);
            drop_ms = 60 - 10 * difficulty;
            score = 0; hp = 4; combo = 0; max_combo = 0;
            nnotes_spawned = 0; active_notes = 0;
            fever_active = 0;
            timer_reset(&t_spawn);
            timer_reset(&t_drop);
            t_fever = 0;
            state = ST_PLAY;
            led_count(4);
            /* R1.3 需設定 srand */
            srand(game_ms());
            return;
        }
        return;
    }

    if (state == ST_PLAY) {
        if (k >= 1 && k <= 7) {
            /* R3.1 PWM發聲 */
            static const int freqs[] = {523, 587, 659, 698, 784, 880, 988};
            pwm_tone(freqs[k - 1]);

            /* R3.2 R3.3 判定打中 */
            int track = k - 1;
            int best_idx = -1;
            int best_y = -1;
            for (int i = 0; i < MAX_NOTES; i++) {
                if (note_on[i] && note_x[i] == 1 + 18 * track) {
                    if (note_y[i] > best_y) {
                        best_y = note_y[i];
                        best_idx = i;
                    }
                }
            }
            if (best_idx >= 0) {
                int bottom = best_y + 3;
                if (bottom >= 52 && bottom <= 60) {
                    note_on[best_idx] = 0;
                    active_notes--;
                    combo++;
                    if (combo > max_combo) max_combo = combo;

                    int pts = 10;
                    /* R7.1 R7.2 Perfect判定 */
                    if (bottom >= 55 && bottom <= 57) pts = 20;
                    /* R5.2 Fever分數×2 */
                    if (fever_active) pts *= 2;
                    score += pts;

                    /* R5.1 Fever觸發 */
                    if (!fever_active && (combo == 10 || combo == 20 || combo == 30)) {
                        fever_active = 1;
                        t_fever = game_ms();
                        rgb_led(0, 1, 0);
                    }
                }
            }
        }
        return;
    }

    if (state == ST_RESULT || state == ST_FAILED) {
        if (k == 9) {
            /* R6.4 結算/失敗按9回開機 */
            state = ST_TITLE;
            seg_clear();
            led_count(0);
            rgb_led(0, 0, 0);
            melody_stop();
            pwm_off();
        }
    }
}

void app_key_up(int k, uint32_t held_ms)
{
    (void)held_ms;
    if (state == ST_PLAY && k >= 1 && k <= 7) {
        /* R3.1 放開按鍵停止發聲 */
        pwm_off();
    }
}

void app_tick(void)
{
    if (state != ST_PLAY) return;

    /* R2.2 R2.3 生成音符 */
    if (nnotes_spawned < 30 && every(&t_spawn, 800)) {
        int idx = -1;
        for (int j = 0; j < MAX_NOTES; j++) {
            if (!note_on[j]) { idx = j; break; }
        }
        if (idx >= 0) {
            note_x[idx] = 1 + 18 * (rand_int(0, 6));
            note_y[idx] = 8;
            note_on[idx] = 1;
            active_notes++;
            nnotes_spawned++;
        }
    }

    /* R2.3 音符掉落 */
    if (every(&t_drop, (uint32_t)drop_ms)) {
        for (int i = 0; i < MAX_NOTES; i++) {
            if (note_on[i]) {
                note_y[i]++;
                /* R4.1 漏拍判定：音符上緣 y > 60 算漏拍，音符消失，HP-1，Combo歸0 */
                if (note_y[i] > 60) {
                    note_on[i] = 0;
                    active_notes--;
                    hp--;
                    combo = 0;
                    /* R4.2 HP歸零進入失敗畫面，LED全暗 */
                    if (hp <= 0) {
                        state = ST_FAILED;
                        seg_show(score);
                        led_count(0);
                        rgb_led(0, 0, 0);
                        return;
                    }
                }
            }
        }
        /* R5.3 檢查30個打完 */
        if (nnotes_spawned == 30 && active_notes == 0) {
            state = ST_RESULT;
            seg_show(score);
            led_count(hp);
            rgb_led(0, 0, 0);
            /* R6.3 勝利播melody_notes */
            melody_notes(victory_notes, 4, 150, 20);
            return;
        }
    }

    /* R5.1 R5.3 Fever計時 */
    if (fever_active && since(t_fever) >= 5000) {
        fever_active = 0;
        rgb_led(0, 0, 0);
    }
}

void app_draw(void)
{
    char buf[24];
    if (state == ST_TITLE) {
        /* R1.1 開機顯示piano_logo */
        draw_bitmap(0, 0, &img_piano_logo);
        /* R1.2 印文字與難度 */
        print_line(2, "Piano Hero");
        sprintf(buf, "Speed:%d", vr_map(1, 5));
        print_line(3, buf);
        /* R1.3 七段/LED全暗 */
        seg_clear();
        led_count(0);
        return;
    }

    if (state == ST_PLAY) {
        /* R2.1 Combo顯示 */
        sprintf(buf, "Combo:%d", combo);
        draw_text5x7(0, 0, buf);
        /* R5.2 Fever提示 */
        if (fever_active) {
            draw_text5x7(98, 0, "FEVER");
        }
        /* R2.1 判定線 */
        draw_line(0, 56, 127, 56, 1);
        /* R2.2 R2.3 畫音符 */
        for (int i = 0; i < MAX_NOTES; i++) {
            if (note_on[i]) {
                fill_rect(note_x[i], note_y[i], 16, 4, 1);
            }
        }
        /* R2.4 七段/LED輸出 */
        seg_show(score);
        led_count(hp);
        return;
    }

    if (state == ST_RESULT || state == ST_FAILED) {
        /* R6.1 清空LCD並印標題 */
        fill_rect(0, 0, 128, 64, 0);
        print_line(1, state == ST_RESULT ? "Result" : "Failed");
        /* R6.2 Score與MaxCombo */
        sprintf(buf, "Score:%d", score);
        draw_text5x7(0, 48, buf);
        sprintf(buf, "MaxCombo:%d", max_combo);
        draw_text5x7(0, 56, buf);
        /* R6.4 七段/LED維持 */
        seg_show(score);
        led_count(state == ST_FAILED ? 0 : hp);
        return;
    }
}
