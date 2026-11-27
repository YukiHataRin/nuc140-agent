/* 機制範例 E08 選框游標、棋盤、閃爍、勝負（關鍵字：選框 游標 棋盤 井字 九宮格 落子 O X 勝負 平手 閃爍 反相）
 * 3x3 棋盤（每格 16x16，左上 (40,8)）。方向鍵移動選框一格，碰邊停住不循環。選框每 500ms 閃爍。
 * 5 在空格落子（O 先、X 後），已有棋子不能覆蓋；每次落子後判斷三連線與平手，結束顯示結果，PB15 重開。 */
#include "exam.h"

static unsigned char cells[3][3];          /* 0 空、1 O、2 X */
static ExGrid g;
static int cc, cr, turn, result;           /* result 0 進行中、1 O 勝、2 X 勝、3 平手 */
static const int lines[8][6] = {
    {0,0,1,0,2,0},{0,1,1,1,2,1},{0,2,1,2,2,2},{0,0,0,1,0,2},{1,0,1,1,1,2},{2,0,2,1,2,2},{0,0,1,1,2,2},{2,0,1,1,0,2} };

static void new_game(void)
{
    grid_init(&g, &cells[0][0], 3, 3, 40, 8, 16, 16);
    grid_fill(&g, 0);
    cc = 0; cr = 0; turn = 1; result = 0;
}
static int check_result(void)
{
    int i, v;
    for (i = 0; i < 8; i++) {
        v = grid_get(&g, lines[i][0], lines[i][1]);
        if (v && v == grid_get(&g, lines[i][2], lines[i][3]) && v == grid_get(&g, lines[i][4], lines[i][5])) return v;
    }
    return grid_count(&g, 0) == 0 ? 3 : 0;
}

void app_init(void) { new_game(); }
void app_pb15(void) { new_game(); }

void app_key(int k)
{
    if (result) return;
    if (k == KEY_UP)    cr = clamp(cr - 1, 0, 2);
    if (k == KEY_DOWN)  cr = clamp(cr + 1, 0, 2);
    if (k == KEY_LEFT)  cc = clamp(cc - 1, 0, 2);
    if (k == KEY_RIGHT) cc = clamp(cc + 1, 0, 2);
    if (k == KEY_5) {
        if (grid_get(&g, cc, cr) != 0) { beep(200, 80); return; }   /* 已有棋子 */
        grid_set(&g, cc, cr, turn);
        result = check_result();
        if (result) beep(1500, 300); else turn = 3 - turn;
    }
}

void app_tick(void) {}

void app_draw(void)
{
    int c, r, x, y;
    grid_draw_lines(&g);
    for (r = 0; r < 3; r++) for (c = 0; c < 3; c++) {
        x = grid_px(&g, c); y = grid_py(&g, r);
        if (grid_get(&g, c, r) == 1) draw_circle(x + 8, y + 8, 5, 1);
        if (grid_get(&g, c, r) == 2) { draw_line(x + 3, y + 3, x + 13, y + 13, 1); draw_line(x + 13, y + 3, x + 3, y + 13, 1); }
    }
    if (!result && blink(500)) fill_rect(grid_px(&g, cc) + 1, grid_py(&g, cr) + 1, 14, 14, 2);  /* 反相：棋子仍看得到 */
    if (result == 1) print_line(3, "O WIN");
    if (result == 2) print_line(3, "X WIN");
    if (result == 3) print_line(3, "DRAW");
}
