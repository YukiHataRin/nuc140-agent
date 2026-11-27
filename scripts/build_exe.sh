#!/usr/bin/env bash
# 用 PyInstaller 打包成單一執行檔：dist/nuc140
# 注意：只能打出「目前這個作業系統」的版本。Windows 的 exe 要在 Windows 上跑 build_exe.ps1。
# 打包後要放在同一層的東西：engine/llama-server（llama.cpp 預編譯版）、models/*.gguf
set -euo pipefail
cd "$(dirname "$0")/.."

# paths.py 打包後找的是 sys._MEIPASS/nuc140_agent/data，所以 --add-data 的目的地要是 nuc140_agent/data
uv run pyinstaller --noconfirm --clean --onefile --name nuc140 \
  --add-data "src/nuc140_agent/data:nuc140_agent/data" \
  --paths src \
  --collect-submodules nuc140_agent \
  scripts/_entry.py

echo "==> 自我檢查"
./dist/nuc140 hal | head -5
./dist/nuc140 examples
echo "==> 完成：dist/nuc140（記得和 engine/、models/ 放同一層）"
