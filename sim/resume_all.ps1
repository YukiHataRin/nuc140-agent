# 恢復回饋模擬：沒跑完的那一輪改名保留，已完成的不重跑，從下一輪接著跑。
$root = Split-Path $PSScriptRoot -Parent
$sop = Join-Path $root 'eval\sop'
$jobs = Join-Path $PSScriptRoot 'jobs'
Remove-Item -LiteralPath (Join-Path $sop 'fb_stop') -Force -ErrorAction SilentlyContinue
$stamp = Get-Date -Format 'MMdd_HHmm'
# 1. 沒有 finished.txt 的回饋模擬資料夾 = 被中斷的那一輪：改名，讓它重跑
Get-ChildItem -LiteralPath $sop -Directory -Filter 'fb_exam*' | Where-Object { $_.Name -notmatch '_interrupted_' -and -not (Test-Path (Join-Path $_.FullName 'finished.txt')) } | ForEach-Object {
  Rename-Item -LiteralPath $_.FullName -NewName ($_.Name + '_interrupted_' + $stamp)
  Write-Host ('中斷的那一輪改名保留：' + $_.Name + '_interrupted_' + $stamp)
}
# 2. 被停掉的工作標成已結束，避免排程以為還在跑
Get-ChildItem -LiteralPath $jobs -Filter '*.running.ps1' | ForEach-Object {
  $done = $_.FullName -replace '\.running\.ps1$', '.done'
  if (-not (Test-Path $done)) { "stopped by pause $stamp" | Out-File -Encoding utf8 $done }
}
# 3. 重新排入 fb_all（已完成的會自動跳過）；fb_redo 交給排程依 plan.txt 排
$next = if (Test-Path (Join-Path $sop 'jobs_pending\fb_night.ps1')) { 'fb_night' } else { 'fb_all' }
Copy-Item -LiteralPath (Join-Path $sop ('jobs_pending\' + $next + '.ps1')) -Destination (Join-Path $jobs ($next + '_' + $stamp + '.ps1')) -Force
# 4. 開排程、開 agent
schtasks /Change /TN "NUC140 SOP tick" /ENABLE 2>&1 | Out-Null
$agent = Get-CimInstance Win32_Process | Where-Object { $_.Name -eq 'powershell.exe' -and $_.CommandLine -match 'agent\.ps1' }
if (-not $agent) { Start-Process powershell.exe -ArgumentList @('-NoProfile','-ExecutionPolicy','Bypass','-File',('"' + (Join-Path $PSScriptRoot 'agent.ps1') + '"')) }
"resumed $(Get-Date -Format o)" | Out-File -Append -Encoding utf8 (Join-Path $sop 'progress.txt')
Write-Host '模擬已恢復：會跳出一個 agent 視窗（不要關），排程也已重新開啟。'
