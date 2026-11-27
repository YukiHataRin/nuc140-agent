$ErrorActionPreference = 'Stop'
# 11/27 Dennis：模擬不要再排程自動暫停（要暫停自己按暫停AI.bat），看到舊的 12:30 自動暫停排程就刪掉
try { schtasks /Query /TN "NUC140 pause 1230" 2>$null | Out-Null; if ($LASTEXITCODE -eq 0) { schtasks /Delete /TN "NUC140 pause 1230" /F 2>&1 | Out-Null; "tick: removed scheduled pause 1230 $(Get-Date -Format o)" | Out-File -Append -Encoding utf8 (Join-Path $PSScriptRoot 'progress.txt') } } catch { }
# 11/25 看門狗：驗收程式（exam3*_check.py）跑超過 20 分鐘就是卡住了（會擋住整個佇列），直接結束它
try {
    Get-CimInstance Win32_Process -Filter "Name='python.exe'" | Where-Object { $_.CommandLine -match '_check\.py' -and $_.CreationDate -lt (Get-Date).AddMinutes(-20) } | ForEach-Object {
        Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue
        ("watchdog killed stuck checker pid=$($_.ProcessId) $(Get-Date -Format o) : " + $_.CommandLine) | Out-File -Append -Encoding utf8 (Join-Path $PSScriptRoot 'progress.txt')
    }
    # 一輪已經寫了 finished.txt 超過 20 分鐘卻還沒有 "done"：收尾卡住（llama-server／驗收／模擬器沒結束），把它們關掉讓佇列繼續
    $pl = @(Get-Content -LiteralPath (Join-Path $PSScriptRoot 'progress.txt') -Encoding UTF8 -Tail 40)
    $lastRun = ($pl | Where-Object { $_ -match '^run (fb_\S+) ' } | Select-Object -Last 1)
    if ($lastRun -match '^run (fb_\S+) ') {
        $rn = $Matches[1]; $fin = Join-Path $PSScriptRoot "$rn\finished.txt"
        if (-not ($pl | Where-Object { $_ -match "^done $rn " }) -and (Test-Path $fin) -and (Get-Item $fin).LastWriteTime -lt (Get-Date).AddMinutes(-20)) {
            Get-Process llama-server -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
            Get-CimInstance Win32_Process | Where-Object { ($_.Name -eq 'python.exe' -and $_.CommandLine -match '_check\.py|fb_bot') -or $_.ExecutablePath -match '\\(grade_tmp|bot_tmp)\\' } | ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
            "watchdog: $rn finished but not done for 20+ min, killed llama-server/checker/sim $(Get-Date -Format o)" | Out-File -Append -Encoding utf8 (Join-Path $PSScriptRoot 'progress.txt')
        }
    }
} catch { }

$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$jobs = Join-Path $root '_agent\jobs'
$status = Join-Path $PSScriptRoot 'status.md'
$plan = Join-Path $PSScriptRoot 'plan.txt'
$done = Join-Path $PSScriptRoot 'plan_done.txt'
$python = 'C:\msys64\ucrt64\bin\python.exe'
$env:PYTHONUTF8 = '1'
$env:PYTHONDONTWRITEBYTECODE = '1'
[Console]::OutputEncoding = [Text.Encoding]::UTF8
$notes = New-Object 'System.Collections.Generic.List[string]'
$mutex = New-Object Threading.Mutex($false, 'Local\NUC140-SOP-tick')
$locked = $false
function Get-RunningJobs {
    Get-ChildItem -LiteralPath $jobs -File -Filter '*.running.ps1' | Where-Object {
        $jobId = $_.Name -replace '\.running\.ps1$', ''
        -not (Test-Path -LiteralPath (Join-Path $jobs ($jobId + '.done')))
    }
}
function Get-RunState {
    $progress = Join-Path $PSScriptRoot 'progress.txt'
    $last = if (Test-Path -LiteralPath $progress) { Get-Content -LiteralPath $progress -Encoding UTF8 -Tail 1 }
    $active = if ($last -match '^run\s+([\w-]+)\s') { $Matches[1] }
    [pscustomobject]@{ File=$progress; Last=$last; Active=$active; Jobs=@(Get-RunningJobs) }
}
function Invoke-Grade([string]$name) {
    $state = Get-RunState
    if ($name -eq $state.Active -and $state.Jobs.Count) { return $false }
    $folder = Join-Path $PSScriptRoot $name
    $grade = Join-Path $folder 'grade.txt'
    $final = Join-Path $folder 'out\final.c'
    $keil = Join-Path $folder 'Keil'
    $checker = switch -Regex ($name) {
        'exam2' { 'alex_check.py'; break }
        'beat' { 'beat_check.py'; break }
        'meteor' { 'meteor_check.py'; break }
    }
    if (!$checker -or !(Test-Path -LiteralPath $final -PathType Leaf) -or !(Test-Path -LiteralPath $keil -PathType Container)) { return $false }
    if (Test-Path -LiteralPath $grade) {
        $lines = @(Get-Content -LiteralPath $grade -Encoding UTF8)
    } else {
        # Relative paths keep the GCC and TinyCC calls independent of the Chinese parent path.
        $relativeFolder = 'eval/sop/' + $name
        $lines = @(& $python ('eval/comp_run/tools/' + $checker) ($relativeFolder + '/out/final.c') ($relativeFolder + '/Keil') 2>&1 | ForEach-Object { "$_" })
        $code = $LASTEXITCODE
        if ($code -ne 0 -or !($lines -match '^(PASS|FAIL) ')) {
            $errorFile = Join-Path $folder ('grade_error_' + (Get-Date -Format 'yyyyMMdd_HHmmss_fff') + '.txt')
            Set-Content -LiteralPath $errorFile -Encoding UTF8 -Value $lines
            $notes.Add("評分未完成 $name，exit=$code，見 $(Split-Path -Leaf $errorFile)")
            return $false
        }
        Set-Content -LiteralPath $grade -Encoding UTF8 -Value $lines
    }
    $marks = @($lines -match '^(PASS|FAIL) ')
    if (!$marks.Count) { return $false }
    $passed = @($marks -match '^PASS ').Count
    $notes.Add("$name $passed/$($marks.Count)")
    foreach ($line in ($marks -match '^FAIL ')) { $notes.Add($line) }
    return $true
}
try {
    try { $locked = $mutex.WaitOne(0) } catch [Threading.AbandonedMutexException] { $locked = $true }
    if (!$locked) { return }
    Push-Location -LiteralPath $root
    try {
        $notes.Add('**健康檢查**')
        $state = Get-RunState
        $notes.Add("progress 最後一行：$($state.Last)")
        if ($state.Jobs.Count) {
            $notes.Add("未完成工作：$($state.Jobs.Name -join ', ')")
            $console = if ($state.Active) { Get-Item -LiteralPath (Join-Path $PSScriptRoot ("console_" + $state.Active + ".txt")) -ErrorAction SilentlyContinue }
            if ($console) { $notes.Add("$($console.Name) 更新時間 $($console.LastWriteTime.ToString('yyyy-MM-dd HH:mm:ss'))") }
            $threshold = (Get-Date).AddMinutes(-20)
            $progressFile = Get-Item -LiteralPath $state.File -ErrorAction SilentlyContinue
            if ($progressFile -and $progressFile.LastWriteTime -lt $threshold -and (!$console -or $console.LastWriteTime -lt $threshold)) { $notes.Add('⚠ 可能卡住') }
        }
        $gpuHot = $false
        $smi = Get-Command nvidia-smi.exe -ErrorAction SilentlyContinue
        if ($smi) {
            foreach ($value in (& $smi.Source --query-gpu=temperature.gpu,power.draw --format=csv,noheader)) {
                $notes.Add("GPU 溫度／功耗：$value")
                if ($value -match '^\s*(\d+(?:\.\d+)?)\s*,' -and [double]$Matches[1] -ge 87) { $gpuHot = $true }
            }
            if ($gpuHot) { $notes.Add('⚠ GPU 過熱') }
        }
        $agent = $null
        try {
            $agent = Get-CimInstance Win32_Process -Filter "Name = 'powershell.exe' OR Name = 'pwsh.exe'" |
                Where-Object { $_.CommandLine -match '(?i)(?:[\\/\s"])agent\.ps1(?:[\s"]|$)' } | Select-Object -First 1
            if (!$agent) { $notes.Add('⚠ agent 沒在跑') } else { $notes.Add("agent PID $($agent.ProcessId)") }
        } catch { $notes.Add("agent 狀態查詢失敗：$($_.Exception.Message)") }
        $notes.Add('**評分**')
        $before = $notes.Count
        foreach ($folder in (Get-ChildItem -LiteralPath $PSScriptRoot -Directory | Sort-Object Name)) {
            if ($folder.Name -match 'exam2|beat|meteor' -and !(Test-Path -LiteralPath (Join-Path $folder.FullName 'grade.txt')) -and
                (Test-Path -LiteralPath (Join-Path $folder.FullName 'out\final.c'))) {
                [void](Invoke-Grade $folder.Name)
            }
        }
        if ($before -eq $notes.Count) { $notes.Add('沒有新增評分。') }
        $notes.Add('**計畫**')
        $before = $notes.Count
        $seen = New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::Ordinal)
        if (Test-Path -LiteralPath $done) { foreach ($line in (Get-Content -LiteralPath $done -Encoding UTF8)) { [void]$seen.Add($line) } }
        if (Test-Path -LiteralPath $plan) {
            foreach ($line in (Get-Content -LiteralPath $plan -Encoding UTF8)) {
                if ($line -match '^\s*(#|$)' -or $seen.Contains($line)) { continue }
                if ($line -match '^\s*queue\s+([\w.-]+\.ps1)\s*$') {
                    $file = $Matches[1]
                    $stem = [IO.Path]::GetFileNameWithoutExtension($file)
                    $pending = @(Get-ChildItem -LiteralPath $jobs -File -Filter '*.ps1' | Where-Object Name -NotLike '*.running.ps1')
                    if ($gpuHot -or !$agent -or $pending.Count -or @(Get-RunningJobs).Count) { $notes.Add("暫緩：$line"); break }
                    $source = Join-Path (Join-Path $PSScriptRoot 'jobs_pending') $file
                    $target = Join-Path $jobs $file
                    if ($stem -match '\.running$' -or !(Test-Path -LiteralPath $source -PathType Leaf) -or
                        (Test-Path -LiteralPath (Join-Path $jobs ($stem + '.done'))) -or
                        (Test-Path -LiteralPath (Join-Path $jobs ($stem + '.running.ps1')))) { $notes.Add("暫緩：來源不存在或工作名稱已使用，$line"); break }
                    [IO.File]::Copy($source, $target, $false)
                    $notes.Add("已排入 $file")
                } elseif ($line -match '^\s*grade\s+([\w-]+)\s*$') {
                    if (!(Invoke-Grade $Matches[1])) { $notes.Add("暫緩：$line"); break }
                } elseif ($line -match '^\s*note\s(.*)$') {
                    $notes.Add($Matches[1])
                } else { $notes.Add("未知計畫指令：$line"); break }
                Add-Content -LiteralPath $done -Encoding UTF8 -Value $line
                [void]$seen.Add($line)
            }
        }
        if ($before -eq $notes.Count) { $notes.Add('沒有新的計畫指令。') }
    } catch { $notes.Add("執行錯誤：$($_.Exception.Message)") }
    finally {
        Pop-Location
        Add-Content -LiteralPath $status -Encoding UTF8 -Value (@('', ('## ' + (Get-Date -Format 'yyyy-MM-dd HH:mm:ss'))) + $notes.ToArray())
    }
} finally {
    if ($locked) { $mutex.ReleaseMutex() }
    $mutex.Dispose()
}

