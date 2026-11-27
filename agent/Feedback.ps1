$script:FeedbackSymptoms = @(
    '畫面完全沒變／沒反應', '有殘影或舊圖沒消失', '閃爍或畫面破掉',
    '速度太快或太慢', '按鍵沒反應或按一次動很多次', '位置不對／跑出畫面／方向相反',
    '數字或七段顯示不對', '碰撞／判定／計分不對', '結束或重來的狀態不對'
)

function Get-AcceptanceLine($Q, $Parts, [int]$Item) {
    # 設計書的「驗收N」常常和題目第 N 項錯位，一律用題目原文
    return $Q.Items[$Item - 1]
}

function Format-BoardFeedback([string]$Observation, $Q, $Parts, [int]$Item) {
    $acceptance = Get-AcceptanceLine $Q $Parts $Item
    if ($Observation -match '當機|當掉|死當|凍結|卡死|整個卡住|重開機|自己重置|亂碼') {
        $Observation += '（當機或亂碼的常見原因，請逐一檢查：1. char 陣列太小，sprintf 寫進去會爆，一律改成 char buf[24]；2. 陣列索引超出範圍，例如刪除或移動元素時 i 到了 n；3. 除以 0 或對 0 取餘數；4. 迴圈的結束條件永遠不成立）'
    }
    return "使用者在板子上觀察到：$Observation。 目前項目：第 $Item 項 $acceptance。 請先用一句話推論最可能的原因（哪個變數、條件或數值），再修改。只改使用者這次提到的問題；使用者說「對了／正確」的部分和沒提到的功能，程式碼保持原樣，不要重寫。"
}

function New-VerificationGuard($Verified, $Q, $Parts, [string]$PreviousCode, [switch]$Redo) {
    $items = @($Verified.Keys | Sort-Object)
    if (-not $items) { return $null }
    $checks = foreach ($item in $items) { "第 $item 項：" + (Get-AcceptanceLine $Q $Parts $item) }
    $prompt = "已驗收、不能改壞的項目：" + [Environment]::NewLine + ($checks -join [Environment]::NewLine)
    $prompt += [Environment]::NewLine + '只修改跟問題直接相關的程式。其他函式、變數、數值、計時原樣保留，不要重新命名或重排程式。'
    return @{ Items=$items; Code=$PreviousCode; Prompt=$prompt; Redo=$Redo.IsPresent }
}

function Get-CommentRequirementTags([string]$Code) {
    $pattern = @'
"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|(?<comment>//[^\r\n]*|/\*[\s\S]*?\*/)
'@
    foreach ($comment in [regex]::Matches($Code,$pattern.Trim())) {
        foreach ($tag in [regex]::Matches($comment.Groups['comment'].Value,'(?<![\w.])R(\d+)\.\d+(?![\w.])')) {
            $tag.Value
        }
    }
}

function Get-GlobalNames([string]$CleanCode, $Functions) {
    $top = [regex]::Replace($CleanCode,'(?m)^[ \t]*#.*(?:\r?\n|$)','')
    foreach ($body in $Functions.Values) { $top = $top.Replace($body, ';') }
    # Replace balanced aggregates so fields and initializer lists are not treated as globals.
    $top = [regex]::Replace($top,'\{(?:[^{}]+|\{(?<nested>)|\}(?<-nested>))*(?(nested)(?!))\}','{}')
    foreach ($statement in ($top -split ';')) {
        $declaration = $statement.Trim()
        if (-not $declaration -or $declaration -match '^(?:typedef\b|(?:struct|union|enum)\s+\w+\s*$)') { continue }
        if ($declaration.EndsWith('{}') -and $declaration -notmatch '=') { continue }
        foreach ($part in ($declaration -split ',(?![^(]*\))(?![^\[]*\])')) {
            $declarator = ($part -split '=', 2)[0].Trim()
            if ($declarator -match '\(\s*\*\s*([A-Za-z_]\w*)\s*\)') {
                $Matches[1]
            } elseif ($declarator -notmatch '\(' -and $declarator -match '\b([A-Za-z_]\w*)\s*(?:\[[^\]]*\]\s*)*$') {
                $Matches[1]
            }
        }
    }
}

function Get-ChangedLineCount([string[]]$Old, [string[]]$New) {
    # A longest common subsequence does not count every shifted line as a change.
    $common = [int[]]::new($New.Count + 1)
    foreach ($line in $Old) {
        $diagonal = 0
        for ($i=1; $i -le $New.Count; $i++) {
            $above = $common[$i]
            if ($line -ceq $New[$i-1]) { $common[$i] = $diagonal + 1 }
            else { $common[$i] = [Math]::Max($common[$i-1],$above) }
            $diagonal = $above
        }
    }
    return [Math]::Max($Old.Count,$New.Count) - $common[$New.Count]
}

function Get-RemovedLineCount([string[]]$Old, [string[]]$New) {
    $common = [int[]]::new($New.Count + 1)
    foreach ($line in $Old) {
        $diagonal = 0
        for ($i=1; $i -le $New.Count; $i++) {
            $above = $common[$i]
            if ($line -ceq $New[$i-1]) { $common[$i] = $diagonal + 1 }
            else { $common[$i] = [Math]::Max($common[$i-1],$above) }
            $diagonal = $above
        }
    }
    return $Old.Count - $common[$New.Count]
}

function Test-VerificationGuard($Guard, [string]$Code) {
    $problems = @()
    $affected = @()
    $oldTags = @(Get-CommentRequirementTags $Guard.Code | Sort-Object -Unique)
    $newTags = @(Get-CommentRequirementTags $Code | Sort-Object -Unique)
    foreach ($item in $Guard.Items) {
        $removed = @($oldTags | Where-Object { $_ -match "^R$($item)\." -and $_ -cnotin $newTags })
        if ($removed) {
            # 標籤只是註解：模型常常改寫時漏掉，功能其實還在。為了這個整輪重送太浪費時間（考場一輪 10 分鐘以上），改成只提醒。
            Say ("    提醒：第 $item 項的程式標籤（$($removed -join '、')）不見了，可能只是註解被刪掉；若第 $item 項在板子上變怪，打 b $item 回到驗收版本。") 'DarkYellow'
        }
    }

    $oldClean = Remove-CommentsStrings $Guard.Code
    $newClean = Remove-CommentsStrings $Code
    $oldFunctions = Get-Functions $oldClean
    $newFunctions = Get-Functions $newClean
    $removedFunctions = @($oldFunctions.Keys | Where-Object { $_ -cnotin $newFunctions.Keys } | Sort-Object)
    $newGlobals = @(Get-GlobalNames $newClean $newFunctions | Sort-Object -Unique)
    $removedGlobals = @(Get-GlobalNames $oldClean $oldFunctions | Sort-Object -Unique | Where-Object { $_ -cnotin $newGlobals })
    # 刪除函式／全域變數只提示、不重送：S3 實測顯示，修正「尚未驗收」的項目時刪掉它自己的變數是合理的，
    # 若強制保留會讓模型退回舊邏輯。已驗收項目的保護靠 R 標籤與改動量檢查。
    $notes = @()
    if ($removedFunctions) { $notes += '刪除了函式 ' + ($removedFunctions -join '、') }
    if ($removedGlobals) { $notes += '刪除了全域變數 ' + ($removedGlobals -join '、') }
    if ($notes) { Say ('    提醒：' + ($notes -join '；') + '。若前面已驗收的項目變怪，請打 b 回到驗收版本。') 'DarkYellow' }

    if (-not $Guard.Redo) {
        $oldLines = @($Guard.Code -split '\r?\n' | ForEach-Object { $_.TrimEnd() })
        $newLines = @($Code -split '\r?\n' | ForEach-Object { $_.TrimEnd() })
        $threshold = [Math]::Max(40, [Math]::Ceiling(0.35 * $oldLines.Count))
        # 只計「舊程式被刪掉或改掉的行」；新增的行（加新項目）不算，避免加功能時誤判。
        $changed = Get-RemovedLineCount $oldLines $newLines
        if ($changed -gt $threshold) {
            $problems += "改動量：原本的程式有 $changed 行被刪掉或改掉，超過 $threshold 行。改太多，只改相關部分，原本的行保持不變。"
            $affected += $Guard.Items
        }
    }
    return @{Problems=$problems; Items=@($affected | Sort-Object -Unique)}
}

function Show-VerificationChecklist($Q, $Parts, [int]$Item) {
    Say '請重新測試：' 'Yellow'
    foreach ($k in 1..$Item) {
        $t = [string](Get-AcceptanceLine $Q $Parts $k)
        if ($t.Length -gt 46) { $t = $t.Substring(0, 46) + '…' }
        Say ("第 $k 項：" + $t) 'Yellow'
    }
}

# 修正後告訴使用者「這次改到哪些函式」，只需要重測和那些函式有關的已驗收項目
function Get-CFunctionMap([string]$Code) {
    # Keep literal bytes significant while hiding braces and comment markers in them.
    $tokens = '"(?:\\.|[^"\\])*"|''(?:\\.|[^''\\])*''|/\*[\s\S]*?\*/|//[^\r\n]*'
    $clean = [regex]::Replace($Code, $tokens, {
        param($m)
        if ($m.Value.StartsWith('/')) { return ' ' }
        $literal = [Text.Encoding]::UTF8.GetBytes($m.Value)
        return '@L' + [Convert]::ToBase64String($literal) + '@'
    })
    $map = [ordered]@{}
    $rx = [regex]'(?m)^[A-Za-z_][\w \t\*]*?\b([A-Za-z_]\w*)\s*\([^;{)]*\)\s*\{'
    $outside = $clean
    foreach ($m in $rx.Matches($clean)) {
        $name = $m.Groups[1].Value
        if ($name -in @('if', 'for', 'while', 'switch')) { continue }
        $i = $m.Index + $m.Length; $depth = 1
        while ($i -lt $clean.Length -and $depth -gt 0) { $c = $clean[$i]; if ($c -eq '{') { $depth++ } elseif ($c -eq '}') { $depth-- }; $i++ }
        $span = $clean.Substring($m.Index, $i - $m.Index)
        $map[$name] = ($span -replace '\s+', '')
        $outside = $outside.Replace($span, '')
    }
    $map['(全域變數與 #define)'] = ($outside -replace '\s+', '')
    return $map
}

function Show-ChangedParts([string]$Old, [string]$New) {
    try {
        $a = Get-CFunctionMap $Old; $b = Get-CFunctionMap $New
        $plain = @{ app_key = '按鍵反應'; app_draw = '畫面／七段／LED 顯示'; app_tick = '計時、移動、自動規則'; app_init = '開機狀態'; app_pb15 = 'PB15' }
        $list = @()
        foreach ($n in $b.Keys) {
            $label = if ($plain.ContainsKey($n)) { "$($plain[$n])($n)" } else { $n }
            if (-not $a.Contains($n)) { $list += "$label 新增" } elseif ($a[$n] -ne $b[$n]) { $list += $label }
        }
        foreach ($n in $a.Keys) { if (-not $b.Contains($n)) { $list += "$n 刪除" } }
        if ($list.Count -eq 0) { Say '這次程式邏輯沒有改變（只改了註解或空白）。' 'Yellow'; return }
        Say ('這次改到：' + ($list -join '、') + '。已驗收的項目裡，和這些有關的要再快速按一次。') 'Yellow'
    } catch { }
}
