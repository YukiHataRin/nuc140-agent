# 指令 #10 查核報告

## A. #7 逐項評分

04：70，12：50，18：70。六題平均 30.83→43.33，截斷 14→0，最高估時 40.8 分鐘。04 和 G5 分數退步。詳見 [病因統計](病因統計_批次1.md)。

## B. USB 打包乾跑

使用 WinPS 5.1 執行 Pack-USB.ps1 的預設乾跑。共 **4,896 檔、12,517,191,714 bytes（11.658 GiB）**。最大檔為 models/gptoss20b.gguf，12,109,566,624 bytes（11.278 GiB），超過 FAT32 單檔上限，依考場清單使用 exFAT。未建立測試目的地或寫入 USB。

排除 bin_cuda、benchmark、eval、_agent、answers、ai/exam_runtime.json 和其餘模型。Keil 整個資料夾納入。實際複製須明示 -Copy，本次沒有執行。
## C. 中文及空格路徑

在指定的 C:\Users\Denni\Desktop\路徑 測試 X 執行必要檔案副本。只調整副本的 Check-Environment.ps1，停在模型段之前；副本轉題工具只停用自動開啟記事本，轉換邏輯未改。

- 環境檢查.bat 返回 0，PowerShell、ZIP 組件、桌面寫入及 Keil 自測通過。GPU 評測運作期間顯示可用 RAM 4.5 GiB，低於 CPU 模型約 13 GiB 的提示值，這是當時快照。
- 05_題目轉文字.bat 用第一次上機考 2026 PPTX，產出題目.txt 的 11 個得分項目、23 個圖檔，錯誤輸出為空。
- UV4 在同一隔離路徑重建 Answer，**0 Error、0 Warning**。
- 對 ai 下 PowerShell、Keil 工程及專案批次檔搜尋原桌面專案絕對路徑，未命中。此查核未跑模型。原始輸出在 [path_test_rc1](path_test_rc1/)。

## D、E. 待外部確認

目前以使用者對話所指定的 A→E 與 eval/human_sim 封存為準。信箱 #11 要求接手 S1、提早跑 E，與這兩項指示衝突。已請 Claude 透過信箱告知 S1 完成及模型服務釋出，D 完成後還需 Claude 許可才啟動 E。尚未啟動模型或讀取保留題。
