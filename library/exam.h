/* exam.h  --  NUC140 上機考用簡化函式庫（答案檔只需要 #include "exam.h"）
 *
 * 程式架構（main 已經寫好，不要自己寫 main / while(1) / 中斷函式）：
 *   void app_init(void);    開機時呼叫一次。設定所有變數初值。
 *   void app_key(int k);    keypad 每「按下一次」呼叫一次，k = 1~9（面板上的數字）。按住不會重複。
 *   void app_pb15(void);    PB15 每按一次呼叫一次（外部中斷 EINT1）。
 *   void app_tick(void);    每 1 ms 呼叫一次。放計時、移動、碰撞等遊戲邏輯。
 *   void app_draw(void);    每 20 ms 呼叫一次。畫面已先清成白色並疊上 ink 圖層，
 *                           在這裡依照目前變數把整個畫面畫出來。
 *   沒用到的函式可以不寫。
 *
 * 畫面：128 x 64，(0,0) 在左上角，x 向右、y 向下。顏色 1 = 黑（亮點）、0 = 白（擦除）、2 = 反相。
 * 所有 draw_ / print_ 函式只能在 app_draw() 裡（或由 app_draw 呼叫的函式裡）使用。
 * 需要「永久保留」的筆跡用 ink_ 函式，可以在任何地方呼叫。
 */
#ifndef EXAM_H
#define EXAM_H
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---------- 你要寫的函式 ---------- */
void app_init(void);
void app_key(int k);
void app_pb15(void);
void app_tick(void);
void app_draw(void);
/* 選用：放開按鍵時呼叫一次，held_ms = 這次按了多久。用來分辨「短按／長按」：
 *   短按才輸入、長按 1 秒做別的事 → app_key 不做事，改在 app_key_up 判斷：
 *   void app_key_up(int k, uint32_t held_ms) { if (held_ms >= 1000) do_long(k); else do_short(k); }
 *   若要「按住滿 1 秒當下就觸發」，在 app_tick 用 key_held_ms(k) >= 1000 加一個只觸發一次的旗標。 */
void app_key_up(int k, uint32_t held_ms);

/* ---------- 按鍵 ---------- */
/* keypad 面板數字 1~9，app_key(k) 收到的就是這些值。 */
#define KEY_1 1
#define KEY_2 2
#define KEY_3 3
#define KEY_4 4
#define KEY_5 5
#define KEY_6 6
#define KEY_7 7
#define KEY_8 8
#define KEY_9 9
/* 方向別名：2 上、8 下、4 左、6 右、5 中 */
#define KEY_UP     2
#define KEY_DOWN   8
#define KEY_LEFT   4
#define KEY_RIGHT  6
#define KEY_CENTER 5
int key_held(int k);          /* 1 = 這個鍵目前被按住（可用來做「按住連續移動」） */
int key_any_held(void);       /* 目前按住的鍵 1~9，沒有按回傳 0 */
int pb15_held(void);          /* 1 = PB15 目前被按住 */

/* ---------- 時間 ---------- */
void lcd_sleep(int on);      /* 1 關顯示，0 喚醒並重繪，狀態與 ink 保留 */
uint32_t key_idle_ms(void);   /* 距最後一次消抖後按鍵（含 PB15）的真實毫秒 */
uint32_t now_ms(void);        /* 開機到現在的毫秒，永遠在走（暫停也照走） */
uint32_t game_ms(void);       /* 遊戲時鐘：game_pause(1) 時停止，恢復後接著走 */
void game_pause(int on);      /* 1 = 暫停遊戲時鐘，0 = 繼續 */
void game_pause_toggle(void);
int  game_paused(void);
/* 週期計時器：用遊戲時鐘，暫停時自動凍結、恢復後保留剩餘時間。
 *   static uint32_t t_move;   在 app_init 裡寫 timer_reset(&t_move);
 *   if (every(&t_move, 200)) { ...每 200 ms 做一次... }                         */
int  every(uint32_t *t, uint32_t period_ms);
void timer_reset(uint32_t *t);              /* 從現在重新開始算 */
uint32_t since(uint32_t t);                 /* game_ms() - t */
int  every_real(uint32_t *t, uint32_t period_ms); /* 同 every，但用 now_ms()，暫停也會動 */
int  blink(uint32_t period_ms);             /* 依 now_ms 每 period_ms 在 1/0 之間切換，做閃爍用 */

/* ---------- LCD 繪圖（只在 app_draw 裡用） ---------- */
#define LCD_W 128
#define LCD_H 64
void draw_pixel(int x, int y, int color);
int  get_pixel(int x, int y);                         /* 讀目前畫面 */
void draw_line(int x0, int y0, int x1, int y1, int color);
void draw_rect(int x, int y, int w, int h, int color);      /* 空心框：左上 (x,y)，寬 w 高 h */
void fill_rect(int x, int y, int w, int h, int color);      /* 實心 */
void draw_circle(int cx, int cy, int r, int color);         /* 圓心 (cx,cy) 半徑 r */
void fill_circle(int cx, int cy, int r, int color);
void draw_triangle(int x0, int y0, int x1, int y1, int x2, int y2, int color);
/* 虛線、弧線、曲線、波浪線（畫面分割線用；放在 app_draw） */
void draw_dash_line(int x0, int y0, int x1, int y1, int dash, int gap, int color); /* 實線 dash 點、空 gap 點交替，例：draw_dash_line(0, 32, 127, 32, 4, 2, 1) */
void draw_arc(int cx, int cy, int r, int start_deg, int end_deg, int color);   /* 圓弧：角度 0 朝右、90 朝上、逆時針，例：上半圓 draw_arc(64, 40, 20, 0, 180, 1) */
void draw_curve(int x0, int y0, int cx, int cy, int x1, int y1, int color);     /* 平滑曲線：從 (x0,y0) 到 (x1,y1)，被控制點 (cx,cy) 拉彎 */
void draw_wave(int x0, int x1, int y_mid, int amp, int period_px, int color);    /* 正弦波浪線：x0~x1，中線 y_mid，振幅 amp，一個波長 period_px 點 */
/* 文字 8x16 字型（每行 16 字，共 4 行）。print_line(0~3, 字串)。 */
void print_line(int line, const char *s);
void draw_text(int x, int y, const char *s);          /* 8x16，左上 (x,y)，黑字 */
void draw_text_color(int x, int y, const char *s, int color); /* color 0 = 白字 2 = 反相 */
void draw_text_invert(int x, int y, const char *s);  /* 反白（黑底白字）：先畫黑框再寫白字，例：選單游標、PAUSE 反白 */
void print_line_invert(int line, const char *s);       /* 整行反白：第 line 行整條塗黑，字從左邊開始、白色 */
void draw_text5x7(int x, int y, const char *s);       /* 5x7 字型（原廠 Font5x7，助教範例用的那種），每字寬 6 px、高 8 px，左上 (x,y) */
void draw_text_small(int x, int y, const char *s);    /* 3x5 小字（數字和大寫字母），每字寬 4 */
void draw_number(int x, int y, int value);            /* 8x16 數字 */
/* 要格式化可用 sprintf：char buf[20]; sprintf(buf, "Score:%d", score); print_line(1, buf); */

/* ---------- 點陣圖 Bitmap ---------- */
/* 格式：寬 w、高 h，資料 w*((h+7)/8) bytes。像素 (x,y) 在 data[(y/8)*w + x] 的第 (y%8) 位元，1 = 黑。
 * 圖片請用 Bitmap工具.html 轉成 .h，放進 Keil/assets，用 #include "assets/xxx.h"。
 * 工具產生的變數型別就是 ExBitmap（例如 const ExBitmap img_cat）。 */
#ifndef EXAM_GFX_H
#define EXAM_GFX_H
typedef struct { uint16_t w; uint16_t h; const uint8_t *data; } ExBitmap;
#endif
#ifndef EX_BITMAP_BYTES
#define EX_BITMAP_BYTES(w, h) ((unsigned)((w) * (((h) + 7) / 8)))
#endif
typedef ExBitmap Bitmap;
void draw_bitmap(int x, int y, const ExBitmap *img);          /* 透明：只畫黑點，白點不蓋掉底下 */
void draw_bitmap_opaque(int x, int y, const ExBitmap *img);   /* 不透明：白點也蓋掉 */
void draw_bitmap_invert(int x, int y, const ExBitmap *img);   /* 黑點反相 */
void draw_bitmap_ex(int x, int y, const ExBitmap *img, int mode, int rot, int flip); /* 全功能：mode 0 透明 1 不透明 2 反相；rot 0~3（每次 90 度）；flip 1 = 左右鏡射。例：翻轉又要蓋住背景 draw_bitmap_ex(x, y, &img, 1, 0, 1) */
/* rot: 0 原圖、1 順時針 90 度、2 180 度、3 逆時針 90 度（轉 90/270 後寬高互換） */
void draw_bitmap_rot(int x, int y, const ExBitmap *img, int rot);
void draw_bitmap_flip(int x, int y, const ExBitmap *img);     /* 左右鏡射 */
/* 直接用陣列（例如 Bmp2asm 產生的 unsigned char 陣列，同樣的頁格式） */
void draw_bitmap_raw(int x, int y, int w, int h, const unsigned char *data);
int  bitmap_pixel(const ExBitmap *img, int x, int y);         /* 圖內 (x,y) 是否黑點 */
/* 兩張圖放在 (ax,ay) 與 (bx,by) 時，是否有黑點重疊（精確碰撞） */
int  bitmap_overlap(const ExBitmap *a, int ax, int ay, const ExBitmap *b, int bx, int by);

/* ---------- ink 永久圖層（筆跡、已放置的東西；app_draw 前自動疊到畫面） ---------- */
void ink_pixel(int x, int y, int color);              /* color 0 = 擦掉這點 */
void ink_line(int x0, int y0, int x1, int y1, int color);
void ink_rect(int x, int y, int w, int h, int color);
void ink_fill_rect(int x, int y, int w, int h, int color);
void ink_circle(int cx, int cy, int r, int color);
void ink_bitmap(int x, int y, const ExBitmap *img);
void ink_erase(int x, int y, int w, int h);           /* 擦掉 ink 的一塊矩形 */
void ink_clear(void);
int  ink_get(int x, int y);

/* ---------- 七段顯示器（4 位，Timer 自動掃描，不會閃） ---------- */
void seg_show(int n);              /* 0~9999 靠右顯示，前面不補 0；n < 0 全暗 */
void seg_show_zero(int n);         /* 4 位補 0，例如 0042 */
void seg_digit(int pos, int d);    /* pos 0 = 最左 ... 3 = 最右；d = 0~9，-1 = 該位不亮 */
void seg_pair(int left2, int right2); /* 左兩位顯示 left2、右兩位顯示 right2（各 0~99，會補 0，例 0105） */
void seg_pair_nopad(int left2, int right2); /* 左兩位、右兩位各自靠右且不補 0（十位是 0 時不亮），-1 = 那兩位全暗。例：關卡 3、秒數 5 → 「 3 5」 */
void seg_clear(void);              /* 全暗（小數點不受影響，要關請用 seg_dot_clear） */
void seg_dot(int pos, int on);     /* 小數點：pos 0 = 最左 ... 3 = 最右，1 亮 0 滅 */
void seg_dot_clear(void);          /* 四個小數點全滅 */
void seg_segments(int pos, const char *segs); /* 單獨點亮某些段：pos 0 = 最左(第1位)；segs 用段名，例如 "abcdefg"、"adg"、"" = 全暗。a 上 b 右上 c 右下 d 下 e 左下 f 左上 g 中 */
void seg_char(int pos, char c);    /* 在第 pos 位顯示一個字元：0~9、A b C c d E F G H h I J L n o P q r S t U u y - _ = 空白 */
void seg_text(const char *s);      /* 從最左邊開始顯示最多 4 個字元，例如 seg_text("Err")、seg_text("PLAY")、seg_text("  Hi")；'.' 會點亮前一位的小數點 */
void seg_show_dp(int value, int decimals); /* 顯示小數，例如 seg_show_dp(123,1) = 12.3、seg_show_dp(5,1) = 0.5；靠右，前面不補 0 */

/* ---------- LED ---------- */
void led_mask(int mask);           /* 4 顆紅 LED：bit3 = 最左(LED1) ... bit0 = 最右(LED4)，1 = 亮。LED1+LED2(左兩顆)=0xC、LED3+LED4(右兩顆)=0x3、全亮=0xF */
void led_count(int n);             /* 亮 n 顆（0~4），靠左亮：減少時「從右邊」熄滅 1110→1100→1000 */
void led_count_right(int n);       /* 亮 n 顆（0~4），靠右亮：減少時「從左邊」熄滅 0111→0011→0001 */
void rgb_led(int r, int g, int b); /* RGB LED，1 = 亮 */

/* ---------- 蜂鳴器（不會卡住程式） ---------- */
void beep(int hz, int ms);         /* 例：beep(1000, 100) */
void beep_stop(void);
int  beep_busy(void);
/* 連續音：notes = {頻率, 長度ms, 頻率, 長度ms, ...}，count = 音的數量（最多 128），gap_ms = 音與音的間隔。頻率 0 = 休止 */
void melody_play(const int *notes, int count, int gap_ms);
/* 只有頻率、每個音一樣長時用這個（最常見）：static const int song[] = {784, 988, 1175, 1568}; melody_notes(song, 4, 150, 20);
 * 注意：melody_play 的陣列一定是「頻率, 長度ms」成對，只放頻率會把下一個頻率當成長度（錯）。 */
void melody_notes(const int *hz, int count, int ms_each, int gap_ms);
void melody_stop(void);
int  melody_busy(void);
#define NOTE_DO 523
#define NOTE_RE 587
#define NOTE_MI 659
#define NOTE_FA 698
#define NOTE_SO 784
#define NOTE_LA 880
#define NOTE_SI 988
#define NOTE_DO_H 1046
#define NOTE_DO_L 262
#define NOTE_RE_L 294
#define NOTE_MI_L 330
#define NOTE_FA_L 349
#define NOTE_SO_L 392
#define NOTE_LA_L 440
#define NOTE_SI_L 494
#define NOTE_RE_H 1175
#define NOTE_MI_H 1318
#define NOTE_FA_H 1397
#define NOTE_SO_H 1568

/* ---------- Lab8：可變電阻 VR1（ADC 第 7 通道，PA7） ---------- */
int  vr_read(void);                /* 0~4095（12 位元 ADC）。轉到一邊約 0，另一邊約 4095 */
int  vr_map(int lo, int hi);       /* VR1 線性對應到 lo~hi（含兩端）。例：擋板 x = vr_map(0, 112)；音高 = vr_map(262, 1046) */

/* ---------- Lab8：PWM 蜂鳴器（PWM1 通道 0 = PB11），連續音，不會卡住程式 ----------
 * pwm_tone(hz)：開始或改變連續音的頻率，一直響到 pwm_off()；每次都用同一個頻率呼叫不會重來，可以放在 app_tick 每次呼叫。
 * 題目要求「用 PWM 發聲」「旋鈕控制音調」「按住按鍵發出音階」時用這組；短促的提示音用 beep，一段旋律用 melody_notes（只有頻率）或 melody_play（頻率,長度 成對）。
 * beep / melody_play 會先關掉 PWM 連續音；pwm_tone 也會先停掉 beep / melody。 */
void pwm_tone(int hz);
void pwm_off(void);
int  pwm_hz(void);                 /* 目前 PWM 頻率，0 = 沒聲音 */

/* ---------- 小工具 ---------- */
int clamp(int v, int lo, int hi);
int rand_int(int lo, int hi);      /* lo~hi 含兩端；每次開機不同（用按鍵時間當種子） */
/* 不需要自己設種子。第一次按 Keypad 或 PB15 後，會自動依按下時間改變亂數。
 * 按鍵前（含 app_init）仍使用固定初始種子。 */
void rand_seed(uint32_t seed);
int rect_overlap(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh);
int point_in_rect(int px, int py, int x, int y, int w, int h);
int circle_overlap(int x1, int y1, int r1, int x2, int y2, int r2);
int iabs(int v);
int sign(int v);

/* =====================================================================
 * 進階工具：常見又容易寫錯的機制，直接用這些函式，不要自己重寫
 * ===================================================================== */

/* ---------- 文字對齊 ---------- */
void print_line_right(int line, const char *s);   /* 第 line 行靠右 */
void print_line_center(int line, const char *s);  /* 第 line 行置中 */
void draw_text_center(int y, const char *s);      /* 8x16，水平置中，上緣 y */

/* ---------- 跑馬燈：文字由右往左捲動（用遊戲時鐘，暫停會停） ----------
 * start = 開始捲動的時間 game_ms()；ms_per_px = 每移動 1px 的毫秒；loop = 1 捲完從右邊重來
 * 回傳 1 = 還在捲，0 = 已經捲完（loop=0 時）                                   */
int draw_marquee(int y, const char *s, uint32_t start, int ms_per_px, int loop);

/* ---------- 自由方向的文字移動（跑馬燈：左右、上下、斜的都可以） ----------
 * draw_text_move(字串, 起點x, 起點y, 終點x, 終點y, start, ms_per_px, loop)
 *   從 (x0,y0) 等速移到 (x1,y1)，每 ms_per_px 毫秒走 1px；start = 開始的 game_ms()。
 *   loop=1 走完從起點重來；loop=0 走完停在終點。回傳 1 = 還在走，0 = 已走完。
 *   文字寬 = text_w(字串) = 字數×8，高 16。超出畫面的部分自動不畫，所以可以從畫面外進來：
 *   由右往左（整串從右邊外面進、左邊外面出）：draw_text_move(s, 128, y, -text_w(s), y, t0, 20, 1)
 *   由左往右：draw_text_move(s, -text_w(s), y, 128, y, t0, 20, 1)
 *   由上往下：draw_text_move(s, x, -16, x, 64, t0, 30, 1)；由下往上：draw_text_move(s, x, 64, x, -16, t0, 30, 1)
 *   滑進來停在 Line 1 置中：draw_text_move(s, 128, 16, (128 - text_w(s)) / 2, 16, t0, 10, 0) */
int text_w(const char *s);
int draw_text_move(const char *s, int x0, int y0, int x1, int y1, uint32_t start, int ms_per_px, int loop);
/* 七段跑馬燈：字串在 4 位七段上一格一格移動（字元同 seg_text：0~9、字母、-、空白）
 * dir = 0 由右往左（新字從右邊進來，像 Lab2 插入），dir = 1 由左往右；ms_per_step = 每移一格的毫秒
 * 例：seg_scroll("12345678", t0, 500, 0, 1)。放在 app_draw 呼叫。 */
void seg_scroll(const char *s, uint32_t start, int ms_per_step, int dir, int loop);

/* ---------- 閃爍節奏（不等長） ----------
 * blink_on_off(600, 900)：亮 600ms、暗 900ms 循環，回傳 1 = 現在該亮（用 now_ms，暫停也會閃）
 * blink_since(t0, on, off)：從 t0（game_ms）開始算的閃爍，暫停會凍結                  */
int blink_on_off(uint32_t on_ms, uint32_t off_ms);
int blink_since(uint32_t t0, uint32_t on_ms, uint32_t off_ms);

/* ---------- 動畫換幀 ---------- */
int anim_frame(uint32_t t0, uint32_t frame_ms, int nframes);
/* ---------- 多段時間軸（依序播放、紅綠燈、亮暗節奏、序列提示） ----------
 * t0 = 開始那一刻的 game_ms()（在「開始播放」的地方記一次，例如 t_play = game_ms();）
 * timeline(t0, ms, n)：依序經過 ms[0]、ms[1]…ms[n-1] 毫秒，回傳現在在第幾段（0..n-1），全部走完回傳 -1。
 * timeline_onoff(t0, on_ms, off_ms, n, &lit)：n 個「亮 on_ms → 暗 off_ms」，回傳現在第幾個（0..n-1），
 *   lit = 1 表示正在亮、0 表示正在暗；n 個都播完（含最後一個的暗）回傳 -1。暫停會一起凍結。
 * 例：播放序列 seq[0..len-1]，每個亮 600 暗 200，播完換輸入：
 *   int lit, i = timeline_onoff(t_play, 600, 200, len, &lit);
 *   if (i < 0) start_input();                 // 播完：只在這裡換狀態
 *   else if (lit) seg_show(seq[i]); else seg_clear(); */
int timeline(uint32_t t0, const uint16_t *ms, int n);
int timeline_onoff(uint32_t t0, int on_ms, int off_ms, int n, int *lit);   /* 從 t0（game_ms）起，每 frame_ms 換一幀，回傳 0..nframes-1 */

/* ---------- 倒數計時（用遊戲時鐘，暫停自動凍結） ----------
 *   static ExCountdown cd;   cd_start(&cd, 30000);   if (cd_done(&cd)) ...;   cd_left_s(&cd) 顯示剩餘秒數 */
typedef struct { uint32_t start, total; int running; } ExCountdown;
void cd_start(ExCountdown *c, uint32_t total_ms);
void cd_stop(ExCountdown *c);
uint32_t cd_left_ms(const ExCountdown *c);
int  cd_left_s(const ExCountdown *c);      /* 無條件進位：剩 29.2 秒顯示 30 */
int  cd_done(const ExCountdown *c);        /* 開始過且時間到 = 1 */

/* ---------- 只觸發一次 / 冷卻 ----------
 * once(&flag, 條件)：條件從 0 變 1 的那一次回傳 1，條件一直成立不會重複（例：撞到只扣一次血、只響一次）
 * cooldown(&t, ms)：第一次一定回傳 1；之後距離上次成功超過 ms 才再回傳 1（例：射擊間隔；t 初值 0，重開時設回 0） */
int once(int *flag, int cond);
int cooldown(uint32_t *t, uint32_t ms);

/* ---------- 陣列（序列）工具：刪除後後面自動往前補 ---------- */
int  arr_remove_at(int *a, int *n, int idx);          /* 刪除第 idx 個，後面往前移，*n 減 1；成功回傳 1 */
int  arr_insert_at(int *a, int *n, int cap, int idx, int v);
int  arr_push(int *a, int *n, int cap, int v);        /* 加到最後；滿了回傳 0 */
int  arr_find(const int *a, int n, int v);            /* 第一個等於 v 的位置，找不到 -1 */
int  arr_find_last(const int *a, int n, int v);       /* 最後一個等於 v 的位置 */

/* ---------- 亂數補充 ---------- */
int rand_int_not(int lo, int hi, int avoid);          /* lo~hi 但不等於 avoid（例：地鼠換到不同格） */

/* ---------- 長條（血條、力道條） ---------- */
void draw_bar(int x, int y, int w, int h, int value, int max);   /* 外框 + 依 value/max 填滿 */

/* ---------- 角度（整數，不用 float） ----------
 * isin(角度)、icos(角度) 回傳 值*1024，角度單位為度，數學角度：0 度朝右、90 度朝上。
 * 螢幕的 y 往下變大，所以往上要用減的：x = x0 + icos(a) * len / 1024，y = y0 - isin(a) * len / 1024 */
int isin(int deg);
int icos(int deg);

/* ---------- 格子地圖（迷宮、棋盤、推箱子、俄羅斯方塊、三消、貪食蛇都用這個） ----------
 *   static unsigned char cells[ROWS][COLS];
 *   static ExGrid g;
 *   grid_init(&g, &cells[0][0], COLS, ROWS, 左上x, 左上y, 格寬, 格高);
 * 遊戲邏輯一律用「格子座標 (c, r)」，畫圖時才用 grid_px(&g,c)、grid_py(&g,r) 轉成像素左上角。
 * 不要自己另外加 HUD 偏移，偏移已經包含在左上 x,y。                                 */
typedef struct { unsigned char *cells; int cols, rows, x0, y0, cw, ch; } ExGrid;
void grid_init(ExGrid *g, unsigned char *cells, int cols, int rows, int x0, int y0, int cw, int ch);
int  grid_in(const ExGrid *g, int c, int r);          /* (c,r) 在格子範圍內 = 1 */
int  grid_get(const ExGrid *g, int c, int r);         /* 範圍外回傳 -1 */
void grid_set(ExGrid *g, int c, int r, int v);        /* 範圍外忽略 */
void grid_fill(ExGrid *g, int v);
int  grid_count(const ExGrid *g, int v);              /* 有幾格等於 v */
int  grid_px(const ExGrid *g, int c);                 /* 格子左上角像素 x */
int  grid_py(const ExGrid *g, int r);                 /* 格子左上角像素 y */
int  grid_col_at(const ExGrid *g, int x);             /* 像素 x 在第幾欄（範圍外 -1） */
int  grid_row_at(const ExGrid *g, int y);
void grid_draw_lines(const ExGrid *g);                /* 畫格線（只在 app_draw） */
void grid_draw_cell(const ExGrid *g, int c, int r, int filled);  /* 畫一格方塊，留 1px 間隔 */
void grid_draw_bitmap(const ExGrid *g, int c, int r, const ExBitmap *img); /* 圖片畫在格子正中央 */
void grid_random_empty(const ExGrid *g, int empty_v, int *c, int *r); /* 隨機找一格等於 empty_v 的格子，沒有時 *c=-1 */

/* ---------- 物件池（子彈、敵人、掉落物、粒子……） ----------
 *   static ExObj enemies[5];          陣列大小 = 同時最多幾個
 *   int i = obj_spawn(enemies, 5);    找空位，回傳索引（滿了 -1），欄位清為 0 並 on=1
 *   在 every() 裡：obj_move_all(enemies, 5); obj_kill_outside(enemies, 5, 0, 8, LCD_W, LCD_H);
 *   在 app_draw 裡：obj_draw_all(enemies, 5);   有 img 就畫圖，沒有就畫 w*h 框            */
typedef struct {
    int on;               /* 1 = 存在 */
    int x, y, w, h;       /* 左上角與大小（像素） */
    int vx, vy;           /* 每次 obj_move_all 移動的量 */
    int kind, hp, value;  /* 自由使用：種類、血量、分數 */
    uint32_t t;           /* 自由使用：例如出生時間 */
    const ExBitmap *img;  /* 圖片，可為 0 */
    int flip;             /* 1 = 圖片左右鏡射 */
} ExObj;
int  obj_spawn(ExObj *pool, int n);
void obj_clear(ExObj *pool, int n);
int  obj_count(const ExObj *pool, int n);
void obj_move_all(ExObj *pool, int n);
void obj_kill_outside(ExObj *pool, int n, int x0, int y0, int x1, int y1);  /* 完全離開 [x0,x1)x[y0,y1) 的物件 on=0 */
int  obj_hit(const ExObj *a, const ExObj *b);                               /* 兩個都 on 且矩形重疊 */
int  obj_hit_rect(const ExObj *a, int x, int y, int w, int h);
int  obj_first_hit(const ExObj *pool, int n, int x, int y, int w, int h);  /* 第一個碰到矩形的物件索引，沒有 -1 */
void obj_draw(const ExObj *o); /* img == NULL 且尺寸為正：繪製 w×h 實心矩形 */
void obj_draw_all(const ExObj *pool, int n);


/* ---------- 補充：格式化文字、單顆 LED、長按、圖片裁切/放大、硬體 Timer 中斷 ---------- */
void lcd_printf(int line, const char *fmt, ...);        /* 像 printf 一樣直接印在第 line 行（0~3），例：lcd_printf(1, "Score:%d", score); */
void draw_printf(int x, int y, const char *fmt, ...);   /* 8x16 字，左上 (x,y) */
void led_set(int pos, int on);     /* 單顆 LED：pos 0 = 最左 ... 3 = 最右 */
void led_toggle(int pos);
int  led_get(int pos);
uint32_t key_held_ms(int k);       /* k 目前已經按住幾 ms（沒按 = 0），例：長按 1 秒 if (key_held_ms(KEY_5) >= 1000) */
/* 只畫出圖片落在裁切框 (cx,cy,cw,ch) 裡的部分（例：轉輪視窗、只顯示在某區域內） */
void draw_bitmap_clip(int x, int y, const ExBitmap *img, int cx, int cy, int cw, int ch);
void draw_bitmap_scale(int x, int y, const ExBitmap *img, int scale);   /* 放大 scale 倍（2 = 兩倍），透明 */
/* 硬體 Timer2 中斷：題目明確要求「用 Timer 中斷」做某件事時使用。
 *   hwtimer_start(500);          Timer2 每 500ms 觸發一次中斷（中斷裡只計數）
 *   在 app_tick：int n = hwtimer_take();  取得上次之後觸發了幾次（通常 0 或 1），n>0 時做該做的事
 *   hwtimer_stop();
 * 一般的遊戲計時用 every() 即可（every 本身也是由 Timer0 每 1ms 的中斷驅動）。                    */
void hwtimer_start(uint32_t period_ms);
void hwtimer_stop(void);
int  hwtimer_take(void);

/* ---------- 相容：原廠 Library 的名字也可以用（都畫到同一個畫面，一樣只能在 app_draw 用） ---------- */
#ifndef FG_COLOR
#define FG_COLOR 0xFFFF
#endif
#ifndef BG_COLOR
#define BG_COLOR 0x0000
#endif
#define draw_Pixel(x, y, fg, bg)                draw_pixel((x), (y), (fg) ? 1 : 0)
#define draw_Line(x0, y0, x1, y1, fg, bg)       draw_line((x0), (y0), (x1), (y1), (fg) ? 1 : 0)
#define draw_Circle(x, y, r, fg, bg)            draw_circle((x), (y), (r), (fg) ? 1 : 0)
#define draw_Rectangle(x0, y0, x1, y1, fg, bg)  exam_rect_corners((x0), (y0), (x1), (y1), (fg) ? 1 : 0, 0)
#define fill_Rectangle(x0, y0, x1, y1, fg, bg)  exam_rect_corners((x0), (y0), (x1), (y1), (fg) ? 1 : 0, 1)
#define draw_Triangle(x0, y0, x1, y1, x2, y2, fg, bg) draw_triangle((x0), (y0), (x1), (y1), (x2), (y2), (fg) ? 1 : 0)
#define print_Line(line, s)                     print_line((line), (s))
#define printS(x, y, s)                         draw_text((x), (y), (s))
#define printS_5x7(x, y, s)                     draw_text5x7((x), (y), (s))
#define clear_LCD()                             ((void)0)
#define init_LCD()                              ((void)0)
#define OpenSevenSegment()                      ((void)0)
#define OpenKeyPad()                            ((void)0)
#define CloseSevenSegment()                     seg_clear()
void exam_rect_corners(int x0, int y0, int x1, int y1, int color, int filled);

/* ===== 題型元件（計時、邊界、冷卻順序都處理好；題目有這些機制就直接用） ===== */
/* ExPhase 多階段流程：static int ms[4]={6000,3000,1500,500}; static ExPhase ph;
 *   phase_start(&ph, ms, 4, PHASE_REAL(2)|PHASE_REAL(3), 1);  第4參數=哪幾段用真實時間（時停中也走），第5參數 1=循環
 *   （進入某段後遊戲在暫停中＝時停，這一段會自動改用真實時間；第4參數寫 0 也不會卡死）
 *   app_tick: int e = phase_update(&ph);  e>=0 = 剛進入第 e 段（只一次）；可在進入時改 ms[e]（陣列不加 const）
 *     例 時停：if(e==0){ms[0]=rand_int(5000,7000); if(phase_cycles(&ph)) game_pause(0);} if(e==2) game_pause(1); if(e==3) 判定一次;
 *   app_draw: phase_now(&ph) 目前段號；phase_left_ms 本段剩餘 */
#define PHASE_REAL(i) (1u << (i))
#define PHASE_END (-2)
typedef struct { const int *ms; int n; int idx; uint32_t t0; uint32_t real_mask; int loop; int fresh; int cycles; uint32_t t0n; int clk; } ExPhase;
void phase_start(ExPhase *p, const int *ms, int n, uint32_t real_mask, int loop);
int  phase_update(ExPhase *p);
int  phase_now(const ExPhase *p);
int  phase_cycles(const ExPhase *p);
uint32_t phase_left_ms(const ExPhase *p);
uint32_t phase_elapsed_ms(const ExPhase *p);
void phase_goto(ExPhase *p, int idx);
void phase_stop(ExPhase *p);
/* ExTimed 限時狀態（Err 顯示 400ms、無敵 1 秒、印章 350ms）：timed_start(&t,ms)；timed_on(&t) 時間內=1；時停中要走用 timed_start_real */
typedef struct { uint32_t t0, ms; int on; int real; } ExTimed;
void timed_start(ExTimed *t, uint32_t ms);
void timed_start_real(ExTimed *t, uint32_t ms);
int  timed_on(ExTimed *t);
uint32_t timed_left_ms(const ExTimed *t);
void timed_stop(ExTimed *t);
/* ExMover 方向移動（含邊界）：mover_init(&m, x,y, w,h, 範圍左上x,y, 範圍右下x,y, 每次px, 每幾ms, 模式)
 *   範圍＝左上角 m.x 可以到 x0~x1、m.y 可以到 y0~y1（含端點）。例：寬16高8的飛船貼著 y=63 地面線左右走 → x 0~112、y 固定 55：mover_init(&pl, 56,55, 16,8, 0,55, 112,55, 4, 0, MOVE_STEP);
 *   每秒N格＝每1000/N ms 走1px。模式 MOVE_KEEP(設方向、放開繼續走、按停止鍵停) MOVE_HOLD(按住才走) MOVE_STEP(按一下走一次)
 *   預設按鍵 2上 8下 4左 6右 5停；別的鍵用 mover_keys(&m, 上,下,左,右,停)（沒有的方向填 0），要在 mover_init 之後呼叫
 *   app_key: if (mover_key(&m,k)) return;  app_tick: mover_tick(&m);  位置 m.x m.y */
enum { MOVE_KEEP = 0, MOVE_HOLD = 1, MOVE_STEP = 2 };
typedef struct { int x, y, w, h; int dirx, diry; int step; uint32_t period, t; int x0, y0, x1, y1; int mode; int held; int ku, kd, kl, kr, ks; } ExMover;
void mover_init(ExMover *m, int x, int y, int w, int h, int x0, int y0, int x1, int y1, int step_px, int period_ms, int mode);
int  mover_key(ExMover *m, int k);
int  mover_tick(ExMover *m);
void mover_stop(ExMover *m);
void mover_set(ExMover *m, int x, int y);
void mover_keys(ExMover *m, int up, int down, int left, int right, int stop);
/* ExShooter 射擊：shot_init(&g, 同時最多幾發, 寬, 高, 每次dx, 每次dy, 每幾ms移動, 冷卻ms)  例 shot_init(&g,1,2,2,0,-1,25,500)
 *   app_key: shot_fire(&g, x, y)（滿了或冷卻中不射，也不吃冷卻；第一發不用等）  app_tick: shot_tick(&g, 0,0,127,63); if (shot_hit(&g, 目標x,y,w,h)) {...}
 *   app_draw: shot_draw(&g) */
#define EX_SHOT_MAX 8
typedef struct { int x, y, on; } ExShot;
typedef struct { ExShot s[EX_SHOT_MAX]; int max, w, h, vx, vy; uint32_t period, t_move, cd, t_fire; int fired; } ExShooter;
void shot_init(ExShooter *g, int max_alive, int w, int h, int vx, int vy, int move_period_ms, int cooldown_ms);
int  shot_fire(ExShooter *g, int x, int y);
void shot_tick(ExShooter *g, int x0, int y0, int x1, int y1);
int  shot_hit(ExShooter *g, int x, int y, int w, int h);
int  shot_count(const ExShooter *g);
void shot_draw(const ExShooter *g);
void shot_clear(ExShooter *g);
/* ExSpawner 定時生成：spawn_init(&s, 最短ms, 最長ms)；app_tick: if (spawn_due(&s)) 生成一個（上限用 obj_spawn 回傳 -1）；spawn_set 換速度 */
typedef struct { int lo, hi; uint32_t t0, wait; } ExSpawner;
void spawn_init(ExSpawner *s, int min_ms, int max_ms);
int  spawn_due(ExSpawner *s);
void spawn_set(ExSpawner *s, int min_ms, int max_ms);
uint32_t spawn_left_ms(const ExSpawner *s);
/* 區域判定（A=小物件 B=區域）：rect_inside 整個在裡面；rect_outside_any 有一點在外面（安全區外就扣血）；center_in_rect 正中間在裡面（準心）
 * judge_window(距離, perfect, good) 回傳 2/1/0；level_by(值, 門檻陣列, 個數) 超過幾個門檻 */
int rect_inside(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh);
int rect_outside_any(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh);
int center_in_rect(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh);
int judge_window(int dist, int perfect_px, int good_px);
int level_by(int value, const int *thresholds, int n);

/* =====================================================================
 * 第三次上機考：ADC 輸入、PWM、UART、I2C、碰撞（詳細用法依題目關鍵字另外提示）
 * Timer0 = 系統 1ms（不要碰）；Timer1 = beep；Timer2 = hwtimer_*；Timer3 = hwtimer3_*；PWM（PB11）= pwm_*
 * 不要自己寫 ADC／UART／I2C／PWM／TIMER 暫存器或 _IRQHandler，全部用下面的函式。
 * ===================================================================== */
/* ADC：12 位元 0~4095。線性轉換 map_range（含夾範圍，可反向）。ch 7 = VR1；ch 0~5 與 keypad 共用腳，不要讀 */
int  map_range(int v, int in_lo, int in_hi, int out_lo, int out_hi);
int  vr_pos(int obj_w);            /* 寬 obj_w 的物件左上 x：0 ~ 128-obj_w，轉到底剛好貼邊 */
int  vr_pos_y(int obj_h);          /* 0 ~ 64-obj_h */
int  vr_stable(int lo, int hi);    /* 同 vr_map 但不會跳動（顯示數字、選單） */
int  vr_zone(int n);               /* 0 ~ n-1 */
int  vr_percent(void);             /* 0 ~ 100 */
int  vr_speed(int max, int dead_pct);   /* 中間 0，左 -max，右 +max */
int  vr_changed(int *last, int tol);    /* 轉動超過 tol 回傳 1；*last 初值 -1 */
int  vr_mv(void);                  /* 電壓 mV 0~3300 */
int  cross_up(int *state, int value, int on_at, int off_at);   /* 升過 on_at 回傳 1 一次 */
int  mirror_x(int x, int obj_w);   /* 128 - x - obj_w */
int  adc_read(int ch);
int  adc_map(int ch, int lo, int hi);
int  adc_smooth(int ch);
int  adc_mv(int ch);

/* PWM 聲音／亮度 */
void pwm_beep(int hz, int ms);     /* 響 ms 毫秒自動停，不卡程式 */
void sound_use_pwm(int on);        /* 1 = beep／melody 也改走 PWM */
int  pwm_busy(void);
void pwm_volume(int pct);          /* 0~100 */
void led_bright(int pos, int pct); /* LED 亮度 0~100（軟體 PWM）；led_mask 取消 */
void led_bright_all(int pct);
void rgb_bright(int r, int g, int b);   /* 各 0~100；rgb_led 取消 */

/* 七段 */
void seg_pair_signed(int left2, int right2);   /* 兩個分數各 -9~99 */
void seg_mmss(int sec);            /* 分.秒 */
void seg_sec_cs(uint32_t ms);      /* 秒.百分秒 */

/* 繪圖 */
void draw_ray(int x, int y, int deg, int len, int color);         /* 0 度右、90 度上 */
void draw_gauge(int cx, int cy, int r, int value, int lo, int hi);
#define EX_PLOT_MAX 128
typedef struct { int16_t v[EX_PLOT_MAX]; int n, head; } ExPlot;
void plot_clear(ExPlot *p);
void plot_push(ExPlot *p, int v);
int  plot_get(const ExPlot *p, int ago);
void plot_draw(const ExPlot *p, int x, int y, int w, int h, int lo, int hi);

/* 移動／亂數 */
int  approach(int cur, int target, int step);
int  wrap(int v, int lo, int hi);
void rand_dir8(int *dx, int *dy);
void arr_shuffle(int *a, int n);
void rand_seed_hw(void);           /* 不用按鍵也每次開機亂數不同 */

/* ExBall 用法（照抄）：
 *   發球：ball_init(&b, 60, 28, 8, 8, 0, 0, 127, 63, 20);  ball_launch_random4(&b, 1);   ← 每 20ms 走一步，不要再包 every()
 *   app_tick：if (ball_move(&b)) {
 *                 if (ball_paddle(&b, 擋板x, 擋板y, 16, 8)) { 撞擋板 }
 *                 else { int w = ball_walls(&b); if (w & BALL_BOTTOM) {...} else if (w & BALL_TOP) {...} else if (w) { 撞左右牆 } } }
 *   app_draw：ball_draw(&b);（實心）。ball_paddle／ball_walls 已經自動反彈和推出，回傳後不要再寫 b.dy = -b.dy 或改 b.x b.y（會抵消反彈）。
 *   速度方向是 b.dx b.dy（沒有 vx vy）。 */
#define BALL_LEFT   1
#define BALL_RIGHT  2
#define BALL_TOP    4
#define BALL_BOTTOM 8
typedef struct { int x, y, w, h, dx, dy; int x0, y0, x1, y1; uint32_t period, t; int run, moved, px, py; } ExBall;
void ball_init(ExBall *b, int x, int y, int w, int h, int x0, int y0, int x1, int y1, int period_ms);   /* (x0,y0)~(x1,y1) 活動範圍 */
void ball_launch(ExBall *b, int dx, int dy);
void ball_launch_random4(ExBall *b, int speed);    /* 四個斜方向隨機 */
int  ball_move(ExBall *b);
int  ball_paddle(ExBall *b, int px, int py, int pw, int ph);
int  ball_paddle_zone(ExBall *b, int px, int py, int pw, int ph, int zones);   /* 2：左半往左右半往右；3、5 段 */
int  ball_grid(ExBall *b, const ExGrid *g, int empty_v, int *col, int *row);    /* 打磚塊格子 */
int  ball_walls(ExBall *b);
int  ball_tick(ExBall *b);         /* = move + walls */
void ball_stop(ExBall *b);
void ball_go(ExBall *b);
void ball_set_period(ExBall *b, int period_ms);
void ball_set_pos(ExBall *b, int x, int y);
void ball_draw(const ExBall *b);
int  bounce_rect(int *x, int *y, int w, int h, int *dx, int *dy, int rx, int ry, int rw, int rh);

/* ExBody：速度「每秒幾格」、重力「每秒每秒幾格」；跳躍、拋物線、砲彈。位置 o.x o.y，o.grounded */
typedef struct { int x, y, w, h, px, py; int32_t ux, uy; int vx, vy, g; uint32_t t; int on, grounded; } ExBody;
void body_init(ExBody *o, int x, int y, int w, int h);
void body_set_pos(ExBody *o, int x, int y);
void body_vel(ExBody *o, int vx, int vy);
void body_vel_deg(ExBody *o, int deg, int speed);
void body_gravity(ExBody *o, int g);
void body_jump(ExBody *o, int speed);           /* 立刻往上跳：只在按跳躍鍵時呼叫，開始遊戲時不要呼叫 */
void body_stop(ExBody *o);
int  body_tick(ExBody *o);         /* 每次 app_tick 呼叫 */
int  body_walls(ExBody *o, int x0, int y0, int x1, int y1, int bounce);
int  body_land(ExBody *o, int ground_y);    /* 每次 body_tick 後呼叫；站在地面時 o.grounded = 1，剛落地回傳 1 */
int  body_hit_rect(ExBody *o, int rx, int ry, int rw, int rh, int bounce);
int  body_out(const ExBody *o);
void body_draw(const ExBody *o);

/* ExMenu：按鍵 2 上 8 下 5 確定（menu_key 回傳 2），或 menu_vr 用旋鈕選；menu_draw 選中的反白 */
typedef struct { const char *const *items; int n, sel, top; } ExMenu;
void menu_init(ExMenu *m, const char *const *items, int n);
int  menu_key(ExMenu *m, int k);
int  menu_vr(ExMenu *m);
void menu_draw(ExMenu *m, int first_line, int rows);

/* UART：uart_begin(0, 115200)（0 = UART0 PB0 RX/PB1 TX；1 = UART1 PB4/PB5）。中斷收進緩衝區。
 * 收字元 uart_getc（-1 = 沒有）；收一行數字 uart_read_int；兩板互傳 link_send('X', v) / link_recv(&tag, &v)；
 * 文字指令 uart_read_cmd(word, 16, args, 4)（word 轉大寫，回傳數字個數，-1 = 沒有）+ str_is；判斷有沒有指令一定用 >= 0（"PAUSE" 沒有數字回傳 0，寫 > 0 會漏掉）。沒呼叫 uart_begin 時第一次用 UART 會自動開 UART0 115200。整行收法擇一，不要跟 uart_getc 混用。 */
void uart_begin(int port, int baud);
int  uart_available(void);           /* 已經收到、還沒讀走的字元數（例：對方送 4 個字元就是 4）*/
int  uart_getc(void);
int  uart_peek(void);
void uart_flush_rx(void);
void uart_putc(int c);
void uart_write(const uint8_t *data, int n);
void uart_print(const char *s);
void uart_printf(const char *fmt, ...);
void uart_send_int(int v);
int  uart_read_line(char *buf, int max);   /* 一整行才回傳長度，否則 -1 */
int  uart_read_int(int *v);
void link_send(char tag, int value);       /* "X64\n" */
int  link_recv(char *tag, int *value);
void link_sendv(char tag, const int *v, int n);   /* "P10,20,5\n" */
int  link_recvv(char *tag, int *v, int max);
int  uart_read_cmd(char *word, int wmax, int *args, int amax);
int  str_is(const char *a, const char *b); /* 不分大小寫 */
uint32_t uart_rx_age(void);                /* 距離上次收到幾 ms */
int  uart_rx_count(void);
#define EX_LOG_LINES 8
typedef struct { char line[EX_LOG_LINES][22]; int n; } ExTextLog;
void textlog_clear(ExTextLog *l);
void textlog_add(ExTextLog *l, const char *s);
void textlog_printf(ExTextLog *l, const char *fmt, ...);
void textlog_draw(const ExTextLog *l, int x, int y, int rows, int small);

/* I2C1（PA11 SCL、PA10 SDA）。板上 EEPROM 24LC64（0x50，8192 bytes）。成功回傳 1 */
int  eeprom_write(int addr, int value);
int  eeprom_read(int addr);                /* 失敗 -1 */
int  eeprom_write_int(int addr, int v);    /* addr 是 byte 位址，一個 int 佔 4 byte：多個整數用 0、4、8… */
int  eeprom_read_int(int addr, int def);   /* 沒存過回傳 def */
int  eeprom_write_buf(int addr, const uint8_t *data, int n);
int  eeprom_read_buf(int addr, uint8_t *data, int n);
int  eeprom_fill(int addr, int n, int value);
int  eeprom_save(int addr, const void *data, int n);   /* 存陣列／結構（有檢查碼） */
int  eeprom_load(int addr, void *data, int n);         /* 沒存過回傳 0 */
int  rank_insert(int *a, int n, int score, int higher_better);   /* 排行榜，回傳名次或 -1 */
void rank_fill(int *a, int n, int value);
int  i2c_write(int dev, const uint8_t *data, int n);
int  i2c_read(int dev, uint8_t *data, int n);
int  i2c_write_read(int dev, const uint8_t *wdata, int wn, uint8_t *rdata, int rn);
int  i2c_probe(int dev);
int  i2c_reg_write(int dev, int reg, int value);
int  i2c_reg_read(int dev, int reg);
int  i2c_reg_read_buf(int dev, int reg, uint8_t *d, int n);
void i2c_slave_begin(int addr);            /* 兩板 I2C：從機 */
int  i2c_slave_getc(void);
int  i2c_slave_recv(char *tag, int *value);
void i2c_slave_set(char tag, int value);
int  i2c_send_value(int dev, char tag, int value);   /* 主機 */
int  i2c_get_value(int dev, char *tag, int *value);

void hwtimer3_start(uint32_t period_ms);
void hwtimer3_stop(void);
int  hwtimer3_take(void);
void soft_reset(void);

/* 常見寫法別名 */
#define EX_KEY_UP     KEY_UP
#define EX_KEY_DOWN   KEY_DOWN
#define EX_KEY_LEFT   KEY_LEFT
#define EX_KEY_RIGHT  KEY_RIGHT
#define EX_KEY_CENTER KEY_CENTER
#define EX_KEY_1 1
#define EX_KEY_2 2
#define EX_KEY_3 3
#define EX_KEY_4 4
#define EX_KEY_5 5
#define EX_KEY_6 6
#define EX_KEY_7 7
#define EX_KEY_8 8
#define EX_KEY_9 9
#define millis() now_ms()

/* ---- Lab9：UART 固定長度封包、數字輸入、1A2B（猜數字）----------------------------------
 * 兩板互傳 4 個字元（例 "1234"，Lab9 用 UART_Write 送 4 個 byte、沒有換行）：
 *   送：uart_print(guess.s);（要相容有換行的對方也可以 uart_printf("%s\n", guess.s)）
 *   收：char rx[5]; if (uart_read_frame(rx, 4)) { ...rx 是 4 個字元的字串... }   有沒有換行都收得到，半包 300 ms 自動丟掉
 *   uart_read_frame 自己會等湊滿 4 個字元，前面不用再判斷 uart_available()；判斷是結果還是猜測：rx[1] == 'A'（例 "1A2B"）
 *   不要同時用 uart_read_line／uart_read_cmd／link_recv 收同一條 UART（擇一）。
 * Keypad 輸入數字（只有 1~9，沒有 0）：static ExDigits in;  digits_init(&in, 4, 1);（4 位、不可重複）
 *   app_key(k)：digits_key(&in, k)（滿了或重複會回傳 0、不加）；PB15 送出前 if (digits_full(&in)) ...；送出後 digits_clear(&in)
 *   顯示 in.s（字串）；退一格 digits_back(&in)；轉成數字 digits_value(&in)
 * 1A2B：char sec[5]; ab_secret(sec, 4);（4 位不重複 1~9）  int a, b; ab_score(sec, rx, &a, &b);  七段顯示 seg_text(sec);
 *   A = 數字和位置都對，B = 數字對位置錯。例 秘密 1234、猜 1253 → 2A1B。結果字串 sprintf(t, "%s %dA%dB", rx, a, b);
 *   歷史紀錄：static ExTextLog log; textlog_add(&log, t); textlog_draw(&log, 0, 0, 3, 0);（最新的 3 行，8x16 字）*/
typedef struct { char s[9]; int n, max, unique; } ExDigits;
int  uart_read_frame(char *buf, int n);   /* 收滿 n 個字元（略過換行）回傳 1，buf 變成字串；否則 0 */
void digits_init(ExDigits *e, int max, int unique);
int  digits_key(ExDigits *e, int k);      /* 加一位 0~9；滿了或（unique 時）重複 → 0 */
void digits_back(ExDigits *e);
void digits_clear(ExDigits *e);
int  digits_full(const ExDigits *e);
int  digits_value(const ExDigits *e);
void ab_secret(char *out, int n);         /* n 位不重複的 1~9 數字字串（out 至少 n+1 格） */
void ab_score(const char *secret, const char *guess, int *a, int *b);
int  str_digits_unique(const char *s, int n);   /* 剛好 n 個數字字元且不重複 → 1 */

/* ---- RGB LED 硬體 PWM 調色（助教 pwm_rgb 範例：PWM0 CH0~2 接 RGB LED，VR1 轉色相）--------------
 * 題目說「用 PWM 控制 RGB LED 的顏色／亮度／混色／色相／呼吸燈」時用這組（rgb_led 只有亮滅、rgb_bright 是軟體 PWM）。
 *   rgb_pwm(r, g, b);          各 0~255，例 rgb_pwm(255, 128, 0) 橘色
 *   rgb_hue(色相);              0~359 全彩：0 紅、60 黃、120 綠、180 青、240 藍、300 紫
 *   rgb_hsv(色相, 飽和度, 亮度); 飽和度、亮度 0~255（呼吸燈：亮度 0→255→0）
 *   vr_hue()                   VR1 換成色相 0~359（= vr_read() * 360 / 4096，跟助教範例一樣）
 *   hsv_to_rgb(h, s, v, &r, &g, &b)  只算顏色不輸出；rgb_pwm_off() 關掉 RGB
 *   rgb_led／rgb_bright 會自動關掉硬體 PWM。PWM0 與蜂鳴器的 PWM（PB11）互不影響。 */
void rgb_pwm(int r, int g, int b);
void rgb_pwm_off(void);
void rgb_hue(int hue);
void rgb_hsv(int h, int s, int v);
void hsv_to_rgb(int h, int s, int v, int *r, int *g, int *b);
int  vr_hue(void);

#ifdef __cplusplus
}
#endif
#endif
