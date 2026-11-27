/* PC simulator port for exam_core.c.  Usage: sim <script.txt>
 * script commands (one per line, # comment):
 *   wait <ms>              advance time
 *   key <k> [hold_ms]      press keypad k (default hold 60 ms) then release, advancing time
 *   press <k> / release    hold / release a key without advancing
 *   pb15 [hold_ms]         press PB15 (interrupt fires on press), default hold 60 ms
 *   dump [label]           print LCD, 7-seg, LEDs
 *   state [label]          print 7-seg, LEDs only
 *   seed <n>               set random seed now
 *   log on|off             print every tone and 7-seg change
 *   vr <0..4095>           set VR1 (ADC7) value
 *   sync <tag>             print "=== SYNC tag t=.." and flush (interactive driving: script "-" reads stdin)
 *   adc <ch> <0..4095>     set ADC channel (ch 7 = VR1, same as vr)
 *   uart <text>            bytes arrive on the UART RX (C escapes \n \r \t \xHH); uartline <text> = same + "\n"
 *   eeprom <addr> <byte>   preset the simulated 24LC64;  eedump <addr> <n>  print bytes
 *   i2cdev <addr> [hex..]  fake I2C device at addr; reads return the hex bytes (master side)
 *   i2cin <hex..>          as I2C slave: a master writes these bytes to us;  i2cread  print our slave reply bytes
 *   reboot                 run exam_boot() again (EEPROM keeps its content, like a power cycle)
 * TX lines are logged as  [t=..] UART TX "..."   /  [t=..] I2C W 0xNN: .. / I2C R 0xNN: ..
 */
#include "exam_hw.h"
#include "exam.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sim_font8x16.h"

static uint32_t t_ms;
static int raw_key, pb_down, pb_pending;
static int leds_left, rgb_r, rgb_g, rgb_b;
static int seg[4] = {-1, -1, -1, -1};
static int segdot[4];
static int segraw[4] = {-1, -1, -1, -1};  /* -1 = digit mode */
void hw_seg_raw(int pos, int segs) { if (pos >= 0 && pos < 4) segraw[pos] = segs & 0x7F; }
void hw_seg_dot(int pos, int on) { if (pos >= 0 && pos < 4) segdot[pos] = on ? 1 : 0; }
static uint8_t frame[1024];
static int log_on = 1;
static int tone_hz; static uint32_t tone_end;
static int lcd_asleep;
void hw_lcd_sleep(int on) { lcd_asleep = !!on; }

void hw_init(void) {}
uint32_t hw_ms(void) { if (tone_hz && (int32_t)(t_ms - tone_end) >= 0) tone_hz = 0; return t_ms; }
int hw_scan_key(void) { return raw_key; }
int hw_take_pb15(void) { int p = pb_pending; pb_pending = 0; return p; }
int hw_pb15_down(void) { return pb_down; }
static int led_pwm_frames, led_pwm_on[4];
void hw_leds_left(int bits)
{
    if (bits & 0x100) {                       /* software-PWM frame: count duty, do not log */
        int i; bits &= 0xF; led_pwm_frames++;
        for (i = 0; i < 4; i++) if (bits & (1 << i)) led_pwm_on[i]++;
        leds_left = bits; return;
    }
    led_pwm_frames = 0; memset(led_pwm_on, 0, sizeof led_pwm_on);
    if (bits != leds_left && log_on) printf("  [t=%u] LED %c%c%c%c\n", t_ms, bits & 1 ? '1' : '0', bits & 2 ? '1' : '0', bits & 4 ? '1' : '0', bits & 8 ? '1' : '0');
    leds_left = bits;
}
static int rgb_frames, rgb_on[3];
void hw_rgb(int r, int g, int b) { rgb_r = r; rgb_g = g; rgb_b = b; rgb_frames++; if (r) rgb_on[0]++; if (g) rgb_on[1]++; if (b) rgb_on[2]++; }
static int pwm_duty_sim = 90, reset_req;
static int rgbp[3] = {-1, -1, -1};
void hw_rgb_pwm(int r, int g, int b)
{
    if (r < 0) { if (rgbp[0] >= 0 && log_on) printf("  [t=%u] RGBPWM off\n", t_ms); rgbp[0] = rgbp[1] = rgbp[2] = -1; return; }
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    if (r < 0) r = 0;
    if (g < 0) g = 0;
    if (b < 0) b = 0;
    if (r == rgbp[0] && g == rgbp[1] && b == rgbp[2]) return;
    rgbp[0] = r; rgbp[1] = g; rgbp[2] = b;
    if (log_on) printf("  [t=%u] RGBPWM %d,%d,%d\n", t_ms, r, g, b);
}
void hw_pwm_duty(int d) { pwm_duty_sim = d; if (log_on) printf("  [t=%u] PWM duty %d\n", t_ms, d); }
void hw_reset(void) { reset_req = 1; }
static char raw_char(int m)
{
    static const struct { int m; char c; } t[] = {{0x3F,'0'},{0x06,'1'},{0x5B,'2'},{0x4F,'3'},{0x66,'4'},{0x6D,'5'},{0x7D,'6'},{0x07,'7'},{0x7F,'8'},{0x6F,'9'},
        {0x77,'A'},{0x7C,'b'},{0x39,'C'},{0x58,'c'},{0x5E,'d'},{0x79,'E'},{0x71,'F'},{0x3D,'G'},{0x76,'H'},{0x74,'h'},{0x04,'i'},{0x1E,'J'},{0x38,'L'},
        {0x54,'n'},{0x5C,'o'},{0x73,'P'},{0x67,'q'},{0x50,'r'},{0x78,'t'},{0x3E,'U'},{0x1C,'u'},{0x6E,'y'},{0x40,'-'},{0x08,'~'},{0x48,'='},{0x03,'^'},{0x00,'_'}};
    int i; for (i = 0; i < (int)(sizeof t / sizeof t[0]); i++) if (t[i].m == m) return t[i].c;
    return '#';
}
static void seg_snapshot(char *o) { int i; for (i = 0; i < 4; i++) o[i] = segraw[i] >= 0 ? raw_char(segraw[i]) : (seg[i] < 0 ? '_' : (char)('0' + seg[i])); o[4] = 0; }
void hw_seg(int pos, int d)
{
    if (pos < 0 || pos > 3) return;
    segraw[pos] = -1;
    if (seg[pos] != d) {
        seg[pos] = d;
    }
}
void hw_tone(int hz, int ms) { tone_hz = hz; tone_end = t_ms + (uint32_t)ms; if (log_on) printf("  [t=%u] TONE %d Hz %d ms\n", t_ms, hz, ms); }
void hw_tone_stop(void) { tone_hz = 0; }
static int sim_vr = 2048, sim_pwm, sim_adc[8] = {2048, 2048, 2048, 2048, 2048, 2048, 2048, 2048};
int hw_vr(void) { return sim_vr; }
static int adc_used[8];
int hw_adc(int ch)
{
    if (ch < 0 || ch > 7) return 0;
    if (ch <= 5 && !adc_used[ch] && log_on) printf("  [t=%u] WARN adc_read(%d) uses a keypad pin (PA%d)\n", t_ms, ch, ch);
    adc_used[ch] = 1;
    return ch == 7 ? sim_vr : sim_adc[ch];
}
/* ---- UART ---- */
static int u_on = -1, u_baud; static unsigned char u_q[4096]; static int u_qh, u_qt;
static char u_tx[128]; static int u_txn; static uint32_t u_tx_t;
static void u_flush(void)
{
    int i;
    if (!u_txn) return;
    printf("  [t=%u] UART TX \"", u_tx_t);
    for (i = 0; i < u_txn; i++) { unsigned char c = (unsigned char)u_tx[i];
        if (c == '\n') printf("\\n"); else if (c == '\r') printf("\\r"); else if (c == '"' || c == '\\') printf("\\%c", c);
        else if (c < 32 || c > 126) printf("\\x%02X", c); else putchar(c); }
    printf("\"\n"); u_txn = 0;
}
void hw_uart_begin(int port, int baud) { u_on = port; u_baud = baud; if (log_on) printf("  [t=%u] UART%d begin %d\n", t_ms, port, baud); }
int hw_uart_rx(void) { int c; if (u_qh == u_qt) return -1; c = u_q[u_qt]; u_qt = (u_qt + 1) % 4096; return c; }
void hw_uart_tx(int c)
{
    if (!u_txn) u_tx_t = t_ms;
    u_tx[u_txn++] = (char)c;
    if (c == '\n' || u_txn >= (int)sizeof u_tx) u_flush();
}
static void u_inject(const char *s, int nl)
{
    int n = 0;
    if (u_on < 0) { printf("  [t=%u] UART RX dropped: uart_begin() was not called\n", t_ms); return; }
    while (*s) {
        int c = (unsigned char)*s++;
        if (c == '\\' && *s) { char e = *s++;
            if (e == 'n') c = '\n'; else if (e == 'r') c = '\r'; else if (e == 't') c = '\t'; else if (e == '0') c = 0;
            else if (e == 'x') { unsigned v = 0; int k; for (k = 0; k < 2 && *s; k++, s++) v = v * 16 + (unsigned)((*s <= '9') ? *s - '0' : ((*s | 32) - 'a' + 10)); c = (int)v; }
            else c = e; }
        u_q[u_qh] = (unsigned char)c; u_qh = (u_qh + 1) % 4096; n++;
    }
    if (nl) { u_q[u_qh] = '\n'; u_qh = (u_qh + 1) % 4096; n++; }
    if (log_on) printf("  [t=%u] >> uart %d bytes\n", t_ms, n);
}
/* ---- I2C ---- */
static unsigned char ee[8192]; static int ee_ptr, ee_init;
static int dev_addr[8], dev_n, dev_rn[8]; static unsigned char dev_r[8][16];
static int sl_on = -1; static int sl_q[256]; static int sl_h, sl_t; static unsigned char sl_reply[16]; static int sl_reply_n;
static void ee_boot(void) { if (!ee_init) { memset(ee, 0xFF, sizeof ee); ee_init = 1; } }
int hw_i2c_xfer(int dev, const uint8_t *w, int wn, uint8_t *r, int rn)
{
    int i, k;
    ee_boot();
    if (dev == 0x50) {
        if (wn >= 2) { int page; ee_ptr = ((w[0] << 8) | w[1]) & 8191; page = ee_ptr & ~31;
            for (i = 2; i < wn; i++) { ee[ee_ptr] = w[i]; ee_ptr = page | ((ee_ptr + 1) & 31); }
            if (wn > 2 && log_on) printf("  [t=%u] EEPROM write %d bytes @%d\n", t_ms, wn - 2, ((w[0] << 8) | w[1]) & 8191); }
        for (i = 0; i < rn; i++) { r[i] = ee[ee_ptr]; ee_ptr = (ee_ptr + 1) & 8191; }
        return 1;
    }
    for (k = 0; k < dev_n; k++) if (dev_addr[k] == dev) break;
    if (k == dev_n) { if (log_on) printf("  [t=%u] I2C NACK 0x%02X\n", t_ms, dev); return 0; }
    if (wn > 0 && log_on) { printf("  [t=%u] I2C W 0x%02X:", t_ms, dev); for (i = 0; i < wn; i++) printf(" %02X", w[i]); printf("\n"); }
    for (i = 0; i < rn; i++) r[i] = dev_rn[k] ? dev_r[k][i < dev_rn[k] ? i : dev_rn[k] - 1] : 0xFF;
    if (rn > 0 && log_on) { printf("  [t=%u] I2C R 0x%02X:", t_ms, dev); for (i = 0; i < rn; i++) printf(" %02X", r[i]); printf("\n"); }
    return 1;
}
void hw_i2c_slave_begin(int addr) { sl_on = addr; if (log_on) printf("  [t=%u] I2C slave 0x%02X\n", t_ms, addr); }
int hw_i2c_slave_rx(void) { int c; if (sl_h == sl_t) return -1; c = sl_q[sl_t]; sl_t = (sl_t + 1) % 256; return c; }
void hw_i2c_slave_reply(const uint8_t *d, int n) { int i; if (n > 16) n = 16; for (i = 0; i < n; i++) sl_reply[i] = d[i]; sl_reply_n = n; }
static int parse_hex_list(const char *s, int *out, int max)
{
    int n = 0; char *e;
    while (n < max) { long v = strtol(s, &e, 16); if (e == s) break; out[n++] = (int)(v & 0xFF); s = e; }
    return n;
}
void hw_pwm(int hz) { if (hz < 0) hz = 0; if (hz != sim_pwm && log_on) printf("  [t=%u] PWM %d Hz\n", t_ms, hz); sim_pwm = hz; }
uint8_t *hw_frame(void) { return frame; }
const unsigned char *hw_font8x16(void) { return Font8x16; }

static uint32_t t2_period, t2_count; static int t2_on, t2_pending;
void hw_timer2_start(uint32_t p) { t2_period = p ? p : 1; t2_count = 0; t2_pending = 0; t2_on = 1; }
void hw_timer2_stop(void) { t2_on = 0; t2_pending = 0; }
int hw_timer2_take(void) { int n = t2_pending; t2_pending = 0; return n; }
static uint32_t t3_period, t3_count; static int t3_on, t3_pending;
void hw_timer3_start(uint32_t p) { t3_period = p ? p : 1; t3_count = 0; t3_pending = 0; t3_on = 1; }
void hw_timer3_stop(void) { t3_on = 0; t3_pending = 0; }
int hw_timer3_take(void) { int n = t3_pending; t3_pending = 0; return n; }
static char last_seg[5] = "____";
static void advance(uint32_t ms)
{
    while (ms--) {
        char s[5];
        t_ms++;
        if (t2_on && ++t2_count >= t2_period) { t2_count = 0; t2_pending++; }
        if (t3_on && ++t3_count >= t3_period) { t3_count = 0; t3_pending++; }
        exam_poll();
        seg_snapshot(s);
        if (log_on && strcmp(s, last_seg) != 0) { printf("  [t=%u] SEG %s\n", t_ms, s); strcpy(last_seg, s); }
        if (u_txn && t_ms - u_tx_t >= 3) u_flush();
        if (reset_req) { reset_req = 0; if (log_on) printf("  [t=%u] RESET (soft_reset)\n", t_ms); u_flush(); u_on = -1; u_qh = u_qt = 0; sl_on = -1; sl_h = sl_t = 0; sim_pwm = 0; exam_boot(); }
    }
}
static void dump(const char *label, int lcd)
{
    int x, y, x0 = 128, x1 = -1, y0 = 64, y1 = -1; char s[5];
    seg_snapshot(s);
    printf("=== DUMP %s t=%u game=%u paused=%d SEG[%s] LED[%c%c%c%c] RGB[%d%d%d] tone=%d DP[%d%d%d%d] PWM=%d VR=%d\n", label, t_ms, game_ms(), game_paused(), s,
           leds_left & 1 ? '1' : '0', leds_left & 2 ? '1' : '0', leds_left & 4 ? '1' : '0', leds_left & 8 ? '1' : '0', rgb_r, rgb_g, rgb_b, tone_hz, segdot[0], segdot[1], segdot[2], segdot[3], sim_pwm, sim_vr);
    if (led_pwm_frames > 0) printf("=== DIM LED %d %d %d %d (percent on)\n", led_pwm_on[0] * 100 / led_pwm_frames, led_pwm_on[1] * 100 / led_pwm_frames, led_pwm_on[2] * 100 / led_pwm_frames, led_pwm_on[3] * 100 / led_pwm_frames);
    if (rgb_frames > 0) printf("=== DIM RGB %d %d %d (percent on since last dump)\n", rgb_on[0] * 100 / rgb_frames, rgb_on[1] * 100 / rgb_frames, rgb_on[2] * 100 / rgb_frames);
    led_pwm_frames = 0; memset(led_pwm_on, 0, sizeof led_pwm_on); rgb_frames = 0; memset(rgb_on, 0, sizeof rgb_on);
    if (lcd_asleep) { puts("SLEEP"); return; }
    if (!lcd) return;
    for (y = 0; y < 64; y++) for (x = 0; x < 128; x++) if ((frame[(y >> 3) * 128 + x] >> (y & 7)) & 1) {
        if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; }
    if (x1 < 0) { printf("(blank LCD)\n"); return; }
    printf("     ");
    for (x = 0; x < 128; x++) putchar(x % 10 == 0 ? '0' + (x / 10) % 10 : ' ');
    printf("\n");
    for (y = 0; y < 64; y++) {
        printf("%3d |", y);
        for (x = 0; x < 128; x++) putchar(((frame[(y >> 3) * 128 + x] >> (y & 7)) & 1) ? '#' : '.');
        printf("|\n");
    }
}
int main(int argc, char **argv)
{
    FILE *f; char line[256];
    if (argc < 2) { fprintf(stderr, "usage: sim script   (script \"-\" = read commands from stdin)\n"); return 2; }
    f = strcmp(argv[1], "-") ? fopen(argv[1], "r") : stdin;
    if (!f) { fprintf(stderr, "cannot open %s\n", argv[1]); return 2; }
    exam_boot();
    while (fgets(line, sizeof line, f)) {
        char cmd[32] = {0}, arg[200] = {0}; int a = 0, b = 0;
        char *h = strchr(line, '#'); if (h && h == line) continue;
        if (sscanf(line, "%31s", cmd) != 1) continue;
        if (!strcmp(cmd, "wait")) { sscanf(line, "%*s %d", &a); advance((uint32_t)a); }
        else if (!strcmp(cmd, "key")) { b = 60; sscanf(line, "%*s %d %d", &a, &b); if (log_on) printf("  [t=%u] >> key %d\n", t_ms, a); raw_key = a; advance((uint32_t)b); raw_key = 0; advance(30); }
        else if (!strcmp(cmd, "press")) { sscanf(line, "%*s %d", &a); if (log_on) printf("  [t=%u] >> press %d\n", t_ms, a); raw_key = a; }
        else if (!strcmp(cmd, "release")) { raw_key = 0; if (log_on) printf("  [t=%u] >> release\n", t_ms); }
        else if (!strcmp(cmd, "pb15")) { b = 60; sscanf(line, "%*s %d", &b); if (log_on) printf("  [t=%u] >> pb15\n", t_ms); pb_down = 1; pb_pending = 1; advance((uint32_t)b); pb_down = 0; advance(30); }
        else if (!strcmp(cmd, "dump")) { sscanf(line, "%*s %199[^\n]", arg); dump(arg, 1); }
        else if (!strcmp(cmd, "state")) { sscanf(line, "%*s %199[^\n]", arg); dump(arg, 0); }
        else if (!strcmp(cmd, "seed")) { sscanf(line, "%*s %d", &a); exam_replay_seed((uint32_t)a); }
        else if (!strcmp(cmd, "vr")) { sscanf(line, "%*s %d", &a); if (a < 0) a = 0; if (a > 4095) a = 4095; if (log_on) printf("  [t=%u] >> vr %d\n", t_ms, a); sim_vr = a; }
        else if (!strcmp(cmd, "sync")) { sscanf(line, "%*s %199s", arg); printf("=== SYNC %s t=%u\n", arg, t_ms); fflush(stdout); }
        else if (!strcmp(cmd, "adc")) { sscanf(line, "%*s %d %d", &a, &b); if (a >= 0 && a < 8) { b = b < 0 ? 0 : (b > 4095 ? 4095 : b); if (a == 7) sim_vr = b; else sim_adc[a] = b; if (log_on) printf("  [t=%u] >> adc %d %d\n", t_ms, a, b); } }
        else if (!strcmp(cmd, "uart") || !strcmp(cmd, "uartline")) { char *p = line + strlen(cmd); size_t L; if (*p == ' ') p++; L = strlen(p); while (L && (p[L-1] == '\n' || p[L-1] == '\r')) p[--L] = 0; u_inject(p, !strcmp(cmd, "uartline")); }
        else if (!strcmp(cmd, "eeprom")) { ee_boot(); sscanf(line, "%*s %d %d", &a, &b); ee[a & 8191] = (unsigned char)b; }
        else if (!strcmp(cmd, "eedump")) { int i; ee_boot(); b = 16; sscanf(line, "%*s %d %d", &a, &b); printf("=== EEPROM @%d:", a); for (i = 0; i < b; i++) printf(" %02X", ee[(a + i) & 8191]); printf("\n"); }
        else if (!strcmp(cmd, "i2cdev")) { int v[17], n, i; char *p = line + 6; a = (int)strtol(p, &p, 16); n = parse_hex_list(p, v, 16);
            for (i = 0; i < dev_n; i++) if (dev_addr[i] == a) break; if (i == dev_n && dev_n < 8) dev_n++; if (i < 8) { dev_addr[i] = a; dev_rn[i] = n; for (b = 0; b < n; b++) dev_r[i][b] = (unsigned char)v[b]; } }
        else if (!strcmp(cmd, "i2cin")) { int v[64], n, i; n = parse_hex_list(line + 5, v, 64);
            if (sl_on < 0) printf("  [t=%u] I2C write ignored: i2c_slave_begin() was not called\n", t_ms);
            else { sl_q[sl_h] = 0x100; sl_h = (sl_h + 1) % 256; for (i = 0; i < n; i++) { sl_q[sl_h] = v[i]; sl_h = (sl_h + 1) % 256; } if (log_on) printf("  [t=%u] >> i2cin %d bytes\n", t_ms, n); } }
        else if (!strcmp(cmd, "i2cread")) { int i; printf("=== I2C SLAVE REPLY t=%u:", t_ms); for (i = 0; i < sl_reply_n; i++) printf(" %02X", sl_reply[i]); printf("\n"); }
        else if (!strcmp(cmd, "reboot")) { if (log_on) printf("  [t=%u] >> reboot\n", t_ms); u_flush(); u_on = -1; u_qh = u_qt = 0; sl_on = -1; sl_h = sl_t = 0; sim_pwm = 0; exam_boot(); }
        else if (!strcmp(cmd, "quit")) break;
        else if (!strcmp(cmd, "log")) { sscanf(line, "%*s %199s", arg); log_on = strcmp(arg, "off") != 0; }
    }
    u_flush();
    return 0;
}

/* ---- rand()/srand() for the simulator (see sim_rand.h): same results on Windows and Linux, 31-bit like the board ---- */
static unsigned long long sim_rand_state = 1;
int sim_rand(void) { sim_rand_state = sim_rand_state * 6364136223846793005ULL + 1442695040888963407ULL; return (int)(sim_rand_state >> 33); }
void sim_srand(unsigned int seed) { sim_rand_state = seed; sim_rand(); }
