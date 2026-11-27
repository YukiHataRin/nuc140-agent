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

- Keil/**/*.uvprojx
- 課程原始範例找不到獨立命名的 pwm_rgb .c/.h；已收錄各 Lab 白名單內的程式。

## 資料檔排除

- agent/Ask2.ps1（personal identifier）
- agent/rules.txt（personal identifier）
- course/lab4/D1481815微處理機實習結報_Lab4.pdf（personal identifier）
- course/lab5/D1481815微處理機實習結報_Lab5.pdf（personal identifier）
- course/lab6/D1481815微處理機實習結報_Lab6.pdf（personal identifier）
- course/lab7/D1481815微處理機實習結報_Lab7.pdf（personal identifier）
- course/lab8/D1481815***_Lab8.pdf（personal identifier）
- course/lab8/D1481815微處理機實習簡報_Lab8.pptx（personal identifier）
- course/lab8/D1481815微處理機實習簡報_Lab8_圖表版.pptx（personal identifier）
- course/lab8/D1481815微處理機實習簡報_Lab8_手冊圖解版.pptx（personal identifier）
- course/lab9/D1481815微處理機實習簡報_Lab9.pptx（personal identifier）
- course/第一次上機考_2026/手打練習/01_A1237/D1481815_***/main.c（personal identifier）
- docs/LCD版面工具.html（personal identifier）
- docs/題目txt攻略.html（personal identifier）
- library/assets/my_name.h（personal identifier）
