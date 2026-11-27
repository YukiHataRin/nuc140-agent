# 考場主選單：AI 寫程式、AI 修改現有程式、自己在 Keil 改、編譯燒錄、版本紀錄，全部共用 Keil\answer.c
param(
    [string]$Model, [string]$Reasoning, [int]$Port, [string]$Server, [int]$CpuMoe, [int]$Context
)
. (Join-Path $PSScriptRoot 'AiCore.ps1')
. (Join-Path $PSScriptRoot 'History.ps1')
try { [Console]::OutputEncoding = [Text.Encoding]::UTF8 } catch {}
$keilAnswer = Join-Path $script:KeilDir 'answer.c'
$proj = Join-Path $script:KeilDir 'KEIL\OfflineExam.uvproj'
$qFile = Join-Path $script:Root '題目.txt'
$passArgs = @()
foreach ($k in 'Model', 'Reasoning', 'Port', 'Server', 'CpuMoe', 'Context') { if ($PSBoundParameters.ContainsKey($k)) { $passArgs += @('-' + $k, [string]$PSBoundParameters[$k]) } }

function Quote-Arg([string]$a) { if ($a -match '[\s"]') { return '"' + ($a -replace '"', '\"') + '"' } return $a }
function Invoke-Child([string]$Script, [string[]]$ChildArgs) {
    # 用新的 PowerShell 執行（子程式結束時呼叫 exit 不會關掉選單）；回傳結束代碼
    $env:NUC140_ESC = '1'
    $argLine = (@($ChildArgs) | ForEach-Object { Quote-Arg $_ }) -join ' '
    if ((Get-ExecutionPolicy) -eq 'Bypass' -and -not $env:NUC140_TEXT_LAUNCH) {
        $al = '-NoProfile -ExecutionPolicy Bypass -File "' + (Join-Path $script:AiDir $Script) + '" ' + $argLine
    } else {
        $env:NUC140_AI_PATH = $script:AiDir
        $env:NUC140_SCRIPT = $Script
        $env:NUC140_SCRIPT_ARGS = $argLine
        $env:NUC140_TEXT_LAUNCH = '1'
        $al = '-NoProfile -ExecutionPolicy Bypass -Command ". ([ScriptBlock]::Create((Get-Content -LiteralPath (Join-Path $env:NUC140_AI_PATH ''Text-Loader.ps1'') -Raw -Encoding UTF8))); Invoke-ExamText"'
    }
    # 直接用同一個視窗（輸出、輸入都在這裡），結束後回到選單
    $p = Start-Process -FilePath 'powershell.exe' -ArgumentList $al -NoNewWindow -Wait -PassThru
    return $p.ExitCode
}
function Snap([string]$Tag) { if (Test-Path -LiteralPath $keilAnswer) { [void](Save-History (Read-Utf8 $keilAnswer) $Tag) } }
function Read-Line1([string]$Prompt) { return ([string](Read-Host $Prompt)).Trim() }
function Test-KeilOpen { return [bool](Get-Process -Name 'UV4' -ErrorAction SilentlyContinue) }

function Start-AiFromQuestion {
    if (-not (Test-Path -LiteralPath $qFile)) { Say '還沒有 題目.txt，先用選項 6 建立。' 'Yellow'; return }
    if (Test-KeilOpen) { Say '提醒：Keil 開著的話，先在 Keil 按 Ctrl+S 存檔；AI 改完 answer.c 時 Keil 會問要不要重新載入，按「是」。' 'Yellow' }
    $start = Read-Line1 '從第幾項開始？（Enter = 1；中斷後要接著做就輸入那一項）'
    if ($start -notmatch '^\d+$') { $start = '1' }
    while ($true) {
        Snap 'before_ai'
        $code = Invoke-Child 'Ask2.ps1' (@('-StartItem', $start) + $passArgs)
        if ($code -ne 3) { break }
        # 3 = 按 Esc 中止
        $resume = '1'
        $rf = Join-Path $script:Root 'answers\resume_item.txt'
        if (Test-Path -LiteralPath $rf) { $resume = (Read-Utf8 $rf).Trim() }
        Say ''
        Say ('已中止。要改題目就在記事本改完存檔關掉。') 'Yellow'
        Say ('  Enter = 從第 {0} 項重新開始（前面驗收過的保留）   1 = 從第 1 項全部重來   e = 先開 題目.txt 修改   q = 回主選單' -f $resume) 'White'
        $c = Read-Line1 '>'
        if ($c -eq 'e') { Start-Process notepad.exe -ArgumentList ('"' + $qFile + '"') -Wait; $c = Read-Line1 ('改好了。Enter = 從第 {0} 項重新開始   1 = 從第 1 項   q = 回主選單' -f $resume) }
        if ($c -eq 'q') { break }
        $start = if ($c -match '^\d+$') { $c } else { $resume }
    }
}
function Build-And-Flash([switch]$Flash) {
    if (-not (Test-Path -LiteralPath $keilAnswer)) { Say '找不到 Keil\answer.c' 'Red'; return }
    if (Test-KeilOpen) { Say '提醒：Keil 開著時，會用「已存檔」的 answer.c 編譯；沒存檔的修改不算。' 'Yellow' }
    $code = Read-Utf8 $keilAnswer
    Say '編譯中...' 'Cyan'
    $kb = Invoke-KeilBuild $code
    if ($kb.Tool) { Say $kb.Text 'Red'; return }
    if (-not $kb.Ok) {
        Say ('編譯失敗：{0} 個錯誤' -f $kb.Errors) 'Red'
        foreach ($m in ($kb.Messages | Select-Object -First 12)) { Say ('  ' + $m) 'Yellow' }
        Say '可以在 Keil 改，或用選項 2 叫 AI 修（修改說明寫「修正編譯錯誤」）。' 'White'
        return
    }
    Say '編譯成功。' 'Green'
    Snap 'build_ok'
    if (-not $Flash) { return }
    $uv = Find-UV4
    $log = Join-Path $env:TEMP ('keil_flash_' + [guid]::NewGuid().ToString('N') + '.txt')
    Say '燒錄中（板子要接好 Nu-Link）...' 'Cyan'
    $p = Start-Process -FilePath $uv -ArgumentList @('-f', "`"$proj`"", '-t', 'Answer', '-j0', '-o', "`"$log`"") -Wait -PassThru -WindowStyle Hidden
    $t = if (Test-Path $log) { [IO.File]::ReadAllText($log, [Text.Encoding]::Default) } else { '' }
    Remove-Item $log -ErrorAction SilentlyContinue
    if ($t -match 'Verify OK|Programming Done|Flash Load finished') { Say '燒錄完成。' 'Green' }
    else { Say ('燒錄可能沒有成功（exit ' + $p.ExitCode + '）。訊息：') 'Red'; Say ((($t -split "`r?`n") | Where-Object { $_.Trim() } | Select-Object -Last 8) -join "`n") 'Yellow'; Say '可以改用 Keil 按 F8 燒錄。' 'White' }
}
function Show-History {
    $items = @()
    foreach ($h in (Get-HistoryList | Select-Object -First 15)) { $items += [pscustomobject]@{ Path = $h.FullName; Label = $h.Name } }
    $run = Get-ChildItem -LiteralPath (Join-Path $script:Root 'answers') -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name -match '^\d{4}_\d{6}$' } | Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if ($run) {
        foreach ($v in (Get-ChildItem -LiteralPath $run.FullName -Filter 'verified_*.c' | Sort-Object { [int]($_.BaseName -replace '\D', '') })) {
            $items += [pscustomobject]@{ Path = $v.FullName; Label = ('第 {0} 項驗收版（{1}）' -f ($v.BaseName -replace '\D', ''), $run.Name) }
        }
    }
    if (-not $items.Count) { Say '還沒有任何紀錄。' 'Yellow'; return }
    Say '版本紀錄（最新在上面）：' 'White'
    for ($i = 0; $i -lt $items.Count; $i++) { Say ('  {0,2}. {1}' -f ($i + 1), $items[$i].Label) }
    $c = Read-Line1 '輸入號碼 = 還原成那一版（目前的會先存一份）；Enter = 返回'
    if ($c -notmatch '^\d+$' -or [int]$c -lt 1 -or [int]$c -gt $items.Count) { return }
    Snap 'before_restore'
    Copy-Item -LiteralPath $items[[int]$c - 1].Path -Destination $keilAnswer -Force
    Say ('已還原：' + $items[[int]$c - 1].Label + '。Keil 開著的話按「是」重新載入。') 'Green'
}

while ($true) {
    Say ''
    Say '================ NUC140 考場主選單 ================' 'Cyan'
    Say '  1 = AI 照 題目.txt 寫程式（生成中按 Esc 可中止，改題目後接著做）'
    Say '  2 = AI 修改現有程式（answer.c 或貼上的程式＋你寫要怎麼改）'
    Say '  3 = 自己在 Keil 改（開 Keil：F7 編譯、F8 燒錄）'
    Say '  4 = 編譯並燒錄目前的 answer.c（不用開 Keil）    5 = 只編譯'
    Say '  6 = 開 題目.txt（記事本）'
    Say '  7 = 版本紀錄／還原'
    Say '  q = 結束'
    $c = Read-Line1 '選擇'
    switch ($c) {
        '1' { Start-AiFromQuestion }
        '2' { Snap 'before_fix'; [void](Invoke-Child 'Fix.ps1' $passArgs) }
        '3' {
            Snap 'before_keil'
            if (-not (Test-KeilOpen)) { Start-Process -FilePath $proj }
            Say 'Keil 已開啟（工程 OfflineExam，目標 Answer）。在左邊 answer.c 修改：' 'Green'
            Say '  Ctrl+S 存檔 → F7 編譯 → F8 燒錄。'
            Say '  切回 AI（選項 1、2）之前一定要先 Ctrl+S 存檔；AI 改完後 Keil 問要不要重新載入，按「是」。'
            Say '  目標下拉選單要是 Answer（不是 Practice 或其他題號）。'
        }
        '4' { Build-And-Flash -Flash }
        '5' { Build-And-Flash }
        '6' {
            if (-not (Test-Path -LiteralPath $qFile)) { Write-Utf8 $qFile "（把題目說明貼在這裡）`n圖片: `n* 第一個得分項目（每一項一行，前面加 *）`n* 第二個得分項目`n" }
            Start-Process notepad.exe -ArgumentList ('"' + $qFile + '"')
        }
        '7' { Show-History }
        'q' { exit 0 }
        default { }
    }
}
