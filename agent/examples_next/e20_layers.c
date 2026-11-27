/* 機制範例 E20 背景、物件與文字三層（關鍵字：圖層 layer 重疊 透明 殘影 合成 背景 疊圖）
 * Immediate-mode：每 20ms 依背景、物件、文字重畫，函式庫只把已改變的 byte 送到 LCD。
 * 物件移開時，下個畫面重新合成背景和其他物件，無需對舊座標畫白色矩形。 */
#include "exam.h"

static const uint8_t star_bits[] = {0x08,0x49,0x2a,0x1c,0x3e,0x1c,0x2a,0x08};
static const uint8_t gem_bits[] = {0x18,0x24,0x42,0x81,0x81,0x42,0x24,0x18};
static const ExBitmap star = {8, 8, star_bits};
static const ExBitmap gem = {8, 8, gem_bits};

typedef struct {
    int x, y, vx;
    const ExBitmap *sprite;
} Actor;

static Actor actors[2] = {{24, 32, 2, &star}, {88, 34, -2, &gem}};
static uint32_t t_move;
static int score, touching;

void app_init(void)
{
    timer_reset(&t_move);
    seg_show(0);
}

void app_pb15(void) { game_pause_toggle(); }

void app_tick(void)
{
    int i, overlap;
    if (!every(&t_move, 100u)) return;
    for (i = 0; i < 2; ++i) {
        Actor *actor = &actors[i];
        int next = actor->x + actor->vx;
        int limit = 126 - actor->sprite->w;
        if (next < 2 || next > limit) actor->vx = -actor->vx;
        actor->x = clamp(next, 2, limit);
    }
    overlap = rect_overlap(actors[0].x, actors[0].y, 8, 8, actors[1].x, actors[1].y, 8, 8);
    if (overlap && !touching) seg_show(++score);
    touching = overlap;
}

void app_draw(void)
{
    int i;
    char hud[18];
    draw_rect(0, 16, LCD_W, LCD_H - 16, 1);
    draw_line(0, 54, LCD_W - 1, 54, 1);
    /* draw_bitmap 的 1 設黑，0 不動，透明重疊等同黑點 OR。 */
    for (i = 0; i < 2; ++i)
        draw_bitmap(actors[i].x, actors[i].y, actors[i].sprite);
    sprintf(hud, "SCORE %d", score);
    print_line(0, hud);
}
