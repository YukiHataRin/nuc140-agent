@echo off
setlocal
rem Drag a PPTX (or TXT copied from PDF) onto this file.
set "NUC140_Q=%~1"
set "NUC140_ROOT=%~dp0."
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "& ([ScriptBlock]::Create((Get-Content -LiteralPath (Join-Path $env:NUC140_ROOT 'ai\Convert-Question.ps1') -Raw -Encoding UTF8)))"
pause
