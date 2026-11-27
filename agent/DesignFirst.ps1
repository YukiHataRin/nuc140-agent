# DesignFirst.ps1 - "design before code" + mechanical coverage checks (generic, question-independent)
# Requires AiCore.ps1 to be dot-sourced first (Read-Utf8, Format-Question ...).

# ------------------------------------------------------------------ design round prompt
function Get-DesignPrompt($Q, $Assets) {
    $s = Format-Question $Q $Assets
    $rmap = (1..$Q.Items.Count | ForEach-Object { $t = ($Q.Items[$_ - 1] -replace '\s+', ' '); "R$_＝" + $t.Substring(0, [Math]::Min(16, $t.Length)) }) -join '；'
    $s += @"

【這一輪的工作：先設計，不要寫程式】
請依完整題目寫出設計書，格式必須完全照下面六段、照這個順序，每段標題原樣保留。不要輸出任何 C 程式碼。
先寫「流程」把整個遊戲從開機到結束想清楚，再依流程拆需求。設計書總長 90 行以內；需求每行 40 字以內。

## 流程
給不會寫程式的人看的白話整理。依遊戲順序，每個狀態寫一段，例如【開機】【遊戲中】【暫停】【結束】，題目有幾個就寫幾個（題目寫「X 秒後才…」時要有等待狀態）。每段固定 5 行：
畫面：LCD 每一行顯示什麼字（靠左/置中/靠右）、圖片和圖形在哪。
七段與 LED：七段顯示什麼（靠右不補 0／補 0／全暗）；LED 亮哪幾顆、怎麼閃、減少時哪邊先熄。
音效：安靜，或什麼事件響幾 Hz 幾秒。
自動規則：每隔多久自動生成或移動什麼、碰到邊界或碰撞時怎樣、加分扣分。
按鍵與離開：每個有作用的鍵（含 PB15）按了做什麼；什麼條件切到哪個狀態；重來時哪些東西回到初始值。每個狀態都要有離開的方法。

## 核對
給不會寫程式的人 30 秒對照題目用，固定 5 行白話，不寫變數名、不寫函式名，題目沒提到的寫「題目沒提」：
按鍵：每個符號是哪顆數字鍵、按了做什麼（例如 S=按鍵5 開始）；哪些狀態下按鍵無效
LCD：每段文字在 Line 幾、靠左／置中／靠右
LED：開始亮哪幾顆、怎麼閃、減少時哪一邊先熄（用 1=亮 0=暗 由左到右寫出變化，例如 1111→0111→0011）
七段：開始顯示什麼、靠右還是靠左、補不補 0
邊界：物件碰到邊界時停住、反彈、消失還是從另一邊出現；數值加減到上下限時循環還是停住

## 需求
依上面的流程，把每一個得分項目拆成「不可再拆的小需求」，每行一個，編號 R<項目>.<序號>，例如 R2.1、R2.2。
R 後面的數字就是題目第幾項，共 $($Q.Items.Count) 項，R<k> 只寫題目第 k 項的內容，不可合併、錯位或搬到別項：$rmap。
每個小需求只講一件可以觀察到的事，題目裡的每一個數字（座標、尺寸、毫秒、px、分數、次數、頻率、範圍）都必須出現在某一行。
例：R3.2：每 100 ms 移動一次，每次 2 px（題目數字：100、2）

## 畫面
列出每個畫面元素：名稱、左上角座標或位置、寬高、用圖片(哪一張)或 Draw2D(哪個函式)、在哪些狀態顯示、屬於 背景/物件/文字 哪一層。15 行以內。

## 計時器
每個週期性的動作一個計時器，一行一個：名稱、週期 ms、在哪些狀態跑、做什麼。不同週期不能共用同一個計時器變數。暫停時哪些要停。15 行以內。

## 驗收
每個得分項目一行，格式：「驗收<項目>：怎麼操作 → 應該看到什麼」，寫成不會寫程式的人也能照著在板子上測的步驟。
"@
    return $s
}

# ------------------------------------------------------------------ parse design
function Get-DesignParts([string]$Text) {
    $req = @{}; $acc = @{}
    $acceptance = 0
    foreach ($l in ($Text -split "`r?`n")) {
        $t = $l.Trim() -replace '^(?:[-+*]|\d+[.)])\s+', ''
        $m = [regex]::Match($t, '^(?:\*\*|__|`)?R(\d+)\.(\d+)(?:\*\*|__|`)?\s*[:：]?\s*(.*)$')
        if ($m.Success -and $m.Groups[3].Value.Trim()) {
            $k = [int]$m.Groups[1].Value
            if (-not $req.ContainsKey($k)) { $req[$k] = @() }
            $req[$k] += ('R{0}.{1}' -f $m.Groups[1].Value, $m.Groups[2].Value) + '：' + $m.Groups[3].Value
            continue
        }
        $m = [regex]::Match($t, '^(?:#{3,6}\s+)?(?:\*\*|__|`)?驗收\s*(\d+)\s*(?:[（(]\s*\d+\s*分\s*[）)])?(?:\*\*|__|`)?\s*(?:[:：](?:\*\*|__|`)?\s*(.*))?$')
        if ($m.Success) {
            $acceptance = [int]$m.Groups[1].Value
            if ($m.Groups[2].Value.Trim()) { $acc[$acceptance] = $m.Groups[2].Value }
        } elseif ($t -match '^#{1,6}\s') {
            $acceptance = 0
        } elseif ($acceptance -gt 0 -and $t) {
            $acc[$acceptance] = ($acc[$acceptance] + ' ' + $t).Trim()
        }
    }
    return @{ Req = $req; Acc = $acc }
}

function Test-DesignComplete($Parts, [int]$ItemCount, [string]$Text) {
    $p = @()
    if ($Text) {
        foreach ($heading in @('流程','需求','畫面','計時器','驗收')) {
            if ($Text -notmatch "(?m)^##\s+$heading\s*$") { $p += "缺少標題 ## $heading。" }
        }
    }
    for ($k = 1; $k -le $ItemCount; $k++) {
        if (-not $Parts.Req.ContainsKey($k)) { $p += "第 $k 項沒有任何 R$k.x 需求。" }
        if (-not $Parts.Acc.ContainsKey($k)) { $p += "第 $k 項沒有「驗收$k：」那一行。" }
    }
    return $p
}

# ------------------------------------------------------------------ numbers in an item
function Get-ItemNumbers([string]$ItemText) {
    $t = $ItemText -replace '^\s*\d+\s*分\s*[｜|:：]', '' -replace '^\s*[★☆]?\s*\(?\d+\s*%\)\s*[A-Z]?\d*', ''
    $nums = @()
    foreach ($m in [regex]::Matches($t, '(?<![A-Za-z_\d.])(\d+(?:\.\d+)?)')) {
        $v = $m.Groups[1].Value
        if ([double]$v -le 1) { continue }
        if ($nums -notcontains $v) { $nums += $v }
    }
    return $nums
}

# numbers of item k that do not appear anywhere in the code (as n, n*1000 for seconds, or n/1000)
function Test-NumberCoverage([string]$Code, [string]$ItemText) {
    $clean = Remove-CommentsStrings $Code
    $missing = @()
    foreach ($n in (Get-ItemNumbers $ItemText)) {
        $alts = @($n)
        $d = [double]$n
        $alts += [string]([int]($d * 1000))
        if ($d -ge 1000 -and ($d % 1000) -eq 0) { $alts += [string]([int]($d / 1000)) }
        $found = $false
        foreach ($a in $alts) { if ($clean -match ('(?<![\w.])' + [regex]::Escape($a) + '(?:[uUlL]{0,2})(?![\w.])')) { $found = $true; break } }
        if (-not $found) { $missing += $n }
    }
    return $missing
}

# requirement tags R<k>.<n> of items 1..K that are not referenced by a comment in the code
function Test-ReqCoverage([string]$Code, $Parts, [int[]]$Items) {
    $missing = @()
    $pattern = @'
"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|(?<comment>//[^\r\n]*|/\*[\s\S]*?\*/)
'@
    $comments = ([regex]::Matches($Code, $pattern.Trim()) | ForEach-Object { $_.Groups['comment'].Value }) -join "`n"
    foreach ($k in $Items) {
        if (-not $Parts.Req.ContainsKey($k)) { continue }
        foreach ($r in $Parts.Req[$k]) {
            $id = ($r -split '：')[0]
            if ($comments -notmatch ('(?<![\w.])' + [regex]::Escape($id) + '(?![\w.])')) { $missing += $r }
        }
    }
    return $missing
}

# ------------------------------------------------------------------ text blocks to add to prompts
function Format-DesignBlock([string]$DesignText, [switch]$Reviewed) {
    $guidance = if ($Reviewed) {
        '原題優先。設計書裡「## 流程」「## 核對」是使用者看過、可能親手改過的版本：R 編號需求或其他段落和它們不一致時，一律以「## 流程」「## 核對」為準。'
    } else {
        '這份設計書尚未由使用者核對，只作參考；和題目原文或使用者補充衝突時，以題目原文和補充為準。'
    }
    return "`n【設計書】$guidance 程式需符合題意與設計，在對應程式碼旁以註解標上需求編號，例如 /* R3.2 */。`n" + $DesignText.Trim() + "`n"
}

function Save-ExamDesign([string]$Text, $Parts, [int]$Count, [string]$OutDir) {
    $Text | Set-Content -LiteralPath (Join-Path $OutDir 'design.md') -Encoding UTF8
    $steps = foreach ($k in 1..$Count) { "驗收${k}：" + $Parts.Acc[$k] }
    $steps | Set-Content -LiteralPath (Join-Path $OutDir '驗收步驟.txt') -Encoding UTF8
    foreach ($line in $steps) { Say $line 'Cyan' }
    return @{ Text=$Text; Parts=$Parts }
}

function Complete-DesignDraft($Q, [string]$Text) {
    $parts = Get-DesignParts $Text
    if (-not $parts.Req.Count -and -not $parts.Acc.Count) { return $null }
    $additions = @()
    foreach ($heading in @('流程','需求','畫面','計時器','驗收')) {
        if ($Text -notmatch "(?m)^##\s+$heading\s*$") {
            $additions += "## $heading"
            $additions += '此段未完整產出，依原題實作與驗收。'
        }
    }
    for ($k=1; $k -le $Q.Items.Count; $k++) {
        if (-not $parts.Req.ContainsKey($k)) {
            $line = "R${k}.1：" + $Q.Items[$k-1]
            $parts.Req[$k] = @($line)
            $additions += $line
        }
        if (-not $parts.Acc.ContainsKey($k)) {
            $parts.Acc[$k] = "依題目第 $k 項逐條測試"
            $additions += "驗收${k}：" + $parts.Acc[$k]
        }
    }
    if ($additions) { $Text = $Text.TrimEnd() + "`n`n## 工具依原題補齊`n" + ($additions -join "`n") }
    return @{ Text=$Text; Parts=$parts; Supplemented=[bool]$additions }
}

function New-ExamDesign($Q, $Assets, [string]$System, [string]$OutDir, [string]$Effort = 'low') {
    $basePrompt = Get-DesignPrompt $Q $Assets
    $prompt = $basePrompt
    for ($attempt=0; $attempt -lt 2; $attempt++) {
        Say ('第 0 輪：設計書（嘗試 {0}／2）' -f ($attempt + 1)) 'Cyan'
        $limit = [Math]::Min(4500, $script:MaxTokens)
        if ($limit -lt 256) { break }
        $answer = Invoke-Model $System $prompt -Effort $Effort -TokenLimit $limit
        Save-ModelMetrics $OutDir "design_$attempt" $answer
        Say ("    設計上限 {0} tokens，回覆 {1} tokens，結束原因 {2}" -f $limit,$answer.Tokens,$answer.Finish)
        $answer.Text | Set-Content -LiteralPath (Join-Path $OutDir "design_attempt_$attempt.md") -Encoding UTF8
        # 模型常把段標題寫成 **畫面** 或 ### 畫面：統一成 ## 畫面，避免被當成缺段、驗收吃進下一段
        $normText = [regex]::Replace($answer.Text, '(?m)^[ \t]*(?:#{1,6}[ \t]*)?\*{0,2}[ \t]*(需求|畫面|狀態|計時器|驗收|流程|核對)[ \t]*[:：]?[ \t]*\*{0,2}[ \t]*$', '## $1')
        $draft = Complete-DesignDraft $Q $normText
        if ($draft) {
            if ($draft.Supplemented) { Say '設計缺漏已依題目補齊，繼續產生程式。' 'Yellow' }
            return (Save-ExamDesign $draft.Text $draft.Parts $Q.Items.Count $OutDir)
        }
        $prompt = $basePrompt + "`n上一輪沒有可解析的需求或驗收。先列每項 R 編號，再列驗收。"
    }
    return @{ Rejected = '兩次設計均未輸出可解析內容。本題沿用題目原文產生程式。' }
}

function Format-CoverageProblems([string[]]$MissingReq, [string[]]$MissingNums, [int]$K) {
    $p = @()
    if ($MissingReq.Count -gt 0) {
        $p += '本項的下列需求找不到對應編號，請以實測確認功能：'
        $p += $MissingReq
    }
    if ($MissingNums.Count -gt 0) {
        $p += ('第 {0} 項題目裡的這些數字在程式中找不到：{1}。請確認每個數字都有照題目使用（建議用 #define 寫在最上面）；若確實已用別的寫法正確表示，就不用改。' -f $K, ($MissingNums -join '、'))
    }
    return $p
}
