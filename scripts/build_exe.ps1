# 用 PyInstaller 打包成單一執行檔：dist\nuc140.exe
# 注意：只能打出「目前這個作業系統」的版本，所以要 Windows 的 exe 就必須在 Windows 上執行這支腳本。
# 打包後要放在同一層的東西：engine\llama-server.exe（llama.cpp 預編譯版）、models\*.gguf
$ErrorActionPreference = "Stop"
Set-Location (Join-Path $PSScriptRoot "..")

# paths.py 打包後找的是 sys._MEIPASS\nuc140_agent\data，所以 --add-data 的目的地要是 nuc140_agent/data
# （Windows 的 --add-data 分隔符號是分號）
uv run pyinstaller --noconfirm --clean --onefile --name nuc140 `
  --add-data "src/nuc140_agent/data;nuc140_agent/data" `
  --paths src `
  --collect-submodules nuc140_agent `
  scripts/_entry.py
if ($LASTEXITCODE -ne 0) { throw "PyInstaller 失敗" }

Write-Host "==> 自我檢查"
& .\dist\nuc140.exe hal | Select-Object -First 5
if ($LASTEXITCODE -ne 0) { throw "dist\nuc140.exe hal 失敗" }
& .\dist\nuc140.exe examples
Write-Host "==> 完成：dist\nuc140.exe（記得和 engine\、models\ 放同一層）"
