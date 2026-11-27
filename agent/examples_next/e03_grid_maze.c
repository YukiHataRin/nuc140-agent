/* 機制範例 E03 格子地圖移動（關鍵字：迷宮 格子 牆 一格 不能穿牆 鑰匙 收集 出口 推箱子 地圖陣列）
 * 16x7 格、每格 8x8，地圖從 y=8 開始（上方 8px HUD）。方向鍵一次走一格，牆不能穿。
 * 收集全部鑰匙後走到出口 = CLEAR。七段顯示步數。5 重開。 */
#include "exam.h"

#define COLS 16
#define ROWS 7
enum { EMPTY = 0, WALL = 1, KEY = 2, EXIT = 3 };
static const char *level[ROWS] = {      /* # 牆  k 鑰匙  E 出口  . 空地 */
    "################",
    "#....#.....k...#",
    "#.##.#.###.###.#",
    "#.#k...#.....#.#",
    "#.####.#.###.#.#",
    "#......#..k#..E#",
    "################" };

static const int win_tune[] = { NOTE_DO, 120, NOTE_MI, 120, NOTE_SO, 240 };   /* 旋律陣列一定要 static const */
static unsigned char cells[ROWS][COLS];
static ExGrid g;
static int pc, pr, steps, keys_left, cleared;

static void load_level(void)
{
    int c, r;
    grid_init(&g, &cells[0][0], COLS, ROWS, 0, 8, 8, 8);    /* 偏移只寫在這裡 */
    for (r = 0; r < ROWS; r++) for (c = 0; c < COLS; c++) {
        char ch = level[r][c];
        grid_set(&g, c, r, ch == '#' ? WALL : ch == 'k' ? KEY : ch == 'E' ? EXIT : EMPTY);
    }
    pc = 1; pr = 1; steps = 0; cleared = 0;
    keys_left = grid_count(&g, KEY);
}

void app_init(void) { load_level(); }

void app_key(int k)
{
    int nc = pc, nr = pr, v;
    if (k == KEY_5) { load_level(); return; }
    if (cleared) return;
    if (k == KEY_UP) nr--;
    else if (k == KEY_DOWN) nr++;
    else if (k == KEY_LEFT) nc--;
    else if (k == KEY_RIGHT) nc++;
    else return;
    v = grid_get(&g, nc, nr);
    if (v < 0 || v == WALL) { beep(200, 60); return; }       /* 出界或牆：不動 */
    if (v == EXIT && keys_left > 0) { beep(200, 60); return; }
    pc = nc; pr = nr; steps++;
    if (v == KEY) { grid_set(&g, pc, pr, EMPTY); keys_left--; beep(1500, 60); }
    if (v == EXIT) { cleared = 1; melody_play(win_tune, 3, 40); }
}

void app_tick(void) { seg_show(steps); }

void app_draw(void)
{
    int c, r, v;
    char buf[20];
    for (r = 0; r < ROWS; r++) for (c = 0; c < COLS; c++) {
        v = grid_get(&g, c, r);
        if (v == WALL) fill_rect(grid_px(&g, c), grid_py(&g, r), 8, 8, 1);
        else if (v == KEY) draw_circle(grid_px(&g, c) + 3, grid_py(&g, r) + 3, 2, 1);
        else if (v == EXIT) draw_rect(grid_px(&g, c) + 1, grid_py(&g, r) + 1, 6, 6, 1);
    }
    fill_rect(grid_px(&g, pc) + 2, grid_py(&g, pr) + 2, 4, 4, 1);            /* 玩家 */
    sprintf(buf, "KEY%d", keys_left); draw_text_small(0, 1, buf);
    if (cleared) print_line_center(2, "CLEAR");
}
