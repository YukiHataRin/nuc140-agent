# 實機探針

HAL（`src/nuc140_agent/data/nuc140_hal.h`）裡有兩個假設還沒在實機驗證：

| 假設 | HAL 巨集 | 預設值 |
|---|---|---|
| LED 極性（亮在低電位還是高電位） | `HAL_LED_ACTIVE_LOW` | `1`（低電位亮） |
| 3x3 按鍵矩陣接線 | `HAL_KEY_SENSE_SHIFT` 與 `key_scan()` | PA0~PA2 驅動、PA3~PA5 讀取 |

板子接回來之後，用這兩支診斷程式一次確認。做法跟專案裡 `diag/` 一樣：不相信手冊，讓板子自己說。
兩支都只借用 `nuc140_hal.h` 的 LCD 與七段顯示，被測的東西（LED 腳位、按鍵腳位）自己用 BSP API 操作，
所以不會被 HAL 的假設影響。

## 怎麼編譯燒錄

兩種方式擇一：

- **Keil**：新建專案（或開 BSP 範例專案），把 `nuc140_hal.h` 和探針的內容貼成單一 `main.c`
  （或兩個檔案放同一個資料夾），加入 BSP 的 `gpio.c sys.c clk.c spi.c`。
- **Makefile**（沿用專案的遠端流程）：把探針複製成 `src/main.c`、`nuc140_hal.h` 放同一個 `src/`，
  Makefile 用 `src/nuc140_agent/data/Makefile`，在有 `arm-none-eabi-gcc` 與 BSP 的機器上 `make flash`。

## led_probe：LED 極性

依序對 LED0~LED3（PC12~PC15）各做兩個階段，每階段 2 秒：

- 階段 A：只有該顆輸出 0，其餘三顆輸出 1。
- 階段 B：只有該顆輸出 1，其餘三顆輸出 0。

LCD 會寫「LED n = PCxx」「OUTPUT NOW: 0 或 1」，七段顯示 `L<n>=<輸出值>`。

**怎麼判讀**：看實體 LED，亮起的那一刻 LCD 上寫的 OUTPUT NOW 是多少。

| 看到 | 代表 | 要做什麼 |
|---|---|---|
| 亮的時候 OUTPUT NOW = 0（其餘三顆暗） | 低電位亮 | HAL 預設就對，不用改 |
| 亮的時候 OUTPUT NOW = 1（其餘三顆暗） | 高電位亮 | 在 `#include "nuc140_hal.h"` 之前加 `#define HAL_LED_ACTIVE_LOW 0`，或直接改 HAL 預設值 |
| 四顆 LED 的 PC 編號和實體位置順序不同 | 腳位順序不同 | 記下對應，改 `led_write()`／`led_set()` 的位元對應 |
| 都不亮 | 腳位或供電不對 | 回頭查手冊與電路圖，探針的 PC12~PC15 假設要重新確認 |

## key_probe：按鍵矩陣接線

PA0~PA5 全設為準雙向。程式逐一把每個腳位當「驅動腳」拉低，其餘腳位當輸入讀取；
如果某顆按鍵接在腳位 a 與 b 之間，按下時會讀到「a 被拉低時 b 也是 0」。
LCD 即時列出偵測到的腳位配對（同一對只列一次，小腳位在前），底下一行是原始 `PA->PIN` 值，
七段顯示目前偵測到幾對。

**怎麼用**：一次只按一個鍵，記下每個鍵出現的配對（例如 `PA1 - PA4`），放開後應回到 `NO KEY`。

**怎麼判讀**：

| 看到 | 代表 | 要做什麼 |
|---|---|---|
| 每個鍵都是「PA0~PA2 其中一個 - PA3~PA5 其中一個」，9 個鍵共 9 種組合 | 符合 HAL 假設 | 不用改，只要確認 key 編號順序（見下） |
| 配對裡腳位範圍不同（例如 PA3~PA5 當驅動、PA0~PA2 讀取） | 驅動／讀取方向相反 | 把 `key_scan()` 的驅動腳與讀取腳對調（`HAL_KEY_SENSE_SHIFT` 改 `0`，驅動位移改成 3） |
| 出現 `IDLE LOW PINS:xx` | 沒按鍵就有腳位是 0：外部下拉、短路或腳位被別的功能佔用 | 記下是哪些腳位，查手冊；那些腳位不能當按鍵腳 |
| 按鍵根本沒反應（一直 `NO KEY`） | 按鍵不在 PA0~PA5 | 查手冊，換腳位範圍，必要時改探針的 `NPIN` 與遮罩 |
| 一個鍵出現兩對以上 | 按鍵矩陣有二極體或你同時按了多個鍵 | 一次只按一個，仍然多對就代表接線不是單純矩陣 |

**key 編號**：HAL 的編號是 `列 * 3 + 欄 + 1`（欄 = 驅動腳 0~2，列 = 讀取腳 0~2）。
按每個實體鍵，把「實體位置 → 腳位配對」整理成表，再對照 HAL 的編號公式；如果實體排列和編號不是你想要的
（例如想要 1 2 3 在最上排），在 `key_scan()` 最後的 `result = r * 3 + c + 1` 改成對應公式。

## 實測完回填

1. 把結果寫進 `src/nuc140_agent/data/nuc140_hal.h`：
   - LED：`HAL_LED_ACTIVE_LOW` 的預設值（以及必要時的 `led_write` 位元對應）。
   - 按鍵：`HAL_KEY_SENSE_SHIFT`、`key_scan()` 的驅動／讀取腳與編號公式。
2. 把檔案頭註解「尚未在實機驗證」那一段改成已驗證。
3. 更新 `src/nuc140_agent/data/api.md` 裡按鍵與 LED 的說明（key 編號對應的實體位置），因為這份文件會直接餵給模型。
4. 重新確認範例還能編過：`uv run nuc140 check src/nuc140_agent/data/examples/key_counter.c`。
