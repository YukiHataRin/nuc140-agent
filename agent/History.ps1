# 版本紀錄：每次換掉 Keil\answer.c 之前存一份到 Keil\history\（檔名有時間和來源）
function Get-HistoryDir { $d = Join-Path $script:KeilDir 'history'; if (-not (Test-Path -LiteralPath $d)) { New-Item -ItemType Directory -Force -Path $d | Out-Null }; return $d }
function Save-History([string]$Code, [string]$Tag) {
    if (-not $Code -or -not $Code.Trim()) { return $null }
    $dir = Get-HistoryDir
    $last = Get-ChildItem -LiteralPath $dir -Filter '*.c' | Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if ($last -and ((Read-Utf8 $last.FullName) -replace "`r`n", "`n") -eq ($Code -replace "`r`n", "`n")) { return $last.FullName }   # 跟上一份一樣就不重複存
    $p = Join-Path $dir ((Get-Date -Format 'MMdd_HHmmss') + '_' + ($Tag -replace '[^\w-]', '') + '.c')
    Write-Utf8 $p $Code
    return $p
}
function Get-HistoryList { $dir = Get-HistoryDir; return @(Get-ChildItem -LiteralPath $dir -Filter '*.c' | Sort-Object LastWriteTime -Descending) }
