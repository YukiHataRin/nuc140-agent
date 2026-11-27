/* 機制範例 E12 三連消除、掉落、補位、連鎖（關鍵字：三消 消除 連線 三個 交換 寶石 掉落 補位 連鎖 選取）
 * 6x4 盤面每格 14x12，左上 (0,8)。3 種寶石（1~3）。開局保證沒有三連。
 * 方向鍵移動選框，5 選取；選取後按方向鍵與相鄰格交換，沒形成三連就換回並低音。
 * 橫或直 3 個以上相同就消除（每顆 +5），上面往下掉，最上方補新寶石；每次消除間隔 300ms，可連鎖。 */
#include "exam.h"

#define C 6
#define R 4
static unsigned char cells[R][C], mark[R][C];
static ExGrid g;
static int cc, cr, picked, score, busy;
static uint32_t t_step;

static int find_matches(void)          /* 標記所有三連，回傳顆數 */
{
    int c, r, k, n = 0, v;
    memset(mark, 0, sizeof mark);
    for (r = 0; r < R; r++) for (c = 0; c + 2 < C; c++) {
        v = grid_get(&g, c, r);
        if (v && v == grid_get(&g, c + 1, r) && v == grid_get(&g, c + 2, r)) for (k = 0; k < 3; k++) mark[r][c + k] = 1;
    }
    for (c = 0; c < C; c++) for (r = 0; r + 2 < R; r++) {
        v = grid_get(&g, c, r);
        if (v && v == grid_get(&g, c, r + 1) && v == grid_get(&g, c, r + 2)) for (k = 0; k < 3; k++) mark[r + k][c] = 1;
    }
    for (r = 0; r < R; r++) for (c = 0; c < C; c++) n += mark[r][c];
    return n;
}
static void remove_and_drop(void)
{
    int c, r, w;
    for (c = 0; c < C; c++) {
        w = R - 1;
        for (r = R - 1; r >= 0; r--) if (!mark[r][c]) { grid_set(&g, c, w, grid_get(&g, c, r)); w--; }
        for (; w >= 0; w--) grid_set(&g, c, w, rand_int(1, 3));          /* 補新寶石 */
    }
}
static void swap(int c1, int r1, int c2, int r2)
{
    int t = grid_get(&g, c1, r1);
    grid_set(&g, c1, r1, grid_get(&g, c2, r2)); grid_set(&g, c2, r2, t);
}

void app_init(void)
{
    int c, r;
    grid_init(&g, &cells[0][0], C, R, 0, 8, 14, 12);
    do { for (r = 0; r < R; r++) for (c = 0; c < C; c++) grid_set(&g, c, r, rand_int(1, 3)); } while (find_matches());
    cc = cr = 0; picked = 0; score = 0; busy = 0;
}

void app_key(int k)
{
    int nc = cc, nr = cr;
    if (busy) return;                       /* 消除動畫進行中不收鍵 */
    if (k == KEY_5) { picked = !picked; return; }
    if (k == KEY_UP) nr--; else if (k == KEY_DOWN) nr++; else if (k == KEY_LEFT) nc--; else if (k == KEY_RIGHT) nc++; else return;
    if (!grid_in(&g, nc, nr)) return;
    if (!picked) { cc = nc; cr = nr; return; }
    swap(cc, cr, nc, nr);
    picked = 0;
    if (find_matches()) { busy = 1; timer_reset(&t_step); cc = nc; cr = nr; }
    else { swap(cc, cr, nc, nr); beep(200, 150); }       /* 沒三連：換回 */
}

void app_tick(void)
{
    int n;
    if (busy && every(&t_step, 300)) {
        n = find_matches();
        if (n) { score += 5 * n; beep(1200, 60); remove_and_drop(); }
        else busy = 0;                        /* 沒有連鎖了 */
    }
    seg_show(score);
}

void app_draw(void)
{
    int c, r, x, y, v;
    for (r = 0; r < R; r++) for (c = 0; c < C; c++) {
        x = grid_px(&g, c) + 4; y = grid_py(&g, r) + 3; v = grid_get(&g, c, r);
        if (v == 1) fill_circle(x + 3, y + 3, 3, 1);
        if (v == 2) fill_rect(x, y, 7, 7, 1);
        if (v == 3) draw_triangle(x + 3, y, x, y + 6, x + 6, y + 6, 1);
    }
    if (!picked || blink(250)) draw_rect(grid_px(&g, cc), grid_py(&g, cr), 14, 12, 1);
}
