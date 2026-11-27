/* 機制範例 E11 方塊下落、旋轉、固定、消行（關鍵字：俄羅斯方塊 方塊 下落 旋轉 固定 消除 消行 整列 加速 堆疊）
 * 8 欄 x 10 列，每格 6x6，左上 (40,2)。方塊用 4x4 的位元表示（bit = x + 4*y），有 I、O、L 三種。
 * 每 500ms 下落一格，按住 8 改 80ms；4/6 左右、2 旋轉（不能撞牆或撞到固定格）。
 * 落到底固定，滿列消除並讓上面往下移，一次 1 列 +10、2 列以上每列 +20。新方塊一出現就重疊 = Game Over。5 重開。 */
#include "exam.h"

#define COLS 8
#define ROWS 10
static const unsigned short shapes[3] = { 0x2222, 0x0660, 0x0446 };   /* I、O、L（4x4 位元） */
static unsigned char cells[ROWS][COLS];
static ExGrid g;
static unsigned short cur;
static int px, py, score, over;
static uint32_t t_fall;

static int bit(unsigned short s, int x, int y) { return (s >> (x + 4 * y)) & 1; }
static unsigned short rotate_cw(unsigned short s)
{
    unsigned short r = 0; int x, y;
    for (y = 0; y < 4; y++) for (x = 0; x < 4; x++) if (bit(s, x, y)) r |= (unsigned short)(1u << ((3 - y) + 4 * x));
    return r;
}
static int fits(unsigned short s, int ox, int oy)
{
    int x, y;
    for (y = 0; y < 4; y++) for (x = 0; x < 4; x++)
        if (bit(s, x, y)) { int v = grid_get(&g, ox + x, oy + y); if (v != 0) return 0; }   /* 出界回傳 -1 也不行 */
    return 1;
}
static void new_piece(void)
{
    cur = shapes[rand_int(0, 2)]; px = 2; py = 0;
    if (!fits(cur, px, py)) { over = 1; beep(200, 1000); }
}
static void lock_and_clear(void)
{
    int x, y, yy, full, lines = 0;
    for (y = 0; y < 4; y++) for (x = 0; x < 4; x++) if (bit(cur, x, y)) grid_set(&g, px + x, py + y, 1);
    for (y = ROWS - 1; y >= 0; y--) {
        full = 1;
        for (x = 0; x < COLS; x++) if (!grid_get(&g, x, y)) full = 0;
        if (full) {
            for (yy = y; yy > 0; yy--) for (x = 0; x < COLS; x++) grid_set(&g, x, yy, grid_get(&g, x, yy - 1));
            for (x = 0; x < COLS; x++) grid_set(&g, x, 0, 0);
            lines++; y++;                          /* 同一列再檢查一次（上面掉下來的） */
        }
    }
    if (lines == 1) score += 10; else if (lines > 1) score += 20 * lines;
    if (lines) beep(1500, 100);
    new_piece();
}

void app_init(void)
{
    grid_init(&g, &cells[0][0], COLS, ROWS, 40, 2, 6, 6);
    grid_fill(&g, 0); score = 0; over = 0; timer_reset(&t_fall);
    new_piece();
}

void app_key(int k)
{
    unsigned short r;
    if (k == KEY_5 && over) { app_init(); return; }
    if (over || game_paused()) return;
    if (k == KEY_LEFT && fits(cur, px - 1, py)) px--;
    if (k == KEY_RIGHT && fits(cur, px + 1, py)) px++;
    if (k == KEY_UP) { r = rotate_cw(cur); if (fits(r, px, py)) cur = r; }
}
void app_pb15(void) { game_pause_toggle(); }

void app_tick(void)
{
    if (!over && every(&t_fall, key_held(KEY_DOWN) ? 80 : 500)) {
        if (fits(cur, px, py + 1)) py++;
        else lock_and_clear();
    }
    seg_show(score);
}

void app_draw(void)
{
    int x, y;
    draw_rect(39, 1, COLS * 6 + 1, ROWS * 6 + 1, 1);                     /* 外框 */
    for (y = 0; y < ROWS; y++) for (x = 0; x < COLS; x++) if (grid_get(&g, x, y)) grid_draw_cell(&g, x, y, 1);
    if (!over) for (y = 0; y < 4; y++) for (x = 0; x < 4; x++) if (bit(cur, x, y)) grid_draw_cell(&g, px + x, py + y, 1);
    if (over) print_line(3, "GAME OVER");
}
