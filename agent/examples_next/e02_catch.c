/* 機制範例 E02 掉落接住（關鍵字：掉落 接 籃子 水果 炸彈 下落 回收 倒數 好壞物件）
 * 籃子在底部按住 4/6 每 100ms 移動 2px。每 1200ms 從上方產生水果(kind 0)或炸彈(kind 1)，最多 4 個，每 120ms 下移 2px。
 * 接到水果 +10，接到炸彈扣 1 命；落地不計分直接回收。30 秒倒數。PB15 暫停。5 開始／重開。 */
#include "exam.h"

#define HUD_H 8
#define BW 16
#define BH 6
#define MAX_ITEM 4

enum { ST_READY, ST_PLAY, ST_OVER };
static int state, bx, score, lives;
static ExObj items[MAX_ITEM];
static ExCountdown cd;
static uint32_t t_move, t_spawn, t_fall;

static void start_game(void)
{
    bx = (LCD_W - BW) / 2; score = 0; lives = 3;
    obj_clear(items, MAX_ITEM);
    timer_reset(&t_move); timer_reset(&t_spawn); timer_reset(&t_fall);
    cd_start(&cd, 30000);
    game_pause(0);
    state = ST_PLAY;
}

void app_init(void) { state = ST_READY; }
void app_key(int k) { if (k == KEY_5 && state != ST_PLAY) start_game(); }
void app_pb15(void) { if (state == ST_PLAY) game_pause_toggle(); }

void app_tick(void)
{
    int i;
    if (state == ST_PLAY) {
        if (every(&t_move, 100)) {
            if (key_held(KEY_LEFT))  bx -= 2;
            if (key_held(KEY_RIGHT)) bx += 2;
            bx = clamp(bx, 0, LCD_W - BW);
        }
        if (every(&t_spawn, 1200)) {
            i = obj_spawn(items, MAX_ITEM);
            if (i >= 0) {
                items[i].w = 8; items[i].h = 8;
                items[i].x = rand_int(0, LCD_W - 8); items[i].y = HUD_H;
                items[i].vy = 2; items[i].kind = rand_int(0, 1);
            }
        }
        if (every(&t_fall, 120)) {
            obj_move_all(items, MAX_ITEM);
            for (i = 0; i < MAX_ITEM; i++) {
                if (obj_hit_rect(&items[i], bx, LCD_H - BH, BW, BH)) {   /* 接住 */
                    items[i].on = 0;
                    if (items[i].kind == 0) { score += 10; beep(1200, 60); }
                    else { lives--; beep(300, 200); }
                }
            }
            obj_kill_outside(items, MAX_ITEM, 0, 0, LCD_W, LCD_H);      /* 落地回收，不計分 */
        }
        if (lives <= 0 || cd_done(&cd)) { state = ST_OVER; beep(250, 500); }
    }
    seg_show(score);
    led_count(state == ST_PLAY ? lives : 0);
}

void app_draw(void)
{
    char buf[20];
    int i;
    if (state == ST_READY) { print_line_center(1, "PRESS 5"); return; }
    if (state == ST_OVER) { print_line_center(1, "TIME UP"); sprintf(buf, "SCORE %d", score); print_line_center(2, buf); return; }
    sprintf(buf, "T%d", cd_left_s(&cd)); draw_text_small(0, 1, buf);
    draw_line(0, HUD_H - 1, LCD_W - 1, HUD_H - 1, 1);
    for (i = 0; i < MAX_ITEM; i++) {
        if (!items[i].on) continue;
        if (items[i].kind == 0) fill_circle(items[i].x + 4, items[i].y + 4, 3, 1);   /* 水果 */
        else draw_rect(items[i].x, items[i].y, 8, 8, 1);                              /* 炸彈 */
    }
    draw_rect(bx, LCD_H - BH, BW, BH, 1);
    if (game_paused()) print_line_center(2, "PAUSE");
}
