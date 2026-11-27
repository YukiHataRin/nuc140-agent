# 檔案來源

本表中的原位置以 NUC140_Offline_AI 為基準。課堂資料來自上一層課程工作區。

| 匯出路徑 | 原位置 |
|---|---|
| 根目錄批次檔 | 白名單指定的啟動與操作 .bat，保留原始 bytes |
| agent | ai |
| library | Keil/v2/next、Keil/v2 舊版、Keil 專案骨架與模組，BSP 在 library/Library |
| sim | eval/comp_run/tools、eval/sop、_agent 指定腳本 |
| eval/exam3 | eval/exam3/questions、ref、codex |
| eval/runs | eval/sop 每輪的 final.c、bot_log.txt、finished.txt、feedback |
| eval/sop | 第二次上機考模擬題與資料摘要 |
| eval/progress_tail.txt | eval/sop/progress.txt 最後 300 行 |
| docs | 根目錄操作文件、上一層 Claude outputs 與第二次上機考亞歷山大完整版 |
| course | 上一層 Lab1～9、第一次上機考及第二次模考考卷、助教範例 |
| course/第二次上機考/第二次上機考2026.pptx | eval/exam2_retest/考場實際紀錄/第二次上機考2026.pptx（Git LFS） |

## 白名單中未找到的路徑

- 課程原始範例找不到獨立命名的 pwm_rgb .c/.h；已收錄各 Lab 白名單內的程式。

## 資料檔排除

- course/lab4/[學號已遮蔽]微處理機實習結報_Lab4.pdf（personal identifier）
- course/lab5/[學號已遮蔽]微處理機實習結報_Lab5.pdf（personal identifier）
- course/lab6/[學號已遮蔽]微處理機實習結報_Lab6.pdf（personal identifier）
- course/lab7/[學號已遮蔽]微處理機實習結報_Lab7.pdf（personal identifier）
- course/lab8/[學號已遮蔽]***_Lab8.pdf（personal identifier）
- course/lab8/[學號已遮蔽]微處理機實習簡報_Lab8.pptx（personal identifier）
- course/lab8/[學號已遮蔽]微處理機實習簡報_Lab8_圖表版.pptx（personal identifier）
- course/lab8/[學號已遮蔽]微處理機實習簡報_Lab8_手冊圖解版.pptx（personal identifier）
- course/lab9/[學號已遮蔽]微處理機實習簡報_Lab9.pptx（personal identifier）
- course/第一次上機考_2026/手打練習/01_A1237/[學號已遮蔽]_***/main.c（personal identifier）
- library/assets/my_name.h（personal identifier）

## 11/27 補上

- `agent/Ask2.ps1`、`agent/rules.txt`、`docs/LCD版面工具.html`、`docs/題目txt攻略.html`：姓名改成「王小明」、學號改成 D0000000 後放入（考題常要求在 LCD 顯示姓名學號，所以規則裡有這段）。
- `library/`：補上 `exam_hw.h`、`exam_font5x7.h`、`exam_config.h`、`hwtest.c`、`sim/sim_rand.h`、`sim/sim_font8x16.h`（少了這些 Keil 和模擬器都編不過），`exam.h`／`agent/AiCore.ps1` 更新到 fix14。
- Keil 專案是 `.uvproj`（不是 .uvprojx）：`library/project/KEIL/OfflineExam.uvproj`。
- `sim/simlib3.py` 加上匯出版資料夾配置的判斷，驗收可直接在 repo 跑。
