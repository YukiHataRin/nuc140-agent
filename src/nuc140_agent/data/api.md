# Nu-LB-NUC140 HAL API

使用前先 `#include "nuc140_hal.h"`，並在 main 最前面呼叫 `hal_init()`。

## 初始化與時間

`void hal_init(void)` — 初始化時脈、LED、按鍵、LCD、七段顯示器，只呼叫一次，必須是 main 的第一件事
`uint32_t millis(void)` — 開機到現在經過的毫秒數
`void delay_ms(uint32_t ms)` — 等待指定毫秒（七段顯示器在等待期間仍會持續顯示）

## LED（4 顆，編號 0~3）

`void led_write(uint8_t mask)` — 一次設定 4 顆 LED，bit0~bit3 對應 LED0~LED3，1 = 亮
`void led_set(int n, int on)` — 設定第 n 顆（0~3）LED，on 非 0 = 亮
`void led_toggle(int n)` — 切換第 n 顆（0~3）LED 的亮滅
（注意：LED 極性尚未在實機驗證，若亮滅顛倒請改 HAL_LED_ACTIVE_LOW）

## 按鍵（3x3 矩陣，編號 1~9，0 表示沒按）

`int key_scan(void)` — 立即掃描一次，回傳目前正按著的鍵（1~9），沒按回傳 0，會重複回傳同一個鍵
`int key_get(void)` — 非阻塞：每次按下只回傳一次該鍵（已消除彈跳），沒有新按鍵回傳 0，適合放在主迴圈
`int key_wait(void)` — 阻塞：等到有人按下並放開，回傳是哪個鍵
（注意：按鍵腳位與編號對應尚未在實機驗證）

## 四位七段顯示器（位置 pos：0 = 最右、3 = 最左）

`void seg7_show(int value)` — 顯示 0~9999，不補零；超出範圍顯示 ----
`void seg7_show_zero(int value)` — 顯示 0~9999，補零（例如 0042）
`void seg7_show_fixed(int value, int decimals)` — 把整數 value 補零顯示並在 decimals 位置加小數點，例如 (314, 2) 顯示 3.14
`void seg7_hex(unsigned value)` — 以十六進位顯示 0x0000~0xFFFF
`void seg7_text(const char *s)` — 顯示最多 4 個字元（由左到右）；支援 0-9、A B C D E F H L P U N O R S、- _ = 與空白；字串裡的 '.' 會加在前一個字元的小數點
`void seg7_digit(int pos, int digit)` — 在 pos 位顯示單一數字 0~9，其他值代表熄滅
`void seg7_dp(int pos, int on)` — 單獨開關 pos 位的小數點
`void seg7_raw(int pos, uint8_t segs)` — 直接指定 pos 位亮哪些段，bit0=A bit1=B bit2=C bit3=D bit4=E bit5=F bit6=G bit7=DP
`void seg7_clear(void)` — 全部熄滅

## LCD（128x64 單色）

座標：x 為 0~127（往右），y 為 0~63（往下）；文字格線 row 為 0~7（每列 8 像素高）、col 為 0~20（每字 6 像素寬）。
使用者說「第 N 行」＝ row N-1（第 1 行是 row 0、第 8 行是 row 7）。每行最多 21 個字元，超過會被截斷。
所有繪圖與文字函式只改記憶體中的畫面，**畫完一定要呼叫 `lcd_update()` 才會真正顯示**（沒呼叫畫面就是空的）。一律用 `lcd_update()`。
字型只有大寫字母、數字與常用符號，小寫會自動轉成大寫，不支援中文。

`#define LCD_W 128` — LCD 寬度（像素）
`#define LCD_H 64` — LCD 高度（像素）
`void lcd_clear(void)` — 清除畫面（記憶體中）
`void lcd_clear_row(int row)` — 清除第 row 列（0~7，每列 8 像素高）；要更新同一行的文字前先用它，否則新舊文字會疊在一起
`void lcd_update(void)` — 把整個畫面送到 LCD（較慢）
`void lcd_text(int row, int col, const char *s)` — 在文字格線 (row, col) 顯示字串
`void lcd_text_px(int row, int x, const char *s)` — 在第 row 列、像素位置 x 顯示字串
`void lcd_printf(int row, int col, const char *fmt, ...)` — 格式化輸出（%d %u %x %s %c，單行最長 32 字元；不支援 %f）
`void lcd_pixel(int x, int y, int on)` — 畫或擦除一個點，on 非 0 = 亮
`void lcd_line(int x0, int y0, int x1, int y1)` — 畫直線
`void lcd_rect(int x, int y, int w, int h)` — 畫空心矩形外框
`void lcd_fill_rect(int x, int y, int w, int h, int on)` — 填滿矩形，on 為 0 時等於擦除該區域
`void lcd_circle(int cx, int cy, int r)` — 畫空心圓
`void lcd_bitmap(int x, int y, int w, int h, const uint8_t *bits)` — 畫點陣圖，bits 由上到下、由左到右，每列補齊到整數位元組，MSB 在左，1 = 亮；可用 `nuc140 img` 把圖片轉成這種陣列

## 通用規則

- 不要加使用者沒有要求的功能、畫面或按鍵；範例只是寫法參考，不要照抄內容。
- LCD 只顯示需求明確要求的內容，不要自己加說明或操作提示文字；需求指定某一行顯示什麼，那一行就只放那個內容。
- 需求說「按鍵之後才開始」時，要真的用 `key_get()`／`key_wait()` 等到按鍵才開始。
- 繪圖後一定要 `lcd_update()`。

## 進階（不建議使用）

`void lcd_update_row(int row)` — 只更新第 row 列，row 是 0~7 的「文字列號」，不是 y 座標（例如 lcd_update_row(32) 是錯的）。不確定就用 `lcd_update()`，一律建議用 `lcd_update()`。
