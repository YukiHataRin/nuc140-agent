# NUC140 離線 AI 上機考工具

考場斷網、只能帶一支 32 GB USB。我用本地大型語言模型，在 i7-14700、32 GB RAM、沒有獨顯的電腦上，把助教題目逐階段轉成能用 Keil 編譯並可上板驗收的 Nu-LB-NUC140 C 程式。

## 架構

~~~mermaid
flowchart TD
  Q[題目.txt] --> V[題目轉換與檢查]
  V --> A[Ask2 逐階段產生]
  A --> H[Get-ComponentHints 關鍵字提示]
  H --> L[llama.cpp 本地模型 純 CPU]
  L --> R[Test-CodeRules 確定性規則]
  R --> K[Keil 編譯]
  R -->|規則失敗| F[修正迴圈]
  K -->|編譯失敗| F
  F --> L
  K -->|通過| B[燒錄上板]
  K --> S[PC 模擬器與驗收程式]
  S --> U[模擬考生回饋 只描述現象]
  U --> F
  N[每晚自動模擬佇列] --> Q
~~~

## 設計

- 函式庫封裝硬體操作，讓模型可專注在題目邏輯。入口為 app_init、app_key、app_pb15、app_tick、app_draw，涵蓋 LCD、七段、LED、Keypad 消抖、計時與暫停、PWM 音效、RGB PWM、ADC、UART 封包和 I2C EEPROM。
- 逐階段生成讓使用者能保存和回退到已驗收版本。確定性規則先抓計時器誤用等已知錯誤，編譯失敗再回饋模型。
- PC 模擬器重播按鍵、旋鈕和 UART，驗收程式讀取畫面與周邊輸出。模擬考生把觀察到的失敗寫成文字回饋，讓整批練習可重複跑。

## 模型與成績

目前規劃以 **Qwen3.6-35B-A3B** 為主、**gpt-oss-20b** 為備援。原專案 Ask2 腳本預設仍是 gpt-oss，Qwen 由 -Model qwen36 明確選用。匯出依個資條件排除了含識別資訊的入口腳本和規則檔。家用開發機 CPU 短測（16 threads）生成約 14.3 / 18.3 tok/s，學校另有 7.6～7.8 tok/s 的歷史回報。舊版四題開發集是 Qwen3-Coder 43.75 與 GPT-OSS 67.50，該 Qwen 型號與現行模型不同。

以下表格逐輪保留 fb_summary 的原始分鐘與分數。q 代表 Qwen，r 代表 gpt-oss；以該輪配置為準。A～H 作為回歸題，I/J 為較高難度測試，K/L/M 是固定 UART 的保留題。驗收修正後，K q1 40 → 70，M q1 60 → 80，G r1 80 → 100；原始紀錄仍100%保留。L q1 為 65。重評原因與考場 CPU 估時見 [模擬結果](eval/comp_run/結果.md) 與 [CPU 記錄](eval/cpu_speed_report.md)。

| 執行 | 原始分數 | 模擬分鐘 |
|---|---:|---:|
| fb_exam2_A_r1 | 30/90 | 111.7 |
| fb_exam2_C_r1 | 0/90 | 300.3 |
| fb_exam2_A_r1b | 50/90 | 119.1 |
| fb_exam2_B_r1b | 70/90 | 124.7 |
| fb_exam2_C_r1 | 55/90 | 105.5 |
| fb_exam2_A_r2 | 15/90 | 118.9 |
| fb_exam2_B_r2 | 60/90 | 150.2 |
| fb_exam2_C_r2 | 55/90 | 117.3 |
| fb_exam2_A_r3 | 55/90 | 71.7 |
| fb_exam2_B_r3 | 85/90 | 125.4 |
| fb_exam2_C_r3 | 65/90 | 67.4 |
| fb_exam2_BL_r1 | 70/90 | 104.4 |
| fb_exam2_CL_r1 | 35/90 | 75.3 |
| fb_exam2_BL_r2 | 90/90 | 78.2 |
| fb_exam2_CL_r2 | 55/90 | 147 |
| fb_exam2_BL_r3 | 60/90 | 150.3 |
| fb_exam2_CL_r3 | 70/90 | 30.6 |
| fb_exam3a_r1 | 100/100 | 64.6 |
| fb_exam3b_r1 | 95/100 | 89.4 |
| fb_exam3c_r1 | 95/100 | 75.9 |
| fb_exam3a_r2 | 80/100 | 114.4 |
| fb_exam3b_r2 | 95/100 | 93.2 |
| fb_exam3a_r3 | 80/100 | 60.3 |
| fb_exam3b_r3 | 20/100 | 134.7 |
| fb_exam3c_r3 | 100/100 | 39.6 |
| fb_exam3d_r1 | 100/100 | 48.2 |
| fb_exam3a_r5 | 75/100 | 150.4 |
| fb_exam3d_r2 | 100/100 | 104.4 |
| fb_exam3e_r1b | 15/100 | 150.3 |
| fb_exam3e_r3 | 15/100 | 150.4 |
| fb_exam3c_r4 | 75/100 | 95 |
| fb_exam3d_r3 | 60/100 | 140.3 |
| fb_exam3e_r4 | 15/100 | 150.2 |
| fb_exam3d_r4 | 20/100 | 150.4 |
| fb_exam3e_r5 | 100/100 | 68.5 |
| fb_exam3d_r5 | 20/100 | 150.2 |
| fb_exam3b_r5 | 100/100 | 80 |
| fb_exam3e_r6 | 80/100 | 150.2 |
| fb_exam3d_r6 | 40/100 | 150.2 |
| fb_exam3c_r5 | 80/100 | 137.5 |
| fb_exam3d_r7 | 60/100 | 150.3 |
| fb_exam3d_r8 | 100/100 | 114.5 |
| fb_exam3a_r6 | 100/100 | 104.1 |
| fb_exam3d_r9 | 80/100 | 113.7 |
| fb_exam3d_q1 | 100/100 | 22.9 |
| fb_exam3e_q1 | 65/100 | 67.1 |
| fb_exam3b_q1 | 100/100 | 27 |
| fb_exam3e_r8 | 80/100 | 52.5 |
| fb_exam3d_r10 | 100/100 | 45.4 |
| fb_exam3d_q2 | 100/100 | 23 |
| fb_exam3e_q2 | 80/100 | 49.4 |
| fb_exam3e_r9 | 100/100 | 39.5 |
| fb_exam3e_q3 | 25/100 | 87.1 |
| fb_exam3b_r6 | 95/100 | 59.5 |
| fb_exam3a_q1 | 100/100 | 31.5 |
| fb_exam3f_r1 | 100/100 | 33.7 |
| fb_exam3f_q1 | 100/100 | 20.3 |
| fb_exam3c_q1 | 100/100 | 25.5 |
| fb_exam3c_r6 | 95/100 | 76 |
| fb_exam3d_q3 | 80/100 | 25.8 |
| fb_exam3e_q4 | 100/100 | 21.4 |
| fb_exam3g_q1 | 100/100 | 24.4 |
| fb_exam3e_r10 | 100/100 | 97.5 |
| fb_exam3g_r1 | 80/100 | 47.9 |
| fb_exam3e_q5 | 100/100 | 21.6 |
| fb_exam3h_q1 | 100/100 | 41.8 |
| fb_exam3f_q2 | 100/100 | 24.4 |
| fb_exam3g_q2 | 85/100 | 27.9 |
| fb_exam3a_q2 | 100/100 | 55.7 |
| fb_exam3b_q2 | 100/100 | 23.1 |
| fb_exam3c_q2 | 100/100 | 28.4 |
| fb_exam3i_q1 | 55/100 | 82.1 |
| fb_exam3i_r1 | 50/100 | 139.7 |
| fb_exam3i_q2 | 55/100 | 86.6 |
| fb_exam3j_q1 | 80/100 | 40.9 |
| fb_exam3k_q1 | 40/100 | 77.4 |
| fb_exam3l_q1 | 65/100 | 110.9 |
| fb_exam3m_q1 | 60/100 | 60.6 |
| fb_exam3j_r1 | 70/100 | 99 |

## 目前限制

I 的 Qwen 兩輪都是 55、gpt-oss 為 50，J 為 80。K 仍有交貨逾時、晚到 ACK 和音效問題，L 有提示燈與 EEPROM 位址問題，M 呼吸燈起點有誤。高難度題含修正的考場 CPU 估算約 148～258 分鐘，與家用模擬實耗口徑不同。PC 模擬和 Keil 建置各自有覆蓋範圍，實板的雙板連線、顯示閃爍與最終手感仍須實測。

## 資料夾與重跑

- [agent](agent) 是 PowerShell 提問、修正與檢索。
- [library](library) 是 C 函式庫、新舊版本與課程 BSP 標頭／來源。
- [sim](sim) 是模擬器驗收、回饋與排程。
- [eval](eval) 是模擬題、參考解、逐輪紀錄與分數。
- [docs](docs) 是文件和操作頁面。[檔案來源表](docs/FILES.md) 記錄原位置。
- [course](course) 是私人 repo 的課堂素材。第二次上機考投影片用 Git LFS，下載需有 repo 存取權限及 Git LFS。開發板手冊與完整 BSP 發行包可從 [Nuvoton 官方網站](https://www.nuvoton.com/) 取得。

在 Windows 使用 Python 3、GCC 或 MSYS2 UCRT64。從 repo 根目錄執行：

~~~powershell
$env:Path = 'C:\msys64\ucrt64\bin;' + $env:Path
& 'C:\msys64\ucrt64\bin\python.exe' sim/exam3k_check.py eval/exam3/ref/exam3k_relay_ref.c
~~~

`sim/simlib3.py` 會自動辨認這個 repo 的資料夾配置（`library/`、`eval/exam3/`），上面的指令在匯出版可以直接跑，參考解應得 100/100（Linux 只要 `python3` 和 `gcc`）。
