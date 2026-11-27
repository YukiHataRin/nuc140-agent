/* 機制範例 E23 依序播放與多段時間（關鍵字：依序 播放 序列 記憶 亮暗 節奏 紅綠燈 提示 輪流 timeline）
 * 按 5 開始：隨機產生 3 個數字，七段最右邊依序亮 600ms、暗 200ms，播完才換成輸入狀態。
 * 重點：只在「開始播放」的地方記 t0；播完（回傳 -1）時才換狀態。 */
#include "exam.h"

enum { ST_TITLE, ST_PLAY, ST_INPUT };
static int state;
static int seq[8], len, entered;
static uint32_t t_play;

static void start_play(void)        /* 進入播放狀態只在這裡做一次 */
{
    int i, prev = 0, d;
    len = 3;
    for (i = 0; i < len; i++) { do { d = rand_int(1, 9); } while (d == prev); seq[i] = d; prev = d; }
    t_play = game_ms();
    state = ST_PLAY;
}
static void start_input(void) { entered = 0; state = ST_INPUT; }

void app_init(void) { state = ST_TITLE; seg_show(0); }

void app_key(int k)
{
    if (state == ST_TITLE && k == 5) { start_play(); return; }
    if (state == ST_INPUT && k >= 1 && k <= 9) {
        if (k == seq[entered]) { entered++; if (entered == len) { beep(1000, 150); start_play(); } }
        else { beep(300, 400); start_play(); }
    }
}

void app_tick(void)
{
    if (state == ST_PLAY) {
        int lit, i = timeline_onoff(t_play, 600, 200, len, &lit);
        if (i < 0) { start_input(); seg_show(0); }
        else if (lit) seg_show(seq[i]);
        else seg_clear();
    }
}

void app_draw(void)
{
    if (state == ST_TITLE) print_line(0, "Press S");
    else if (state == ST_PLAY) print_line(1, "Watch");
    else print_line(1, "Your turn");
}
