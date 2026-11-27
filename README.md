# nuc140-agent

Nu-LB-NUC140（NUC140VE3CN）的單檔程式碼產生工具：用**本機 CPU 小模型**把一句需求變成可以直接貼進
Keil 的 `main.c`，並用 `arm-none-eabi-gcc` 先編譯確認能過。

核心想法：模型不寫驅動。會踩坑的硬體細節（時脈、LCD 的 SPI、七段掃描）都收在已實機驗證過的
`nuc140_hal.h`，模型只負責用 HAL 的函式（LED、按鍵、七段、LCD 文字／繪圖／圖片）寫應用邏輯。
設計取捨見 [docs/design.md](docs/design.md)。

## 使用流程

```
nuc140 gen "按鍵 1 加一、按鍵 2 減一，數字顯示在七段顯示器" --out out
        ↓ 模型寫程式 → 自動合併 HAL → 編譯 → 失敗就把錯誤回饋給模型重寫
out/app.c    使用者程式（只有邏輯）
out/main.c   合併 HAL 後的單檔 ← 整份貼進 Keil 專案的 main.c，Build、Download
```

Keil 專案需要加入 BSP 的 `gpio.c`、`sys.c`、`clk.c`、`spi.c`（HAL 用到這四個驅動）。

不想用模型也可以手寫：寫 `app.c`（`#include "nuc140_hal.h"`、`int main(void)`、先呼叫 `hal_init()`），
再 `nuc140 bundle app.c -o main.c`。`nuc140 examples` 有可以直接參考的範例。

## 安裝

```bash
uv sync
uv run nuc140 doctor     # 檢查編譯工具、BSP、ssh、推論伺服器
```

Python 環境用 uv 管理（專案內 `.venv`）。需要 Python 3.11 以上，目前固定用 3.12。

## 指令一覽

| 指令 | 用途 |
|---|---|
| `nuc140 hal` | 印出 HAL 函式參考（也是餵給模型的文件） |
| `nuc140 bundle APP.c [-o main.c]` | 把 HAL 與使用者程式合併成單檔 `main.c` |
| `nuc140 check FILE.c [--remote HOST] [--bundled]` | 編譯檢查；`--bundled` 表示 FILE 已經是合併後的單檔 |
| `nuc140 gen TASK [--out DIR] [--server URL] [--engine PATH --model GGUF] [--remote HOST] [--rounds N] [--no-check] [--temperature F] [--task-file FILE]` | 用本機模型產生程式並自動編譯修正 |
| `nuc140 img IMAGE [--width W] [--height H] [--threshold N] [--invert] [--name NAME] [-o FILE]` | 圖片轉 LCD 點陣圖 C 陣列，搭配 `lcd_bitmap()` |
| `nuc140 examples [NAME]` | 列出或顯示範例程式 |
| `nuc140 doctor` | 檢查環境設定 |

## 設定

**編譯檢查後端**（擇一）：

- 遠端：`--remote HOST` 或環境變數 `NUC140_REMOTE=HOST`。該主機要能 ssh 連線，且有 `arm-none-eabi-gcc` 與 BSP
  （預設在 `~/nuc140/NUC100BSP`）。
- 本機：安裝 `arm-none-eabi-gcc`，並設定環境變數 `NUC140_BSP` 指向 NUC100BSP（OpenNuvoton/NUC100BSP）資料夾。

**推論引擎與模型**：

- 引擎是 llama.cpp 官方釋出的預編譯 `llama-server`（Windows 是 `llama-server.exe`），模型是 GGUF 檔。
- 慣例上放在專案旁的 `engine/` 與 `models/` 資料夾（兩個資料夾都已加入 `.gitignore`，不會進版控）。
- **目前 CLI 不會自動掃描這兩個資料夾**，要用 `--engine engine/llama-server --model models/xxx.gguf` 指定；
  伺服器沒開時會自動啟動，結束時關閉。也可以自己先啟動伺服器，再用 `--server URL`（預設 `http://127.0.0.1:8080`）連。
- 模型檔動輒 1~5GB，放在隨身碟時要用 exFAT（FAT32 單檔上限 4GB）。

## HAL 驗證狀態

| 項目 | 狀態 |
|---|---|
| 七段顯示器（段選、位選、掃描） | 已在實機驗證 |
| LCD（UC1601、硬體 SPI3 9 位元、欄位偏移與鏡像、50MHz 時脈與 SPI 4MHz） | 已在實機驗證 |
| LED 極性（預設低電位亮） | **未實測** |
| 3x3 按鍵矩陣（預設 PA0~PA2 驅動、PA3~PA5 讀取、編號 1~9） | **未實測** |

未實測的兩項，板子接回來之後用 [tools/](tools/README.md) 裡的 `led_probe.c`、`key_probe.c` 確認，
並依結果回填 HAL。

## 打包成 exe

PyInstaller **只能在對應的作業系統上打包**：要 Windows 的 `nuc140.exe` 就得在 Windows 上跑
`scripts/build_exe.ps1`；在 Mac 上跑 `scripts/build_exe.sh` 只會得到 Mac 版執行檔，不是 Windows exe。

```powershell
# Windows PowerShell
.\scripts\build_exe.ps1
```

```bash
# macOS / Linux
./scripts/build_exe.sh
```

產出在 `dist/nuc140`（Windows 為 `dist\nuc140.exe`）。要隨身碟點開即用，同一層資料夾這樣放：

```
nuc140.exe
engine/llama-server.exe     （llama.cpp 官方預編譯版，另行下載）
models/*.gguf
```

## 已知限制

- Keil MDK 只有 Windows 版，目標使用者多半在 Windows；Keil 本身要自行安裝與授權，無法隨隨身碟分發。
- `arm-none-eabi-gcc` 只是 Keil 編譯器的代理驗證。純 C99 加 CMSIS 差異很小，但不保證完全一致。
- **編譯過不代表硬體行為正確**：腳位衝突、時序、邏輯錯誤都編得過。
- 小模型會編造函式名稱，靠 HAL 文件、範例與編譯迴圈壓低但不會歸零。
- HAL 只涵蓋 LED、按鍵、七段顯示器、LCD；其他周邊（ADC、PWM、UART…）要先人工驗證再加進 HAL。
