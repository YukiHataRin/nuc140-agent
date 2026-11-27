/* 機制範例 E17 記憶序列、播放與輸入比對（關鍵字：記憶 序列 Simon 重複 播放 輸入 比對 音高 旋律 回合）
 * 5 開始。每回合在序列尾端加一個隨機方向（2/4/6/8），依序播放：每個方向反相顯示 400ms 並發對應音高，間隔 200ms。
 * 播放時按鍵無效；播完玩家依序輸入，按下時也發同樣的音。全對 +回合數 分並進下一回合；按錯低音並 Game Over。 */
#include "exam.h"

#define MAXSEQ 32
enum { ST_READY, ST_SHOW, ST_INPUT, ST_OVER };
static const int keys4[4] = { KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT };
static const int tones[4] = { NOTE_DO, NOTE_MI, NOTE_SO, NOTE_DO_H };
static int state, seq[MAXSEQ], n, pos, lit, score;
static uint32_t t_step;

static int idx_of(int k) { int i; for (i = 0; i < 4; i++) if (keys4[i] == k) return i; return -1; }
static void next_round(void) { seq[n++] = rand_int(0, 3); pos = 0; lit = -1; state = ST_SHOW; timer_reset(&t_step); }

void app_init(void) { state = ST_READY; }

void app_key(int k)
{
    int i;
    if (k == KEY_5 && (state == ST_READY || state == ST_OVER)) { n = 0; score = 0; next_round(); return; }
    if (state != ST_INPUT) return;                        /* 播放時按鍵無效 */
    i = idx_of(k);
    if (i < 0) return;
    beep(tones[i], 200);
    if (i != seq[pos]) { state = ST_OVER; beep(150, 1000); return; }
    if (++pos == n) { score += n; state = ST_SHOW; pos = 0; lit = -1; timer_reset(&t_step); if (n < MAXSEQ) seq[n++] = rand_int(0, 3); }
}

void app_tick(void)
{
    /* 播放：每個 600ms 一格 = 亮 400ms + 間隔 200ms */
    if (state == ST_SHOW && every(&t_step, 600)) {
        if (pos < n) { lit = seq[pos]; beep(tones[lit], 400); pos++; }
        else { lit = -1; pos = 0; state = ST_INPUT; }
    }
    if (state == ST_SHOW && lit >= 0 && since(t_step) >= 400) lit = -1;
    seg_show(score);
}

void app_draw(void)
{
    static const int bx[4] = { 56, 56, 32, 80 }, by[4] = { 8, 44, 26, 26 };
    char buf[20];
    int i;
    if (state == ST_READY) { print_line_center(1, "PRESS 5"); return; }
    for (i = 0; i < 4; i++) {
        draw_rect(bx[i], by[i], 16, 14, 1);
        if (lit == i) fill_rect(bx[i], by[i], 16, 14, 2);
    }
    sprintf(buf, "R%d", n); draw_text(0, 0, buf);
    if (state == ST_OVER) print_line_right(3, "WRONG");
}
