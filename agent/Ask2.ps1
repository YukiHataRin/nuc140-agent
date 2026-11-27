param(
    [string]$QuestionFile,
    [switch]$Auto,
    [string]$OutDir,
    [int]$StartItem = 1,
    [ValidateSet('skeleton', 'blank')][string]$Base = 'blank',
    [ValidateSet('primary','gptoss20b','qwen3think','qwen36','backup')][string]$Model = 'gptoss20b',
    [ValidateSet('medium','low')][string]$Reasoning = 'low',
    [ValidateRange(1024,65535)][int]$Port = 18088,
    [ValidateSet('cpu','cuda')][string]$Server = 'cpu',
    [ValidateRange(0,99)][int]$CpuMoe = 12,
    [ValidateSet(24576,32768,49152)][int]$Context = 49152,
    [ValidateSet('v2','next')][string]$Lib = 'next',
    [ValidateSet('on','off')][string]$Examples = 'on',
    [ValidateSet('on','off')][string]$Design = 'on',
    [string]$ExistingDesign,
    [string]$FeedbackDir,
    [ValidateSet('on','off')][string]$ProtectVerified = 'on',
    [ValidateSet('on','off')][string]$Patch = 'off'
)
. (Join-Path $PSScriptRoot 'AiCore.ps1')
if ($Model -in @('gptoss20b','qwen3think','qwen36')) { $script:MaxTokens = 16000 }
$script:QuestionTokenBudget = 120000
$exampleCount = 2
$designEffort = 'low'
$runtimePath = Join-Path $script:AiDir 'exam_runtime.json'
if ($env:NUC140_FIXED_EXAM_PROFILE -ne '1' -and -not $Auto -and $Server -eq 'cpu' -and
    $Model -eq 'gptoss20b' -and (Test-Path -LiteralPath $runtimePath)) {
    try {
        $runtime = Read-Utf8 $runtimePath | ConvertFrom-Json
        if ($runtime.Model -ne $Model -or $runtime.MaxTokens -notin @(4096,8192,12000) -or
            $runtime.ExampleCount -notin @(0,1,2) -or $runtime.CodeEffort -notin @('low','medium') -or
            $runtime.DesignEffort -notin @('low','medium')) { throw '設定格式不符' }
        if (-not $PSBoundParameters.ContainsKey('Reasoning')) { $Reasoning = $runtime.CodeEffort }
        if (-not $PSBoundParameters.ContainsKey('Design') -and -not $runtime.AllowDesign) { $Design = 'off' }
        if (-not $PSBoundParameters.ContainsKey('Examples')) { $exampleCount = [int]$runtime.ExampleCount }
        $script:MaxTokens = [int]$runtime.MaxTokens
        Say ("依環境實測：程式 {0}、設計 {1}/{2}、範例上限 {3}、每輪上限 {4} tokens。" -f $Reasoning,$Design,$designEffort,$exampleCount,$script:MaxTokens) 'Cyan'
    } catch { Say ('環境速度設定無法讀取，沿用預設：' + $_.Exception.Message) 'Yellow' }
}
if ($Examples -eq 'on' -and $Lib -ne 'next') { throw '範例檢索需要 -Lib next。' }
if ($Design -eq 'on') { . (Join-Path $PSScriptRoot 'DesignFirst.ps1') }
if ($Auto -and $FeedbackDir) { throw 'FeedbackDir 需要逐項驗收，不能與 Auto 一起使用。' }
if (-not $Auto) { . (Join-Path $PSScriptRoot 'Feedback.ps1') }
try { [Console]::OutputEncoding = [Text.Encoding]::UTF8 } catch {}

if (-not $QuestionFile) { $QuestionFile = Join-Path $script:Root '題目.txt' }
if (-not (Test-Path -LiteralPath $QuestionFile)) {
    Write-Utf8 $QuestionFile "（把題目說明貼在這裡）`n圖片: `n* 第一個得分項目（每一項一行，前面加 *）`n* 第二個得分項目`n"
    Say "已建立 $QuestionFile ，請用記事本貼上題目後存檔，再執行一次。" 'Yellow'
    Start-Process notepad.exe -ArgumentList "`"$QuestionFile`""
    exit 1
}

$script:ActiveModel = $Model
$script:ModelEffort = $Reasoning
$script:Url = "http://127.0.0.1:$Port"

# ---- model server
if (-not (Test-Server)) {
    Say "正在載入本機模型 $Model..." 'Yellow'
    $contextSize = if ($Model -in @('gptoss20b','qwen3think','qwen36')) { $Context } else { 20480 }
    $startedServer = Start-ModelServer $Model $Port $contextSize $Reasoning '' $Server $CpuMoe
    Wait-ModelServer $startedServer $Model
}
$served = Get-ServedModel
if ($served -ne $Model) { throw "連接埠 $Port 目前載入 $served，這次要求的是 $Model。" }

# ---- question
$projectLock = [Threading.Mutex]::new($false, 'Local\NUC140_Offline_AI_Keil')
$locked = $false
try {
try { $locked = $projectLock.WaitOne(0) } catch [Threading.AbandonedMutexException] { $locked = $true }
if (-not $locked) { throw '另一個答題程序正在使用 Keil 工程。' }
Set-ExamLibrary $Lib

function Read-OneLine([string]$Prompt) {
    # Read-Host 一次只收一行：多行貼上時，剩下的行會被後面的提問誤收，所以讀完把剩下的清掉並提醒
    $line = Read-Host $Prompt
    $extra = $false
    try { if ([Console]::KeyAvailable) { $extra = $true }; $Host.UI.RawUI.FlushInputBuffer() } catch { }
    if ($extra) { Say '  注意：這裡一次只收一行，多貼的幾行已丟掉。修正說明很長或多行時，輸入 e 開記事本寫；LCD 版面說明請貼到 題目.txt 的「補充：」。' 'Yellow' }
    return $line
}
$Q = Read-Question $QuestionFile
if ($Q.KeyUnfilled) {
    Say '注意：題目.txt 的「按鍵對應」還是範本（請填寫…），AI 不知道 S、+、- 是哪顆鍵。' 'Yellow'
    Say '建議先關掉這個視窗，用記事本把那行改成例如：按鍵對應：S=按鍵5，-=按鍵4，+=按鍵6，存檔後再執行。' 'Yellow'
    if (-not $FeedbackDir) { $ans = Read-OneLine '直接按 Enter = 不填也繼續；輸入 q = 結束去填'; if ($ans -match '^\s*q') { return } }
}
$qc = Join-Path $PSScriptRoot 'QuestionCheck.ps1'
if (Test-Path -LiteralPath $qc) {
    try {
        . $qc
        $gapRep = Get-QuestionGapReport $Q.Items '' $null $null
        if ($gapRep.Count -gt 0) {
            Say ("題目缺漏檢查：還有 {0} 個地方題目沒寫清楚（本地 AI 會用猜的）：" -f $gapRep.Count) 'Yellow'
            foreach ($ln in ((Format-QuestionGapReport $gapRep) -split "`r?`n")) { if ($ln.Trim()) { Say ('  ' + $ln) 'Yellow' } }
            Say '補法：在題目.txt 那一項下面另起一行寫清楚，存檔後重新執行。' 'Yellow'
            if (-not $FeedbackDir -and -not $Auto) { $ans = Read-OneLine '直接按 Enter = 照現在的題目繼續；輸入 q = 結束去補'; if ($ans -match '^\s*q') { return } }
        }
    } catch { }
}
$assetNames = @($Q.Assets)
if ($assetNames.Count -eq 0 -and $Q.NoImages) { Say '  題目.txt 寫「圖片: 無」：本題不使用任何 BMP。' }
elseif ($assetNames.Count -eq 0) { $assetNames = @(Get-AllQuestionBmps); if ($assetNames.Count -gt 0) { Say ("  「題目圖片」資料夾裡有 BMP，自動使用：" + ($assetNames -join ', ') + "（不是這題的圖就關掉視窗，把它們移出「題目圖片」資料夾；本題沒有圖就在 題目.txt 寫「圖片: 無」）") 'Yellow' } }
if ((($Q.Desc + "`n" + ($Q.Items -join "`n")) -match '名字|姓名|中文名|學號') -and ($assetNames -notcontains 'my_name')) { $assetNames += 'my_name'; Say '  題目提到名字或學號，自動加入 my_name（王小明 48x16 圖、學號 MY_ID）。' }
$assets = @(Get-AssetInfo $assetNames)
$sys = Get-SystemPrompt $Lib
$script:PatchMode = ($Patch -eq 'on')
if (-not $OutDir) { $OutDir = Join-Path $script:Root ('answers\' + (Get-Date -Format 'MMdd_HHmmss')) }
New-Item -ItemType Directory -Path $OutDir -Force | Out-Null
$script:Log = Join-Path $OutDir 'log.txt'
Copy-Item -LiteralPath $QuestionFile -Destination (Join-Path $OutDir 'question.txt')

Say ("題目共 {0} 項：" -f $Q.Items.Count) 'White'
for ($i = 0; $i -lt $Q.Items.Count; $i++) { Say ("  {0}. {1}" -f ($i + 1), $Q.Items[$i]) }
foreach ($a in $assets) { Say ("  圖片 {0}: {1}" -f $a.File, ($a.Vars -join ', ')) }
Say "每一版程式都存在 $OutDir" 'DarkGray'

$prefix = ''
$exampleBlock = ''
$designParts = $null
$designReviewed = [bool]$ExistingDesign
if ($Design -eq 'on') {
    $header = Read-Utf8 (Join-Path $script:KeilDir 'v2\exam.h')
    $plan = if ($ExistingDesign) {
        $draft = Read-Utf8 $ExistingDesign
        $parts = Get-DesignParts $draft
        $issues = @(Test-DesignComplete $parts $Q.Items.Count $draft)
        if ($issues) { throw ('先前設計稿無法續用：' + ($issues -join ' / ')) }
        Say '沿用先前已輸出的設計稿，繼續產生程式。' 'Yellow'
        Save-ExamDesign $draft $parts $Q.Items.Count $OutDir
    } else {
        New-ExamDesign $Q $assets $sys $OutDir $designEffort
    }
    if ($plan.Rejected) {
        Say $plan.Rejected 'Yellow'
        Write-Utf8 (Join-Path $OutDir 'design_fallback.txt') $plan.Rejected
    } else {
        # 設計書白話核對：考場模式停下來讓使用者對照題目（自動評測模式不停）
        if (-not $FeedbackDir -and -not $ExistingDesign -and -not $Auto) {
            for ($round = 0; $round -lt 3; $round++) {
                $flow = [regex]::Match($plan.Text, '(?ms)^##\s*流程\s*$(.*?)(?=^##\s|\z)')
                $chk = [regex]::Match($plan.Text, '(?ms)^##\s*核對\s*$(.*?)(?=^##\s|\z)')
                Say '' ; Say '===== 請對照題目，核對 AI 對題目的理解（寫程式前改最省時間）=====' 'Yellow'
                if ($flow.Success) { Say '【流程】' 'Yellow'; foreach ($cl in ($flow.Groups[1].Value.Trim() -split "`r?`n")) { if ($cl.Trim()) { Say ('  ' + $cl.Trim()) 'White' } } }
                if ($chk.Success) { Say '【核對 5 件事】' 'Yellow'; foreach ($cl in ($chk.Groups[1].Value.Trim() -split "`r?`n")) { if ($cl.Trim()) { Say ('  ' + $cl.Trim()) 'White' } } }
                foreach ($ak in ($plan.Parts.Acc.Keys | Sort-Object)) { Say ('  驗收' + $ak + '：' + $plan.Parts.Acc[$ak]) 'Cyan' }
                $fix = Read-OneLine '都對按 Enter；錯一點打一行白話更正；錯很多打 e 用記事本直接改設計書'
                if (-not $fix.Trim()) { $designReviewed = $true; break }
                if ($fix.Trim() -match '^[eE]$') {
                    $dpath = Join-Path $OutDir 'design.md'
                    Write-Utf8 $dpath $plan.Text
                    Say '已用記事本打開設計書：直接改錯的地方（流程、驗收、需求都可以），存檔後關掉記事本就會繼續。' 'Yellow'
                    Start-Process notepad.exe -ArgumentList ('"' + $dpath + '"') -Wait
                    $edited = Read-Utf8 $dpath
                    $plan = @{ Text = $edited; Parts = (Get-DesignParts $edited) }
                    $round--
                    if ($round -lt -5) { break }
                    continue
                }
                $Q.Desc = $Q.Desc + "`n補充（使用者核對設計書時更正，以這段為準）：" + $fix.Trim()
                Say '收到，依更正重新設計…' 'Yellow'
                $again = New-ExamDesign $Q $assets $sys $OutDir $designEffort
                if ($again.Rejected) { Say '重新設計失敗，沿用上一版設計，你的更正會放進題目補充。' 'Yellow'; break }
                $plan = $again
            }
        }
        $prefix = (Format-Question $Q $assets) + (Format-DesignBlock $plan.Text -Reviewed:$designReviewed)
        $designParts = $plan.Parts
    }
}
if ($Examples -eq 'on' -and $exampleCount -gt 0) {
    if (-not $prefix) { $prefix = Format-Question $Q $assets }
    $references = @(Get-ExampleRefs ($Q.Desc + "`n" + ($Q.Items -join "`n")) $exampleCount)
    $exampleBlock = Format-ExampleRefs $references
    Write-Utf8 (Join-Path $OutDir 'examples.txt') (($references | ForEach-Object { $_.Name }) -join ', ')
}

$answerPath = Join-Path $script:KeilDir 'answer.c'

function Backup-VerifiedToUsb([string]$Code, [int]$Item) {
    # 考場電腦有還原卡：每驗收一項就備份到隨身碟，當機重開也能接續
    if ($FeedbackDir) { return }
    try {
        $rootDrive = [IO.Path]::GetPathRoot($script:Root)
        foreach ($d in [IO.DriveInfo]::GetDrives()) {
            if ($d.DriveType -ne 'Removable' -or -not $d.IsReady) { continue }
            if ($d.RootDirectory.FullName -eq $rootDrive) { continue }
            if (-not (Test-Path -LiteralPath (Join-Path $d.RootDirectory.FullName 'NUC140_Offline_AI'))) { continue }
            $dst = Join-Path $d.RootDirectory.FullName ('NUC140_考場備份\' + (Split-Path -Leaf $OutDir))
            New-Item -ItemType Directory -Path $dst -Force | Out-Null
            Write-Utf8 (Join-Path $dst "verified_$Item.c") $Code
            Copy-Item -LiteralPath $QuestionFile -Destination (Join-Path $dst '題目.txt') -Force
            Say ("  已備份到隨身碟 {0}" -f $dst) 'DarkGray'
            return
        }
    } catch { }
}

$history = New-Object System.Collections.ArrayList
$verified = @{}
$feedbackRounds = @{}
$itemComplaints = @{}   # k -> list of user observations for this item (used to vary redo)
$script:ConfirmedFixes = @{}   # k -> 使用者對第 k 項的修正（該項驗收後才記，之後每輪提示都附上）
$redoBase = $null
$done = @()
if ($StartItem -gt 1 -and (Test-Path $answerPath)) {
    $code = Read-Utf8 $answerPath
    $done = @(1..($StartItem - 1))
} else {
    $code = Get-StartCode $assets $Base
}

function Save-Good([string]$c, [string]$name) {
    Write-Utf8 $answerPath $c
    Write-Utf8 (Join-Path $OutDir $name) $c
}

$k = $StartItem
while ($k -le $Q.Items.Count) {
    Say ''
    Say ("===== 第 {0} 項：{1}" -f $k, $Q.Items[$k - 1]) 'White'
    if (Test-TokenPressure) { Say '本題已達 80% token 預算，後續不附範例，最多修正一次。' 'Yellow' }
    $redo = $null -ne $redoBase
    $roundStart = if ($redo) { $redoBase } else { @{ Code=$code; Done=$done } }
    $redoBase = $null
    $guard = if ($ProtectVerified -eq 'on' -and $verified.Count) { New-VerificationGuard $verified $Q $designParts $roundStart.Code -Redo:$redo }
    $script:PatchForceFull = $false
    $prompt = Get-ItemPrompt $Q $assets $k $roundStart.Done $roundStart.Code $Base (Get-RoundPrefix $prefix $exampleBlock) $designParts
    $script:SeedOverride = $null; $script:TempOverride = $null
    if ($redo) {
        # 重做時一定要換寫法：固定 seed 會產生一模一樣的程式（S3 實測）。
        $script:SeedOverride = Get-Random -Minimum 1 -Maximum 2000000000
        $script:TempOverride = 0.6
        if ($itemComplaints.ContainsKey($k) -and $itemComplaints[$k].Count) {
            $prompt += "`n【這一項上一版在板子上的問題，這次要用不同的寫法避免】`n" + (($itemComplaints[$k] | ForEach-Object { '- ' + $_ }) -join "`n") + "`n"
        }
    }
    $goal = "加入第 $k 項：" + $Q.Items[$k - 1]
    $tag = if ($redo) { 'item{0}_redo_{1}' -f $k,(Get-Date -Format 'HHmmss_fff') } else { "item$k" }
    $res = Invoke-Round $sys $Q $assets $prompt $goal $OutDir $tag $roundStart.Code $prefix $designParts $k $exampleBlock $guard
    if ($res.Ok) {
        [void]$history.Add(@{ Code=$code; Done=$done })
        $code = $res.Code
        $done = @($roundStart.Done + $k | Sort-Object -Unique)
        $snapshot = if ($redo) { "$tag.c" } else { "step$($k)_ok.c" }
        Save-Good $code $snapshot
        Say ("第 {0} 項完成，已寫入 Keil\answer.c（可以 Build + Download 測試）" -f $k) 'Green'
        if ($redo) { Show-VerificationChecklist $Q $designParts $k }
    } else {
        Write-Utf8 $answerPath $code
        if ($res.Tool) { Say 'Keil 無法執行，請確認 Keil 安裝。' 'Red'; break }
        Say ("第 {0} 項未通過，已嘗試修正 {1} 次，保留上一版程式。" -f $k,$res.Rounds) 'Red'
    }
    Say ("本項（題目原文）：" + $Q.Items[$k - 1]) 'Cyan'
    if ($Auto) { $k++; continue }

    while ($true) {
        Say ''
        Say '請上板測試這一項。接下來：' 'White'
        Say '  直接按 Enter = 確認已驗收，做下一項'
        Say '  輸入問題描述 = 讓 AI 修正（例如：按5沒有開始、球碰到上面沒有反彈）'
        Say '  也可以輸入 1~9 選常見問題；要寫很長或多行就輸入 e（開記事本寫）'
        Say '  r = 這一項重做   u = 回到上一版   a = 剩下的項目自動做完   q = 結束'
        Say '  b = 回到最後驗收通過的版本   b 3 = 回到第 3 項驗收版本'
        Say '  ok 3 = 第 3 項以前都已經在板子上測過、都正確（AI 已經提前寫好），直接跳到第 4 項'
        if ($FeedbackDir) {
            $feedbackRound = [int]$feedbackRounds[$k]
            $feedbackFile = Join-Path $FeedbackDir "item$($k)_r$feedbackRound.txt"
            Say ("等待模擬驗收：" + (Split-Path -Leaf $feedbackFile)) 'Cyan'
            while (-not (Test-Path -LiteralPath $feedbackFile -PathType Leaf)) { Start-Sleep -Milliseconds 200 }
            $in = (Read-Utf8 $feedbackFile).Trim()
            $feedbackRounds[$k] = $feedbackRound + 1
            if ($in -eq 'skip' -or ($feedbackRound -ge 3 -and $in)) { $k++; break }
        } else {
            $in = [string](Read-OneLine '>')
            $in = $in.Trim()
            if ($in -eq 'e') {
                # 長回饋：用記事本寫，可以多行、不限字數；存檔關閉後送出
                $draft = Join-Path $OutDir ("feedback_item{0}_{1}.txt" -f $k, (Get-Date -Format 'HHmmss'))
                Write-Utf8 $draft "# 在下面寫這一項的問題，可以多行。寫完按 Ctrl+S 存檔，再關掉記事本。`r`n# 井字號開頭的行不會送出。全部空白 = 取消。`r`n"
                Say '  已開記事本：寫完存檔並關閉記事本，就會送出。' 'Cyan'
                Start-Process notepad.exe -ArgumentList ('"' + $draft + '"') -Wait
                $in = ((Read-Utf8 $draft) -split "`r?`n" | Where-Object { $_.Trim() -and $_.Trim() -notmatch '^#' } | ForEach-Object { $_.Trim() }) -join '；'
                if (-not $in) { Say '  沒有內容，取消。' 'Yellow'; continue }
                Say ('  送出：' + $in) 'Cyan'
            }
        }
        if ($in -eq '') {
            $verifiedPath = Join-Path $OutDir "verified_$k.c"
            Write-Utf8 $verifiedPath $code
            $verified[$k] = @{ Path=$verifiedPath; Done=@($done) }
            Say "第 $k 項已驗收，已存 verified_$k.c。" 'Green'
            if ($itemComplaints.ContainsKey($k) -and $itemComplaints[$k].Count) { $script:ConfirmedFixes[$k] = (@($itemComplaints[$k]) -join ' → ') }
            Backup-VerifiedToUsb $code $k
            $k++
            break
        }
        if ($in -match '^ok\s*(\d{1,2})$') {
            $upto = [int]$Matches[1]
            if ($upto -lt $k -or $upto -gt $Q.Items.Count) { Say ("請輸入 ok 加上 {0}~{1} 之間的項次。" -f $k, $Q.Items.Count) 'Yellow'; continue }
            for ($j = $k; $j -le $upto; $j++) {
                $verifiedPath = Join-Path $OutDir "verified_$j.c"
                Write-Utf8 $verifiedPath $code
                if ($done -notcontains $j) { $done = @($done + $j | Sort-Object -Unique) }
                $verified[$j] = @{ Path=$verifiedPath; Done=@($done) }
            }
            if ($itemComplaints.ContainsKey($k) -and $itemComplaints[$k].Count) { $script:ConfirmedFixes[$k] = (@($itemComplaints[$k]) -join ' → ') }
            Say ("第 {0}~{1} 項已驗收（板子上已經正確），直接跳到第 {2} 項。" -f $k, $upto, ($upto + 1)) 'Green'
            Backup-VerifiedToUsb $code $upto
            $k = $upto + 1
            break
        }
        if ($in -eq 'q') { Say '結束。Keil\answer.c 是最後一版可編譯的程式。'; exit 0 }
        if ($in -eq 'a') { $Auto = $true; $k++; break }
        if ($in -eq 'r') {
            $redoBase = $roundStart
            break
        }
        if ($in -match '^b(?:\s+(\d{1,9}))?$') {
            $target = if ($Matches[1]) { [int]$Matches[1] } else { $verified.Keys | Sort-Object -Descending | Select-Object -First 1 }
            if (-not $target -or -not $verified.ContainsKey($target)) {
                Say '找不到指定的已驗收版本。先實測並按 Enter 才會存檔。' 'Yellow'
                continue
            }
            $saved = $verified[$target]
            $code = Read-Utf8 $saved.Path
            $done = @($saved.Done)
            foreach ($later in @($verified.Keys | Where-Object { $_ -gt $target })) { $verified.Remove($later) }
            foreach ($later in @($script:ConfirmedFixes.Keys | Where-Object { $_ -gt $target })) { $script:ConfirmedFixes.Remove($later) }
            foreach ($later in @($itemComplaints.Keys | Where-Object { $_ -gt $target })) { $itemComplaints.Remove($later) }
            $history.Clear()
            $k = $target
            $roundStart = @{ Code=$code; Done=$done }
            Save-Good $code ('restore_verified_{0}_{1}.c' -f $target,(Get-Date -Format 'HHmmss_fff'))
            Say "已回到第 $k 項驗收版本，answer.c 已更新。按 Enter 可繼續下一項。" 'Green'
            Show-VerificationChecklist $Q $designParts $k
            continue
        }
        if ($in -eq 'u') {
            if ($history.Count -gt 0) {
                $h = $history[$history.Count - 1]
                $history.RemoveAt($history.Count - 1)
                $code = $h.Code
                $done = $h.Done
                Save-Good $code 'undo.c'
                Say '已回到上一版，answer.c 已更新。' 'Yellow'
            } else { Say '沒有上一版了。' 'Yellow' }
            continue
        }
        if (-not $FeedbackDir -and $in -match '^[1-9]$') {
            $in = $script:FeedbackSymptoms[[int]$in - 1]
            $extra = Read-OneLine '補充說明（可直接 Enter）'
            if ($extra -and $extra.Trim()) { $in += '。' + $extra.Trim() }
        }
        if (-not $itemComplaints.ContainsKey($k)) { $itemComplaints[$k] = New-Object System.Collections.ArrayList }
        [void]$itemComplaints[$k].Add($in)
        $script:SeedOverride = $null; $script:TempOverride = $null
        $sameIssue = $false
        if ($itemComplaints[$k].Count -ge 2 -and $in -notmatch '對了|正確|沒問題|OK') {
            # 只有和上一次回報「幾乎同一件事」才算重複回報（字元二元組重疊 >= 40%）
            $prevIn = [string]$itemComplaints[$k][$itemComplaints[$k].Count - 2]
            $bg = { param($s) $h = @{}; for ($q = 0; $q -lt $s.Length - 1; $q++) { $h[$s.Substring($q, 2)] = 1 }; $h }
            $a1 = & $bg $prevIn; $a2 = & $bg $in
            $common = @($a2.Keys | Where-Object { $a1.ContainsKey($_) }).Count
            $sameIssue = ($a2.Count -gt 0) -and (($common / [Math]::Max(1, [Math]::Min($a1.Count, $a2.Count))) -ge 0.4)
        }
        if ($sameIssue) {
            # 同一項第二次以上的回饋：換 seed 並稍微提高溫度，避免重複同樣的錯誤修法。
            $script:SeedOverride = Get-Random -Minimum 1 -Maximum 2000000000
            $script:TempOverride = 0.4
            $in = $in + '（這是這一項第 ' + $itemComplaints[$k].Count + ' 次回報同一類問題，前面的修法沒有改變板子上的行為，請重新檢查邏輯，不要只改註解。）'
        }
        $observation = Format-BoardFeedback $in $Q $designParts $k
        $script:PatchForceFull = $false
        $fixPrompt = Get-RepairPrompt $Q $assets $code $observation '修正使用者回報的問題，核對本項驗收' (Get-RoundPrefix $prefix $exampleBlock) $designParts $k
        $guard = if ($ProtectVerified -eq 'on') { New-VerificationGuard $verified $Q $designParts $code }
        $res = Invoke-Round $sys $Q $assets $fixPrompt ('修正：' + $in) $OutDir ("item{0}_user{1}" -f $k,(Get-Date -Format 'HHmmss_fff')) $code $prefix $designParts $k $exampleBlock $guard
        if ($res.Ok) {
            [void]$history.Add(@{ Code=$code; Done=$done })
            $code = $res.Code
            if ($done -notcontains $k) { $done = @($done + $k | Sort-Object -Unique) }
            Save-Good $code ("step{0}_fix_{1}.c" -f $k,(Get-Date -Format 'HHmmss_fff'))
            Say '已修正並編譯成功，answer.c 已更新，請再測一次。' 'Green'
            Show-ChangedParts $history[$history.Count - 1].Code $code
            Show-VerificationChecklist $Q $designParts $k
        } else {
            Write-Utf8 $answerPath $code
            Say '這次修正無法編譯，answer.c 維持原本版本。可以換個說法再描述一次。' 'Red'
        }
    }
}
Say ''
Say ('全部做完。完成並可編譯的項目：' + ($done -join ', ')) 'Green'
Write-Utf8 (Join-Path $OutDir 'final.c') $code
Write-Utf8 (Join-Path $OutDir 'done.txt') ($done -join ',')
} catch {
    if ([string]$_.Exception.Message -notmatch 'NUC140_USER_CANCEL') { throw }
    $script:UserCancelled = $true
    $resumeAt = if ($k) { [int]$k } else { $StartItem }
    try { Write-Utf8 (Join-Path $script:Root 'answers\resume_item.txt') ([string]$resumeAt) } catch {}
    if ($code) { try { Write-Utf8 (Join-Path $script:KeilDir 'answer.c') $code } catch {} }
    Say ''
    Say ('已中止（按了 Esc）。Keil\answer.c 是最後一版可編譯的程式；第 {0} 項以前驗收過的版本都保留在 {1}。' -f $resumeAt, $OutDir) 'Yellow'
} finally {
    if ($locked) { $projectLock.ReleaseMutex() }
    $projectLock.Dispose()
}
if ($script:UserCancelled) { exit 3 }
