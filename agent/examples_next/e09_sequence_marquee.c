/* 機制範例 E09 數字序列、刪除補位、跑馬燈、不等長閃爍（關鍵字：序列 佇列 刪除 補位 靠右 跑馬燈 由右往左 捲動 數字 入侵 閃爍 HP）
 * 開機第 1 行跑馬燈 "DIGIT GAME" 由右往左捲動，按 5 開始。
 * 每 1500ms 在序列尾端加入隨機 0~9（最多 14 個），序列在第 1 行靠右顯示。
 * 4/6 讓玩家數字 0~9 循環加減；8 發射：刪除序列中「最靠近玩家（最左邊）」的相同數字，後面自動補位，得分 = 該數字。
 * 序列超過 14 個時最左邊那個碰到玩家：移除並扣 1 HP。HP 4 條用 LED 顯示，並一直閃爍（暗 900ms、亮 600ms）。
 * HP 歸零：第 1 行 "Game Over!"，第 2 行 "Score: xx"。七段靠右顯示總分。 */
#include "exam.h"

#define MAX_SEQ 15
enum { ST_TITLE, ST_PLAY, ST_OVER };
static int state, player, score, hp;
static int seq[MAX_SEQ], nseq;
static uint32_t t_title, t_spawn;

void app_init(void) { state = ST_TITLE; t_title = game_ms(); }

void app_key(int k)
{
    int i;
    if (state != ST_PLAY) {
        if (k == KEY_5) { state = ST_PLAY; player = 0; score = 0; hp = 4; nseq = 0; timer_reset(&t_spawn); }
        return;
    }
    if (k == KEY_LEFT)  player = (player + 9) % 10;
    if (k == KEY_RIGHT) player = (player + 1) % 10;
    if (k == KEY_DOWN) {
        i = arr_find(seq, nseq, player);           /* 最左邊（最靠近玩家）的相同數字 */
        if (i >= 0) { score += seq[i]; arr_remove_at(seq, &nseq, i); beep(1200, 50); }
        else beep(300, 50);
    }
}

void app_tick(void)
{
    if (state == ST_PLAY && every(&t_spawn, 1500)) {
        arr_push(seq, &nseq, MAX_SEQ, rand_int(0, 9));
        if (nseq > 14) {                           /* 碰到玩家：移除最左邊並扣血 */
            arr_remove_at(seq, &nseq, 0);
            hp--; beep(200, 200);
            if (hp <= 0) state = ST_OVER;
        }
    }
    seg_show(score);                               /* 靠右、前面不補 0 */
    if (state == ST_PLAY) { if (blink_on_off(600, 900)) led_count(hp); else led_count(0); }
    else led_count(0);
}

void app_draw(void)
{
    char buf[20];
    int i;
    if (state == ST_TITLE) { draw_marquee(16, "DIGIT GAME", t_title, 15, 1); return; }
    if (state == ST_OVER) { print_line(1, "Game Over!"); sprintf(buf, "Score: %d", score); print_line(2, buf); return; }
    sprintf(buf, "%d:", player);
    draw_text(0, 16, buf);
    for (i = 0; i < nseq; i++) {                    /* 靠右：最後一個在最右邊 */
        buf[0] = (char)('0' + seq[i]); buf[1] = 0;
        draw_text(LCD_W - (nseq - i) * 8, 16, buf);
    }
}
