# AI 修改現有程式：拿 Keil\answer.c（或貼上的程式碼）＋你寫的修改說明，AI 只改要求的部分，Keil 編譯通過才換掉 answer.c。
# 每次換掉前先存到 Keil\history\，打 u 可以回上一版。
param(
    [ValidateSet('primary','gptoss20b','qwen3think','qwen36','backup')][string]$Model = 'gptoss20b',
    [ValidateSet('medium','low')][string]$Reasoning = 'low',
    [ValidateRange(1024,65535)][int]$Port = 18088,
    [ValidateSet('cpu','cuda')][string]$Server = 'cpu',
    [ValidateRange(0,99)][int]$CpuMoe = 12,
    [ValidateSet(24576,32768,49152)][int]$Context = 49152
)
. (Join-Path $PSScriptRoot 'AiCore.ps1')
. (Join-Path $PSScriptRoot 'History.ps1')
if ($Model -in @('gptoss20b','qwen3think','qwen36')) { $script:MaxTokens = 16000 }
try { [Console]::OutputEncoding = [Text.Encoding]::UTF8 } catch {}
$script:ActiveModel = $Model
$script:ModelEffort = $Reasoning
$script:Url = "http://127.0.0.1:$Port"

function Read-Line1([string]$Prompt) { $l = Read-Host $Prompt; while ([Console]::KeyAvailable) { [void][Console]::ReadKey($true) }; return ([string]$l).Trim() }
function Edit-InNotepad([string]$Path, [string]$Template) {
    if (-not (Test-Path -LiteralPath $Path) -or $Template) { Write-Utf8 $Path $Template }
    Start-Process notepad.exe -ArgumentList ('"' + $Path + '"') -Wait
    return (Read-Utf8 $Path)
}
function Get-NoComment([string]$Text) { return ((($Text -split "`r?`n") | Where-Object { $_.Trim() -notmatch '^#' }) -join "`n").Trim() }

Say '==== AI 修改現有程式 ====' 'Cyan'
$keilAnswer = Join-Path $script:KeilDir 'answer.c'
$work = Join-Path $script:Root ('answers\fix_' + (Get-Date -Format 'MMdd_HHmmss'))
New-Item -ItemType Directory -Force -Path $work | Out-Null

# ---- 1. 要改哪一份程式
Say '要改哪一份程式？' 'White'
Say '  Enter = 目前的 Keil\answer.c（AI 寫的或你在 Keil 改過的，要先在 Keil 按 Ctrl+S 存檔）'
Say '  p     = 貼上一份程式碼（開記事本貼上、存檔、關掉）'
$src = Read-Line1 '>'
if ($src -eq 'p') {
    $code = Edit-InNotepad (Join-Path $work 'pasted.c') ''
    if (-not $code.Trim()) { Say '沒有貼上程式碼，結束。' 'Yellow'; exit 0 }
} else {
    if (-not (Test-Path -LiteralPath $keilAnswer)) { Say '找不到 Keil\answer.c。' 'Red'; exit 1 }
    $code = Read-Utf8 $keilAnswer
}
$code = $code -replace "`r`n", "`n"
if ($code -notmatch 'app_tick|app_draw') { Say '注意：這份程式沒有 app_tick / app_draw，可能不是用 exam.h 函式庫寫的，AI 會照函式庫的寫法改。' 'Yellow' }

# ---- 模型
if (-not (Test-Server)) {
    Say "正在載入本機模型 $Model ..." 'Yellow'
    $contextSize = if ($Model -in @('gptoss20b','qwen3think','qwen36')) { $Context } else { 20480 }
    $srv = Start-ModelServer $Model $Port $contextSize $Reasoning '' $Server $CpuMoe
    Wait-ModelServer $srv $Model
}
$served = Get-ServedModel
if ($served -ne $Model) { throw "連接埠 $Port 目前載入 $served，這次要求的是 $Model。" }

$projectLock = [Threading.Mutex]::new($false, 'Local\NUC140_Offline_AI_Keil')
$locked = $false
try {
try { $locked = $projectLock.WaitOne(0) } catch [Threading.AbandonedMutexException] { $locked = $true }
if (-not $locked) { throw '另一個 AI 視窗正在使用 Keil 工程，請先把它關掉。' }
Set-ExamLibrary next
$system = Get-SystemPrompt 'next'

# 先確認原本的程式能編譯（不能編譯也可以改，AI 會一起修）
$kb0 = Invoke-KeilBuild $code
if ($kb0.Tool) { Say $kb0.Text 'Red'; exit 1 }
if ($kb0.Ok) { Say '原本的程式可以編譯。' 'Green' } else { Say ('原本的程式有 {0} 個編譯錯誤，AI 會一起修。' -f $kb0.Errors) 'Yellow' }
Save-History $code 'before_fix' | Out-Null

$qFile = Join-Path $script:Root '題目.txt'
$round = 0
while ($true) {
    $round++
    Say ''
    Say '寫下要怎麼改（開記事本，可以多行；存檔後關掉）。例：' 'White'
    Say '  球碰到上邊時改成扣 2 分、七段改顯示 分:秒、按 9 要回到開機畫面而不是重來'
    $tmpl = "# 在下面寫要怎麼改，可以多行。寫完 Ctrl+S 存檔，再關掉記事本。`r`n# 井字號開頭的行不會送出。全部空白 = 回主選單。`r`n"
    $req = Get-NoComment (Edit-InNotepad (Join-Path $work ("request_{0}.txt" -f $round)) $tmpl)
    if (-not $req) { Say '沒有寫修改說明，回主選單。' 'Yellow'; break }
    $useQ = $false
    if (Test-Path -LiteralPath $qFile) {
        $a = Read-Line1 '附上 題目.txt 給 AI 參考？（Enter = 附上，n = 不要）'
        $useQ = ($a -ne 'n')
    }
    $prompt = ''
    if ($useQ) { $prompt += "【題目（參考用，這次只做下面要求的修改）】`n" + (Read-Utf8 $qFile) + "`n" }
    $prompt += "`n【目前的 answer.c】`n``````c`n$code`n```````n"
    $prompt += "`n【要修改的地方】`n$req`n"
    $hints = Get-ComponentHints $req
    if ($hints) { $prompt += "`n" + $hints + "`n" }
    $prompt += "`n【工作】只做上面要求的修改。其他功能、畫面座標、按鍵、計時一律維持原樣，不要重寫或整理沒有被要求的部分。先用 3～6 句說明要改哪些函式、怎麼改，再輸出程式。`n"
    $prompt += (Get-PatchInstruction)

    $new = $null
    $problems = @()
    for ($try = 0; $try -le 2; $try++) {
        $p = $prompt
        if ($problems.Count) { $p += "`n【上一版的問題，這次一併修正】`n" + ($problems -join "`n") + "`n（如果 PATCH 一直合併失敗，可以改成輸出完整的 answer.c）" }
        Say ('  送出給 AI（第 {0} 次）...' -f ($try + 1)) 'Cyan'
        try { $ans = Invoke-Model $system $p }
        catch {
            if ([string]$_.Exception.Message -notmatch 'NUC140_USER_CANCEL') { throw }
            Say '  已中止這次生成（Esc）。' 'Yellow'; $new = $null; break
        }
        Write-Utf8 (Join-Path $work ("r{0}_t{1}.prompt.txt" -f $round, $try)) $p
        Write-Utf8 (Join-Path $work ("r{0}_t{1}.answer.md" -f $round, $try)) $ans.Text
        $got = Get-CodeFromAnswer $ans.Text
        if (-not $got) { $problems = @('上一次沒有輸出程式碼區塊。'); continue }
        if (Test-IsPatch $got) {
            $mg = Merge-CPatch $code $got
            if (-not $mg.Ok) { $problems = @('PATCH 無法合併：' + $mg.Error); Say ('  補丁無法合併：' + $mg.Error) 'Yellow'; continue }
            $cand = $mg.Code
            $changed = if ($mg.Changed.Count) { $mg.Changed -join '、' } else { '（沒有改動）' }
        } else {
            $cand = $got
            $changed = '（AI 輸出完整程式）'
        }
        $rules = @(Test-CodeRules $cand)
        $kb = Invoke-KeilBuild $cand
        if ($kb.Tool) { Say $kb.Text 'Red'; break }
        if ($kb.Ok -and $rules.Count -eq 0) { $new = $cand; Say ('  改動：' + $changed) 'Green'; break }
        $problems = @()
        if (-not $kb.Ok) { $problems += ('Keil 編譯錯誤：' + (($kb.Messages | Select-Object -First 8) -join "`n")) }
        $problems += $rules
        Say ('  這一版不能用（{0}），請 AI 再修一次。' -f (($problems | Select-Object -First 1) -replace "`n", ' ')) 'Yellow'
    }
    if ($new) {
        $hp = Save-History $new ('fix' + $round)
        $code = $new
        Write-Utf8 $keilAnswer $code
        Write-Utf8 (Join-Path $work ("r{0}_final.c" -f $round)) $code
        Say '已編譯成功，Keil\answer.c 已更新。到 Keil 按「是」重新載入，F8 燒錄測試。' 'Green'
    } else {
        Write-Utf8 $keilAnswer $code
        Say '這次沒有成功，answer.c 維持修改前的版本。可以換個說法再寫一次。' 'Red'
    }
    Say ''
    Say '  Enter = 再改別的地方   u = 回到這次修改前   q = 回主選單' 'White'
    $c = Read-Line1 '>'
    if ($c -eq 'u') {
        $prev = Get-HistoryList | Where-Object { $_.Name -notmatch ('_fix' + $round + '\.c$') } | Select-Object -First 1
        if ($prev) { $code = (Read-Utf8 $prev.FullName) -replace "`r`n", "`n"; Write-Utf8 $keilAnswer $code; Say ('已回到 ' + $prev.Name) 'Green' }
        $c = Read-Line1 'Enter = 再改別的地方   q = 回主選單'
    }
    if ($c -eq 'q') { break }
}
} finally {
    if ($locked) { $projectLock.ReleaseMutex() }
    $projectLock.Dispose()
}
