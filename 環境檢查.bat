@echo off
setlocal
set "PSModulePath="
set "NUC140_SCRIPT=Check-Environment.ps1"
set "NUC140_AI_PATH=%~dp0ai"
rem Detect policy before running a script, so ordinary answer errors do not trigger a retry.
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "if ((Get-ExecutionPolicy) -eq 'Bypass') {exit 0}; exit 1"
if errorlevel 1 goto text
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%NUC140_AI_PATH%\%NUC140_SCRIPT%" %*
goto end
:text
set "NUC140_TEXT_LAUNCH=1"
set "NUC140_SCRIPT_ARGS=%*"
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command ". ([ScriptBlock]::Create((Get-Content -LiteralPath (Join-Path $env:NUC140_AI_PATH 'Text-Loader.ps1') -Raw -Encoding UTF8))); Invoke-ExamText"
goto end

:end
pause
