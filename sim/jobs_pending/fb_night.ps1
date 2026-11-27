# 【常駐佇列】依 eval\sop\queue.txt 由上往下跑（每輪開始前重新讀檔，可以隨時加新的一行；已經跑過的會自動跳過）。
#  佇列空了就等 10 分鐘再看。11/27 起不再定時停止或自動暫停（要停就按 暫停AI.bat 或放 fb_stop）。
$sop = Join-Path (Split-Path (Split-Path $PSScriptRoot)) 'eval\sop'
if (-not (Test-Path (Join-Path $sop 'fb_bot3.py'))) { $sop = Split-Path $PSScriptRoot }
$live = Split-Path $sop | Split-Path
$prog = Join-Path $sop 'progress.txt'
$qf = Join-Path $sop 'queue.txt'
"fb_queue start $(Get-Date -Format o)" | Out-File -Append -Encoding utf8 $prog
$tried = @{}
while ($true) {
    if (Test-Path (Join-Path $sop 'fb_stop')) { "fb_queue: fb_stop" | Out-File -Append -Encoding utf8 $prog; break }
    $next = $null
    if (Test-Path $qf) {
        foreach ($l in Get-Content $qf -Encoding UTF8) {
            $n = $l.Trim(); if (-not $n -or $n.StartsWith('#') -or $tried.ContainsKey($n)) { continue }
            $job = Join-Path $sop "jobs_pending\$n.ps1"; if (-not (Test-Path $job)) { continue }
            $m = [regex]::Match([IO.File]::ReadAllText($job, [Text.Encoding]::UTF8), "\`$name = '([^']+)'")
            if ($m.Success -and (Test-Path (Join-Path $sop $m.Groups[1].Value))) { $tried[$n] = 1; continue }
            $next = $n; break
        }
    }
    if (-not $next) { Start-Sleep -Seconds 600; continue }
    $tried[$next] = 1
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $sop "jobs_pending\$next.ps1") *> (Join-Path $sop "$next.job.out")
}
"fb_queue end $(Get-Date -Format o)" | Out-File -Append -Encoding utf8 $prog
