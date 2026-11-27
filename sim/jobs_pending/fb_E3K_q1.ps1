# 【第三次上機考 exam3k_relay.txt，Codex 助教板互聯題（holdout）】有回饋的模擬測試：Ask2 每做完一項就由 fb_bot3.py 用模擬器驗收、寫回饋（模擬考生），一直修到過或 4 輪。
$ErrorActionPreference = 'Stop'
$live = $PSScriptRoot; while ($live -and -not (Test-Path (Join-Path $live 'ai\AiCore.ps1'))) { $live = Split-Path $live }
$base = Join-Path $live 'eval\sop'
$prog = Join-Path $base 'progress.txt'
$name = 'fb_exam3k_q1'; $qf = Join-Path $live 'eval\exam3\questions\exam3k_relay.txt'; $seed = '1234'
$py = 'C:\msys64\ucrt64\bin\python.exe'
$env:PATH = 'C:\msys64\ucrt64\bin;' + $env:PATH
$env:PYTHONIOENCODING = 'utf-8'
. (Join-Path $live 'ai\AiCore.ps1')
$script:Url = 'http://127.0.0.1:18089'; $script:ActiveModel = 'qwen36'
$snap = Join-Path $base $name
if (Test-Path $snap) { "skip $name (exists)" | Out-File -Append -Encoding utf8 $prog; return }
New-Item -ItemType Directory -Force $snap | Out-Null
robocopy (Join-Path $live 'ai') (Join-Path $snap 'ai') /E /NFL /NDL /NJH /NJS | Out-Null
robocopy (Join-Path $live 'Keil') (Join-Path $snap 'Keil') /E /NFL /NDL /NJH /NJS /XD build _v2_backup | Out-Null
robocopy (Join-Path $live 'tools') (Join-Path $snap 'tools') /E /NFL /NDL /NJH /NJS | Out-Null
New-Item -ItemType Directory -Force (Join-Path $snap '題目圖片') | Out-Null
New-Item -ItemType Directory -Force (Join-Path $snap 'models'), (Join-Path $snap 'feedback') | Out-Null
$out = Join-Path $snap 'out'; New-Item -ItemType Directory -Force $out | Out-Null
"run $name $(Get-Date -Format o)" | Out-File -Append -Encoding utf8 $prog
$t0 = Get-Date
$srv = Start-ModelServer 'qwen36' 18089 49152 'low' (Join-Path $snap 'server') 'cuda' 32
$w = $null; $bot = $null
try {
    Wait-ModelServer $srv 'qwen36'
    $args2 = @('-NoProfile','-ExecutionPolicy','Bypass','-File',('"' + (Join-Path $snap 'ai\Ask2.ps1') + '"'),
        '-QuestionFile',('"' + $qf + '"'),'-OutDir',('"' + $out + '"'),'-Base','blank','-Model','qwen36',
        '-Reasoning','low','-Port','18089','-Server','cuda','-CpuMoe','32','-Context','49152','-Lib','next','-Examples','on','-Design','on',
        '-FeedbackDir',('"' + (Join-Path $snap 'feedback') + '"'),'-ProtectVerified','on')
    $env:NUC140_FIXED_EXAM_PROFILE = '1'; $env:NUC140_SEED = $seed
    $w = Start-Process powershell.exe -ArgumentList $args2 -WorkingDirectory $snap -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $snap 'console.txt') -RedirectStandardError (Join-Path $snap 'console.err')
    $bot = Start-Process $py -ArgumentList @(('"' + (Join-Path $base 'fb_bot3.py') + '"'), ('"' + $snap + '"'), ('"' + $qf + '"')) -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $snap 'bot.out') -RedirectStandardError (Join-Path $snap 'bot.err')
    $botArgs = @(('"' + (Join-Path $base 'fb_bot3.py') + '"'), ('"' + $snap + '"'), ('"' + $qf + '"'))
    $limit = (Get-Date).AddMinutes(150)
    while (-not $w.HasExited) {
        Start-Sleep -Seconds 15
        if ($bot.HasExited) {   # 模擬考生意外結束：重開，避免 Ask2 一直等回饋
            "bot restarted $name $(Get-Date -Format o)" | Out-File -Append -Encoding utf8 $prog
            $bot = Start-Process $py -ArgumentList $botArgs -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $snap 'bot2.out') -RedirectStandardError (Join-Path $snap 'bot2.err')
        }
        if ((Get-Date) -gt $limit) { $w.Kill(); "timeout $name" | Out-File -Append -Encoding utf8 $prog; break }
    }
} finally {
    $min = [math]::Round(((Get-Date) - $t0).TotalMinutes, 1)
    "exit=$(if ($w) { $w.ExitCode }) minutes=$min" | Out-File -Encoding utf8 (Join-Path $snap 'finished.txt')
    Start-Sleep -Seconds 8
    if ($bot -and -not $bot.HasExited) { $bot.Kill() }
    if ($srv -and -not $srv.HasExited) { $srv.Kill(); $srv.WaitForExit() }
    # 成績：最後的程式（final.c，沒有就用 Keil\answer.c）
    $fc = Join-Path $out 'final.c'; if (-not (Test-Path $fc)) { $fc = Join-Path $snap 'Keil\answer.c' }
    $env:ALEX_TMP = Join-Path $snap 'grade_tmp'
    $pts = (& $py (Join-Path $live 'eval\comp_run\tools\exam3k_check.py') $fc 2>&1 | Select-Object -Last 1)
    $rounds = 0; $per = @{}
    if (Test-Path (Join-Path $snap 'bot_log.txt')) {
        foreach ($l in Get-Content (Join-Path $snap 'bot_log.txt') -Encoding UTF8) { if ($l -match '"event": "feedback", "item": (\d+)') { $rounds++; $per[$Matches[1]] = 1 + [int]$per[$Matches[1]] } }
    }
    $perText = ($per.Keys | Sort-Object { [int]$_ } | ForEach-Object { "${_}:$($per[$_])" }) -join ' '
    "$name minutes=$min feedback_rounds=$rounds per_item=[$perText] $pts" | Out-File -Append -Encoding utf8 (Join-Path $base 'fb_summary.txt')
    "done $name $(Get-Date -Format o)" | Out-File -Append -Encoding utf8 $prog
}
