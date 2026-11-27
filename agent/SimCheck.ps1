# 行為回歸檢查：用 USB 裡的 TinyCC 把 answer.c 編成 PC 模擬器，自動跑「開機 → 按開始鍵 → 放著跑 12 秒」，
# 跟上一個已驗收版本比較。抓 Keil 編譯 0 Error 但一開機就壞、時停卡死這類問題。
# 需要：tools\tcc\tcc.exe、Keil\v2\exam_core.c、Keil\v2\sim\exam_hw_sim.c。缺任何一個就自動略過。

$script:SimCheck = $true
$script:SimInclude = @()   # 額外 include 目錄（測試用）

function Get-SimPaths {
    $tcc = Join-Path $script:Root 'tools\tcc\tcc.exe'
    $v2 = Join-Path $script:KeilDir 'v2'
    $core = Join-Path $v2 'exam_core.c'
    $hw = Join-Path $v2 'sim\exam_hw_sim.c'
    if (-not ((Test-Path -LiteralPath $tcc) -and (Test-Path -LiteralPath $core) -and (Test-Path -LiteralPath $hw))) { return $null }
    return @{ Tcc = $tcc; TccDir = Split-Path -Parent $tcc; V2 = $v2; Core = $core; Hw = $hw }
}

function Invoke-SimBuild([string]$Code, [string]$Exe) {
    $sp = Get-SimPaths
    if (-not $sp) { return $false }
    $dir = Split-Path -Parent $Exe
    New-Item -ItemType Directory -Force -Path $dir | Out-Null
    $src = [IO.Path]::ChangeExtension($Exe, '.c')
    [IO.File]::WriteAllText($src, $Code, (New-Object Text.UTF8Encoding($false)))
    $args1 = @('-w', '-I', (Join-Path $sp.TccDir 'include'), '-I', (Join-Path $sp.TccDir 'include\winapi'), '-L', (Join-Path $sp.TccDir 'lib'),
        '-I', $sp.V2, '-I', (Join-Path $sp.V2 'sim'), '-I', $script:KeilDir, '-I', (Join-Path $script:KeilDir 'assets')) + @($script:SimInclude | ForEach-Object { '-I', $_ }) + @($src, $sp.Core, $sp.Hw, '-o', $Exe)
    if (Test-Path -LiteralPath $Exe) { Remove-Item -LiteralPath $Exe -Force -ErrorAction SilentlyContinue }
    $null = & $sp.Tcc @args1 2>&1
    return (Test-Path -LiteralPath $Exe)
}

function Invoke-SimRun([string]$Exe, [string]$Script) {
    $sim = [IO.Path]::ChangeExtension($Exe, '.sim')
    [IO.File]::WriteAllText($sim, $Script, (New-Object Text.ASCIIEncoding))
    $psi = New-Object Diagnostics.ProcessStartInfo
    $psi.FileName = $Exe; $psi.Arguments = '"' + $sim + '"'; $psi.UseShellExecute = $false; $psi.RedirectStandardOutput = $true; $psi.CreateNoWindow = $true
    $p = [Diagnostics.Process]::Start($psi)
    $out = $p.StandardOutput.ReadToEndAsync()
    if (-not $p.WaitForExit(15000)) { try { $p.Kill() } catch { }; return @{ Ok = $false; Hang = $true; Dumps = @() } }
    $dumps = @(); $cur = $null
    foreach ($line in ($out.Result -split "`r?`n")) {
        $m = [regex]::Match($line, '^=== DUMP (\S+) t=(\d+) game=(\d+) paused=(\d+) SEG\[(.{4})\] LED\[(\d{4})\]')
        if ($m.Success) {
            $cur = @{ Label = $m.Groups[1].Value; T = [int]$m.Groups[2].Value; Game = [int]$m.Groups[3].Value; Paused = [int]$m.Groups[4].Value; Seg = $m.Groups[5].Value; Led = $m.Groups[6].Value; Lcd = New-Object Text.StringBuilder }
            $dumps += $cur; continue
        }
        if ($cur -and $line -match '^\s*\d+ \|([#.]{128})\|') { [void]$cur.Lcd.Append($Matches[1]) }
        if ($cur -and $line -like '(blank LCD)*') { [void]$cur.Lcd.Append('blank') }
    }
    return @{ Ok = ($p.ExitCode -eq 0); Hang = $false; Dumps = $dumps }
}

function Get-SimScript([int]$StartKey) {
    $s = "wait 300`ndump boot`nkey $StartKey`nwait 300`ndump s0`n"
    for ($i = 1; $i -le 48; $i++) { $s += "wait 500`nstate p$i`n" }
    return $s + "dump last`n"
}

function Get-SimStartKey([string]$Exe) {
    foreach ($k in 5, 9, 1, 2, 3, 4, 6, 7, 8) {
        $r = Invoke-SimRun $Exe ("wait 300`ndump boot`nkey $k`nwait 300`ndump s0`n")
        if (-not $r.Ok -or $r.Dumps.Count -lt 2) { continue }
        if ($r.Dumps[0].Lcd.ToString() -ne $r.Dumps[1].Lcd.ToString()) { return $k }
    }
    return 5
}

function Test-SimRegression([string]$VerifiedCode, [string]$Code, [string]$WorkDir, [string]$ItemText = '') {
    # 回傳 @{ Problems = 必須重送的問題; Notes = 只提醒 }
    $res = @{ Problems = @(); Notes = @() }
    if (-not $script:SimCheck -or -not (Get-SimPaths) -or -not $VerifiedCode) { return $res }
    $dir = Join-Path $WorkDir 'simcheck'
    $vExe = Join-Path $dir 'verified.exe'; $cExe = Join-Path $dir 'candidate.exe'
    if (-not (Invoke-SimBuild $VerifiedCode $vExe)) { return $res }      # 舊版都編不過（例如用到模擬器沒有的東西）：不檢查
    if (-not (Invoke-SimBuild $Code $cExe)) { $res.Notes += 'PC 模擬器編不過這一版（Keil 可以），略過行為檢查'; return $res }
    $key = Get-SimStartKey $vExe
    $script1 = Get-SimScript $key
    $v = Invoke-SimRun $vExe $script1
    $c = Invoke-SimRun $cExe $script1
    if ($c.Hang) { $res.Problems += '模擬器跑這一版 15 秒沒結束（程式卡在無窮迴圈或等待）。不要用 while 等待，計時改用 every 或 now_ms。'; return $res }
    if (-not $v.Ok -or -not $c.Ok -or $v.Dumps.Count -lt 3 -or $c.Dumps.Count -lt 3) { return $res }
    $vb = $v.Dumps[0]; $cb = $c.Dumps[0]; $vs = $v.Dumps[1]; $cs = $c.Dumps[1]
    # 1. 按開始鍵後畫面要有變化（舊版有變、新版沒變 = 開不了局）
    if ($vb.Lcd.ToString() -ne $vs.Lcd.ToString() -and $cb.Lcd.ToString() -eq $cs.Lcd.ToString()) {
        $res.Problems += "開機後按開始鍵（按鍵 $key）畫面沒有變化，上一個驗收版本會進入遊戲。請檢查開機狀態、開始鍵的處理，以及有沒有在開機畫面就判定結束（例如血量還是 0 就進結算）。"
    }
    # 2. 時停／暫停卡死：開局後連續 6 秒以上 paused=1（這段腳本沒有按 PB15）
    $run = 0; $maxRun = 0
    foreach ($d in $c.Dumps[1..($c.Dumps.Count - 1)]) { if ($d.Paused -eq 1) { $run += 500; if ($run -gt $maxRun) { $maxRun = $run } } else { $run = 0 } }
    $vRun = 0; $vMax = 0
    foreach ($d in $v.Dumps[1..($v.Dumps.Count - 1)]) { if ($d.Paused -eq 1) { $vRun += 500; if ($vRun -gt $vMax) { $vMax = $vRun } } else { $vRun = 0 } }
    if ($maxRun -ge 6000 -and $vMax -lt 6000) {
        $res.Problems += "開局後遊戲時間停住超過 $([int]($maxRun/1000)) 秒都沒有恢復（沒有按暫停鍵），時停或暫停卡死了。時停中的等待要用 now_ms() 或 PHASE_REAL，恢復時呼叫 game_pause(0)。"
    }
    # 3. 開機畫面不同、開局 1 秒後 LED/七段不同：只提醒
    if ($vb.Lcd.ToString() -ne $cb.Lcd.ToString()) { $res.Notes += '開機畫面和上一個驗收版本不同' }
    $v2 = $v.Dumps | Where-Object { $_.Label -eq 'p2' } | Select-Object -First 1
    $c2 = $c.Dumps | Where-Object { $_.Label -eq 'p2' } | Select-Object -First 1
    if ($v2 -and $c2 -and $v2.Led -ne $c2.Led) {
        # 這一項題目沒提到 LED，開局後 LED 卻變了：多半是改壞前面的功能，要重送
        # 結算／結束畫面那一項不該影響「開局 1 秒」的 LED；其他項目沒提到 LED 也不該改
        $lessLit = (($c2.Led.ToCharArray() | Where-Object { $_ -eq '1' }).Count) -lt (($v2.Led.ToCharArray() | Where-Object { $_ -eq '1' }).Count)
        if ($lessLit -and $ItemText -and ($ItemText -notmatch 'LED|燈|血量|生命|HP|hp' -or ($ItemText -match '結算|結束畫面|勝利|失敗|Game ?Over|GAME ?OVER' -and $ItemText -notmatch '開局|開始時|進入遊戲|遊戲中'))) {
            $res.Problems += ("開局 1 秒後 LED 從 {0}（上一個版本）變成 {1}，但這一項題目沒有要求改 LED。請找出這次修改中動到 LED 的地方（例如 led_mask、led_count、重設函式），恢復上一版的行為。" -f $v2.Led, $c2.Led)
        } else { $res.Notes += ("開局 1 秒後 LED 從 {0} 變成 {1}" -f $v2.Led, $c2.Led) }
    }
    return $res
}
