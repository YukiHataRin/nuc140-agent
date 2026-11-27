/* 機制範例 E01 射擊（關鍵字：射擊 子彈 發射 敵人 戰機 飛機 打中 擊落 無敵）
 * 玩家在底部，按住 4/6 每 60ms 移動 2px；PB15 發射（最多 3 發、間隔 150ms）。
 * 敵人每 900ms 從上方隨機 x 出現，每 100ms 下移 1px。子彈打中 +10；敵人撞到玩家扣 1 命並無敵閃爍 1 秒。
 * 5 開始／重開，3 命用完 Game Over。七段分數、LED 生命。 */
#include "exam.h"
#include "assets/star.h"                 /* 敵人圖 img_star 8x8 */

#define HUD_H 8
#define PW 9
#define PH 5
#define MAX_SHOT 3
#define MAX_ENEMY 5

enum { ST_READY, ST_PLAY, ST_OVER };
static int state, px, score, lives, hurt;
static ExObj shots[MAX_SHOT], enemies[MAX_ENEMY];
static uint32_t t_move, t_spawn, t_enemy, t_shot, t_fire, t_hurt;

static void start_game(void)
{
    px = (LCD_W - PW) / 2; score = 0; lives = 3; hurt = 0;
    obj_clear(shots, MAX_SHOT); obj_clear(enemies, MAX_ENEMY);
    timer_reset(&t_move); timer_reset(&t_spawn); timer_reset(&t_enemy); timer_reset(&t_shot);
    t_fire = 0;                           /* cooldown 從頭開始 */
    game_pause(0);
    state = ST_PLAY;
}

void app_init(void) { state = ST_READY; }

void app_key(int k)
{
    if (k == KEY_5 && state != ST_PLAY) start_game();
}

void app_pb15(void)
{
    int i;
    if (state != ST_PLAY || game_paused()) return;
    if (!cooldown(&t_fire, 150)) return;
    i = obj_spawn(shots, MAX_SHOT);       /* 滿了回傳 -1：不能再射 */
    if (i < 0) return;
    shots[i].x = px + PW / 2; shots[i].y = LCD_H - PH - 3; shots[i].w = 1; shots[i].h = 3; shots[i].vy = -3;
    beep(1500, 30);
}

void app_tick(void)
{
    int i, j;
    if (state == ST_PLAY) {
        if (every(&t_move, 60)) {
            if (key_held(KEY_LEFT))  px -= 2;
            if (key_held(KEY_RIGHT)) px += 2;
            px = clamp(px, 0, LCD_W - PW);
        }
        if (every(&t_spawn, 900)) {
            i = obj_spawn(enemies, MAX_ENEMY);
            if (i >= 0) {
                enemies[i].w = img_star.w; enemies[i].h = img_star.h; enemies[i].img = &img_star;
                enemies[i].x = rand_int(0, LCD_W - enemies[i].w); enemies[i].y = HUD_H; enemies[i].vy = 1;
            }
        }
        if (every(&t_shot, 40)) {                       /* 子彈：移動 → 回收 → 打中 */
            obj_move_all(shots, MAX_SHOT);
            obj_kill_outside(shots, MAX_SHOT, 0, HUD_H, LCD_W, LCD_H);
            for (i = 0; i < MAX_SHOT; i++) {
                for (j = 0; j < MAX_ENEMY; j++) {
                    if (obj_hit(&shots[i], &enemies[j])) {
                        shots[i].on = 0; enemies[j].on = 0;
                        score += 10; beep(1200, 60);
                        break;
                    }
                }
            }
        }
        if (every(&t_enemy, 100)) {                     /* 敵人：移動 → 回收 → 撞玩家 */
            obj_move_all(enemies, MAX_ENEMY);
            obj_kill_outside(enemies, MAX_ENEMY, 0, 0, LCD_W, LCD_H);
            i = obj_first_hit(enemies, MAX_ENEMY, px, LCD_H - PH, PW, PH);
            if (i >= 0 && !hurt) {
                enemies[i].on = 0;
                lives--; hurt = 1; t_hurt = game_ms(); beep(300, 200);
                if (lives <= 0) { state = ST_OVER; beep(200, 600); }
            }
        }
        if (hurt && since(t_hurt) >= 1000) hurt = 0;
    }
    seg_show(score);
    led_count(state == ST_PLAY ? lives : 0);
}

void app_draw(void)
{
    char buf[20];
    if (state == ST_READY) { print_line_center(1, "PRESS 5"); return; }
    if (state == ST_OVER) {
        print_line_center(1, "GAME OVER");
        sprintf(buf, "SCORE %d", score); print_line_center(2, buf);
        return;
    }
    draw_line(0, HUD_H - 1, LCD_W - 1, HUD_H - 1, 1);
    sprintf(buf, "S%d", score); draw_text_small(0, 1, buf);
    obj_draw_all(enemies, MAX_ENEMY);
    obj_draw_all(shots, MAX_SHOT);
    if (!(hurt && blink(100))) fill_rect(px, LCD_H - PH, PW, PH, 1);
}
