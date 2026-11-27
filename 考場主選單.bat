@echo off
setlocal
rem NUC140 exam menu: AI from question / AI fix existing code / edit in Keil / build+flash / history
set "PSModulePath="
set "NUC140_SCRIPT=Menu.ps1"
set "NUC140_FIXED_EXAM_PROFILE=1"
set "NUC140_AI_PATH=%~dp0ai"
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "if ((Get-ExecutionPolicy) -eq 'Bypass') {exit 0}; exit 1"
if errorlevel 1 goto text
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%NUC140_AI_PATH%\%NUC140_SCRIPT%" %*
goto end
:text
set "NUC140_TEXT_LAUNCH=1"
set "NUC140_SCRIPT_ARGS=%*"
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command ". ([ScriptBlock]::Create((Get-Content -LiteralPath (Join-Path $env:NUC140_AI_PATH 'Text-Loader.ps1') -Raw -Encoding UTF8))); Invoke-ExamText"
:end
pause
