/* ============================================================================
 * nuc140_sim.h — nuc140_hal.h 的「假硬體層」（只在電腦上用主機編譯器跑，不會給使用者）
 *
 * 由 sim.py 的 build_sim_source() 把 nuc140_hal.h 裡每個 @@HW:<name> 區塊換成這裡同名的
 * @@SIM:<name> 區塊；可攜的邏輯（繪圖、七段字型、key_get/key_wait…）沿用真實 HAL 的原始碼。
 * 最後接上 SIM:runtime（放在使用者程式之後）：解析參數、執行使用者的 main、輸出 JSON。
 *
 * 虛擬時間：delay_ms 直接把 sim_now 往前推；millis()、key_scan() 每呼叫一次推進 1 ms，
 * 所以「忙等迴圈」不會永遠卡住。時間到 --duration 就輸出 JSON 並 exit(0)。
 * 命令列：sim --duration MS --keys "T:K,T:K" --snap "T,T,..."
 * ========================================================================== */

/* @@SIM:bsp_includes */
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <ctype.h>
#include <setjmp.h>
#include <sys/time.h>
#ifndef BIT
#define BIT(n) (1u << (n))
#endif
#ifndef __NOP
#define __NOP() ((void)0)
#endif
#define SIM_LCD_W 128
#define SIM_LCD_H 64
static void sim_hook_text(int row, int x, const char *s);
static void sim_hook_clip(void);
#define HAL_HOOK_TEXT(row, x, s) sim_hook_text((row), (x), (s))
#define HAL_HOOK_CLIP() sim_hook_clip()
/* @@END */

/* @@SIM:time */
/* ---- 模擬引擎：虛擬時間、按鍵、事件與快照的暫存 ---- */
static int64_t sim_now = 0;
static int64_t sim_duration = 5000;
static int sim_inited = 0, sim_init_warned = 0;
static volatile int sim_busy = 0;      /* >0 表示正在引擎內部（malloc/stdio），逾時訊號不可在這時跳走 */
static volatile int sim_touched = 0;   /* 使用者程式是否呼叫過任何會動到時間／硬體的 HAL 函式 */

typedef struct { int64_t t; int key; } sim_key_t;
#define SIM_MAX_KEYS  256
#define SIM_MAX_SNAPS 256
#define SIM_MAX_EVENTS 2000
#define SIM_KEY_HOLD_MS 100
static sim_key_t sim_keys[SIM_MAX_KEYS];
static int sim_nkeys = 0, sim_next_key = 0;
static int64_t sim_snap_t[SIM_MAX_SNAPS];
static int sim_nsnaps = 0, sim_next_snap = 0;

static char *sim_events[SIM_MAX_EVENTS];
static int sim_nevents = 0;
static char *sim_snap_out[SIM_MAX_SNAPS + 2];
static int sim_nsnap_out = 0;
static int64_t sim_last_snap_t = -1;

/* 定義在 SIM:runtime（需要用到 LED / 七段 / LCD 的狀態）*/
static void sim_record_changes(void);
static void sim_take_snapshot(int64_t t);
static void sim_finish(void);
static void sim_output(const char *exit_kind);

static void sim_json_escape(const char *s, char *out, size_t cap)
{
    size_t n = 0;
    for (; *s && n + 8 < cap; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') { out[n++] = '\\'; out[n++] = (char)c; }
        else if (c == '\n') { out[n++] = '\\'; out[n++] = 'n'; }
        else if (c == '\r') { out[n++] = '\\'; out[n++] = 'r'; }
        else if (c == '\t') { out[n++] = '\\'; out[n++] = 't'; }
        else if (c < 0x20) n += (size_t)snprintf(out + n, 7, "\\u%04x", c);
        else out[n++] = (char)c;
    }
    out[n] = 0;
}

static void sim_add_event(const char *json)
{
    if (sim_nevents < SIM_MAX_EVENTS) sim_events[sim_nevents++] = strdup(json);
}

#define SIM_WARN_REPEAT 3
static void sim_warn(const char *msg)           /* 相同訊息整次執行最多記 3 次，避免洗版 */
{
    static char *seen[256];
    static int cnt[256], nseen = 0;
    int i;
    for (i = 0; i < nseen; i++) if (strcmp(seen[i], msg) == 0) break;
    if (i == nseen) {
        if (nseen >= 256) return;
        seen[nseen] = strdup(msg); cnt[nseen] = 0; nseen++;
    }
    if (cnt[i] >= SIM_WARN_REPEAT) return;
    cnt[i]++;
    sim_busy++;
    char esc[1200], buf[1400];
    sim_json_escape(msg, esc, sizeof esc);
    snprintf(buf, sizeof buf, "{\"t\":%lld,\"type\":\"warn\",\"msg\":\"%s\"}", (long long)sim_now, esc);
    sim_add_event(buf);
    sim_busy--;
}

static void sim_check_init(void)
{
    sim_touched = 1;
    if (sim_inited || sim_init_warned) return;
    sim_init_warned = 1;
    sim_warn("沒有先呼叫 hal_init() 就使用 HAL（millis/delay_ms/key_*/LED/七段/LCD）；真實板子上 SysTick 還沒啟動，時間不會前進、顯示器也不會掃描");
}

static void sim_hook_text(int row, int x, const char *s)
{
    char buf[400];
    int len = (int)strlen(s);
    int avail = x < SIM_LCD_W - 5 ? (SIM_LCD_W - 5 - x + 5) / 6 : 0;   /* 對應 lcd_text_px 的迴圈條件 x < LCD_W - 5 */
    if (row < 0 || row > 7) {
        snprintf(buf, sizeof buf, "文字的列號 %d 必須是 0~7（不是 y 座標），實際畫在第 %d 列", row, row & 7);
        sim_warn(buf);
    }
    if (x < 0) {
        snprintf(buf, sizeof buf, "文字的 x 座標是負數（x=%d），會寫到螢幕緩衝區外面", x);
        sim_warn(buf);
    }
    if (len > avail) {
        char shown[64];
        int cut = len > 40 ? 40 : len;
        while (cut > 0 && cut < len && ((unsigned char)s[cut] & 0xC0) == 0x80) cut--;   /* 不要切在 UTF-8 中間 */
        memcpy(shown, s, (size_t)cut);
        strcpy(shown + cut, cut < len ? "…" : "");
        snprintf(buf, sizeof buf, "文字「%s」超出螢幕寬度被截斷（每行最多 21 個字元）", shown);
        sim_warn(buf);
    }
}

static void sim_hook_clip(void)
{
    sim_warn("有繪圖座標超出 128×64 螢幕範圍，被忽略");
}

static void sim_process_due(void)               /* 處理已到期的按鍵事件與快照 */
{
    char buf[128];
    while (sim_next_key < sim_nkeys && sim_keys[sim_next_key].t <= sim_now) {
        snprintf(buf, sizeof buf, "{\"t\":%lld,\"type\":\"key\",\"key\":%d}",
                 (long long)sim_keys[sim_next_key].t, sim_keys[sim_next_key].key);
        sim_add_event(buf);
        sim_next_key++;
    }
    while (sim_next_snap < sim_nsnaps && sim_snap_t[sim_next_snap] <= sim_now) {
        sim_take_snapshot(sim_snap_t[sim_next_snap]);
        sim_next_snap++;
    }
}

static void sim_advance(int64_t n)              /* 把虛擬時間往前推 n 毫秒（遇到按鍵／快照／結束時間會停下來處理）*/
{
    sim_check_init();
    sim_busy++;
    while (n > 0) {
        sim_record_changes();                   /* 狀態變化記在「推進之前」的時間點 */
        int64_t target = sim_now + n;
        if (target > sim_duration) target = sim_duration;
        if (sim_next_key < sim_nkeys && sim_keys[sim_next_key].t < target) target = sim_keys[sim_next_key].t;
        if (sim_next_snap < sim_nsnaps && sim_snap_t[sim_next_snap] < target) target = sim_snap_t[sim_next_snap];
        if (target <= sim_now) target = sim_now + 1;
        n -= target - sim_now;
        sim_now = target;
        sim_process_due();
        if (sim_now >= sim_duration) sim_finish();
    }
    sim_busy--;
}

HAL_API uint32_t millis(void) { sim_advance(1); return (uint32_t)sim_now; }

HAL_API void delay_ms(uint32_t ms) { sim_advance((int64_t)ms); }
/* @@END */

/* @@SIM:led */
static uint8_t sim_led_mask;                    /* 邏輯亮滅：bit0~3 = LED0~3，1 = 亮（不管電路極性）*/

HAL_API void led_write(uint8_t mask) { sim_touched = 1; sim_led_mask = mask & 0x0F; }

HAL_API void led_set(int n, int on)
{
    sim_touched = 1;
    n &= 3;
    if (on) sim_led_mask |= (uint8_t)(1u << n); else sim_led_mask &= (uint8_t)~(1u << n);
}

HAL_API void led_toggle(int n) { sim_touched = 1; sim_led_mask ^= (uint8_t)(1u << (n & 3)); }
/* @@END */

/* @@SIM:key_scan */
HAL_API int key_scan(void)                      /* 每次掃描推進 1 ms；事件的按鍵在 [t, t+100ms) 內回傳該鍵 */
{
    sim_advance(1);
    for (int i = 0; i < sim_nkeys; i++)
        if (sim_keys[i].t <= sim_now && sim_now < sim_keys[i].t + SIM_KEY_HOLD_MS) return sim_keys[i].key;
    return 0;
}
/* @@END */

/* @@SIM:seg_scan */
/* 模擬：七段顯示狀態直接由 hal_seg_raw 決定，不需要逐位掃描 */
/* @@END */

/* @@SIM:lcd_hw */
static uint8_t sim_shown[8][128];               /* 螢幕「實際顯示」的內容：只有 lcd_update* 才會從 hal_fb 複製過來 */

static void hal_lcd_send9(uint16_t w) { (void)w; }

static void hal_lcd_init(void)
{
    memset(hal_fb, 0, sizeof hal_fb);
    memset(sim_shown, 0, sizeof sim_shown);
}

static void sim_log_lcd_update(const char *rows)
{
    char buf[128];
    sim_touched = 1;
    sim_busy++;
    sim_record_changes();                       /* 先記錄 shown 的內容變化，再記錄這次更新動作 */
    snprintf(buf, sizeof buf, "{\"t\":%lld,\"type\":\"lcd_update\",\"rows\":[%s]}", (long long)sim_now, rows);
    sim_add_event(buf);
    sim_busy--;
}

HAL_API void lcd_update_row(int row)
{
    char rows[8];
    if (row < 0 || row > 7) {
        char buf[200];
        snprintf(buf, sizeof buf, "lcd_update_row(%d) 的列號必須是 0~7（不是 y 座標），實際更新的是第 %d 列", row, row & 7);
        sim_warn(buf);
    }
    row &= 7;
    memcpy(sim_shown[row], hal_fb[row], 128);
    snprintf(rows, sizeof rows, "%d", row);
    sim_log_lcd_update(rows);
}

HAL_API void lcd_update(void)
{
    memcpy(sim_shown, hal_fb, sizeof sim_shown);
    sim_log_lcd_update("0,1,2,3,4,5,6,7");
}
/* @@END */

/* @@SIM:init */
HAL_API void hal_init(void)
{
    sim_inited = 1;
    sim_touched = 1;
    sim_led_mask = 0;
    hal_lcd_init();
    seg7_clear();
}
/* @@END */

/* @@SIM:runtime */
#undef main

static FILE *sim_out;
static int sim_exit_ok = 0;
static sigjmp_buf sim_env;
static double sim_wall = 8.0;           /* 使用者程式空轉超過這麼多秒（真實時間）就視為停在原地 */
static uint8_t sim_last_led;
static char sim_last_seg[16];
static uint8_t sim_last_shown[8][128];

/* 七段：由 segment 圖樣反查字元，查不到用 '?'；小數點接在該字元後面 */
static void sim_seg_text(char *out)
{
    static const char cands[] = "0123456789AbCcdEFHhLPUnor-_=";
    int n = 0;
    for (int pos = 3; pos >= 0; pos--) {
        uint8_t raw = hal_seg_raw[pos];
        uint8_t base = raw & 0x7F;
        char ch = '?';
        if (base == 0) ch = ' ';
        else for (const char *c = cands; *c; c++) if (hal_seg_char(*c) == base) { ch = *c; break; }
        out[n++] = ch;
        if (raw & 0x80) out[n++] = '.';
    }
    out[n] = 0;
}

/* LCD：用 5x7 字型比對還原某個 8 像素高的列、第 c 格（6 像素寬）的字元 */
static char sim_lcd_cell(int page, int c)
{
    const uint8_t *col = &sim_shown[page][c * 6];
    int empty = 1;
    for (int i = 0; i < 6; i++) if (col[i]) empty = 0;
    if (empty) return ' ';
    if (col[5] == 0)
        for (int ch = HAL_FONT_FIRST + 1; ch <= HAL_FONT_LAST; ch++)
            if (memcmp(col, hal_font5x7[ch - HAL_FONT_FIRST], 5) == 0) return (char)ch;
    return '#';
}

static void sim_lcd_stats(int *lit, char *hash)
{
    uint64_t h = 1469598103934665603ULL;
    int n = 0;
    for (int p = 0; p < 8; p++)
        for (int x = 0; x < 128; x++) {
            uint8_t b = sim_shown[p][x];
            h = (h ^ b) * 1099511628211ULL;
            for (; b; b &= (uint8_t)(b - 1)) n++;
        }
    *lit = n;
    snprintf(hash, 17, "%016llx", (unsigned long long)h);
}

static void sim_record_changes(void)            /* 比較目前狀態與上次記錄，不同就記一筆事件 */
{
    char buf[256], seg[16], hash[20], esc[64];
    int lit;
    if (sim_led_mask != sim_last_led) {
        sim_last_led = sim_led_mask;
        snprintf(buf, sizeof buf, "{\"t\":%lld,\"type\":\"led\",\"mask\":%d}", (long long)sim_now, sim_led_mask);
        sim_add_event(buf);
    }
    sim_seg_text(seg);
    if (strcmp(seg, sim_last_seg) != 0) {
        strcpy(sim_last_seg, seg);
        sim_json_escape(seg, esc, sizeof esc);
        snprintf(buf, sizeof buf, "{\"t\":%lld,\"type\":\"seg\",\"text\":\"%s\"}", (long long)sim_now, esc);
        sim_add_event(buf);
    }
    if (memcmp(sim_shown, sim_last_shown, sizeof sim_shown) != 0) {
        memcpy(sim_last_shown, sim_shown, sizeof sim_shown);
        sim_lcd_stats(&lit, hash);
        snprintf(buf, sizeof buf, "{\"t\":%lld,\"type\":\"lcd\",\"hash\":\"%s\",\"lit\":%d}", (long long)sim_now, hash, lit);
        sim_add_event(buf);
    }
}

static void sim_take_snapshot(int64_t t)
{
    char buf[2048], seg[16], seg_esc[64], hash[20], rows[8 * 64 + 8];
    int lit, n = 0;
    if (sim_nsnap_out >= SIM_MAX_SNAPS + 2) return;
    sim_seg_text(seg);
    sim_json_escape(seg, seg_esc, sizeof seg_esc);
    sim_lcd_stats(&lit, hash);
    for (int p = 0; p < 8; p++) {
        char line[22], esc[64];
        for (int c = 0; c < 21; c++) line[c] = sim_lcd_cell(p, c);
        line[21] = 0;
        sim_json_escape(line, esc, sizeof esc);
        n += snprintf(rows + n, sizeof rows - (size_t)n, "%s\"%s\"", p ? "," : "", esc);
    }
    snprintf(buf, sizeof buf,
             "{\"t\":%lld,\"leds\":%d,\"seg\":\"%s\",\"lcd\":[%s],\"lcd_lit\":%d,\"lcd_hash\":\"%s\",\"lcd_pending\":%s}",
             (long long)t, sim_led_mask, seg_esc, rows, lit, hash,
             memcmp(hal_fb, sim_shown, sizeof sim_shown) ? "true" : "false");
    sim_snap_out[sim_nsnap_out++] = strdup(buf);
    sim_last_snap_t = t;
}

static void sim_output(const char *exit_kind)
{
    sim_busy++;
    sim_record_changes();
    if (sim_last_snap_t != (sim_exit_ok ? sim_duration : sim_now)) sim_take_snapshot(sim_exit_ok ? sim_duration : sim_now);
    fprintf(sim_out, "{\"exit\":\"%s\",\"duration_ms\":%lld,\"events\":[", exit_kind, (long long)sim_duration);
    for (int i = 0; i < sim_nevents; i++) fprintf(sim_out, "%s%s", i ? "," : "", sim_events[i]);
    fprintf(sim_out, "],\"snapshots\":[");
    for (int i = 0; i < sim_nsnap_out; i++) fprintf(sim_out, "%s%s", i ? "," : "", sim_snap_out[i]);
    fprintf(sim_out, "]}\n");
    fflush(sim_out);
    exit(0);
}

static void sim_finish(void)
{
    sim_check_init();
    sim_exit_ok = 1;
    sim_output("ok");
}

static void sim_parse_keys(char *s)             /* "T:K,T:K" */
{
    for (char *tok = strtok(s, ","); tok && sim_nkeys < SIM_MAX_KEYS; tok = strtok(NULL, ",")) {
        char *colon = strchr(tok, ':');
        if (!colon) continue;
        sim_key_t k;
        k.t = atoll(tok);
        k.key = atoi(colon + 1);
        int i = sim_nkeys++;
        while (i > 0 && sim_keys[i - 1].t > k.t) { sim_keys[i] = sim_keys[i - 1]; i--; }   /* 依時間排序 */
        sim_keys[i] = k;
    }
}

static void sim_parse_snaps(char *s)            /* "T,T,..." */
{
    for (char *tok = strtok(s, ","); tok && sim_nsnaps < SIM_MAX_SNAPS; tok = strtok(NULL, ",")) {
        int64_t t = atoll(tok);
        int i = sim_nsnaps++;
        while (i > 0 && sim_snap_t[i - 1] > t) { sim_snap_t[i] = sim_snap_t[i - 1]; i--; }
        sim_snap_t[i] = t;
    }
}

static void sim_arm(double sec)
{
    struct itimerval it;
    memset(&it, 0, sizeof it);
    it.it_value.tv_sec = (long)sec;
    it.it_value.tv_usec = (long)((sec - (long)sec) * 1e6);
    if (sec > 0 && it.it_value.tv_sec == 0 && it.it_value.tv_usec == 0) it.it_value.tv_usec = 1;
    setitimer(ITIMER_REAL, &it, NULL);
}

static void sim_on_alarm(int sig)               /* 真實時間逾時：使用者程式在空轉 */
{
    (void)sig;
    if (sim_busy) { sim_arm(0.2); return; }     /* 正在引擎內部，晚點再看 */
    siglongjmp(sim_env, 1);
}

int main(int argc, char **argv)
{
    fflush(stdout);
    sim_out = fdopen(dup(1), "w");              /* JSON 走原本的 stdout；使用者程式自己的 printf 改導到 stderr */
    dup2(2, 1);
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--duration") && i + 1 < argc) sim_duration = atoll(argv[++i]);
        else if (!strcmp(argv[i], "--keys") && i + 1 < argc) sim_parse_keys(argv[++i]);
        else if (!strcmp(argv[i], "--snap") && i + 1 < argc) sim_parse_snaps(argv[++i]);
        else if (!strcmp(argv[i], "--wall") && i + 1 < argc) sim_wall = atof(argv[++i]);
    }
    sim_seg_text(sim_last_seg);                 /* 以初始狀態當作「上次記錄」，之後只記變化 */
    sim_process_due();
    if (sim_now >= sim_duration) sim_finish();
    if (sigsetjmp(sim_env, 1) == 0) {
        signal(SIGALRM, sim_on_alarm);
        if (sim_wall > 0) sim_arm(sim_wall);
        sim_user_main();
        sim_arm(0);
    } else {
        /* 空轉逾時：從頭到尾沒碰過任何 HAL 函式 = 卡死；否則（例如結尾的 for(;;);）視為停在原地，剩下的時間閒置 */
        sim_busy = 0;
        if (!sim_touched) sim_output("hang");
    }
    sim_advance(sim_duration - sim_now);        /* 使用者的 main 回傳或停在原地：剩下的時間就閒置 */
    sim_finish();
    return 0;
}
/* @@END */
