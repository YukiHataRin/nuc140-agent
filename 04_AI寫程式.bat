@echo off
setlocal
set "PSModulePath="
set "NUC140_SCRIPT=Ask2.ps1"
set "NUC140_FIXED_EXAM_PROFILE=1"
set "NUC140_AI_PATH=%~dp0ai"
set "START=1"
set /p START=Start item (Enter = 1; crash/restart: type the item to resume): 
rem Detect policy before running a script, so ordinary answer errors do not trigger a retry.
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "if ((Get-ExecutionPolicy) -eq 'Bypass') {exit 0}; exit 1"
if errorlevel 1 goto text
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%NUC140_AI_PATH%\%NUC140_SCRIPT%" -StartItem %START% %*
goto end
:text
set "NUC140_TEXT_LAUNCH=1"
set "NUC140_SCRIPT_ARGS=-StartItem %START% %*"
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command ". ([ScriptBlock]::Create((Get-Content -LiteralPath (Join-Path $env:NUC140_AI_PATH 'Text-Loader.ps1') -Raw -Encoding UTF8))); Invoke-ExamText"
goto end

:end
pause
