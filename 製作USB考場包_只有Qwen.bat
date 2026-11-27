@echo off
setlocal
rem 製作考場 USB：只複製考試需要的檔案（約 17 GB，只放 Qwen，給容量不夠的隨身碟）到 隨身碟:\NUC140_Offline_AI
set "SRC=%~dp0."
set /p DRV=請輸入隨身碟代號（例如 E）然後按 Enter: 
if "%DRV%"=="" goto end
set "DEST=%DRV%:\NUC140_Offline_AI"
powershell -NoProfile -Command "$v=Get-Volume -DriveLetter '%DRV%' -ErrorAction SilentlyContinue; if($v){'檔案系統: '+$v.FileSystem+'   剩餘空間 GB: '+[math]::Round($v.SizeRemaining/1GB,1); if($v.FileSystem -eq 'FAT32'){'!!! FAT32 放不下 17GB 的模型，請先把隨身碟格式化成 exFAT（先備份裡面的檔案）'; exit 2}} else {'找不到這個磁碟'; exit 3}"
if errorlevel 2 goto end
echo 開始複製到 %DEST% ，大約 3~10 分鐘...
robocopy "%SRC%" "%DEST%" "00_複製到桌面.bat" "01_Run_Primary.bat" "run_model.bat" "04_AI寫程式.bat" "考場主選單.bat" "05_題目轉文字.bat" "開啟Keil專案.bat" "環境檢查.bat" "00_考場步驟.html" "SOP_考場操作手冊.html" "對話手冊.html" "考場手冊.html" "Bitmap工具.html" "bitmap.js" "頁面.css" "備用_網頁對話.html" "備用_系統提示_v2.txt" "備用_系統提示_next.txt" "備用_逐項提問.txt" "測試題_小方塊計時.txt" "題目.txt" "考場測速.bat" "考場測試清單.html" "測試題_小方塊計時.txt" /R:1 /W:1 /NJH /NDL
robocopy "%SRC%\bin" "%DEST%\bin" /E /R:1 /W:1 /NJH /NDL /NFL
robocopy "%SRC%\ai" "%DEST%\ai" /E /R:1 /W:1 /NJH /NDL /NFL /XF exam_runtime.json
robocopy "%SRC%\tools\tcc" "%DEST%\tools\tcc" /E /R:1 /W:1 /NJH /NDL /NFL
robocopy "%SRC%\Keil" "%DEST%\Keil" /E /R:1 /W:1 /NJH /NDL /NFL /XD build Objects Listings
robocopy "%SRC%\models" "%DEST%\models" qwen36.gguf /R:1 /W:1 /NJH /NDL
if errorlevel 8 (echo 複製有錯誤，請看上面的訊息) else (echo 全部完成，隨身碟準備好了。)
:end
pause
