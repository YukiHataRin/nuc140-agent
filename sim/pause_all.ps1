# Stop every AI / eval / simulation process so the PC is free (games). Safe to run anytime.
# 恢復：雙擊 恢復模擬.bat
$me = $PID
$root = Split-Path $PSScriptRoot -Parent
# 1. 先讓排程與佇列不要再排新工作
New-Item -ItemType File -Force (Join-Path $root 'eval\sop\fb_stop') | Out-Null
schtasks /Change /TN "NUC140 SOP tick" /DISABLE 2>&1 | Out-Null
# 2. 停掉所有相關程式
$procs = Get-CimInstance Win32_Process | Where-Object {
  $_.ProcessId -ne $me -and (
    $_.Name -in @('llama-server.exe','curl.exe','UV4.exe') -or
    ($_.Name -eq 'powershell.exe' -and $_.CommandLine -match 'Eval\.ps1|Ask2\.ps1|RunScheduled|Launcher|ModelAB|PrepareBlind|Queue|Night|agent\.ps1|\.running\.ps1|jobs_pending|tick\.ps1|NUC140_Offline_AI.*(?:StayAwake|Measure-CudaSettings)\.ps1') -or
    ($_.Name -match '^python' -and $_.CommandLine -match 'fb_bot\d*\.py|_check\.py|alex_points\.py') -or
    ($_.ExecutablePath -match '\\(bot_tmp|grade_tmp)\\') -or
    ($_.Name -match '^alex' ) -or
    ($_.Name -eq 'cmd.exe' -and $_.CommandLine -match 'run_model\.bat'))
}
foreach ($p in $procs) { Stop-Process -Id $p.ProcessId -Force -ErrorAction SilentlyContinue }
$log = Join-Path $PSScriptRoot 'pause_log.txt'
((Get-Date -Format 'MM-dd HH:mm:ss') + ' paused, stopped ' + $procs.Count + ' processes: ' + (($procs | ForEach-Object { $_.Name }) -join ',')) | Out-File -Append -Encoding utf8 $log
"paused $(Get-Date -Format o)" | Out-File -Append -Encoding utf8 (Join-Path $root 'eval\sop\progress.txt')
Write-Host ('已停止 ' + $procs.Count + ' 個 AI／模擬相關程式，排程也已暫停。可以開始玩遊戲了。')
Write-Host '玩完要恢復模擬：雙擊 NUC140_Offline_AI 資料夾裡的 恢復模擬.bat'
