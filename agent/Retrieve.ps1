# Retrieve.ps1 - pick verified mechanism examples (ai\examples_next\e*.c) whose keywords appear in the question.
# Each example's first comment line contains "（關鍵字：k1 k2 k3 ...）".
function Get-ExampleRefs([string]$QuestionText, [int]$Max = 2) {
    $dir = Join-Path $script:AiDir 'examples_next'
    if (-not (Test-Path -LiteralPath $dir)) { return @() }
    $scored = @()
    foreach ($f in Get-ChildItem -LiteralPath $dir -Filter 'e*.c' | Sort-Object Name) {
        $txt = Read-Utf8 $f.FullName
        $m = [regex]::Match($txt, '關鍵字：([^）]+)）')
        if (-not $m.Success) { continue }
        $kws = $m.Groups[1].Value -split '\s+' | Where-Object { $_.Length -ge 2 }
        $hits = @($kws | Where-Object { $QuestionText.IndexOf($_, [StringComparison]::OrdinalIgnoreCase) -ge 0 })
        $score = 0
        foreach ($h in $hits) { $score += [math]::Min(3, $h.Length) }   # longer keywords count more
        if ($score -ge 4) { $scored += New-Object psobject -Property @{ Name = $f.Name; Score = $score; Text = $txt; Hits = ($hits -join ' ') } }
    }
    return @($scored | Sort-Object -Property @{Expression='Score';Descending=$true}, @{Expression='Name';Descending=$false} | Select-Object -First $Max)
}

function Format-ExampleRefs($Refs) {
    if (-not $Refs -or $Refs.Count -eq 0) { return '' }
    $s = "`n【參考機制範例】以下程式已在板子模擬器驗證過，可以照它的寫法（狀態、計時器、物件池、格子、碰撞、重設）。" +
         "但數值、按鍵、規則、畫面一律以本題為準，範例裡本題沒有要求的功能不要放進來。`n"
    foreach ($r in $Refs) { $s += "`n// ---- 範例 " + $r.Name + "（相關關鍵字：" + $r.Hits + "）----`n``````c`n" + $r.Text.Trim() + "`n```````n" }
    return $s
}
