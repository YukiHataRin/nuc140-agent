/* ============================================================================
 * nuc140_hal.h — Nu-LB-NUC140（NUC140VE3CN）單檔 HAL
 *
 * 用法：#include 本檔後先呼叫 hal_init()，之後用下面的函式操作板上硬體。
 * 需要編譯的 BSP 驅動：gpio.c sys.c clk.c spi.c（Keil 專案要加入這四個檔案）。
 * 全部函式都是 static，整份可以直接貼進單一 main.c。
 *
 * 已在實機驗證：七段顯示器、LCD（含 50MHz 時脈與 SPI 4MHz）。
 * 尚未在實機驗證：LED 極性（預設低電位亮）、按鍵腳位（預設 PA0~PA5 3x3 矩陣）。
 *   若實測不同，在 #include 之前定義對應巨集即可，例如 #define HAL_LED_ACTIVE_LOW 0
 * ========================================================================== */
#ifndef NUC140_HAL_H
#define NUC140_HAL_H

#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
/* @@HW:bsp_includes */
#include "NUC100Series.h"
#include "gpio.h"
#include "clk.h"
#include "sys.h"
#include "spi.h"
/* @@END */

#ifndef HAL_HOOK_TEXT
#define HAL_HOOK_TEXT(row, x, s)      /* 模擬器專用的檢查點，實機為空 */
#endif
#ifndef HAL_HOOK_CLIP
#define HAL_HOOK_CLIP()
#endif

#define HAL_API static __inline

#ifndef HAL_LED_ACTIVE_LOW
#define HAL_LED_ACTIVE_LOW 1          /* 1 = 低電位點亮（未實測）*/
#endif
#ifndef HAL_KEY_SENSE_SHIFT
#define HAL_KEY_SENSE_SHIFT 3         /* PA0~PA2 依序拉低當「欄」、PA3~PA5 讀取當「列」（未實測）*/
#endif

/* ---------------------------------------------------------------------------
 * 時間
 * ------------------------------------------------------------------------- */
/* @@HW:time */
static volatile uint32_t hal_ms_ticks;
static void hal_seg7_scan(void);

void SysTick_Handler(void)
{
    hal_ms_ticks++;
    hal_seg7_scan();                  /* 七段顯示器每 1ms 掃一位 */
}

HAL_API uint32_t millis(void) { return hal_ms_ticks; }

HAL_API void delay_ms(uint32_t ms)
{
    uint32_t t0 = hal_ms_ticks;
    while ((uint32_t)(hal_ms_ticks - t0) < ms);
}
/* @@END */

/* ---------------------------------------------------------------------------
 * LED：4 顆，編號 0~3 對應 PC12~PC15
 * 注意：七段掃描的中斷也會改 PC，所以這裡一律用 GPIO_PIN_DATA（每個腳位自己的暫存器，
 * 單次寫入只影響那一個腳位），不要用 PC->DOUT |= ... 這種讀取再寫回的寫法，避免互相蓋掉。
 * ------------------------------------------------------------------------- */
/* @@HW:led */
HAL_API void led_write(uint8_t mask)               /* bit0~bit3 = LED0~LED3，1 = 亮 */
{
    for (int i = 0; i < 4; i++)
        GPIO_PIN_DATA(2, 12 + i) = ((mask >> i) & 1) ^ HAL_LED_ACTIVE_LOW;
}

HAL_API void led_set(int n, int on)                /* n = 0~3 */
{
    GPIO_PIN_DATA(2, 12 + (n & 3)) = (on ? 1 : 0) ^ HAL_LED_ACTIVE_LOW;
}

HAL_API void led_toggle(int n) { GPIO_PIN_DATA(2, 12 + (n & 3)) ^= 1; }
/* @@END */

/* ---------------------------------------------------------------------------
 * 按鍵：3x3 矩陣，回傳 1~9（0 = 沒按）
 * ------------------------------------------------------------------------- */
/* @@HW:key_scan */
HAL_API int key_scan(void)                         /* 立即掃描一次，回傳目前按下的第一個鍵 */
{
    int result = 0;
    for (int c = 0; c < 3 && !result; c++) {
        PA->DOUT = (PA->DOUT | 0x3Fu) & ~(1u << c);
        for (volatile int i = 0; i < 200; i++) __NOP();
        uint32_t in = (PA->PIN >> HAL_KEY_SENSE_SHIFT) & 0x07;
        for (int r = 0; r < 3; r++)
            if (!(in & (1u << r))) { result = r * 3 + c + 1; break; }
    }
    PA->DOUT |= 0x3Fu;
    return result;
}
/* @@END */

static int hal_key_last;
HAL_API int key_get(void)          /* 非阻塞：每次按下只回傳一次（有消除彈跳），沒有新按鍵回傳 0 */
{
    int k = key_scan();
    if (k && k != hal_key_last) {
        delay_ms(15);
        if (key_scan() == k) { hal_key_last = k; return k; }
        return 0;
    }
    if (!k) hal_key_last = 0;
    return 0;
}

HAL_API int key_wait(void)         /* 阻塞：等到有人按下並放開，回傳是哪個鍵 */
{
    int k;
    while (!(k = key_get()));
    while (key_scan()) delay_ms(10);
    hal_key_last = 0;
    return k;
}

/* ---------------------------------------------------------------------------
 * 四位七段顯示器（對應關係已實機確認）
 *   位置 pos：0 = 最右（個位）… 3 = 最左（千位）
 *   段選 PE0..PE7 = C, DP, F, A, B, D, E, G（低電位亮）；位選 PC4..PC7（高電位選中）
 *   「raw」格式：bit0=A bit1=B bit2=C bit3=D bit4=E bit5=F bit6=G bit7=DP，1 = 亮
 * ------------------------------------------------------------------------- */
static volatile uint8_t hal_seg_raw[4];     /* 邏輯格式 */
static volatile uint8_t hal_seg_pe[4];      /* 已換成 PE 腳位格式（亮=1）*/

HAL_API uint8_t hal_seg_to_pe(uint8_t raw)
{
    static const uint8_t pe_of[8] = { 0x08, 0x10, 0x01, 0x20, 0x40, 0x04, 0x80, 0x02 };
    uint8_t out = 0;
    for (int i = 0; i < 8; i++) if (raw & (1u << i)) out |= pe_of[i];
    return out;
}

HAL_API void seg7_raw(int pos, uint8_t segs)       /* 直接指定該位的亮段 */
{
    pos &= 3;
    hal_seg_raw[pos] = segs;
    hal_seg_pe[pos] = hal_seg_to_pe(segs);
}

HAL_API uint8_t hal_seg_char(char ch)
{
    switch (ch) {
    case '0': return 0x3F; case '1': return 0x06; case '2': return 0x5B; case '3': return 0x4F;
    case '4': return 0x66; case '5': return 0x6D; case '6': return 0x7D; case '7': return 0x07;
    case '8': return 0x7F; case '9': return 0x6F;
    case 'A': case 'a': return 0x77; case 'B': case 'b': return 0x7C;
    case 'C': return 0x39;           case 'c': return 0x58;
    case 'D': case 'd': return 0x5E; case 'E': case 'e': return 0x79;
    case 'F': case 'f': return 0x71; case 'H': return 0x76; case 'h': return 0x74;
    case 'L': case 'l': return 0x38; case 'P': case 'p': return 0x73;
    case 'U': case 'u': return 0x3E; case 'N': case 'n': return 0x54;
    case 'O': return 0x3F;           case 'o': return 0x5C;
    case 'R': case 'r': return 0x50; case 'S': case 's': return 0x6D;
    case '-': return 0x40; case '_': return 0x08; case '=': return 0x48;
    default:  return 0x00;                         /* 空白與不支援的字元 */
    }
}

HAL_API void seg7_clear(void) { for (int i = 0; i < 4; i++) seg7_raw(i, 0); }

HAL_API void seg7_digit(int pos, int digit)        /* 在 pos 位顯示 0~9，其他值 = 熄滅（不影響小數點）*/
{
    pos &= 3;
    uint8_t dp = hal_seg_raw[pos] & 0x80;
    seg7_raw(pos, (digit >= 0 && digit <= 9 ? hal_seg_char((char)('0' + digit)) : 0) | dp);
}

HAL_API void seg7_dp(int pos, int on)              /* 單獨開關某一位的小數點 */
{
    pos &= 3;
    seg7_raw(pos, on ? (hal_seg_raw[pos] | 0x80) : (hal_seg_raw[pos] & 0x7F));
}

HAL_API void seg7_show(int value)                  /* 顯示 0~9999（超出範圍顯示 ----），不補零 */
{
    if (value < 0 || value > 9999) { for (int i = 0; i < 4; i++) seg7_raw(i, 0x40); return; }
    for (int i = 0; i < 4; i++) {
        if (i > 0 && value == 0) seg7_raw(i, 0);
        else seg7_raw(i, hal_seg_char((char)('0' + value % 10)));
        value /= 10;
    }
}

HAL_API void seg7_show_zero(int value)             /* 顯示 0~9999，補零（例如 0042）*/
{
    if (value < 0) value = 0;
    if (value > 9999) value = 9999;
    for (int i = 0; i < 4; i++) { seg7_raw(i, hal_seg_char((char)('0' + value % 10))); value /= 10; }
}

HAL_API void seg7_hex(unsigned value)              /* 十六進位顯示 0x0000~0xFFFF */
{
    static const char hex[] = "0123456789ABCDEF";
    for (int i = 0; i < 4; i++) { seg7_raw(i, hal_seg_char(hex[value & 15])); value >>= 4; }
}

HAL_API void seg7_text(const char *s)              /* 最多 4 個字元由左到右；'.' 會接在前一個字元的小數點 */
{
    uint8_t out[4] = {0, 0, 0, 0};
    int n = 0;
    for (; *s && n < 4; s++) {
        if (*s == '.') { if (n > 0) out[n - 1] |= 0x80; continue; }
        out[n++] = hal_seg_char(*s);
    }
    for (int i = 0; i < 4; i++) seg7_raw(3 - i, out[i]);   /* 字串第 0 個字元在最左（pos 3）*/
}

HAL_API void seg7_show_fixed(int value, int decimals)   /* 例如 seg7_show_fixed(314, 2) 顯示 3.14 */
{
    seg7_show_zero(value);
    for (int i = 0; i < 4; i++) seg7_dp(i, i == decimals && decimals > 0);
}

/* @@HW:seg_scan */
static void hal_seg7_scan(void)                    /* 由 SysTick 中斷呼叫，使用者不要自己呼叫 */
{
    static uint8_t d;
    for (int i = 4; i < 8; i++) GPIO_PIN_DATA(2, i) = 0;       /* 先全部取消位選（單腳位寫入，不影響 LED）*/
    for (volatile int i = 0; i < 240; i++) __NOP();      /* 空白時間，讓位選電晶體完全截止 */
    PE->DOUT = (PE->DOUT & ~0xFFu) | (uint8_t)~hal_seg_pe[d];   /* PE 只有七段使用 */
    GPIO_PIN_DATA(2, 4 + d) = 1;
    d = (d + 1) & 3;
}
/* @@END */

/* ---------------------------------------------------------------------------
 * LCD 128x64 單色（UC1601，硬體 SPI3 9 位元；實機驗證可用）
 *   所有繪圖函式只改記憶體中的畫面，要呼叫 lcd_update() 才會真的顯示。
 *   文字格線：row 0~7（每列 8 像素高）、col 0~20（每字 6 像素寬）；字型只有大寫、數字與常用符號，
 *   小寫字母會自動轉成大寫。座標 x 0~127（往右）、y 0~63（往下）。
 * ------------------------------------------------------------------------- */
#define LCD_W 128
#define LCD_H 64
#define HAL_FONT_FIRST 0x20
#define HAL_FONT_LAST  0x5A
static const unsigned char hal_font5x7[][5] = {
    {0x00,0x00,0x00,0x00,0x00}, {0x00,0x00,0x5F,0x00,0x00}, {0x00,0x07,0x00,0x07,0x00}, {0x14,0x7F,0x14,0x7F,0x14},
    {0x24,0x2A,0x7F,0x2A,0x12}, {0x23,0x13,0x08,0x64,0x62}, {0x36,0x49,0x56,0x20,0x50}, {0x00,0x08,0x07,0x03,0x00},
    {0x00,0x1C,0x22,0x41,0x00}, {0x00,0x41,0x22,0x1C,0x00}, {0x2A,0x1C,0x7F,0x1C,0x2A}, {0x08,0x08,0x3E,0x08,0x08},
    {0x00,0x80,0x70,0x30,0x00}, {0x08,0x08,0x08,0x08,0x08}, {0x00,0x00,0x60,0x60,0x00}, {0x20,0x10,0x08,0x04,0x02},
    {0x3E,0x51,0x49,0x45,0x3E}, {0x00,0x42,0x7F,0x40,0x00}, {0x72,0x49,0x49,0x49,0x46}, {0x21,0x41,0x49,0x4D,0x33},
    {0x18,0x14,0x12,0x7F,0x10}, {0x27,0x45,0x45,0x45,0x39}, {0x3C,0x4A,0x49,0x49,0x31}, {0x41,0x21,0x11,0x09,0x07},
    {0x36,0x49,0x49,0x49,0x36}, {0x46,0x49,0x49,0x29,0x1E}, {0x00,0x00,0x14,0x00,0x00}, {0x00,0x40,0x34,0x00,0x00},
    {0x00,0x08,0x14,0x22,0x41}, {0x14,0x14,0x14,0x14,0x14}, {0x00,0x41,0x22,0x14,0x08}, {0x02,0x01,0x59,0x09,0x06},
    {0x3E,0x41,0x5D,0x59,0x4E},
    {0x7C,0x12,0x11,0x12,0x7C}, {0x7F,0x49,0x49,0x49,0x36}, {0x3E,0x41,0x41,0x41,0x22}, {0x7F,0x41,0x41,0x41,0x3E},
    {0x7F,0x49,0x49,0x49,0x41}, {0x7F,0x09,0x09,0x09,0x01}, {0x3E,0x41,0x41,0x51,0x73}, {0x7F,0x08,0x08,0x08,0x7F},
    {0x00,0x41,0x7F,0x41,0x00}, {0x20,0x40,0x41,0x3F,0x01}, {0x7F,0x08,0x14,0x22,0x41}, {0x7F,0x40,0x40,0x40,0x40},
    {0x7F,0x02,0x1C,0x02,0x7F}, {0x7F,0x04,0x08,0x10,0x7F}, {0x3E,0x41,0x41,0x41,0x3E}, {0x7F,0x09,0x09,0x09,0x06},
    {0x3E,0x41,0x51,0x21,0x5E}, {0x7F,0x09,0x19,0x29,0x46}, {0x26,0x49,0x49,0x49,0x32}, {0x03,0x01,0x7F,0x01,0x03},
    {0x3F,0x40,0x40,0x40,0x3F}, {0x1F,0x20,0x40,0x20,0x1F}, {0x3F,0x40,0x38,0x40,0x3F}, {0x63,0x14,0x08,0x14,0x63},
    {0x03,0x04,0x78,0x04,0x03}, {0x61,0x59,0x49,0x4D,0x43},
};

static uint8_t hal_fb[8][128];                     /* [頁][x]，bit0 = 該頁最上方像素 */

/* @@HW:lcd_hw */
static void hal_lcd_send9(uint16_t w)
{
    SPI_SET_SS0_LOW(SPI3);
    SPI_WRITE_TX0(SPI3, w);
    SPI_TRIGGER(SPI3);
    while (SPI_IS_BUSY(SPI3));
    SPI_SET_SS0_HIGH(SPI3);
}

static void hal_lcd_init(void)
{
    GPIO_SetMode(PD, BIT14, GPIO_PMD_OUTPUT);
    PD14 = 1;                                      /* 先關閉背光/電源 */
    SYS_UnlockReg();
    CLK_EnableModuleClock(SPI3_MODULE);
    CLK_SetModuleClock(SPI3_MODULE, CLK_CLKSEL1_SPI3_S_HCLK, MODULE_NoMsk);
    SYS->GPD_MFP |= SYS_GPD_MFP_PD8_SPI3_SS0 | SYS_GPD_MFP_PD9_SPI3_CLK |
                    SYS_GPD_MFP_PD10_SPI3_MISO0 | SYS_GPD_MFP_PD11_SPI3_MOSI0;
    SYS_LockReg();
    SPI_Open(SPI3, SPI_MASTER, SPI_MODE_0, 9, 4000000);
    SPI_DisableAutoSS(SPI3);
    SPI_SET_SS0_HIGH(SPI3);
    CLK_SysTickDelay(50000);
    hal_lcd_send9(0xEB); hal_lcd_send9(0x81); hal_lcd_send9(0xA0);
    hal_lcd_send9(0xC0); hal_lcd_send9(0xAF);
    CLK_SysTickDelay(40000);
    memset(hal_fb, 0, sizeof hal_fb);
    for (int p = 0; p < 8; p++) {
        hal_lcd_send9(0xB0 | p); hal_lcd_send9(0x10); hal_lcd_send9(0x02);
        for (int x = 0; x < 128; x++) hal_lcd_send9(0x100);
    }
    PD14 = 0;                                      /* 打開背光/電源 */
}

HAL_API void lcd_update_row(int row)               /* 只把第 row 列（0~7，每列 8 像素高）送到 LCD */
{
    row &= 7;
    hal_lcd_send9(0xB0 | row);
    hal_lcd_send9(0x10);
    hal_lcd_send9(0x02);                           /* 欄位偏移 2、左右鏡像：x 由 127 往 0 送 */
    for (int x = 127; x >= 0; x--) hal_lcd_send9(0x100 | hal_fb[row][x]);
}

HAL_API void lcd_update(void) { for (int r = 0; r < 8; r++) lcd_update_row(r); }
/* @@END */

HAL_API void lcd_clear(void) { memset(hal_fb, 0, sizeof hal_fb); }

HAL_API void lcd_clear_row(int row) { memset(hal_fb[row & 7], 0, 128); }   /* 清除第 row 列（0~7）*/

HAL_API void lcd_pixel(int x, int y, int on)
{
    if ((unsigned)x >= LCD_W || (unsigned)y >= LCD_H) { HAL_HOOK_CLIP(); return; }
    if (on) hal_fb[y >> 3][x] |= (uint8_t)(1u << (y & 7));
    else    hal_fb[y >> 3][x] &= (uint8_t)~(1u << (y & 7));
}

HAL_API void lcd_fill_rect(int x, int y, int w, int h, int on)
{
    for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) lcd_pixel(i, j, on);
}

HAL_API void lcd_rect(int x, int y, int w, int h)  /* 空心矩形外框 */
{
    for (int i = x; i < x + w; i++) { lcd_pixel(i, y, 1); lcd_pixel(i, y + h - 1, 1); }
    for (int j = y; j < y + h; j++) { lcd_pixel(x, j, 1); lcd_pixel(x + w - 1, j, 1); }
}

HAL_API void lcd_line(int x0, int y0, int x1, int y1)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;   /* dy 為負值 */
    int err = dx + dy;
    for (;;) {
        lcd_pixel(x0, y0, 1);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

HAL_API void lcd_circle(int cx, int cy, int r)     /* 空心圓 */
{
    int x = r, y = 0, err = 1 - r;
    while (x >= y) {
        lcd_pixel(cx + x, cy + y, 1); lcd_pixel(cx - x, cy + y, 1);
        lcd_pixel(cx + x, cy - y, 1); lcd_pixel(cx - x, cy - y, 1);
        lcd_pixel(cx + y, cy + x, 1); lcd_pixel(cx - y, cy + x, 1);
        lcd_pixel(cx + y, cy - x, 1); lcd_pixel(cx - y, cy - x, 1);
        y++;
        if (err < 0) err += 2 * y + 1; else { x--; err += 2 * (y - x) + 1; }
    }
}

HAL_API void lcd_text_px(int row, int x, const char *s)   /* 文字，x 為像素位置，其餘同 lcd_text */
{
    HAL_HOOK_TEXT(row, x, s);
    for (; *s && x < LCD_W - 5; s++, x += 6) {
        char ch = *s;
        if (ch >= 'a' && ch <= 'z') ch -= 32;
        if (ch < HAL_FONT_FIRST || ch > HAL_FONT_LAST) ch = '?';
        for (int i = 0; i < 5; i++) hal_fb[row & 7][x + i] = hal_font5x7[ch - HAL_FONT_FIRST][i];
        hal_fb[row & 7][x + 5] = 0;
    }
}

HAL_API void lcd_text(int row, int col, const char *s) { lcd_text_px(row, col * 6, s); }

HAL_API void lcd_printf(int row, int col, const char *fmt, ...)   /* 格式化輸出，單行最長 32 字元 */
{
    char buf[33];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    lcd_text(row, col, buf);
}

HAL_API void lcd_bitmap(int x, int y, int w, int h, const uint8_t *bits)
{   /* 點陣圖：由上到下、由左到右，每列補齊到整數位元組，MSB 在左，1 = 亮。可用 `nuc140 img` 產生 */
    int stride = (w + 7) / 8;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++)
            lcd_pixel(x + i, y + j, (bits[j * stride + (i >> 3)] >> (7 - (i & 7))) & 1);
}

/* ---------------------------------------------------------------------------
 * 初始化：呼叫一次即可（時脈 50MHz → LED → 按鍵 → LCD → 七段 → 1ms SysTick）
 * ------------------------------------------------------------------------- */
/* @@HW:init */
HAL_API void hal_init(void)
{
    SYS_UnlockReg();
    CLK->PWRCON |= CLK_PWRCON_XTL12M_EN_Msk;
    while (!(CLK->CLKSTATUS & CLK_CLKSTATUS_XTL12M_STB_Msk));
    CLK_SetCoreClock(50000000);
    SYS_LockReg();

    GPIO_SetMode(PC, BIT12 | BIT13 | BIT14 | BIT15, GPIO_PMD_OUTPUT);
    led_write(0);
    GPIO_SetMode(PA, 0x3F, GPIO_PMD_QUASI);
    PA->DOUT |= 0x3F;

    hal_lcd_init();                                /* 內部用 CLK_SysTickDelay，必須在 SysTick_Config 之前 */
    GPIO_SetMode(PE, 0xFF, GPIO_PMD_OUTPUT);
    GPIO_SetMode(PC, BIT4 | BIT5 | BIT6 | BIT7, GPIO_PMD_OUTPUT);
    PE->DOUT |= 0xFF;
    for (int i = 4; i < 8; i++) GPIO_PIN_DATA(2, i) = 0;
    seg7_clear();
    SysTick_Config(SystemCoreClock / 1000);
}
/* @@END */

#endif /* NUC140_HAL_H */
