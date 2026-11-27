/* 機制範例 E10 隨機目標出現與敲擊（關鍵字：打地鼠 隨機 出現 換位置 不同格 敲 擊中 九宮格 計分 最低0 變快 倒數）
 * 3x3 方格，目標每 1000ms 換到「不同」的隨機格；10 秒後改每 500ms。選框用方向鍵移動。
 * PB15 敲擊：選框在目標上 +10，否則 -2（最低 0）。按住 PB15 不會連續（app_pb15 每按一次只來一次）。
 * 30 秒倒數，PB15 以外 5 開始；暫停用 9：暫停時目標不動、時間不走。 */
#include "exam.h"

enum { ST_READY, ST_PLAY, ST_OVER };
static int state, target, sel, score;
static ExCountdown cd;
static uint32_t t_move;

void app_init(void) { state = ST_READY; }

void app_key(int k)
{
    if (k == KEY_5 && state != ST_PLAY) {
        state = ST_PLAY; score = 0; sel = 4; target = rand_int(0, 8);
        cd_start(&cd, 30000); timer_reset(&t_move); game_pause(0);
        return;
    }
    if (state != ST_PLAY) return;
    if (k == KEY_9) { game_pause_toggle(); return; }
    if (game_paused()) return;
    if (k == KEY_UP && sel >= 3) sel -= 3;
    if (k == KEY_DOWN && sel <= 5) sel += 3;
    if (k == KEY_LEFT && sel % 3 != 0) sel--;
    if (k == KEY_RIGHT && sel % 3 != 2) sel++;
}

void app_pb15(void)
{
    if (state != ST_PLAY || game_paused()) return;
    if (sel == target) { score += 10; beep(1500, 60); target = rand_int_not(0, 8, target); timer_reset(&t_move); }
    else { score = score >= 2 ? score - 2 : 0; beep(300, 80); }
}

void app_tick(void)
{
    uint32_t period;
    if (state == ST_PLAY) {
        period = (cd_left_ms(&cd) <= 20000u) ? 500u : 1000u;      /* 開始 10 秒後變快 */
        if (every(&t_move, period)) target = rand_int_not(0, 8, target);
        if (cd_done(&cd)) state = ST_OVER;
    }
    seg_show(score);
}

void app_draw(void)
{
    int i, x, y;
    char buf[16];
    if (state == ST_READY) { print_line_center(1, "PRESS 5"); return; }
    for (i = 0; i < 9; i++) {
        x = 40 + (i % 3) * 16; y = 8 + (i / 3) * 16;
        draw_rect(x, y, 16, 16, 1);
        if (i == target) fill_circle(x + 8, y + 8, 4, 1);
        if (i == sel) draw_rect(x + 2, y + 2, 12, 12, 1);
    }
    sprintf(buf, "%d", cd_left_s(&cd)); draw_text(0, 0, buf);
    if (state == ST_OVER) print_line_right(3, "END");
    if (game_paused()) print_line_right(3, "PAUSE");
}
