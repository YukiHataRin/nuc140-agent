/* key_probe：找出按鍵矩陣的實際接線（Nu-LB-NUC140，HAL 預設假設 PA0~PA2 驅動、PA3~PA5 讀取）。
 *
 * 做法：PA0~PA5 全設為準雙向；逐一把每個腳位當「驅動腳」拉低，其餘腳位當輸入讀取。
 * 如果某顆按鍵接在腳位 a 與 b 之間，按下時「驅動 a 會讓 b 讀到 0」，反之亦然。
 * LCD 即時顯示目前偵測到的腳位配對（同一對只顯示一次，小腳位在前）。
 *
 * 這支程式只借用 nuc140_hal.h 的 LCD／七段顯示；按鍵偵測完全自己寫，不用 HAL 的 key_scan()。
 * 可貼進 Keil 單檔使用（連同 nuc140_hal.h 一起貼）。 */
#include "nuc140_hal.h"

#define NPIN 6
#define MAXPAIR 12

static void probe(uint8_t pair_lo[], uint8_t pair_hi[], int *count, uint8_t *idle_low)
{
    *count = 0;
    *idle_low = 0;
    for (int d = 0; d < NPIN; d++) {
        PA->DOUT |= 0x3Fu;                         /* 全部放開（準雙向輸出 1 = 上拉）*/
        PA->DOUT &= ~(1u << d);                    /* 只把第 d 腳拉低 */
        for (volatile int i = 0; i < 400; i++) __NOP();
        uint32_t in = PA->PIN & 0x3Fu;
        for (int p = 0; p < NPIN; p++) {
            if (p == d || (in & (1u << p))) continue;    /* 只看「被拉低」的其他腳 */
            if (p > d && *count < MAXPAIR) {            /* 同一對只記一次：驅動 d 看到 p（p > d）*/
                pair_lo[*count] = (uint8_t)d;
                pair_hi[*count] = (uint8_t)p;
                (*count)++;
            }
        }
    }
    PA->DOUT |= 0x3Fu;
    /* 沒人按鍵時，所有腳位都放開應該全是 1；若有腳位讀到 0，代表外部有下拉或短路 */
    for (volatile int i = 0; i < 400; i++) __NOP();
    *idle_low = (uint8_t)(~PA->PIN & 0x3Fu);
}

int main(void)
{
    uint8_t lo[MAXPAIR], hi[MAXPAIR], idle_low;
    int count, last_sig = -1;

    hal_init();
    GPIO_SetMode(PA, 0x3F, GPIO_PMD_QUASI);
    PA->DOUT |= 0x3Fu;

    lcd_clear();
    lcd_text(0, 0, "KEY PROBE  PA0-PA5");
    lcd_text(1, 0, "PRESS KEYS ONE BY ONE");
    lcd_update();

    for (;;) {
        probe(lo, hi, &count, &idle_low);

        /* 簽章：只有結果變了才重畫，避免閃爍與拖慢掃描 */
        int sig = count * 4096 + idle_low;
        for (int i = 0; i < count; i++) sig = sig * 31 + lo[i] * 8 + hi[i];
        if (sig == last_sig) continue;
        last_sig = sig;

        lcd_fill_rect(0, 16, LCD_W, 48, 0);
        if (idle_low) {
            lcd_printf(2, 0, "IDLE LOW PINS:%02X", idle_low);   /* 沒按鍵就有腳位是 0：外部下拉／短路 */
        } else if (count == 0) {
            lcd_text(2, 0, "NO KEY");
        } else {
            for (int i = 0; i < count && i < 4; i++)
                lcd_printf(2 + i, 0, "PA%d - PA%d", lo[i], hi[i]);
            if (count > 4) lcd_printf(6, 0, "+%d MORE", count - 4);
        }
        lcd_printf(7, 0, "PIN=%02X", (unsigned)(PA->PIN & 0x3Fu));
        lcd_update();
        seg7_show(count);
    }
}
