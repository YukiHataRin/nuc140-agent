# 任務：把 NUC140 離線 AI 上機考工具整理成一個乾淨的分支，推到 GitHub 給學長看

## 目標
- 把我（Dennis）到目前為止做的東西整理好，推到 https://github.com/YukiHataRin/nuc140-agent 的**新分支**，讓學長看得懂我做了什麼。
- 分支名稱：`dennis/nuc140-offline-exam-agent`（已經有同名分支就加日期 `-1127`）。
- **不要動 main，不要 force push，不要開 PR**（我之後自己決定）。

## 一定要先遵守的規則
1. **原始資料夾只讀不改**：`C:\Users\Denni\Desktop\微處理機\NUC140_Offline_AI\` 正在跑模擬，裡面任何檔案都不能修改、移動或刪除；不要在裡面 `git init`，也不要結束任何 powershell／python／llama-server／Keil 程序。
2. 在別的地方工作：把 repo clone 到 `C:\Users\Denni\Desktop\nuc140-agent-export\`，從 main 開新分支，用「白名單」把檔案**複製**進去。不要把整個資料夾整包複製。
3. **先確認 repo 是公開還是私人**（`gh repo view YukiHataRin/nuc140-agent --json visibility`，或看 GitHub 網頁）：
   - **私人**：可以放下面「課堂資料」那一區。
   - **公開，或查不到**：課堂資料（助教的考題、Lab 講義、助教範例程式、學校的開發板手冊／BSP）**全部不要放**，只放我自己寫的程式、文件和模擬數據，然後在最後的回報裡寫明你略過了哪些。
4. **大檔與二進位一律不放**：`*.gguf`（模型，12～18GB）、`bin\`、`bin_cuda\`、`*.exe`、`*.dll`、`*.zip`、`*.rar`、`*.tgz`、`*.pptx` 以外的 Office 暫存檔、Keil 的 `build\`、`Objects\`、`Listings\`、`*.axf`、`*.hex`、`*.o`、`__pycache__`、`*.bak*`、`live_backup_*`、`grade_tmp\`、`bot_tmp\`、`server.out`、`server.err`、`console*.txt`。單一檔案超過 5MB 先停下來列給我看。整個分支希望在 100MB 以內。
5. **秘密與個資**：放之前先搜 `token`、`api_key`、`password`、`sk-`、`ghp_`、`hf_`、`Authorization`、`.env`。有就不要放，並告訴我在哪個檔案。
6. **第三方的東西不放**：`參考資料\朋友_*`（朋友的架構文件）、`02_歷屆考題與參考資料\同學原始參考資料\`、`NUC140_USB_Exam_XuYiZhan\`（同學的）、`給Gemini_NUC140資料包.zip`。
7. 只用 `git add` 白名單裡的路徑，不要 `git add -A`。先建 `.gitignore`（把第 4 點列進去）。

## 要放進分支的內容（白名單；路徑相對於 `微處理機\NUC140_Offline_AI\`，除非另外寫）

### A. 架構與流程（`ai\`）→ 放到 `agent/`
- `ai\*.ps1`（不含 `*.bak*`）：主要是 `Ask2.ps1`（逐階段出題給模型）、`AiCore.ps1`（元件提示 Get-ComponentHints、確定性規則 Test-CodeRules、Keil 編譯 Invoke-KeilBuild、模型伺服器 Start-ModelServer）、`DesignFirst.ps1`、`Feedback.ps1`、`Fix.ps1`、`Patch.ps1`、`Retrieve.ps1`、`QuestionCheck.ps1`、`Convert-Question.ps1`、`School-Test.ps1`、`Serve.ps1`、`SimCheck.ps1`、`Menu.ps1` 等。
- `ai\rules*.txt`、`ai\examples_next\`、`ai\example.c`、`ai\dev_*.json`、`ai\viewer_template.html`。
- 根目錄的入口：`考場主選單.bat`、`04_AI寫程式.bat`、`01_Run_Primary.bat`、`02_Run_Backup.bat`、`run_model.bat`、`05_題目轉文字.bat`、`考場測速.bat`、`製作USB考場包.bat`、`製作USB考場包_只有Qwen.bat`、`環境檢查.bat`、`恢復模擬.bat`、`暫停AI.bat`。`.bat` 是 cp950（Big5）編碼，**保持原本的位元組，不要轉碼**；在 `.gitattributes` 設 `*.bat -text`。

### B. 我們的函式庫（考試時 AI 只能呼叫它）→ `library/`
- `Keil\v2\next\`：`exam.h`、`exam_core.c`、`exam_hw_nuc140.c`、`sim\exam_hw_sim.c`（PC 模擬器的硬體層），不含 `*.bak*`。
- `Keil\v2\` 根目錄的同名檔（舊一版，放 `library/v2_prev/`）。
- Keil 專案骨架：`Keil\` 裡的 `.uvprojx`、`main.c`、`MCU_init.h`、`Library\`（BSP 標頭；**repo 公開時不放**）、`Keil\tests\board_selftest_e3.c`、`Keil\tests\rgb_pwm_test.c`、`Keil\v2\board_check.c`。
- 提前寫好的模組／範例：`Keil\examples\`、`Keil\core\`、`Keil\board\`、`Keil\assets\`（只放 `.c/.h/.txt/.md`，圖片小於 1MB 才放）。

### C. 模擬器與驗收程式 → `sim/`
- `eval\comp_run\tools\`：`simlib3.py`、`simlib.py`、`exam3a_check.py` ～ `exam3m_check.py`、`alex_check.py`、`alex_points.py`、`exam_timeline.py`（不含 `*.bak*`、`*_v1/v2/v3.py`）。
- `eval\sop\fb_bot3.py`（模擬考生：每做完一個階段就跑驗收、只描述現象的回饋）。
- `eval\sop\tick.ps1`、`eval\sop\jobs_pending\fb_night.ps1`、`eval\sop\jobs_pending\fb_E3*_q1.ps1`（只放一個當範例，`fb_E3K_q1.ps1`）、`eval\sop\jobs_pending\deploy_fix14.ps1`。
- `_agent\pause_all.ps1`、`_agent\resume_all.ps1`。

### D. 模擬題與數據 → `eval/`
- 第三次上機考模擬題：`eval\exam3\questions\*.txt`（A～M 共 13 題，不含 `.bak*`）、`eval\exam3\ref\*_ref.c`（參考解）、`eval\exam3\codex\`（Codex 出的助教板互聯題 K/L/M：題目、驗收規格、參考解）。
- 第二次上機考模擬：`eval\sop\exam2_A.txt`、`exam2_B.txt`、`exam2_C.txt`。
- 成績數據：`eval\sop\fb_summary.txt`、`eval\sop\queue.txt`、`eval\sop\grades_reference.txt`、`eval\comp_run\結果.md`、`eval\模型比較.md`、`eval\cpu_speed_report.md`、`eval\病因統計_批次1.md`、`eval\exam2_retest\REPORT.md`、`eval\exam2_retest\CPU快取實測_Claude.md`、`eval\patch_test\AB結果.md`、`eval\REPORT_*.md`、`eval\SECTION23_HOLDOUT.md`、`eval\model_ab_scores.json`、`eval\section21_scores.json`。
- 每一輪模擬（`eval\sop\fb_exam3*_q*`、`fb_exam3*_r*` 資料夾）**只挑這幾個小檔**，放到 `eval/runs/<資料夾名>/`：`out\final.c`、`bot_log.txt`、`finished.txt`、`feedback\*.txt`。**不要**複製資料夾裡的 `ai\`、`Keil\`、`tools\`、`models\`、`server\`（那些是快照，很大）。
- `eval\sop\progress.txt` 只放最後 300 行（存成 `eval/progress_tail.txt`）。

### E. 文件與給人看的頁面 → `docs/`
- `SOP_考場操作手冊.html`、`00_先看這個_工具索引.html`、`00_考場步驟.html`、`考場手冊.html`、`考場測試清單.html`、`考場風險預想.html`、`題目txt攻略.html`、`對話手冊.html`、`LCD版面工具.html`、`Bitmap工具.html`、`bitmap.js`、`頁面.css`、`00_開始.md`、`20題對照.md`。
- `交接給Codex.md`、`給Codex的出題Prompt.md`、`給Codex的修改Prompt_助教板互聯.md`、本檔 `給Codex的推送Prompt_GitHub.md`。
- 上一層 `微處理機\Claude outputs\` 裡的 `.md`、`.html`。
- 第二次上機考我的作答：`微處理機\第二次上機考_亞歷山大_完整版\answer_亞歷山大_完整版.c`、`說明.txt`。

### F. 課堂資料（**只有私人 repo 才放**）→ `course/`
- 第一次正式上機考：`微處理機\02_歷屆考題與參考資料\第一次上機考_2026\`（題目、`第一次上機考2026.pptx`、`2026_exam1_sample`；`手打練習` 只放 `.c/.h/.txt`）。
- 第二次正式上機考：`微處理機\02_歷屆考題與參考資料\第二次上機考_模考01\考卷\`，以及第二次上機考題目原文（在 `微處理機\` 底下找檔名有「第二次上機考」的題目檔，找不到就列給我）。
- 課程 Lab：`微處理機\01_課程原始資料\lab1` ～ `lab9`：只放題目／講義（`.pptx`、`.pdf`、`.txt`、`.md`）和 `.c/.h`；不放 `KEIL` 建置檔，也不放 `.docx` 結報（那是我的作業，含學號）。
- 助教的工具：`pwm_rgb` 相關 `.c/.h`（在 `01_課程原始資料` 或 `NUC140_Offline_AI` 底下搜 `pwm_rgb`）。
- 開發板手冊、`Nu-LB-NUC140_BSP...`：**不要放**（太大，網路上就有），在 README 寫來源即可。

## 要你新寫的檔案
1. **`README.md`（繁體中文，給學長看）**，內容依序：
   - **一句話**：考場斷網、只能帶一支 32GB USB，用本地大型語言模型在 i7-14700／32GB RAM／沒有獨顯的電腦上，把助教的題目逐階段寫成 NUC140（Nu-LB-NUC140）可編譯、可上板的 C 程式。
   - **架構圖**（用 Mermaid）：題目.txt → 題目轉換／檢查 → Ask2 逐階段 → Get-ComponentHints（關鍵字對應函式庫用法）→ 本地模型（llama.cpp，純 CPU）→ Test-CodeRules（確定性規則）→ Keil 編譯 → 修正迴圈 → 上板；旁邊另一條：PC 模擬器＋驗收程式＋模擬考生回饋（只描述現象）→ 每晚佇列自動跑模擬題。
   - **為什麼這樣設計**：小模型不擅長底層暫存器 → 自己寫一層 `exam.h` 函式庫（app_init／app_key／app_pb15／app_tick／app_draw 框架，LCD、七段、LED、Keypad 消抖、計時與暫停、PWM 音效、RGB PWM、ADC、UART 封包、I2C EEPROM），讓模型只寫遊戲邏輯；逐階段比一次寫完穩；確定性規則抓模型常犯的錯；用模擬器自動驗收才能大量跑題。
   - **模型**：主力 Qwen3.6-35B-A3B、備援 gpt-oss-20b（從 `eval\comp_run\結果.md`、`eval\模型比較.md` 摘要分數與 CPU 時間）。
   - **模擬成績表**：從 `eval\sop\fb_summary.txt` 整理每題每次的分數與分鐘數，並說明哪些題是 holdout、哪些分數在驗收修正後重評過（看 `結果.md`）。
   - **目前限制**：高難度題 CPU 時間偏長、哪些題還沒滿分（照 `結果.md` 寫，**不要美化**）。
   - **資料夾導覽**與「怎麼在自己電腦跑模擬器」（需要 python3＋gcc 或 MSYS2 ucrt64；`python simlib3` 的驗收用法：`python sim/exam3k_check.py eval/exam3/ref/exam3k_relay_ref.c`）。
   - 課堂資料若沒放，寫一句「課堂資料因 repo 公開未放入」。
2. `docs/FILES.md`：分支裡每個資料夾放了什麼、原本在哪個路徑。

## 最後檢查與推送
1. 試跑一個驗收：`python sim\exam3k_check.py eval\exam3\ref\exam3k_relay_ref.c`（Windows 用 `C:\msys64\ucrt64\bin\python.exe`，PATH 前面加 `C:\msys64\ucrt64\bin`）。跑不起來就在 README 註明，不要硬改程式。
2. `git status`、`git diff --cached --stat` 確認只有白名單裡的檔案；`git count-objects -vH` 看大小。
3. commit 訊息：`NUC140 offline exam agent: library, pipeline, simulator, mock exams and results (2026-11-27)`。
4. `git push -u origin <分支名>`。沒有推送權限或要登入就停下來告訴我，**不要改用別的帳號或 token**。

## 做完回報給我
- 分支網址、commit hash、總大小。
- repo 是公開還是私人，以及因此略過了哪些課堂資料。
- 你排除的大檔、疑似秘密、找不到的檔案清單。
