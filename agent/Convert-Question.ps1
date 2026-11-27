param([string]$Path, [string]$Root, [switch]$NoOpen)
# 把助教的 PPTX（或從 PDF 複製出來的 .txt）轉成 題目.txt。完全離線，只用 PowerShell 內建功能。
$ErrorActionPreference = 'Stop'
if (-not $Root) { $Root = $env:NUC140_ROOT }
if (-not $Root) { $Root = Split-Path -Parent $PSScriptRoot }
$Root = (Resolve-Path -LiteralPath $Root).Path
if (-not $Path) { $Path = $env:NUC140_Q }
if (-not $Path) { $Path = (Read-Host '請把 PPTX 或 TXT 檔拖進這個視窗後按 Enter').Trim('"', ' ') }
if (-not (Test-Path -LiteralPath $Path)) { Write-Host "找不到檔案：$Path" -ForegroundColor Red; return }
$Path = (Resolve-Path -LiteralPath $Path).Path
$ext = [IO.Path]::GetExtension($Path).ToLower()
$utf8 = New-Object System.Text.UTF8Encoding($true)
$itemRe = '^\s*[★☆]?\s*(?:[\(（]\s*\d+\s*%\s*[\)）]|\d+\s*分\s*[｜|:：]|[A-Z]\d+\s)'
# 「階段介紹 P2」「結算內容 P6」「其餘優化 EX」這種一頁一個階段的格式（第二次上機考）：整個階段當一個得分項目
$stageRe = '^[\u4e00-\u9fff]{0,6}\s*(?:P\d{1,2}|EX\d?)\s*(?:【[^】]{1,12}】)?\s*$'

if ($ext -eq '.pdf') {
    Write-Host 'PDF 不能直接轉。請用 Edge 打開 PDF，按 Ctrl+A 全選、Ctrl+C 複製，' -ForegroundColor Yellow
    Write-Host '貼到記事本存成 題目原文.txt（存檔時編碼選 UTF-8），再把那個 txt 拖到這個工具上。' -ForegroundColor Yellow
    return
}

# ---- 1. 讀出段落（PPTX 以投影片為單位，TXT 全部當成一張）
$slides = New-Object System.Collections.ArrayList
$slideMedia = New-Object System.Collections.ArrayList   # 每頁的圖片／影片檔名（給 題目檢視.html）
if ($ext -eq '.pptx') {
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $zip = [System.IO.Compression.ZipFile]::OpenRead($Path)
    try {
        $imgDir = Join-Path $Root '題目圖片'
        $entries = @($zip.Entries | Where-Object { $_.FullName -match '^ppt/slides/slide(\d+)\.xml$' } |
            Sort-Object { [int]([regex]::Match($_.FullName, '(\d+)\.xml$').Groups[1].Value) })
        foreach ($e in $entries) {
            $sr = New-Object System.IO.StreamReader($e.Open(), [System.Text.Encoding]::UTF8)
            $xml = [xml]$sr.ReadToEnd(); $sr.Close()
            $ns = New-Object System.Xml.XmlNamespaceManager($xml.NameTable)
            $ns.AddNamespace('a', 'http://schemas.openxmlformats.org/drawingml/2006/main')
            $paras = New-Object System.Collections.ArrayList
            foreach ($node in $xml.SelectNodes('//a:p[not(ancestor::a:tbl)] | //a:tr', $ns)) {
                if ($node.LocalName -eq 'tr') {
                    $cells = @()
                    foreach ($tc in $node.SelectNodes('a:tc', $ns)) {
                        $cells += ((@($tc.SelectNodes('.//a:t', $ns)) | ForEach-Object { $_.InnerText }) -join ' ').Trim()
                    }
                    [void]$paras.Add('表格：' + ($cells -join ' ｜ '))
                } else {
                    [void]$paras.Add(((@($node.SelectNodes('.//a:t', $ns)) | ForEach-Object { $_.InnerText }) -join '').Trim())
                }
            }
            [void]$slides.Add($paras)
            # 這頁用到的圖片與影片（影片封面圖不列）
            $sm = New-Object System.Collections.ArrayList
            try {
                $num = [regex]::Match($e.FullName, '(\d+)\.xml$').Groups[1].Value
                $re = $zip.GetEntry("ppt/slides/_rels/slide$num.xml.rels")
                if ($re) {
                    $sr2 = New-Object System.IO.StreamReader($re.Open(), [System.Text.Encoding]::UTF8); $relText = $sr2.ReadToEnd(); $sr2.Close()
                    $slideText = $xml.OuterXml
                    $posters = @{}
                    foreach ($pm in [regex]::Matches($slideText, '<p:pic>.*?</p:pic>')) {
                        if ($pm.Value -match 'videoFile') { foreach ($em in [regex]::Matches($pm.Value, 'r:embed="([^"]+)"')) { $posters[$em.Groups[1].Value] = 1 } }
                    }
                    foreach ($rm in [regex]::Matches($relText, '<Relationship [^>]*>')) {
                        $rid = [regex]::Match($rm.Value, 'Id="([^"]+)"').Groups[1].Value
                        $tgt = [regex]::Match($rm.Value, 'Target="([^"]+)"').Groups[1].Value
                        if ($tgt -notmatch 'media/([^/"]+)$') { continue }
                        $name = $Matches[1]
                        $kind = if ($name -match '\.(mp4|m4v|mov|webm|wmv|avi)$') { 'video' } elseif ($name -match '\.(png|jpe?g|gif|bmp)$') { 'image' } else { '' }
                        if (-not $kind) { continue }
                        if ($kind -eq 'image' -and $posters.ContainsKey($rid)) { continue }
                        $dup = $false; foreach ($x in $sm) { if ($x.Name -eq $name) { $dup = $true } }
                        if (-not $dup) { [void]$sm.Add(@{ Name = $name; Kind = $kind }) }
                    }
                }
            } catch { }
            [void]$slideMedia.Add($sm)
        }
        $media = @($zip.Entries | Where-Object { $_.FullName -like 'ppt/media/*' -and $_.Length -gt 0 })
        if ($media.Count -gt 0) {
            if (-not (Test-Path -LiteralPath $imgDir)) { New-Item -ItemType Directory -Path $imgDir | Out-Null }
            foreach ($m in $media) {
                [System.IO.Compression.ZipFileExtensions]::ExtractToFile($m, (Join-Path $imgDir $m.Name), $true)
            }
        }
    } finally { $zip.Dispose() }
} elseif ($ext -eq '.txt') {
    # 從 PDF 複製出來的文字：長行後面接中文開頭的行 = 自動換行，接回去。頁碼在分類時處理。
    $raw = [IO.File]::ReadAllText($Path, [System.Text.Encoding]::UTF8)
    $paras = New-Object System.Collections.ArrayList
    $prevLong = $false
    foreach ($l in ($raw -split "`r?`n")) {
        $t = $l.Trim()
        if (-not $t) { $prevLong = $false; continue }
        $last = if ($paras.Count -gt 0) { [string]$paras[$paras.Count - 1] } else { '' }
        if ($prevLong -and $last -and $last -notmatch '[。！？]$' -and $t -notmatch $itemRe -and $t -match '^[\u4e00-\u9fff，。、）)]') {
            $paras[$paras.Count - 1] = $last + $t
        } else { [void]$paras.Add($t) }
        $prevLong = ($t.Length -ge 30)
    }
    if ($paras.Count -gt 0) { [void]$slides.Add($paras) }
} else {
    Write-Host '只支援 .pptx 或 .txt（PDF 請先複製成 txt）。' -ForegroundColor Red; return
}

# ---- 2. 分成「說明」和「得分項目」
$desc = New-Object System.Collections.ArrayList
$seen = @{}
$items = New-Object System.Collections.ArrayList
$itemSlides = New-Object System.Collections.ArrayList   # 每個得分項目在第幾頁
$slideNo = 0
$keyLabels = New-Object System.Collections.ArrayList
foreach ($paras in $slides) {
    $cur = $null
    $slideNo++
    foreach ($p in $paras) {
        $t = ($p -replace '[\r\n\t]+', ' ').Trim()
        if (-not $t) { continue }
        if ($t -match '^\d{1,2}$' -and ($ext -eq '.pptx' -or -not $cur)) { continue }   # 頁碼（txt 的項目中保留，因為可能是題目的數字）
        if ($t -match '^(?i)[\w ,]*(youtube|wikipedia)[\w ,]*$' -or $t -match '^(?i)link$') { continue }  # 連結文字
        if ($t.Length -le 8 -and $t -notmatch '[\u4e00-\u9fff0-9]') {   # 圖片上的按鍵標示，例如 S、- + >
            foreach ($k in ($t -split '\s+')) { if ($k -and -not $keyLabels.Contains($k)) { [void]$keyLabels.Add($k) } }
            continue
        }
        if ($t -match '^Q\d+\s*[\.．]' -or $seen.ContainsKey($t)) {      # 每頁重複的標題：結束目前項目
            if ($cur) { [void]$itemSlides.Add($slideNo); [void]$items.Add(($cur -replace '；\d{1,2}$', '')); $cur = $null }
            if (-not $seen.ContainsKey($t)) { $seen[$t] = 1; [void]$desc.Add($t) }
            continue
        }
        if ($t -match $stageRe -or ($t -match '^以下功能要求共\s*\d+\s*%' -and -not $cur -and $desc.Count -gt 0 -and [string]$desc[$desc.Count - 1] -match $stageRe)) {
            if ($t -match '^以下功能要求共') { $t = [string]$desc[$desc.Count - 1] + '：' + $t; $desc.RemoveAt($desc.Count - 1) }
            if ($cur) { [void]$itemSlides.Add($slideNo); [void]$items.Add($cur) }
            $cur = $t
            continue
        }
        if ($t -match $itemRe) {
            if ($cur) { [void]$itemSlides.Add($slideNo); [void]$items.Add($cur) }
            $cur = $t
        } elseif ($cur) {
            $cur = $cur + '；' + $t
        } elseif (-not $seen.ContainsKey($t)) {
            $seen[$t] = 1; [void]$desc.Add($t)
        }
    }
    if ($cur) { [void]$itemSlides.Add($slideNo); [void]$items.Add(($cur -replace '；\d{1,2}$', '')) }
}

# ---- 3. 寫出 題目.txt
$out = Join-Path $Root '題目.txt'
if (Test-Path -LiteralPath $out) {
    Copy-Item -LiteralPath $out -Destination (Join-Path $Root ('題目_備份_' + (Get-Date -Format 'HHmmss') + '.txt'))
}
$sb = New-Object System.Text.StringBuilder
[void]$sb.AppendLine(($desc -join "`r`n"))
[void]$sb.AppendLine('')
$labels = if ($keyLabels.Count -gt 0) { '（題目圖片上的按鍵標示：' + ($keyLabels -join ' ') + '）' } else { '' }
[void]$sb.AppendLine('按鍵對應：請填寫' + $labels + '，例如 S=按鍵5，-=按鍵4，+=按鍵6，>=按鍵8')
[void]$sb.AppendLine('補充：（題目圖片或影片看到、但文字沒寫的規則，用白話寫在這裡；沒有就刪掉這行）')
[void]$sb.AppendLine('圖片: ')
foreach ($it in $items) { [void]$sb.AppendLine('* ' + $it) }
[IO.File]::WriteAllText($out, $sb.ToString(), $utf8)

# ---- 3b. 缺漏檢查（固定規則，不用 AI）
$gapRep = $null; $slideGaps = @{}
$qc = Join-Path $Root 'ai\QuestionCheck.ps1'
if (Test-Path -LiteralPath $qc) {
    try {
        . $qc
        $media = if ($ext -eq '.pptx') { $slideMedia } else { $null }
        $isl = if ($ext -eq '.pptx') { $itemSlides } else { $null }
        $gapRep = Get-QuestionGapReport @($items | ForEach-Object { [string]$_ }) '按鍵對應：請填寫' $isl $media
        $gapText = "題目缺漏清單（補在題目.txt 那一項的下面一行，存檔後 04 開跑前會再檢查一次）`r`n" + (Format-QuestionGapReport $gapRep)
        [IO.File]::WriteAllText((Join-Path $Root '題目_缺漏清單.txt'), $gapText, $utf8)
        foreach ($r in $gapRep) {
            $sn = if ($r.Item -gt 0 -and $isl -and $r.Item -le $isl.Count) { [int]$isl[$r.Item - 1] } else { 0 }
            if (-not $slideGaps.ContainsKey($sn)) { $slideGaps[$sn] = New-Object System.Collections.ArrayList }
            $gmsg = if ($r.Item -gt 0) { '第 ' + $r.Item + ' 項：' + $r.Msg } else { $r.Label + '：' + $r.Msg }
            [void]$slideGaps[$sn].Add($gmsg)
        }
    } catch { Write-Host ('缺漏檢查失敗：' + $_.Exception.Message) -ForegroundColor Yellow }
}

# ---- 4. 題目檢視.html：每頁文字旁邊放這頁的圖片和影片，可以量 LCD 座標、算速度（完全離線）
$viewer = $null
if ($ext -eq '.pptx') {
    try {
        $tpl = Join-Path $Root 'ai\viewer_template.html'
        if (-not (Test-Path -LiteralPath $tpl)) { $tpl = Join-Path $PSScriptRoot 'viewer_template.html' }
        if (Test-Path -LiteralPath $tpl) {
            function JsStr([string]$s) {
                $b = New-Object System.Text.StringBuilder; [void]$b.Append('"')
                foreach ($ch in $s.ToCharArray()) {
                    switch ($ch) { '"' { [void]$b.Append('\"') } '\' { [void]$b.Append('\\') } "`n" { [void]$b.Append('\n') } "`r" { } "`t" { [void]$b.Append(' ') } '<' { [void]$b.Append('\u003c') } default { [void]$b.Append($ch) } }
                }
                [void]$b.Append('"'); return $b.ToString()
            }
            $js = New-Object System.Text.StringBuilder
            [void]$js.Append('{"source":' + (JsStr ([IO.Path]::GetFileName($Path))) + ',"slides":[')
            for ($si = 0; $si -lt $slides.Count; $si++) {
                if ($si -gt 0) { [void]$js.Append(',') }
                $txt = @($slides[$si] | Where-Object { $_ -and $_.Trim() } | ForEach-Object { JsStr $_ })
                $med = @(); if ($si -lt $slideMedia.Count) { $med = @($slideMedia[$si] | ForEach-Object { '{"name":' + (JsStr $_.Name) + ',"kind":"' + $_.Kind + '"}' }) }
                $gp = @(); if ($slideGaps.ContainsKey($si + 1)) { $gp = @($slideGaps[$si + 1] | ForEach-Object { JsStr $_ }) }
                [void]$js.Append('{"n":' + ($si + 1) + ',"text":[' + ($txt -join ',') + '],"media":[' + ($med -join ',') + '],"gaps":[' + ($gp -join ',') + ']}')
            }
            $gg = @(); if ($slideGaps.ContainsKey(0)) { $gg = @($slideGaps[0] | ForEach-Object { JsStr $_ }) }
            [void]$js.Append('],"gaps":[' + ($gg -join ',') + ']}')
            $html = [IO.File]::ReadAllText($tpl, [System.Text.Encoding]::UTF8)
            $data = $js.ToString()
            $html = [regex]::Replace($html, '/\*__DATA__\*/.*?/\*__END__\*/', { param($m) $data }, 'Singleline')
            $viewer = Join-Path $Root '題目檢視.html'
            [IO.File]::WriteAllText($viewer, $html, (New-Object System.Text.UTF8Encoding($false)))
        }
    } catch { Write-Host ('題目檢視.html 產生失敗：' + $_.Exception.Message) -ForegroundColor Yellow; $viewer = $null }
}

Write-Host ''
Write-Host ("已轉出 {0} 個得分項目，存到 題目.txt" -f $items.Count) -ForegroundColor Green
if ($items.Count -eq 0) { Write-Host '沒有找到 (5%) 這種項目標記，請手動在每個得分項目前面加 *' -ForegroundColor Yellow }
if ($ext -eq '.pptx') { Write-Host '題目裡的圖片已經存到 題目圖片 資料夾，可以打開來看。' -ForegroundColor Cyan }
if ($gapRep) {
    Write-Host ''
    Write-Host ("缺漏檢查：有 {0} 個地方要補（清單在 題目_缺漏清單.txt，題目檢視.html 每頁上方也有）：" -f $gapRep.Count) -ForegroundColor Yellow
    Write-Host (Format-QuestionGapReport $gapRep) -ForegroundColor Yellow
}
if ($viewer) { Write-Host '已產生 題目檢視.html：每頁文字旁邊有這頁的圖片和影片，可以逐格看影片、量 LCD 座標和速度（離線可用）。' -ForegroundColor Cyan }
Write-Host '請在記事本裡做三件事：1. 填好「按鍵對應」 2. 把圖片才看得到的規則寫進「補充」 3. 助教的 BMP 複製到「題目圖片」資料夾，「圖片:」後面寫檔名（不用 .bmp）或留空。存檔後再執行 04_AI寫程式.bat。' -ForegroundColor Yellow
if (-not $NoOpen) { Start-Process notepad.exe -ArgumentList ('"' + $out + '"') }
if (-not $NoOpen -and $viewer) { Start-Process -FilePath $viewer }
