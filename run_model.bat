@echo off
setlocal
set "PSModulePath="
set "NUC140_SCRIPT=Serve.ps1"
set "NUC140_AI_PATH=%~dp0ai"
rem Detect policy before running a script, so ordinary answer errors do not trigger a retry.
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "if ((Get-ExecutionPolicy) -eq 'Bypass') {exit 0}; exit 1"
if errorlevel 1 goto text
if not "%~1"=="" if /I not "%~1"=="-Model" goto named_file
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%NUC140_AI_PATH%\%NUC140_SCRIPT%" %*
exit /b %errorlevel%
:named_file
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%NUC140_AI_PATH%\%NUC140_SCRIPT%" -Model %*
exit /b %errorlevel%
:text
set "NUC140_TEXT_LAUNCH=1"
if not "%~1"=="" if /I not "%~1"=="-Model" goto named_text
set "NUC140_SCRIPT_ARGS=%*"
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command ". ([ScriptBlock]::Create((Get-Content -LiteralPath (Join-Path $env:NUC140_AI_PATH 'Text-Loader.ps1') -Raw -Encoding UTF8))); Invoke-ExamText"
exit /b %errorlevel%
:named_text
set "NUC140_SCRIPT_ARGS=-Model %*"
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command ". ([ScriptBlock]::Create((Get-Content -LiteralPath (Join-Path $env:NUC140_AI_PATH 'Text-Loader.ps1') -Raw -Encoding UTF8))); Invoke-ExamText"
exit /b %errorlevel%
