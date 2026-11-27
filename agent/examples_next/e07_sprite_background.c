/* 機制範例 E07 Bitmap 角色在背景上往返、動畫、鏡射（關鍵字：Bitmap 圖片 背景 圖層 動畫 換幀 往返 鏡射 透明 殘影 人物 跑動）
 * 背景用 Draw2D 畫（地面、房子），角色圖片在背景上左右往返跑動：每 50ms 移動 1px，碰到左右界限就反向，
 * 往左跑時圖片左右鏡射。換幀每 150ms。角色是透明畫法，不會擦掉背景；每 20ms 依變數重畫，不會留殘影。 */
#include "exam.h"
#include "assets/walk1.h"     /* img_walk1 */
#include "assets/walk2.h"     /* img_walk2 */

static const ExBitmap *frames[2] = { &img_walk1, &img_walk2 };
static int x, dir;
static uint32_t t_move, t_anim;

void app_init(void) { x = 0; dir = 1; timer_reset(&t_move); t_anim = game_ms(); }
void app_pb15(void) { game_pause_toggle(); }

void app_tick(void)
{
    int w = frames[0]->w;
    if (every(&t_move, 50)) {
        x += dir;
        if (x <= 0) { x = 0; dir = 1; }
        if (x >= LCD_W - w) { x = LCD_W - w; dir = -1; }
    }
}

void app_draw(void)
{
    const ExBitmap *img = frames[anim_frame(t_anim, 150, 2)];
    int y = 52 - (int)img->h;
    /* 1. 背景 */
    draw_line(0, 52, LCD_W - 1, 52, 1);
    draw_rect(90, 30, 24, 22, 1);
    draw_triangle(88, 30, 102, 18, 116, 30, 1);
    /* 2. 角色（透明：只畫黑點） */
    if (dir > 0) draw_bitmap(x, y, img);
    else draw_bitmap_flip(x, y, img);
}
