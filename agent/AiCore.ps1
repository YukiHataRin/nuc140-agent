# AiCore.ps1 - shared functions for the offline exam assistant (Windows PowerShell 5.1 compatible)
$ErrorActionPreference = 'Stop'
$script:AiDir   = $PSScriptRoot
$script:Root    = Split-Path -Parent $PSScriptRoot
$script:KeilDir = Join-Path $script:Root 'Keil'
$script:Url     = 'http://127.0.0.1:18088'
$script:MaxRepair = 2
$script:MaxTokens = 5000
$script:QuestionTokenBudget = 0
$script:QuestionTokensUsed = 0
$script:ActiveModel = 'primary'
$script:ModelEffort = 'medium'
$script:Log = $null
. (Join-Path $PSScriptRoot 'Retrieve.ps1')
. (Join-Path $PSScriptRoot 'Patch.ps1')
. (Join-Path $PSScriptRoot 'SimCheck.ps1')
$script:PatchMode = $false      # Ask2 -Patch on：有現成程式時只請模型輸出改動的部分
$script:PatchForceFull = $false # 上一次補丁合併失敗：下一次改回完整輸出
$script:ReuseThought = $false   # 想太久被打斷時，把上一次的思考筆記交給重送（實驗中）

function Set-ExamLibrary([string]$Library) {
    $v2 = Join-Path $script:KeilDir 'v2'
    $backup = Join-Path $v2 '_v2_backup'
    $files = @('exam.h','exam_core.c','exam_hw.h','exam_hw_nuc140.c','sim\exam_hw_sim.c')
    if (-not (Test-Path -LiteralPath (Join-Path $backup 'READY'))) {
        foreach ($file in $files) {
            $target = Join-Path $backup $file
            New-Item -ItemType Directory -Force -Path (Split-Path -Parent $target) | Out-Null
            Copy-Item -LiteralPath (Join-Path $v2 $file) -Destination $target -Force
        }
        Write-Utf8 (Join-Path $backup 'READY') 'v2'
    }
    $source = if ($Library -eq 'next') { Join-Path $v2 'next' } else { $backup }
    $pending = @()
    foreach ($file in $files) {
        $target = Join-Path $v2 $file
        $before = [IO.File]::ReadAllBytes($target)
        $after = [IO.File]::ReadAllBytes((Join-Path $source $file))
        if (-not [Collections.StructuralComparisons]::StructuralEqualityComparer.Equals($before, $after)) {
            $pending += @{ Path=$target; Before=$before; After=$after }
        }
    }
    $written = @()
    try {
        foreach ($entry in $pending) {
            $written += $entry
            [IO.File]::WriteAllBytes($entry.Path, $entry.After)
        }
    } catch {
        foreach ($entry in $written) { [IO.File]::WriteAllBytes($entry.Path, $entry.Before) }
        throw
    }
}

function Read-Utf8([string]$Path) { return [IO.File]::ReadAllText($Path, [Text.Encoding]::UTF8) }
function Write-Utf8([string]$Path, [string]$Text) {
    $dir = Split-Path -Parent $Path
    if ($dir -and -not (Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Path $dir -Force | Out-Null }
    [IO.File]::WriteAllText($Path, $Text, (New-Object Text.UTF8Encoding($false)))
}
function Say([string]$Text, [string]$Color = 'Gray') {
    Write-Host $Text -ForegroundColor $Color
    if ($script:Log) { [IO.File]::AppendAllText($script:Log, $Text + "`r`n", [Text.Encoding]::UTF8) }
}

# ------------------------------------------------------------------ prompt pieces
function Get-SystemPrompt([string]$Library = 'v2') {
    $rules = Read-Utf8 (Join-Path $script:AiDir 'rules.txt')
    if ($Library -eq 'next') { $rules += "`n" + (Read-Utf8 (Join-Path $script:AiDir 'rules_next.txt')) }
    $hdr   = Read-Utf8 (Join-Path $script:KeilDir 'v2\exam.h')
    $ex    = Read-Utf8 (Join-Path $script:AiDir 'example.c')
    return $rules + "`n" + $hdr + "`n`n下面是可執行的 API 演示。僅參考回呼分工，按鍵、流程和數值以題目為準。`n``````c`n" + $ex + "`n``````"
}

# ------------------------------------------------------------------ BMP -> ExBitmap (auto)
function Find-QuestionBmp([string]$Name, [switch]$QuestionDirOnly) {
    $clean = ($Name -replace '(?i)\.(bmp|h)$', '').Trim()
    $dirs = if ($QuestionDirOnly) { @((Join-Path $script:Root '題目圖片')) } else { @((Join-Path $script:Root '題目圖片'), (Join-Path $script:KeilDir 'assets'), $script:Root) }
    foreach ($d in $dirs) {
        if (-not (Test-Path -LiteralPath $d)) { continue }
        $all = @(Get-ChildItem -LiteralPath $d -File | Where-Object { $_.Extension -ieq '.bmp' })
        $hit = @($all | Where-Object { $_.BaseName -ieq $clean })
        if ($hit.Count -eq 0) { $hit = @($all | Where-Object { $_.BaseName.ToLower().StartsWith($clean.ToLower()) }) }
        if ($hit.Count -ge 1) { return $hit[0].FullName }
    }
    return $null
}

function Get-BmpCName([string]$Base) {
    $c = ($Base -replace '[^A-Za-z0-9_]', '_').Trim('_').ToLower()
    if (-not $c -or ($Base -match '[^\x00-\x7F]')) {
        # 中文或特殊符號檔名：用固定雜湊避免兩張圖撞名
        $sum = 0; foreach ($b in [Text.Encoding]::UTF8.GetBytes($Base)) { $sum = ($sum * 31 + $b) -band 0xFFFF }
        $c = ('pic_{0:x4}' -f $sum)
    }
    if ($c -match '^[0-9]') { $c = 'p' + $c }
    return $c
}

function Get-AllQuestionBmps {
    $d = Join-Path $script:Root '題目圖片'
    if (-not (Test-Path -LiteralPath $d)) { return @() }
    Add-Type -AssemblyName System.Drawing
    $ok = @()
    foreach ($f in (Get-ChildItem -LiteralPath $d -File | Where-Object { $_.Extension -ieq '.bmp' })) {
        try {
            $img = New-Object System.Drawing.Bitmap $f.FullName; $w = $img.Width; $h = $img.Height; $img.Dispose()
            if ($w -le 128 -and $h -le 64) { $ok += $f.BaseName } else { Write-Host ("  略過 {0}（{1}x{2}，超過 LCD 128x64，不是素材）" -f $f.Name, $w, $h) -ForegroundColor DarkGray }
        } catch { Write-Host ("  略過 {0}（讀不出來）" -f $f.Name) -ForegroundColor DarkGray }
    }
    return $ok
}

function ConvertTo-ExBitmapHeader([string]$BmpPath, [int]$Threshold = 128) {
    Add-Type -AssemblyName System.Drawing
    $base = [IO.Path]::GetFileNameWithoutExtension($BmpPath)
    $c = Get-BmpCName $base
    $img = New-Object System.Drawing.Bitmap $BmpPath
    try {
        $w = $img.Width; $h = $img.Height
        if ($w -gt 128 -or $h -gt 64) { throw "圖片 $base 是 ${w}x${h}，超過 LCD 128x64" }
        $dark = New-Object 'bool[,]' $w, $h
        $nDark = 0
        for ($y = 0; $y -lt $h; $y++) { for ($x = 0; $x -lt $w; $x++) {
            $px = $img.GetPixel($x, $y)
            $lum = 0.299 * $px.R + 0.587 * $px.G + 0.114 * $px.B
            $on = ($px.A -ge 128) -and ($lum -lt $Threshold)
            $dark[$x, $y] = $on; if ($on) { $nDark++ } } }
    } finally { $img.Dispose() }
    $pages = [int][Math]::Ceiling($h / 8)
    $bytes = New-Object System.Collections.Generic.List[string]
    for ($pg = 0; $pg -lt $pages; $pg++) { for ($x = 0; $x -lt $w; $x++) {
        $v = 0
        for ($b = 0; $b -lt 8; $b++) { $yy = $pg * 8 + $b; if ($yy -lt $h -and $dark[$x, $yy]) { $v = $v -bor (1 -shl $b) } }
        $bytes.Add(('0x{0:x2}' -f $v)) } }
    $sb = New-Object System.Text.StringBuilder
    $guard = 'ASSET_AUTO_' + $c.ToUpper() + '_H'
    [void]$sb.AppendLine("/* 由 $base.bmp 自動轉換：${w}x${h}，黑點=1，閾值 $Threshold */")
    [void]$sb.AppendLine("#ifndef $guard"); [void]$sb.AppendLine("#define $guard")
    [void]$sb.AppendLine("static const uint8_t img_${c}_bits[] = {")
    for ($i = 0; $i -lt $bytes.Count; $i += 12) { [void]$sb.AppendLine('    ' + (($bytes.GetRange($i, [Math]::Min(12, $bytes.Count - $i))) -join ', ') + ',') }
    [void]$sb.AppendLine('};')
    [void]$sb.AppendLine("static const ExBitmap img_$c = {${w}u, ${h}u, img_${c}_bits};")
    [void]$sb.AppendLine('#endif')
    $out = Join-Path $script:KeilDir ("assets\$c.h")
    [IO.File]::WriteAllText($out, $sb.ToString(), (New-Object Text.UTF8Encoding($false)))
    if ($nDark -eq 0) { Write-Host "  注意：$base 轉換後沒有黑點，可能是白底白圖或需要反轉" -ForegroundColor Yellow }
    if ($nDark -gt ($w * $h * 0.8)) { Write-Host "  注意：$base 幾乎全黑（黑底白圖？）。LCD 上黑點會亮，若看起來相反，回饋時說「圖片黑白相反」，AI 會改用 draw_bitmap_invert。" -ForegroundColor Yellow }
    if ($w -le 64) {
        Write-Host ("  {0} 轉換結果預覽（# = LCD 上亮的點）：" -f $base) -ForegroundColor DarkGray
        for ($y = 0; $y -lt $h; $y++) { $row = ''; for ($x = 0; $x -lt $w; $x++) { $row += $(if ($dark[$x, $y]) { '#' } else { '.' }) }; Write-Host ('    ' + $row) -ForegroundColor DarkGray }
    }
    return $out
}

function Get-AssetInfo([string[]]$Names) {
    # returns list of @{File='assets/x.h'; Vars=@('img_x (16x16)')}
    $out = @()
    foreach ($n in $Names) {
        $raw = ($n.Trim() -replace '(?i)\.(bmp|h)$', '').Trim()
        if (-not $raw) { continue }
        $n = $raw + '.h'
        $p = Join-Path $script:KeilDir ('assets\' + $n)
        $fresh = Find-QuestionBmp $raw -QuestionDirOnly   # 考場當天給的 BMP 優先，避免被舊的同名 .h 擋住
        if ($fresh) {
            $p = ConvertTo-ExBitmapHeader $fresh
            $n = Split-Path -Leaf $p
            Write-Host ("  已自動把 {0} 轉成 Keil\assets\{1}" -f (Split-Path -Leaf $fresh), $n) -ForegroundColor Green
        } elseif (-not (Test-Path -LiteralPath $p)) {
            $bmp = Find-QuestionBmp ($n -replace '\.h$','')
            if ($bmp) {
                $p = ConvertTo-ExBitmapHeader $bmp
                $n = Split-Path -Leaf $p
                Write-Host ("  已自動把 {0} 轉成 Keil\assets\{1}" -f (Split-Path -Leaf $bmp), $n) -ForegroundColor Green
            } else { throw "找不到圖片 $($n -replace '\.h$','')：請把 BMP 檔放進「題目圖片」資料夾，檔名要和「圖片:」後面寫的一樣（前幾個字一樣也可以）" }
        }
        $txt = Read-Utf8 $p
        $vars = @()
        foreach ($m in [regex]::Matches($txt, 'const\s+(?:ExBitmap|Bitmap)\s+(\w+)\s*=\s*\{\s*(\d+)u?\s*,\s*(\d+)u?')) {
            $w = [int]$m.Groups[2].Value; $h = [int]$m.Groups[3].Value; $mx = 128 - $w; $my = 64 - $h; $cx = [int](($mx) / 2); $cy = [int](($my) / 2)
            $vars += ('{0}（原圖 {1}，寬 {2} x 高 {3}；整張在畫面內 x 最大 {4}、y 最大 {5}；左上角座標：左上(0,0)、正中間({6},{7})、右上({4},0)、左下(0,{5})、底部中間({6},{5})、右下({4},{5})）' -f $m.Groups[1].Value, $raw, $w, $h, $mx, $my, $cx, $cy)
        }
        $out += @{ File = 'assets/' + $n; Vars = $vars }
    }
    return $out
}

function Read-Question([string]$Path) {
    # 題目檔格式：一般文字 = 題目說明；以 * 開頭的行 = 一個得分項目；「圖片:」開頭 = 用到的 assets 標頭檔
    $lines = (Read-Utf8 $Path) -split "`r?`n"
    $desc = @(); $items = @(); $assets = @(); $keyUnfilled = $false; $noImages = $false
    $inLayout = $false
    $starAttach = $false
    $starStop = '^(?:補充|按鍵對應|額外說明|其餘優化|【畫面|畫面版面|圖片|图片|題目描述|Keypad|階段介紹\s*$|副本介紹|結算內容\s*$)'
    foreach ($l in $lines) {
        $t = $l.Trim()
        if ($t -match '^(【畫面|畫面版面)') { $inLayout = $true }
        # 「*標題」下面緊接的說明行（沒有 *）也算這一項的內容：接到項目後面，同時保留在題目說明
        if ($starAttach -and $items.Count -gt 0) {
            # 項目正下方的「補充：xxx」是這一項的補充（題目 SOP 的寫法），照樣接上；空的「補充：」才當成段落結束
            if (-not $t -or ($t -match $starStop -and $t -notmatch '^補充\s*[:：]\s*\S') -or $t -match '^[\*＊]') { $starAttach = $false }
            else { $prevItem = $items[$items.Count - 1]; $sep = if ($prevItem -match '[：:]') { ' ' } else { '： ' }; $items[$items.Count - 1] = $prevItem + $sep + $t }
        }
        # 05 轉檔留下、但沒被改過的範本行：不能當成題目內容（範例的 S=按鍵5 會被誤當真的對應）
        if ($t -match '^按鍵對應' -and $t -match '請填寫') { $keyUnfilled = $true; continue }
        if ($t -match '^補充' -and $t -match '沒有就刪掉這行') { continue }
        if ($t -match '^(圖片|图片|images?)\s*[:：]\s*(.*)$') {
            $v = $Matches[2].Trim()
            # 只接受「檔名清單」：空白、無、或帶說明文字（例如 版面工具舊格式「charmander（32x32）左上角…」）就不當成圖片名，改當題目說明
            if ($v -match '^(無|none|沒有)$') { if (-not $inLayout -or $t -match '^(圖片|图片|images?)\s*:') { $noImages = $true }; continue }
            if ($v -eq '') { continue }
            if ($v -match '[（(）)；;。]|左上|座標|透明') { $desc += $l; continue }
            $assets += ($v -split '[,，、\s]+' | Where-Object { $_ -and $_ -notmatch '^(無|none)$' }); continue
        }
        if ($t -match '^[\*＊]\s*(.+)$') { $items += $Matches[1].Trim(); $starAttach = $true; continue }
        $desc += $l
    }
    if ($items.Count -eq 0) {
        $dotItems = [Collections.Generic.HashSet[int]]::new()
        $run = [Collections.Generic.List[int]]::new()
        $previous = -1
        # Numbered prose can also start with "1.". Require at least three consecutive numbers.
        for ($i = 0; $i -lt $desc.Count; $i++) {
            if ($desc[$i].Trim() -notmatch '^([0-9]{1,3})[.．]\s+\S') { continue }
            $number = [int]$Matches[1]
            if ($number -ne $previous + 1) {
                if ($run.Count -ge 3) { $dotItems.UnionWith($run) }
                $run.Clear()
            }
            $run.Add($i)
            $previous = $number
        }
        if ($run.Count -ge 3) { $dotItems.UnionWith($run) }

        $weighted = '^(?:\d+\s*(?:分\s*[｜|:：]|[｜|])|[（(]\s*\d+\s*[%％]\s*[)）]|\d+\s*[%％])'
        $labeled = '^(?:[★☆]\s*\S|[A-Z]\d+(?=\s|[\p{IsCJKUnifiedIdeographs}])|\d+[)）]\s*\S|[一二三四五六七八九十]+、\s*\S)'
        $desc2 = @()
        # PDF 換行：項目的下一行（例如「依 Combo 改變難度」「Do/Mi/So」）接回同一項，遇到空行、頁碼、標題才停
        $attach = $false
        $stopAttach = '^(?:\d{1,2}$|第\s*\d+\s*頁|\d+\s*/\s*\d+$|(?i:page)\s*\d+|Q\d|補充|畫面版面|【|題目描述|Keypad|LCD\s*Line\s*為|.{0,12}畫面$)|示意'
        for ($i = 0; $i -lt $desc.Count; $i++) {
            $t = $desc[$i].Trim()
            if ($t -match $weighted -or $t -match $labeled -or $dotItems.Contains($i)) {
                $items += $t; $attach = $true
            } elseif ($attach -and $t -and $t -notmatch $stopAttach) {
                $prev = $items[$items.Count - 1]
                $sep = if ($t -match '^\d') { ' ｜ ' } elseif ($prev -match '[：:]$') { ' ' } else { '' }
                $items[$items.Count - 1] = $prev + $sep + $t
            } else {
                if (-not $t -or $t -match $stopAttach) { $attach = $false }
                $desc2 += $desc[$i]
            }
        }
        $desc = $desc2
    }
    $d = ($desc -join "`n").Trim()
    if ($items.Count -eq 0) { $items = @($d); }
    if ($d -match '畫面版面') { $d += "`n（注意：「畫面版面」區塊是使用者從題目示意圖目測的近似座標。題目原文已寫明的數字、座標、置中／靠右，一律以題目原文為準；版面區塊只用來補題目沒寫的位置。）" }
    # LCD 行號正規化：「LCDLine 1」「Line1」→「LCD Line 1（y=16）」，避免模型把 Line 1 當成最上面那行
    $lineFix = {
        param([string]$text)
        return [regex]::Replace($text, '(?i)(?<![A-Za-z])(?:LCD\s*)?Line\s*([0-3])(?![0-9]|\s*[~～\-]|\s*[（(]y=)', { param($m) $n = [int]$m.Groups[1].Value; "LCD Line $n（y=$($n*16)）" })
    }
    $items = @($items | ForEach-Object { & $lineFix $_ })
    $d = & $lineFix $d
    # 按鍵對應展開：「按鍵對應：S=按鍵5，左=按鍵4」→ 題目中的 S 改寫成「S(按鍵5)」，避免模型把 S 當成 PB15。
    $keyMap = [ordered]@{}
    foreach ($m in [regex]::Matches(($d + "`n" + ($items -join "`n")), '(?<lab>[A-Za-z+\-<>*#\^~!?@%&/]{1,3}|[◀▶◁▷←→↑↓▲▼△▽]|[\p{IsCJKUnifiedIdeographs}]{1,2})\s*[=＝]\s*(?:按鍵|鍵|KEY|Key|key)\s*(?<n>[1-9])')) {
        $lab = $m.Groups['lab'].Value
        if (-not $keyMap.Contains($lab)) { $keyMap[$lab] = $m.Groups['n'].Value }
    }
    if ($keyMap.Count -gt 0) {
        $expand = {
            param([string]$text)
            # 引號內是要顯示的文字（例如 "Press S"），不改
            $parts = [regex]::Split($text, '("[^"]*"|「[^」]*」|“[^”]*”)')
            for ($i = 0; $i -lt $parts.Count; $i++) {
                if ($parts[$i] -match '^("|「|“)') { continue }
                foreach ($lab in $keyMap.Keys) {
                    $n = $keyMap[$lab]
                    $esc = [regex]::Escape($lab)
                    if ($lab -match '^[A-Za-z]') {
                        $parts[$i] = [regex]::Replace($parts[$i], "(?<![A-Za-z0-9(（=＝])$esc(?![A-Za-z0-9)）]|\s*[=＝]|\(按鍵)", "$lab(按鍵$n)")
                    } else {
                        $parts[$i] = [regex]::Replace($parts[$i], "$esc(鍵)(?!\(按鍵)", "`$0(按鍵$n)")
                    }
                }
            }
            return ($parts -join '')
        }
        $items = @($items | ForEach-Object { & $expand $_ })
        $d = & $expand $d
        $d += "`n（按鍵提醒：" + (($keyMap.Keys | ForEach-Object { "$_ = 按鍵 $($keyMap[$_])，在 app_key 收到 $($keyMap[$_])" }) -join '；') + "。PB15 只用在題目明確寫 PB15 的地方。）"
    }
    # 音名自動標頻率：「低音 Do」→「低音 Do(262 Hz)」、「Mi」→「Mi(659 Hz)」（已經寫了頻率的不動；引號內要顯示的字不動）
    $noteFix = {
        param([string]$text)
        $mid = @{ do = 523; re = 587; mi = 659; fa = 698; so = 784; sol = 784; la = 880; si = 988; ti = 988 }
        $parts = [regex]::Split($text, '("[^"]*"|「[^」]*」|“[^”]*”)')
        for ($i = 0; $i -lt $parts.Count; $i++) {
            if ($parts[$i] -match '^("|「|“)') { continue }
            $parts[$i] = [regex]::Replace($parts[$i], '(?<oct>低音|高音)?\s*(?<![A-Za-z])(?<n>Do|Re|Mi|Fa|Sol|So|La|Si|Ti|do|re|mi|fa|sol|so|la|si|ti|DO|RE|MI|FA|SOL|SO|LA|SI)(?![A-Za-z])(?!\s*[（(]\s*\d)(?!\s*\d+\s*Hz)', {
                param($m)
                $f = $mid[$m.Groups['n'].Value.ToLower()]
                if ($m.Groups['oct'].Value -eq '低音') { $f = [int][Math]::Round($f / 2.0) }
                elseif ($m.Groups['oct'].Value -eq '高音') { $f = $f * 2 }
                return $m.Value + "($f Hz)"
            })
        }
        return ($parts -join '')
    }
    $items = @($items | ForEach-Object { & $noteFix $_ })
    $d = & $noteFix $d
    # 速度自動換算：「每秒移動 20 格」→ 後面標「(＝每 50 ms 移 1 px)」；「速度*2／2 倍」→ 標「(＝間隔除以 2，每次仍移 1 px)」
    $speedFix = {
        param([string]$text)
        $parts = [regex]::Split($text, '("[^"]*"|「[^」]*」|“[^”]*”)')
        for ($i = 0; $i -lt $parts.Count; $i++) {
            if ($parts[$i] -match '^("|「|“)') { continue }
            $parts[$i] = [regex]::Replace($parts[$i], '每\s*秒\s*(?:鐘)?\s*(?:移動|移|走|前進|下降|掉落|上升|飛行|跑)?\s*(?<n>\d+)\s*(?:格|px|PX|點|像素|pixel)(?!\s*[（(]＝)', {
                param($m)
                $n = [int]$m.Groups['n'].Value
                if ($n -le 0) { return $m.Value }
                $ms = [int][Math]::Round(1000.0 / $n)
                if ($ms -lt 1) { $ms = 1 }
                return $m.Value + "(＝every 每 $ms ms 移 1 px，不是每次移 $n px)"
            })
            # 「第 2 行（y=32）」：AI 常把「第 2 行」當成 print_line(1)。有寫 y 的就直接註明 print_line 的參數
            $parts[$i] = [regex]::Replace($parts[$i], '第\s*[一二三四1-4]\s*行\s*[（(]\s*y\s*[=＝:：]\s*(?<y>0|16|32|48)\s*[)）](?![^（(]{0,4}[（(]＝)', { param($m) $m.Value + '(＝print_line(' + ([int]$m.Groups['y'].Value / 16) + ', …))' })
            $parts[$i] = [regex]::Replace($parts[$i], '(?:由|從)\s*右(?:邊|側)?(?:開始|往左)?\s*(?:逐顆|依序|一顆一顆)?\s*(?:熄滅|熄|暗)(?![^（(]{0,6}[（(]＝)', { param($m) $m.Value + '(＝led_count(生命)：亮的靠左，1111→1110→1100，不是 led_count_right)' })
            $parts[$i] = [regex]::Replace($parts[$i], '(?:由|從)\s*左(?:邊|側)?(?:開始|往右)?\s*(?:逐顆|依序|一顆一顆)?\s*(?:熄滅|熄|暗)(?![^（(]{0,6}[（(]＝)', { param($m) $m.Value + '(＝led_count_right(生命)：亮的靠右，1111→0111→0011)' })
            $parts[$i] = [regex]::Replace($parts[$i], '(?<s>\d+(?:\.\d+)?)\s*秒(?:內|左右|鐘)?\s*(?:就|會)?\s*(?:掉|落|移|走|飛|滑|跑|降)(?:到|至|落到|下到)(?![^（(]{0,30}[（(]＝)', {
                param($m)
                $sec = [double]$m.Groups['s'].Value
                $ex = [int][Math]::Round($sec * 1000 / 55)
                return $m.Value + "(＝$($m.Groups['s'].Value) 秒內走完整段距離：每次移 1 px，間隔 = $([int]($sec*1000)) ms ÷ 整段距離 px，例如整段 55 px → 每 $ex ms 移 1 px；不是每 $($m.Groups['s'].Value) 秒才移 1 px)"
            })
            $parts[$i] = [regex]::Replace($parts[$i], '速度\s*(?:的|為|是)?\s*(?:[*＊×xX]\s*(?<k>\d+)|(?<k>\d+)\s*倍)(?!\s*[（(]＝)', {
                param($m)
                return $m.Value + "(＝移動間隔除以 $($m.Groups['k'].Value)，每次仍移 1 px)"
            })
        }
        return ($parts -join '')
    }
    $items = @($items | ForEach-Object { & $speedFix $_ })
    $d = & $speedFix $d
    return @{ Desc = $d; Items = $items; Assets = $assets; KeyUnfilled = $keyUnfilled; NoImages = $noImages }
}

function Get-StartCode($Assets, [string]$Base = 'blank') {
    $includes = foreach ($a in $Assets) { '#include "{0}"' -f $a.File }
    if ($Base -eq 'skeleton') {
        $source = Read-Utf8 (Join-Path $script:KeilDir 'v2\skeleton.c')
        $header = [regex]::Match($source, '(?m)^#include "exam\.h"[^\S\r\n]*(?:\r?\n|$)')
        if (-not $header.Success) { throw 'skeleton.c 缺少 #include "exam.h"' }
        if ($includes) {
            return $source.Insert($header.Index + $header.Length, ($includes -join "`n") + "`n")
        }
        return $source
    }
    $s = "#include `"exam.h`"`n"
    foreach ($include in $includes) { $s += "$include`n" }
    $s += "`n/* 尚未實作任何項目 */`nvoid app_init(void) {}`nvoid app_key(int k) { (void)k; }`nvoid app_pb15(void) {}`nvoid app_tick(void) {}`nvoid app_draw(void) {}`n"
    return $s
}

function Format-Question($Q, $Assets) {
    $s = "【完整題目】`n" + $Q.Desc + "`n得分項目：`n"
    for ($i = 0; $i -lt $Q.Items.Count; $i++) { $s += ('第{0}項：{1}' -f ($i + 1), $Q.Items[$i]) + "`n" }
    if ($Assets.Count -gt 0) {
        $s += "`n【已轉好的圖片】（直接 #include 並使用，不要自己寫陣列）`n"
        foreach ($a in $Assets) { $s += ('#include "{0}" 提供：{1}' -f $a.File, ($a.Vars -join '、')) + "`n" }
    } else {
        $s += "`n【圖片】沒有提供圖片檔，需要的圖形用 draw_ 函式畫。`n"
    }
    return $s
}

function Get-ConfirmedFixesBlock {
    # 使用者在板子上回報、修好、並按 Enter 驗收的修正：之後每一輪都要保持（防止加新功能時把它改回去）
    if (-not $script:ConfirmedFixes -or $script:ConfirmedFixes.Count -eq 0) { return '' }
    $lines = foreach ($k in ($script:ConfirmedFixes.Keys | Sort-Object)) { "- 第 $k 項：" + $script:ConfirmedFixes[$k] }
    $t = ($lines -join "`n")
    if ($t.Length -gt 1200) { $t = $t.Substring($t.Length - 1200) }
    return "`n【使用者在板子上確認過的修正（已驗收，之後每一輪都要保持；和題目推測或設計書衝突時以這裡為準）】`n$t`n"
}

function Get-OutputInstruction([string]$Code) {
    if ($script:PatchMode -and -not $script:PatchForceFull -and $Code -and $Code -match '\bapp_draw\s*\(') { return "`n" + (Get-PatchInstruction) }
    return "輸出完整的 answer.c，同名函式只定義一次。"
}

function Get-ComponentHints([string]$Text) {
    # 依本項題目文字，附上 exam.h 題型元件的建議寫法（模型自己組 every/cooldown 最容易錯的機制）
    $h = @()
    if ($Text -match '(?<!計)時停|時間停止|凍結|審判|(預告.{0,30}秒)|(秒.{0,6}後.{0,6}(攻擊|塗黑))|相位|紅綠燈|依序.{0,10}(秒|ms)') {
        $h += "多段流程用 ExPhase：static int ph_ms[4] = {6000, 3000, 1500, 500}; static ExPhase ph; 開局 phase_start(&ph, ph_ms, 4, PHASE_REAL(2) | PHASE_REAL(3), 1);（時停那幾段標 PHASE_REAL）。app_tick 最前面（任何 return 之前）：int e = phase_update(&ph); if (e == 0) { ph_ms[0] = rand_int(5000, 7000); if (phase_cycles(&ph) > 0) game_pause(0); } if (e == 1) 隨機選攻擊; if (e == 2) game_pause(1); if (e == 3) 判定一次; app_draw 用 phase_now(&ph) 決定畫什麼。段數、毫秒照題目改。"
    }
    if ($Text -match '子彈|發射|射擊|開火') {
        $h += "子彈用 ExShooter：開局 shot_init(&gun, 同時幾發, 寬, 高, 0, -1, 每幾ms移1px, 冷卻ms); app_key 按射擊鍵 shot_fire(&gun, x, y); app_tick shot_tick(&gun, 0, 0, 127, 63); if (shot_hit(&gun, 目標x, 目標y, 目標寬, 目標高)) {...}; app_draw shot_draw(&gun);。冷卻與「前一發消失才能再射」都已處理。"
    }
    if ($Text -match '上下左右|方向鍵|走動|◀|▶|左右鍵|2\s*[、,/]\s*4\s*[、,/]\s*6\s*[、,/]\s*8|按.{0,15}[上下左右](移|走)|往[上下左右](走|移)' -and $Text -match '按' -and $Text -notmatch '(PB15|按鍵15).{0,6}暫停') {
        $h += "角色移動用 ExMover：開局 mover_init(&pl, 起點x, 起點y, 寬, 高, x最小, y最小, x最大, y最大, 每次px, 每幾ms, MOVE_KEEP 或 MOVE_HOLD 或 MOVE_STEP);（最小／最大是左上角 pl.x pl.y 能到的範圍，例：寬 16 高 8 的飛船貼著 y=63 地面線左右走 → mover_init(&pl, 56, 55, 16, 8, 0, 55, 112, 55, 4, 0, MOVE_STEP)）。按鍵不是 2上 8下 4左 6右 5停 時，mover_init 後加 mover_keys(&pl, 上, 下, 左, 右, 停)（沒有的填 0）。app_key: if (mover_key(&pl, k)) return; app_tick: mover_tick(&pl); 位置 pl.x pl.y。每秒 N 格 = 每 1000/N ms 走 1 px；放開繼續走、按停止鍵停用 MOVE_KEEP；按一下走一次用 MOVE_STEP。"
    }
    if (-not ($h -match 'ExPhase') -and $Text -match '每\s*[\d.~～\-]+\s*(秒|ms|毫秒).{0,40}(生成|出現|產生)|隨機.{0,6}(秒|時間).{0,10}(生成|出現)') {
        $h += "定時生成用 ExSpawner：spawn_init(&sp, 最短ms, 最長ms); app_tick: if (spawn_due(&sp)) 生成一個。"
    }
    if ($Text -match '無敵|顯示.{0,12}(\d+\s*(ms|毫秒|秒)).{0,6}(再|後)(恢復|消失)|Err') {
        $h += "限時狀態（無敵、暫時顯示）用 ExTimed：timed_start(&t, 毫秒); timed_on(&t) 期間內為 1。"
    }
    if ($Text -match 'LED.{0,12}(表示|代表|顯示).{0,6}(生命|血|命)|(生命|命).{0,10}LED') {
        $h += "LED 表示生命：不要在 if/else 裡各寫一個 led_mask 常數。每次 app_tick（或生命改變時）呼叫 led_count(hp)（扣命時從右邊熄）或 led_count_right(hp)（從左邊熄）；要某一顆閃爍時，先算好亮的遮罩再用 every 切換那一位。開機與結束畫面依題目設 led_mask(0)。"
    }
    if ($Text -match '(七段|LED).{0,10}(全暗|全滅|不亮|不顯示)') {
        $h += "七段／LED 全暗要跟著狀態：在 app_draw 用 if (state == 開機畫面) seg_clear(); else seg_show(分數);（結束畫面照題目要不要保留）（LED 同理 led_mask(0)）。不要在 app_draw 無條件 seg_show，否則開機畫面也會亮。"
    }
    if ($Text -match '七段.{0,15}(不再更新|停止|停在|停住|維持|凍結)|(通關|結束|結算).{0,10}時間') {
        $h += "結算後七段停住：用一個變數 shown_time 存要顯示的時間。只有 state == 遊戲中 時才更新 shown_time（例如 if (every(&t_sec, 100)) shown_time++;），進入勝利／失敗畫面時不要再改它；app_draw 一律 seg_show(shown_time)。不要在 app_draw 用 since(開始時間) 直接算，否則結算後還會一直跑。"
    }
    # 第三次上機考（Lab8）：VR1、PWM、球
    if ($Text -match 'VR1|可變電阻|ADC|旋鈕|轉盤|0\s*[-~～]\s*409[56]') {
        $h += "ADC／VR1（旋鈕）：不要自己寫 ADC 暫存器、不要自己除 4095。寬 W 的物件跟著旋鈕左右走、轉到底剛好貼邊：x = vr_pos(W);（= vr_map(0, 128 - W)）。其他範圍用 vr_map(最小, 最大)（例：難度 vr_map(1, 5)、速度 ms vr_map(500, 50) 反向也可以）；題目要「0~4096 轉成 0~127」就是 vr_map(0, 127) 或 map_range(vr_read(), 0, 4095, 0, 127)。顯示數值或選單用 vr_stable(最小, 最大)（不會抖）或 vr_zone(區數)。要即時跟著轉就在 app_tick 每次重讀。"
    }
    if ($Text -match 'PWM') {
        $h += "PWM 聲音：固定長度的音效直接 pwm_beep(頻率, 毫秒)，時間到自動停、不卡程式（例：撞牆 pwm_beep(226, 16)）；連續音 pwm_tone(頻率) 一直響到 pwm_off()（同頻率重複呼叫不會重來）；按住才響：app_key 裡 pwm_tone(頻率) 並記下按鍵 k，app_tick 裡 if (k && !key_held(k)) { pwm_off(); k = 0; }。題目要求 beep／旋律也要用 PWM 時在 app_init 呼叫 sound_use_pwm(1)。不要用 delay、while 等待或自己開 Timer。"
    }
    if ($Text -match 'melody|旋律|音樂|給愛麗絲') {
        $h += "播一段旋律：陣列只放頻率、每個音一樣長就用 melody_notes(陣列, 個數, 每個音ms, 間隔ms)，例：static const int song[] = {784, 988, 1175, 1568}; melody_notes(song, 4, 150, 20);。melody_play 的陣列必須是 {頻率, 長度, 頻率, 長度, ...} 成對，只放頻率會播錯。只在進入結算畫面的那一次呼叫，不要每個 tick 呼叫。"
    }
    if ($Text -match '球' -and $Text -match '反彈|彈|碰撞|撞') {
        $h += "會反彈的球用 ExBall（不要用 ExShooter、不要自己寫反彈）：開球 ball_init(&b, x, y, 寬, 高, 0, 0, 127, 63, 每幾ms走一步); ball_launch_random4(&b, 1);（四個斜方向隨機）或 ball_launch(&b, dx, dy)。app_tick：if (ball_move(&b)) { if (ball_paddle(&b, 擋板x, 擋板y, 寬, 高)) {...擋板/磚塊...} else { int w = ball_walls(&b); if (w & BALL_BOTTOM) {...} else if (w & BALL_TOP) {...} else if (w) {...左右牆...} } }。先判斷擋板（磚塊也用 ball_paddle，打到後把磚塊設成不存在）再判斷牆，反彈方向和推出都已處理：回傳後不要再寫 b.dy = -b.dy、b.dx = -b.dx 或改 b.y（會把反彈抵消）。不要把 ball_move 再包在 every() 裡。倒數期間 ball_stop(&b)，開始 ball_go(&b)；位置 b.x b.y；畫 ball_draw(&b) 或 draw_bitmap(b.x, b.y, &圖)。若題目補充自己規定了反彈細節（例如擋板左半邊往左上、右半邊往右上，或先判斷牆再移動），就照題目：在 ball_paddle 回傳 1 之後再改 b.dx／b.dy，或照題目自己寫。"
        $h = @($h | Where-Object { $_ -notmatch '^子彈用 ExShooter' })
    }
    if ($Text -match 'UART|序列|串列|終端機|另一塊|兩塊板|RS-?232|TX|RX|鮑率|baud') {
        $h += "UART：app_init 呼叫 uart_begin(0, 115200);（UART0 = PB0 RX、PB1 TX；題目指定 UART1 就 uart_begin(1, 鮑率)）。不要自己寫 UART 暫存器或中斷函式（已經寫好，收到的資料自動進緩衝區）。收：電腦鍵盤一個字元控制用 int c; while ((c = uart_getc()) >= 0) { if (c == 'a') ...; }；收數字（一行一個，例如 64 加換行）用 int v; if (uart_read_int(&v)) ...；兩塊板子互傳用 link_send('X', 數值) 與 char tag; int v; while (link_recv(&tag, &v)) { if (tag == 'X') ... }。送：uart_printf(格式, ...)（每筆結尾加換行 \n）。只在數值改變時送或用 every(&t, 50) 限速，不要每 1ms 送。"
    }
    if ($Text -match 'I2C|I\^?2C|EEPROM|24LC|最高分|紀錄|記錄.{0,6}(保存|斷電|重開)|斷電') {
        $h += "I2C：板上 EEPROM（24LC64，位址 0x50）用 eeprom_read_int(位址, 預設值) 讀、eeprom_write_int(位址, 值) 寫（例：開機 best = eeprom_read_int(0, 0); 破紀錄時 eeprom_write_int(0, best);，只在改變時寫）；1 byte 用 eeprom_read／eeprom_write。兩塊板子用 I2C：從機 i2c_slave_begin(0x15) + i2c_slave_recv(&tag, &v)／i2c_slave_set(tag, v)，主機 i2c_send_value(0x15, tag, v)／i2c_get_value(0x15, &tag, &v)。其他 I2C 裝置用 i2c_write／i2c_read／i2c_write_read(7 位元位址, ...)。不要自己寫 I2C 暫存器或中斷函式。"
    }
    if ($Text -match '倒數' -and $Text -match '\d\s*(秒|s)') {
        $h += "倒數用 ExCountdown：cd_start(&cd, 3000); app_tick: if (state == 倒數 && cd_done(&cd)) { state = 遊戲中; 開球...; } app_draw 顯示 cd_left_s(&cd)（3、2、1）。倒數期間擋板／球不能動就在 app_tick 用 state 擋掉。"
    }
    if ($Text -match '(扣|減|-)\s*1\s*分|負分|扣分' -and $Text -match '七段') {
        $h += "分數可能變負的：七段用 seg_pair_signed(左兩位, 右兩位)（各 -9~99），一個分數用 seg_show（負數要自己處理）。"
    }
    if ($Text -match 'Timer|計時器' -and $Text -match '中斷|個') {
        $h += "Timer：Timer0（系統 1ms）不要碰。題目要「用 Timer 中斷」做週期工作：hwtimer_start(ms)（Timer2）／hwtimer3_start(ms)（Timer3），app_tick 裡 if (hwtimer_take()) {...}。其他計時一律用 every／cd_start／pwm_beep／ExBall 的週期，不要自己開 TIMER_Open。"
    }
    # 第三次上機考（2）：各種變化
    if ($Text -match '跳躍|跳起|往上跳|起跳|重力|拋物|砲|拋出|自由落體|墜落|彈道') {
        $h += "跳躍／重力／拋物線用 ExBody（速度單位是每秒幾格）：body_init(&p, x, y, 寬, 高); body_gravity(&p, 每秒每秒幾格); 跳：按跳躍鍵時 if (p.grounded) body_jump(&p, 初速);（body_jump 是「立刻跳」，開始遊戲時不要呼叫）； 砲彈：body_vel_deg(&s, 角度, 每秒幾格)（0 度右、90 度上）。app_tick 每次 body_tick(&p); body_land(&p, 地面y)（回傳 1 = 剛落地）；撞東西 body_hit_rect(&p, x, y, w, h, 1 反彈或 0 停住)；出畫面 body_out(&p)。位置 p.x p.y。不要自己寫浮點或加速度。"
    }
    if ($Text -match '選單|menu|Menu|選擇.{0,8}(難度|模式|關卡|項目)') {
        $h += "選單用 ExMenu：static const char *const items[] = {""Easy"", ""Normal"", ""Hard""}; static ExMenu m; menu_init(&m, items, 3); app_key：if (menu_key(&m, k) == 2) { 選了 m.sel }（2 上 8 下 5 確定）；用旋鈕選就在 app_tick 呼叫 menu_vr(&m)；app_draw：menu_draw(&m, 第幾行開始, 幾行)（選中的自動反白）。"
    }
    if ($Text -match '指令|命令|command|輸入.{0,6}字串|字串.{0,6}(控制|指令)') {
        $h += "UART 收文字指令：char w[16]; int a[4]; int n = uart_read_cmd(w, 16, a, 4); if (n >= 0) { if (str_is(w, ""START"")) ...; else if (str_is(w, ""SPEED"") && n >= 1) speed = a[0]; }（第一個字自動轉大寫，後面的數字放 a，n = 數字個數，沒有新指令時 n = -1；判斷一定用 n >= 0，不要寫 > 0，因為 PAUSE 這種沒有數字的指令 n = 0）。回覆用 uart_printf。"
    }
    if ($Text -match '聊天|訊息|收到的.{0,6}(顯示|印)|顯示.{0,8}收到|紀錄.{0,4}(顯示|列)') {
        $h += "收到的訊息要列在 LCD：static ExTextLog lg; 收到一行就 textlog_add(&lg, 字串) 或 textlog_printf(&lg, 格式, ...)；app_draw 用 textlog_draw(&lg, x, y, 行數, 1)（1 = 5x7 小字每行 8px）。舊的會自動捲上去。"
    }
    if ($Text -match '排行|前\s*\d\s*名|Top\s*\d|名次|Leader') {
        $h += "排行榜：static int top[5]; app_init：rank_fill(top, 5, 0); eeprom_load(0, top, sizeof top);（沒存過會保持 0）。遊戲結束：int r = rank_insert(top, 5, score, 1);（1 = 越大越前面，時間類用 0）if (r >= 0) eeprom_save(0, top, sizeof top);。"
    }
    if ($Text -match '亮度|呼吸燈|調光|漸亮|漸暗|明暗') {
        $h += "LED／RGB 亮度用軟體 PWM：led_bright(第幾顆 0~3, 0~100)、led_bright_all(0~100)、rgb_bright(r, g, b 各 0~100)，例：旋鈕調亮度 led_bright_all(vr_percent())。呼叫 led_mask／rgb_led 會回到一般亮滅。不要自己寫 PWM 暫存器。"
    }
    if ($Text -match '音量') { $h += "蜂鳴器音量：pwm_volume(0~100)，之後的 pwm_tone／pwm_beep 都套用。" }
    if ($Text -match '波形|示波|曲線|歷史|折線') {
        $h += "ADC 波形：static ExPlot pl; app_tick：if (every(&t, 取樣ms)) plot_push(&pl, vr_read()); app_draw：plot_draw(&pl, x, y, 寬, 高, 0, 4095)（最新在右邊）。"
    }
    if ($Text -match '儀表|指針|量表') { $h += "儀表板：draw_gauge(圓心x, 圓心y, 半徑, 值, 最小, 最大)；只要畫一條指針用 draw_ray(x, y, 角度, 長度, 1)。" }
    if ($Text -match '角度|砲台|瞄準|發射方向') {
        $h += "旋鈕控制角度：deg = vr_map(0, 180)（0 = 右、90 = 上、180 = 左）；畫砲管 draw_ray(x, y, deg, 長度, 1)；發射用 ExBody：body_vel_deg(&s, deg, 每秒幾格)。"
    }
    if ($Text -match '電腦.{0,6}(對手|控制|玩家)|自動.{0,4}(追|跟)') { $h += "電腦對手追球：每隔幾 ms 執行 ai_x = approach(ai_x, 球x - 擋板寬/2 + 球寬/2, 每次最多幾格); 再 clamp 到範圍內。" }
    if ($Text -match '穿牆|另一邊.{0,6}(出現|出來|回來)|循環移動') { $h += "穿牆：x = wrap(x, 0, 127 - 寬 + 1) 或 wrap(x, 0, 127)。" }
    if ($Text -match 'RGB|三色|彩色|顏色|色相|混色|呼吸燈|紅綠藍') { $h += "RGB LED 用 PWM 調色／亮度：rgb_pwm(r, g, b)（各 0~255，硬體 PWM0，助教 pwm_rgb 範例同一組）；色相 rgb_hue(0~359)（0 紅 60 黃 120 綠 180 青 240 藍 300 紫）；VR1 轉色相 rgb_hue(vr_hue())；呼吸燈 rgb_hsv(色相, 255, 亮度 0~255)；只有亮滅用 rgb_led(r, g, b)。不要自己寫 PWM0 暫存器。" }
    if ($Text -match '1A2B|幾\s*A\s*幾\s*B|猜數字|\dA\dB|\?A\?B|不重複.{0,6}數字|4\s*個\s*[Bb]yte|四個字元|Bulls|bulls') { $h += "1A2B／固定長度封包：秘密 char sec[5]; ab_secret(sec, 4);（4 位不重複 1~9），七段 seg_text(sec)。Keypad 輸入 static ExDigits in; digits_init(&in, 4, 1); app_key 裡 digits_key(&in, k)；PB15 送出前 if (digits_full(&in)) { uart_print(in.s); ... digits_clear(&in); }，沒滿 4 位不送。收對方 4 個字元：char rx[5]; if (uart_read_frame(rx, 4)) { int a, b; ab_score(sec, rx, &a, &b); sprintf(t, ""%s %dA%dB"", rx, a, b); textlog_add(&log, t); }（有沒有換行都收得到，不要再混用 uart_read_line／uart_read_cmd）。兩塊板子對戰時兩種 4 字元都會收到，要先分辨：rx[1] == 'A' 是對方回傳給你的結果（rx[0]-'0' 個 A，4A0B 代表你猜中）；其他是對方的猜測 → ab_score(sec, rx, &a, &b); sprintf(r, ""%dA%dB"", a, b); uart_print(r); 回傳給對方，a == 4 代表你的密碼被猜中。輸入中的數字畫在題目指定的那一行，例 sprintf(b, ""Input:%s"", in.s); print_line(3, b);。" }
    if ($Text -match '斷線|連線狀態|沒有收到|逾時|timeout') { $h += "連線偵測：uart_rx_age() 回傳距離最後收到資料幾 ms，例：if (uart_rx_age() > 1000) 顯示 ""No link""（對方要定時送資料）。" }
    if ($Text -match '分.{0,2}秒|mm:ss|MM:SS|碼錶|計時器顯示|百分秒|0\.01') { $h += "七段顯示時間：分.秒 用 seg_mmss(秒)；秒.百分秒 用 seg_sec_cs(毫秒)。時間用 game_ms() 或自己累加的變數算。" }
    if ($Text -match '重新開機|重開機|Reset|reset|重置系統') { $h += "整個板子重開機用 soft_reset()；只是重玩就把變數設回初值（自己寫 reset_game()），不要重開機。" }
    if ($Text -match '電壓|伏特|\d\.\d+\s*V') { $h += "電壓：vr_mv() 回傳 0~3300 mV；七段顯示 1.65 用 seg_show_dp(vr_mv() / 10, 2)。" }
    if ($Text -match '(左半|右半|兩側|邊緣|位置).{0,12}(角度|方向|斜)' -and $Text -match '擋板|球') { $h += "依打到擋板的位置改方向：用 ball_paddle_zone(&b, 擋板x, 擋板y, 寬, 高, 2)（左半往左、右半往右；3 = 左/維持/右；5 = 五段）代替 ball_paddle。" }
    if ($Text -match '磚') { $h += "磚塊可以放在 ExGrid（格子 = 一塊磚，0 = 沒有），球用 if (ball_grid(&b, &g, 0, &c, &r)) { grid_set(&g, c, r, 0); 加分; }（自動反彈）。" }
    if ($Text -match '多個數|座標.{0,6}(傳|送)|同步|狀態.{0,6}(傳|送)') { $h += "UART 一次傳多個數字：int v[3] = {x, y, score}; link_sendv('P', v, 3);（送出 ""P10,20,5\n""）；收：int r[3]; char tag; if (link_recvv(&tag, r, 3) == 3 && tag == 'P') {...}。" }
    if ($Text -match '開機.{0,10}(隨機|亂數)|每次開機.{0,8}不同') { $h += "每次開機亂數不同：有「按任意鍵開始」時第一次按鍵會自動改種子；如果開機就要隨機，app_init 呼叫 rand_seed_hw()。" }
    if ($Text -match '實心') { $h += "實心方塊用 fill_rect(x, y, 寬, 高, 1)；draw_rect 只畫外框（空心），題目寫實心就不能用 draw_rect。" }
    if (([regex]::Matches($Text, '【畫面[：:]')).Count -ge 2) { $h += "有好幾個畫面時，app_draw 用 if／switch 依目前狀態只畫那個畫面的東西：開機圖、標題只在開機畫面畫，遊戲畫面不要再畫開機圖（畫面每次都會先清空，沒畫的就不會出現）。同一顆按鍵在不同畫面有不同功能時（例如按 5 開始、遊戲中按 5 跳），app_key 要用 if (state == 開機) {...} else if (state == 遊戲中) {...} 分開，不要寫成兩個獨立的 if，否則按一次會同時觸發兩件事。" }
    if ($h.Count -eq 0) { return '' }
    return "`n【建議用 exam.h 題型元件（比自己寫 every／cooldown 不容易錯）】`n- " + ($h -join "`n- ") + "`n"
}

function Get-ItemPrompt($Q, $Assets, [int]$K, [int[]]$Done, [string]$Code, [string]$Base = 'blank', [string]$Prefix, $DesignParts) {
    $item = $Q.Items[$K - 1]
    $s = if ($Prefix) { $Prefix } else { "【本輪優先】第 $K 項：$item`n`n" }
    if ($K -eq 1 -and $Base -eq 'skeleton') {
        $s += "【第 0 版】目前程式是已驗證的通用遊戲骨架。依完整題目修改 #define、功能開關、鍵位、物件種類與碰撞效果。刪掉題目沒有的功能，例如不倒數時設 TIME_LIMIT_S 為 0。保留適用的狀態機、暫停、重設、獨立計時器與 update_outputs 寫法，並完整做出第 1 項。`n`n"
    }
    if (-not $Prefix) { $s += Format-Question $Q $Assets }
    $doneText = if ($Done.Count -gt 0) { '前面通過編譯的輪次為 ' + ($Done -join '、') + '。功能尚未驗證，請直接讀程式。' } else { '目前沒有通過編譯的先前輪次。' }
    $s += "`n【目前的 answer.c】$doneText`n``````c`n$Code`n```````n"
    $s += Get-ConfirmedFixesBlock
    $s += "`n【交付前驗收】`n第 $K 項：$item`n"
    $s += "依這項的每個子條件追蹤可到達的入口、狀態改變、畫面和輸出。若條件缺漏就實際修改程式，不能只改註解或照抄。保留先前已實作的行為。`n"
    $s += Get-ComponentHints $item
    if ($DesignParts) {
        $s += "`n【本輪需求】逐一實作並在對應 C 程式碼旁以註解標上編號，保留前面項目的編號。`n" + ($DesignParts.Req[$K] -join "`n") + "`n（R 編號是設計書整理的參考，可能漏；本輪以上面「第 $K 項」題目原文為準，原文每個數字、音效、LED、七段要求都要做到。）`n"
    } elseif ($K -eq $Q.Items.Count) {
        $s += "這是最後一輪。核對完整題幹和每一項配分，補齊仍缺少的功能。確認正常開機、操作、邊界及題目要求的暫停或重開流程。`n"
        $s += "在程式碼區塊前逐項寫一行驗收：觸發事件 → 程式確實更新的狀態 → 可觀察的結果。用題目的實際數字核對；發現缺漏就先修程式。`n"
    }
    $s += (Get-OutputInstruction $Code)
    return $s
}

function Get-RepairPrompt($Q, $Assets, [string]$Code, [string]$Problems, [string]$Goal, [string]$Prefix, $DesignParts, [int]$Item) {
    $s = if ($Prefix) { $Prefix } else { Format-Question $Q $Assets }
    $s += "`n【目前的 answer.c】`n``````c`n$Code`n```````n"
    $s += "`n【問題】`n$Problems`n"
    $s += Get-ConfirmedFixesBlock
    if ($DesignParts) { $s += "`n" + ($DesignParts.Req[$Item] -join "`n") + "`n" }
    if ($Item -ge 1 -and $Item -le $Q.Items.Count) { $s += "（上面 R 編號是設計書整理的參考，可能漏或錯位；本項以題目第 $Item 項原文為準：" + $Q.Items[$Item - 1] + "）`n" }
    $s += "`n【工作】$Goal`n修正上面的問題後，確認本輪功能仍可從題目指定的入口操作。保留其他功能。" + (Get-OutputInstruction $Code)
    return $s
}

# ------------------------------------------------------------------ model
function Get-ServerArguments([string]$Model, [int]$Port, [int]$Context, [string]$Reasoning, [string]$Server = 'cpu', [int]$CpuMoe = 12) {
    $weights = Join-Path $script:Root "models\$Model.gguf"
    if (-not (Test-Path -LiteralPath $weights -PathType Leaf)) { throw "Missing model $weights" }
    # threads = physical cores (school i7-14700: 20; measured faster than 12 on 11/12)
    $threads = 12
    try { $pc = [int](Get-CimInstance Win32_Processor | Measure-Object -Property NumberOfCores -Sum).Sum; if ($pc -ge 4) { $threads = $pc } } catch { }
    try { $tf = Join-Path $script:AiDir 'exam_threads.txt'; $tv = 0; if ((Test-Path -LiteralPath $tf) -and [int]::TryParse((Get-Content -LiteralPath $tf -Raw).Trim(), [ref]$tv) -and $tv -ge 2) { $threads = $tv } } catch { }   # 考場測速.bat 測出的最快執行緒數
    $options = @('--offline','--no-ui-mcp-proxy','--host','127.0.0.1','--port',"$Port",
        '-m', ('"' + $weights + '"'), '--alias', $Model, '-t',"$threads",'-tb',"$([Math]::Max($threads, [Environment]::ProcessorCount))",'-c',"$Context",'-np','1')
    if ($Server -eq 'cuda') { $options += @('-ngl','99','--n-cpu-moe',"$CpuMoe",'-fit','off') }
    else { $options += @('-ngl','0') }
    if ($Model -in @('gptoss20b','qwen3think','qwen36')) { $options += @('--jinja','--reasoning-format','deepseek') }
    if ($Model -eq 'gptoss20b') { $options += @('--reasoning-effort',$Reasoning) }
    if ($Model -eq 'qwen3think' -and $Reasoning -eq 'low') { $options += @('--reasoning-budget','2048') }
    if ($Model -eq 'qwen36') { $qb = if ($env:NUC140_QWEN_BUDGET) { $env:NUC140_QWEN_BUDGET } elseif ($Reasoning -eq 'low') { '3072' } else { '8192' }; $options += @('--reasoning-budget', $qb) }
    return $options
}

function Start-ModelServer([string]$Model, [int]$Port, [int]$Context, [string]$Reasoning, [string]$Log, [string]$Server = 'cpu', [int]$CpuMoe = 12) {
    $options = @(Get-ServerArguments $Model $Port $Context $Reasoning $Server $CpuMoe)
    $folder = if ($Server -eq 'cuda') { 'bin_cuda' } else { 'bin' }
    $settings = @{FilePath=(Join-Path $script:Root "$folder\llama-server.exe"); ArgumentList=$options; WindowStyle='Hidden'; PassThru=$true}
    if ($Log) {
        $settings.RedirectStandardOutput = "$Log.out"
        $settings.RedirectStandardError = "$Log.err"
    }
    Start-Process @settings
}

function Get-ServedModel {
    $props = Invoke-RestMethod -Uri "$script:Url/props" -TimeoutSec 5
    if ($props.model_path) { return [IO.Path]::GetFileNameWithoutExtension($props.model_path) }
    $models = Invoke-RestMethod -Uri "$script:Url/v1/models" -TimeoutSec 5
    return [IO.Path]::GetFileNameWithoutExtension([string]$models.data[0].id)
}

function Wait-ModelServer($Process, [string]$Model) {
    $until = (Get-Date).AddMinutes(10)
    while (-not (Test-Server)) {
        if ($Process.HasExited) { throw "llama-server exited ($($Process.ExitCode)) loading $Model" }
        if ((Get-Date) -ge $until) { throw "llama-server timed out loading $Model" }
        Start-Sleep -Seconds 2
    }
    if ($Process.HasExited -or (Get-ServedModel) -ne $Model) { throw "Unexpected server model; expected $Model" }
}

function Test-Server {
    try {
        $r = [Net.HttpWebRequest]::Create("$script:Url/health"); $r.Proxy = $null; $r.Timeout = 3000
        $resp = $r.GetResponse(); $ok = [int]$resp.StatusCode -eq 200; $resp.Close(); return $ok
    } catch { return $false }
}

function Get-VisibleModelText([string]$Text) {
    return $Text -replace '(?is)<think>.*?(?:</think>|\z)', ''
}

function Test-TokenPressure {
    return $script:QuestionTokenBudget -gt 0 -and $script:QuestionTokensUsed -ge 0.8 * $script:QuestionTokenBudget
}

function Get-CodeRoundTokenLimit([string]$Code) {
    $estimated = [int][Math]::Ceiling($Code.Length / 3.0 * 1.6 + 2000)
    return [Math]::Min(12000, [Math]::Max(7000, $estimated))
}

function Get-RoundPrefix([string]$Prefix, [string]$ExampleBlock) {
    if (Test-TokenPressure) { return $Prefix }
    return $Prefix + $ExampleBlock
}

function Test-EscPressed {
    # 只有從考場主選單啟動（NUC140_ESC=1）才會檢查；輸入被導向（自動模擬）時 KeyAvailable 會出錯，直接當作沒按
    try {
        while ([Console]::KeyAvailable) { if ([Console]::ReadKey($true).Key -eq [ConsoleKey]::Escape) { return $true } }
    } catch { }
    return $false
}

function Invoke-Model([string]$System, [string]$User, [switch]$Quiet, [string]$Effort = $script:ModelEffort,
    [int]$TokenLimit = $script:MaxTokens) {
    $msgs = @(@{ role = 'system'; content = $System }, @{ role = 'user'; content = $User })
    $seedValue = if ($script:SeedOverride) { [int]$script:SeedOverride } elseif ($env:NUC140_SEED) { [int]$env:NUC140_SEED } else { 1234 }   # NUC140_SEED：測試重複跑用
    $tempValue = if ($script:TempOverride) { [double]$script:TempOverride } else { 0.2 }
    $request = @{ model = $script:ActiveModel; messages = $msgs; temperature = $tempValue; top_p = 0.8; top_k = 20; seed = $seedValue;
                  max_tokens = $TokenLimit; stream = $true; cache_prompt = $true;
                  stream_options = @{include_usage=$true} }
    if ($script:ActiveModel -eq 'gptoss20b') {
        $request.reasoning_effort = $Effort
        $request.chat_template_kwargs = @{reasoning_effort=$Effort}
    }
    $body = $request | ConvertTo-Json -Depth 6 -Compress
    $bytes = [Text.Encoding]::UTF8.GetBytes($body)
    $req = [Net.HttpWebRequest]::Create("$script:Url/v1/chat/completions")
    $req.Method = 'POST'; $req.ContentType = 'application/json; charset=utf-8'; $req.Proxy = $null
    $req.Timeout = 3600000; $req.ReadWriteTimeout = 3600000; $req.ContentLength = $bytes.Length
    $t0 = Get-Date
    $st = $req.GetRequestStream(); $st.Write($bytes, 0, $bytes.Length); $st.Close()
    $escOn = ($env:NUC140_ESC -eq '1')
    if ($escOn -and -not $Quiet -and -not $script:EscTold) { Say '    （AI 生成中按 Esc 可以中止，例如發現題目打錯）' 'DarkGray'; $script:EscTold = $true }
    $ar = $req.BeginGetResponse($null, $null)
    while (-not $ar.AsyncWaitHandle.WaitOne(200)) {
        if ($escOn -and (Test-EscPressed)) { $req.Abort(); throw 'NUC140_USER_CANCEL' }
    }
    $resp = $req.EndGetResponse($ar)
    $rd = New-Object IO.StreamReader($resp.GetResponseStream(), [Text.Encoding]::UTF8)
    $sb = New-Object Text.StringBuilder
    $n = 0; $thought = 0; $finish = ''; $first = $null; $usage = $null; $timings = $null
    $rsb = New-Object Text.StringBuilder
    try {
        while (-not $rd.EndOfStream) {
            $line = $rd.ReadLine()
            if (-not $line.StartsWith('data: ')) { continue }
            $data = $line.Substring(6)
            if ($data -eq '[DONE]') { break }
            $obj = $data | ConvertFrom-Json
            if ($obj.usage) { $usage = $obj.usage }
            if ($obj.timings) { $timings = $obj.timings }
            if (-not $obj.choices) { continue }
            $ch = $obj.choices[0]
            if ($ch.delta -and ($ch.delta.content -or $ch.delta.reasoning_content -or $ch.delta.reasoning)) {
                if (-not $first) { $first = Get-Date }
                if ($ch.delta.content) { [void]$sb.Append($ch.delta.content) }
                $thinking = $ch.delta.reasoning_content -or $ch.delta.reasoning
                if ($thinking) { $thought++; $tt = if ($ch.delta.reasoning_content) { $ch.delta.reasoning_content } else { $ch.delta.reasoning }; if ($tt -is [string]) { [void]$rsb.Append($tt) } }
                $n++
                if (-not $Quiet -and ($n % 25) -eq 0) {
                    $sec = ((Get-Date) - $first).TotalSeconds
                    $rate = if ($sec -gt 0) { [math]::Round($n / $sec, 1) } else { 0 }
                    $phase = if ($thinking -or $sb.ToString() -match '(?is)<think>(?:(?!</think>).)*\z') { '思考' } else { '輸出' }
                    Write-Host -NoNewline ("`r    AI 正在{0}... {1} tokens  ({2} tok/s)   " -f $phase, $n, $rate)
                }
                if ($escOn -and ($n % 5) -eq 0 -and (Test-EscPressed)) { $finish = 'user_cancel'; break }
                if (($n % 200) -eq 0 -and (Test-Runaway (Get-VisibleModelText $sb.ToString()))) { $finish = 'runaway'; break }
                # 想太久還沒開始輸出：CPU 上 3000 tokens 約 6 分鐘，直接打斷改要求直接輸出
                if ($thought -gt 3000 -and $sb.Length -lt 50 -and $TokenLimit -gt 3000) { $finish = 'overthink'; break }
            }
            if ($ch.finish_reason) { $finish = $ch.finish_reason }
        }
    } finally { if ($finish -eq 'user_cancel') { try { $req.Abort() } catch {} }; try { $rd.Close(); $resp.Close() } catch {} }
    if (-not $Quiet) { Write-Host '' }
    if ($finish -eq 'user_cancel') { throw 'NUC140_USER_CANCEL' }
    $secs = ((Get-Date) - $t0).TotalSeconds
    return @{ Text = (Get-VisibleModelText $sb.ToString()); Finish = $finish; Tokens = $n; Thought = $thought; Seconds = [math]::Round($secs, 1);
        CompletionTokens=$usage.completion_tokens; PromptTokens=$usage.prompt_tokens; Timings=$timings; Effort=$Effort; TokenLimit=$TokenLimit; Reasoning=$rsb.ToString() }
}

function Save-ModelMetrics([string]$Dir, [string]$Label, $Answer) {
    if ($script:QuestionTokenBudget) {
        $count = if ($null -ne $Answer.CompletionTokens) { $Answer.CompletionTokens }
                 elseif ($Answer.Timings.predicted_n) { $Answer.Timings.predicted_n }
                 else { $Answer.Tokens }
        $script:QuestionTokensUsed += [int]$count
        Say ("    本題已用 {0}/{1} 生成 tokens" -f $script:QuestionTokensUsed,$script:QuestionTokenBudget)
    }
    $record = [ordered]@{ round=$Label; effort=$Answer.Effort; finish=$Answer.Finish; token_limit=$Answer.TokenLimit; seconds=$Answer.Seconds;
        completion_tokens=$Answer.CompletionTokens; prompt_tokens=$Answer.PromptTokens; stream_chunks=$Answer.Tokens; thought_chunks=$Answer.Thought; timings=$Answer.Timings }
    $line = $record | ConvertTo-Json -Compress -Depth 5
    [IO.File]::AppendAllText((Join-Path $Dir 'metrics.jsonl'), $line + "`n", [Text.UTF8Encoding]::new($false))
}

function Test-Runaway([string]$Text) {
    # the same non-trivial line repeated many times near the end = model is looping
    $tail = if ($Text.Length -gt 3000) { $Text.Substring($Text.Length - 3000) } else { $Text }
    $lines = $tail -split "`n" | ForEach-Object { $_.Trim() } | Where-Object { $_.Length -ge 6 }
    $g = $lines | Group-Object | Sort-Object Count -Descending | Select-Object -First 1
    return ($g -and $g.Count -ge 25)
}

function Get-CodeFromAnswer([string]$Text) {
    $best = $null
    foreach ($m in [regex]::Matches($Text, '```[ \t]*(?:c|C|cpp|c\+\+)?[ \t]*\r?\n([\s\S]*?)```')) {
        if (-not $best -or $m.Groups[1].Value.Length -gt $best.Length) { $best = $m.Groups[1].Value }
    }
    if ($best) { return $best }
    $pm = [regex]::Match($Text, '/\*\s*PATCH\s*\*/')
    if ($pm.Success -and $Text -notmatch '```') { return $Text.Substring($pm.Index) }
    $m = [regex]::Match($Text, '```[ \t]*(?:c|C|cpp)?[ \t]*\r?\n([\s\S]*)$')
    if ($m.Success) { return $m.Groups[1].Value }
    if ($Text -match '#include') { return $Text.Substring($Text.IndexOf('#include')) }
    return $null
}

# ------------------------------------------------------------------ static checks
function Remove-CommentsStrings([string]$Code) {
    # replace comments and string/char literals by spaces (keep newlines so line numbers stay)
    $sb = New-Object Text.StringBuilder $Code.Length
    $i = 0; $n = $Code.Length
    while ($i -lt $n) {
        $c = $Code[$i]
        if ($c -eq '/' -and $i + 1 -lt $n -and $Code[$i + 1] -eq '/') {
            while ($i -lt $n -and $Code[$i] -ne "`n") { [void]$sb.Append(' '); $i++ }
        } elseif ($c -eq '/' -and $i + 1 -lt $n -and $Code[$i + 1] -eq '*') {
            [void]$sb.Append('  '); $i += 2
            while ($i -lt $n -and -not ($Code[$i] -eq '*' -and $i + 1 -lt $n -and $Code[$i + 1] -eq '/')) {
                if ($Code[$i] -eq "`n") { [void]$sb.Append("`n") } else { [void]$sb.Append(' ') }; $i++
            }
            if ($i -lt $n) { [void]$sb.Append('  '); $i += 2 }
        } elseif ($c -eq '"' -or $c -eq "'") {
            $q = $c; [void]$sb.Append($q); $i++
            while ($i -lt $n -and $Code[$i] -ne $q -and $Code[$i] -ne "`n") {
                if ($Code[$i] -eq '\' -and $i + 1 -lt $n) { [void]$sb.Append('  '); $i += 2; continue }
                [void]$sb.Append(' '); $i++
            }
            if ($i -lt $n -and $Code[$i] -eq $q) { [void]$sb.Append($q); $i++ }
        } else { [void]$sb.Append($c); $i++ }
    }
    return $sb.ToString()
}

function Get-Functions([string]$Clean) {
    # top-level function definitions: name -> body text
    $funcs = @{}
    $depth = 0; $i = 0; $n = $Clean.Length; $start = -1; $name = $null
    while ($i -lt $n) {
        $c = $Clean[$i]
        if ($c -eq '{') {
            if ($depth -eq 0) {
                $before = $Clean.Substring([math]::Max(0, $i - 300), [math]::Min(300, $i))
                $m = [regex]::Match($before, '([A-Za-z_]\w*)\s*\([^;{}()]*(?:\([^()]*\)[^;{}()]*)*\)\s*$')
                if ($m.Success -and $m.Groups[1].Value -notin @('if', 'for', 'while', 'switch', 'sizeof', 'return')) { $name = $m.Groups[1].Value; $start = $i } else { $name = $null }
            }
            $depth++
        } elseif ($c -eq '}') {
            $depth--
            if ($depth -eq 0 -and $name) { $funcs[$name] = $Clean.Substring($start, $i - $start + 1); $name = $null }
            if ($depth -lt 0) { $depth = 0 }
        }
        $i++
    }
    return $funcs
}

$script:DrawFns = @('draw_pixel','draw_line','draw_rect','fill_rect','draw_circle','fill_circle','draw_triangle','print_line','draw_text','draw_text_color',
    'draw_text_small','draw_number','draw_bitmap','draw_bitmap_opaque','draw_bitmap_invert','draw_bitmap_rot','draw_bitmap_flip','draw_bitmap_raw',
    'print_line_right','print_line_center','draw_text_center','draw_marquee','draw_bar','grid_draw_cell','grid_draw_bitmap','grid_draw_lines','obj_draw_all',
    'lcd_printf','draw_printf','draw_bitmap_clip','draw_bitmap_scale','draw_text5x7','obj_draw','draw_bar','draw_bitmap_raw',
    'draw_Pixel','draw_Line','draw_Circle','draw_Rectangle','fill_Rectangle','draw_Triangle','print_Line','printS','printS_5x7')

function Repair-CodeText([string]$Code) {
    # deterministic fixes that never change meaning
    $c = $Code -replace "`r`n", "`n"
    $keep = New-Object System.Collections.ArrayList
    $hasExam = $false
    foreach ($l in ($c -split "`n")) {
        if ($l -match '^\s*#\s*include\s*[<"]([^>"]+)[>"]') {
            $h = $Matches[1]
            if ($h -eq 'exam.h') { if ($hasExam) { continue }; $hasExam = $true; [void]$keep.Add($l); continue }
            if ($h -like 'assets/*') { [void]$keep.Add($l); continue }
            if ($h -in @('stdint.h', 'stdio.h', 'string.h', 'stdlib.h', 'math.h', 'stdbool.h', 'limits.h')) { [void]$keep.Add($l); continue }
            continue   # drop every board / BSP header: exam.h already covers them
        }
        [void]$keep.Add($l)
    }
    $c = ($keep -join "`n")
    # app_ 回呼在 exam.h 宣告成非 static，寫成 static 會編譯錯誤
    $c = [regex]::Replace($c, '(?m)^(\s*)static\s+(void\s+app_(?:init|key|key_up|pb15|tick|draw)\s*\()', '$1$2')
    if (-not $hasExam) { $c = "#include `"exam.h`"`n" + $c }
    return $c.TrimEnd() + "`n"
}

function Test-IsTimedAt([string]$Clean, [int]$Index, [int]$Depth = 0) {
    # 這個位置的程式是不是在 every／since／spawn_due／cooldown 等計時條件裡面執行
    $timed = '\b(every|every_real|since|cooldown|cd_\w+|\w+_due|timer_\w+|game_ms|now_ms)\s*\(|%'
    $j = $Index - 1; $level = 0; $stmtStart = -1
    while ($j -ge 0) {
        $ch = $Clean[$j]
        if ($ch -eq '}') { if ($level -eq 0 -and $stmtStart -lt 0) { $stmtStart = $j + 1 }; $level++ }
        elseif ($ch -eq '{') {
            if ($level -eq 0) { break }
            $level--
        }
        elseif ($ch -eq ';' -and $level -eq 0 -and $stmtStart -lt 0) { $stmtStart = $j + 1 }
        $j--
    }
    if ($stmtStart -lt 0) { $stmtStart = $j + 1 }
    if ($Clean.Substring($stmtStart, $Index - $stmtStart) -match $timed) { return $true }
    if ($j -lt 0) { return $true }
    $k = $j - 1
    while ($k -ge 0 -and $Clean[$k] -ne ';' -and $Clean[$k] -ne '}' -and $Clean[$k] -ne '{') { $k-- }
    $header = $Clean.Substring($k + 1, $j - $k - 1)
    if ($header -match $timed) { return $true }
    $fm = [regex]::Match($header, '^\s*(?:static\s+)?(?:void|int|uint32_t|bool)\s+(\w+)\s*\([^)]*\)\s*$')
    if ($fm.Success) {
        $name = $fm.Groups[1].Value
        if ($name -match '^app_') { return $false }
        if ($Depth -ge 3) { return $true }
        $calls = [regex]::Matches($Clean, '\b' + $name + '\s*\(')
        foreach ($c in $calls) {
            if ($c.Index -eq $header.IndexOf($name) + $k + 1) { continue }
            $after = $Clean.Substring($c.Index, [Math]::Min(200, $Clean.Length - $c.Index))
            if ($after -match ('^' + $name + '\s*\([^)]*\)\s*\{')) { continue }
            if (Test-IsTimedAt $Clean $c.Index ($Depth + 1)) { return $true }
        }
        return $false
    }
    return (Test-IsTimedAt $Clean $j ($Depth + 1))
}

function Test-CodeRules([string]$Code) {
    $p = @()
    $clean = Remove-CommentsStrings $Code
    if ($clean -match '\b(int|void)\s+main\s*\(') { $p += '不可以寫 main 函式（exam.h 的函式庫已經有 main，會自動呼叫 app_init/app_key/app_pb15/app_tick/app_draw）。請刪掉 main，把裡面的工作搬到對應的 app_ 函式。' }
    if ($clean -match 'while\s*\(\s*(1|true)\s*\)' -or $clean -match 'for\s*\(\s*;\s*;\s*\)') { $p += '不可以有 while(1) 或 for(;;) 無窮迴圈，函式庫會不斷呼叫 app_tick。' }
    if ($clean -match '\w+_IRQHandler\s*\(') { $p += '不可以自己寫中斷函式 (_IRQHandler)，用 app_tick / app_pb15。' }
    # uart_read_cmd：沒指令 -1、"PAUSE" 這種沒數字的指令回傳 0 → 用 > 0 / <= 0 判斷會漏掉指令
    $rcBad = $clean -match 'uart_read_cmd\s*\([^;]*\)\s*(>|<=)\s*0\b'
    if (-not $rcBad) { foreach ($rm in [regex]::Matches($clean, '\b([A-Za-z_]\w*)\s*=\s*uart_read_cmd\s*\(')) { $win = $clean.Substring($rm.Index, [Math]::Min(160, $clean.Length - $rm.Index)); if ($win -match ('\b' + $rm.Groups[1].Value + '\s*(>|<=)\s*0\b')) { $rcBad = $true } } }
    if ($rcBad) { $p += 'uart_read_cmd 沒有新指令回傳 -1，有指令回傳數字個數（"PAUSE" 這種沒有數字的指令回傳 0）。判斷有沒有指令要寫 n >= 0（或 n < 0 就 return），不要寫 n > 0 / n <= 0，不然沒有數字的指令全部收不到。' }
    # 11/27 fix14：eeprom_write_int／read_int 是 byte 位址，每個 int 4 byte，位址差不到 4 會互相蓋掉
    $ea = @([regex]::Matches($clean, '\beeprom_(?:write|read)_int\s*\(\s*(\d+)\s*[,)]') | ForEach-Object { [int]$_.Groups[1].Value } | Sort-Object -Unique)
    for ($ei = 1; $ei -lt $ea.Count; $ei++) { if ($ea[$ei] - $ea[$ei - 1] -lt 4) { $p += ('eeprom_write_int／eeprom_read_int 的位址是 byte 位址，一個 int 佔 4 個 byte：位址 ' + $ea[$ei - 1] + ' 和 ' + $ea[$ei] + ' 會互相蓋掉。存兩個以上的整數要用 0、4、8… 這種相差 4 的位址。'); break } }
    if ($clean -match '\b(CLK_SysTickDelay|Delay|delay_ms|delay|Sleep)\s*\(') { $p += '不可以用 Delay 等待（會卡住程式），計時改用 every(&計時器, 毫秒)。' }
    $m = [regex]::Matches($clean, '\{(\s*(0x[0-9A-Fa-f]+|\d+)u?\s*,){48,}')
    if ($m.Count -gt 0 -and $Code -notmatch 'assets/') { $p += '不要自己寫很長的圖片或資料陣列。題目沒有提供圖片時用 draw_ 函式畫；需要地圖時用小陣列或程式產生。' }
    $funcs = Get-Functions $clean
    if ($funcs.ContainsKey('app_draw')) {
        $reach = New-Object 'System.Collections.Generic.HashSet[string]'
        $queue = New-Object System.Collections.Queue; $queue.Enqueue('app_draw'); [void]$reach.Add('app_draw')
        while ($queue.Count -gt 0) {
            $f = $queue.Dequeue()
            foreach ($cm in [regex]::Matches($funcs[$f], '\b([A-Za-z_]\w*)\s*\(')) {
                $g = $cm.Groups[1].Value
                if ($funcs.ContainsKey($g) -and $reach.Add($g)) { $queue.Enqueue($g) }
            }
        }
        foreach ($f in $funcs.Keys) {
            if ($reach.Contains($f)) { continue }
            $calls = @()
            foreach ($cm in [regex]::Matches($funcs[$f], '\b([A-Za-z_]\w*)\s*\(')) { if ($script:DrawFns -contains $cm.Groups[1].Value) { $calls += $cm.Groups[1].Value } }
            if ($calls.Count -gt 0) {
                $p += ('函式 {0} 在 app_draw 以外呼叫了 {1}。畫面每 20 ms 會清空並重新呼叫 app_draw，所以在別處畫的東西會立刻消失。請改成：在 {0} 只改變數（狀態、位置、要顯示的文字），在 app_draw 裡依變數畫出來。需要永久保留的筆跡才用 ink_ 函式。' -f $f, (($calls | Select-Object -Unique) -join ', '))
            }
        }
    } else {
        foreach ($d in $script:DrawFns) { if ($clean -match ('\b' + $d + '\s*\(')) { $p += '程式有畫圖但沒有 app_draw 函式。所有畫面都要在 void app_draw(void) 裡依照變數畫出來。'; break } }
    }
    # app_draw 每 20 ms 會被呼叫：裡面不能有音效、亂數、計時器重設或修改遊戲變數
    if ($funcs.ContainsKey('app_draw')) {
        $dr = New-Object 'System.Collections.Generic.HashSet[string]'
        $dq = New-Object System.Collections.Queue; $dq.Enqueue('app_draw'); [void]$dr.Add('app_draw')
        while ($dq.Count -gt 0) { $f = $dq.Dequeue(); foreach ($cm in [regex]::Matches($funcs[$f], '\b([A-Za-z_]\w*)\s*\(')) { $g = $cm.Groups[1].Value; if ($funcs.ContainsKey($g) -and $dr.Add($g)) { $dq.Enqueue($g) } } }
        $globals = @()
        foreach ($gm in [regex]::Matches($clean, '(?m)^(?:static\s+)?(?:volatile\s+)?(?:unsigned\s+|signed\s+)?(?:int|long|short|char|bool|float|double|uint8_t|uint16_t|int8_t|int16_t|int32_t)\s+([^;(){}]+);')) {   # uint32_t 多半是時間戳，不檢查
            foreach ($part in ($gm.Groups[1].Value -split ',')) { if ($part.Trim() -match '^\**\s*([A-Za-z_]\w*)') { $globals += $Matches[1] } }
        }
        $bad = @()
        foreach ($f in $dr) {
            $body = $funcs[$f]
            foreach ($cm in [regex]::Matches($body, '\b(beep|melody_play|rand_int|rand|srand|timer_reset|cd_start|cd_stop|game_pause|game_pause_toggle|arr_push|arr_remove_at)\s*\(')) { $bad += ($cm.Groups[1].Value + '()') }
            $noFor = [regex]::Replace($body, 'for\s*\([^)]*\)', 'for()')
            foreach ($gname in ($globals | Select-Object -Unique)) {
                $e = [regex]::Escape($gname)
                if ($noFor -match "(?<![\w.>])$e\s*(\[[^\]]*\])?\s*(\+\+|--|[+\-*/%]?=(?!=))" -or $noFor -match "(\+\+|--)\s*$e\b") { $bad += ('修改 ' + $gname) }
            }
        }
        if ($bad.Count -gt 0) { $p += ('app_draw（以及它呼叫的函式）每 20 ms 就會執行一次，只能依變數畫圖和設定七段/LED 顯示。裡面出現了：' + (($bad | Select-Object -Unique) -join '、') + '。這會讓蜂鳴器狂叫、分數或亂數一直變。請把這些搬到 app_tick（計時到）或 app_key（按鍵）裡。') }
    }
    # every(&t, ...) 每次到期都會把 t 往前推，同一個 t 再拿去 since(t)/blink_since 量「經過多久」永遠量不到
    $periods = @{}
    $defs = @{}
    foreach ($m in [regex]::Matches($clean, '(?m)^\s*#\s*define\s+(\w+)\s+\(?\s*(\d+)')) { $defs[$m.Groups[1].Value] = [int]$m.Groups[2].Value }
    foreach ($m in [regex]::Matches($clean, '\bevery(?:_real)?\s*\(\s*&\s*(\w+)\s*,\s*(\w+)')) {
        $v = $m.Groups[1].Value; $tok = $m.Groups[2].Value
        $pv = if ($tok -match '^(\d+)') { [int]$Matches[1] } elseif ($defs.ContainsKey($tok)) { $defs[$tok] } else { 0 }
        if (-not $periods.ContainsKey($v) -or $pv -lt $periods[$v]) { $periods[$v] = $pv } }
    $both = @()
    foreach ($m in [regex]::Matches($clean, '\bsince\s*\(\s*(\w+)\s*\)\s*>=?\s*(\d+)')) { $v = $m.Groups[1].Value; if ($periods.ContainsKey($v) -and [int]$m.Groups[2].Value -gt $periods[$v]) { $both += $v } }
    $both = @($both | Select-Object -Unique)
    if ($both.Count -gt 0) { $p += ('計時器 ' + ($both -join '、') + ' 同時用在 every() 和 since()。every 每次到期都會把它往前推，since 永遠量不到題目要的總時間，狀態會卡住不切換。請另開一個變數記錄「進入這個狀態的時間」（進入時設成 game_ms()），用 since(那個變數) 判斷，或改用 cd_start/cd_done 倒數。') }
    # 字串緩衝區太小：sprintf 寫進 char buf[4] 之類會蓋掉記憶體，板子會當機或亂碼
    $sizes = @{}
    foreach ($m in [regex]::Matches($clean, '\bchar\s+(\w+)\s*\[\s*(\d+)\s*\]')) { $sizes[$m.Groups[1].Value] = [int]$m.Groups[2].Value }
    $small = @()
    foreach ($m in [regex]::Matches($Code, '\bsn?printf\s*\(\s*(\w+)\s*,\s*(?:[^,]+,\s*)?"((?:[^"\\]|\\.)*)"')) {
        $v = $m.Groups[1].Value; if (-not $sizes.ContainsKey($v)) { continue }
        $fmt = $m.Groups[2].Value
        $need = ([regex]::Replace($fmt, '%[-0 +#]*\d*(?:\.\d+)?l?[dui]', 'xxxxx') -replace '%[-0 +#]*\d*l?[xX]', 'xxxxxxxx' -replace '%s', 'xxxxxxxxxxxxxxxx' -replace '%c', 'x' -replace '%%', '%').Length + 1
        if ($need -gt $sizes[$v]) { $small += ('{0}[{1}] 放 "{2}"' -f $v, $sizes[$v], $fmt) }
    }
    # 同一個計時變數拿去做兩件事（例：t_cd 同時給 cooldown 和子彈移動的 every）：互相把時間往前推，兩邊都會壞
    $uses = @{}
    foreach ($m in [regex]::Matches($clean, '\b(every|every_real|cooldown)\s*\(\s*&\s*(\w+)\s*,\s*(\w+)')) {
        $v = $m.Groups[2].Value; $k = $m.Groups[1].Value + ':' + $m.Groups[3].Value
        if (-not $uses.ContainsKey($v)) { $uses[$v] = New-Object System.Collections.ArrayList }
        if (-not $uses[$v].Contains($k)) { [void]$uses[$v].Add($k) }
    }
    $shared = @($uses.Keys | Where-Object { $uses[$_].Count -gt 1 })
    if ($shared.Count -gt 0) { $p += ('計時變數 ' + ($shared -join '、') + ' 同時用在不同的 every/cooldown（' + (($shared | ForEach-Object { $uses[$_] -join ' 和 ' }) -join '；') + '）。每個計時器只能管一件事，否則會互相干擾（例如子彈移動把射擊冷卻重設）。請每件事各用一個 static uint32_t 變數。') }
    # 同一個變數同時給 every 和 since：every 每次觸發都把它往前推，since 永遠只算到不到一個間隔
    $evVars = @([regex]::Matches($clean, '\bevery(?:_real)?\s*\(\s*&\s*(\w+)') | ForEach-Object { $_.Groups[1].Value } | Select-Object -Unique)
    $mix = @($evVars | Where-Object { $clean -match ('\bsince\s*\(\s*' + $_ + '\s*\)') })
    if ($mix.Count -gt 0) { $p += ('計時變數 ' + ($mix -join '、') + ' 同時用在 every(&' + $mix[0] + ', …) 和 since(' + $mix[0] + ')。every 每觸發一次就把它往前推，since 只會算到 0～一個間隔，例如經過秒數永遠是 0。要累計時間請另外用一個變數：開局 timer_reset(&t_start)，顯示 since(t_start) / 1000；every 用別的變數。') }
    # 時停自動恢復卻用遊戲時鐘計時：game_pause(1) 後 every/since/cd_/game_ms 都停住，永遠等不到恢復
    #   只看「會自動呼叫 game_pause(0) 的函式」以及呼叫它們的函式（不含按鍵/PB15/開機），那些函式裡要有 now_ms/every_real
    if ($clean -match '\bgame_pause\s*\(\s*1\s*\)') {
        $skip = @('app_key','app_pb15','app_init','app_key_up')
        $chain = New-Object 'System.Collections.Generic.HashSet[string]'
        # 只算「用遊戲時鐘判斷時間到了才恢復」：since/game_ms/every/cd_ 後面（同一個判斷裡）接 game_pause(0) 或會呼叫 game_pause(0) 的函式。
        # 收到 UART "RESUME"、按鍵、遊戲結束時順手 game_pause(0) 都不是自動恢復，不擋。
        $resumers = @($funcs.Keys | Where-Object { $funcs[$_] -match '\bgame_pause\s*\(\s*0\s*\)' })
        $alt = (@('game_pause\s*\(\s*0\s*\)') + @($resumers | ForEach-Object { [regex]::Escape($_) + '\s*\(' })) -join '|'
        foreach ($f in $funcs.Keys) { if ($skip -notcontains $f -and $funcs[$f] -match ('\b(since|game_ms|every|cd_\w+|phase_update)\s*\([^;{}]{0,80}\)\s*\{?[^;{}]{0,40}?\b(' + $alt + ')')) { [void]$chain.Add($f) } }
        $grew = $true
        while ($grew) {
            $grew = $false
            foreach ($f in $funcs.Keys) {
                if ($skip -contains $f -or $chain.Contains($f)) { continue }
                foreach ($c in @($chain)) { if ($funcs[$f] -match ('\b' + [regex]::Escape($c) + '\s*\(')) { [void]$chain.Add($f); $grew = $true; break } }
            }
        }
        if ($chain.Count -gt 0) {
            $real = $false
            foreach ($f in $chain) { if ($funcs[$f] -match '\b(every_real|now_ms|millis)\s*\(' -or ($funcs[$f] -match '\btimed_on\s*\(' -and $clean -match '\btimed_start_real\s*\(') -or ($funcs[$f] -match '\bphase_update\s*\(' -and $clean -match '\bPHASE_REAL\s*\(')) { $real = $true } }
            if (-not $real) { $p += ('時停會在時間到後自動恢復（' + (($chain | Sort-Object) -join '、') + ' 呼叫 game_pause(0)），但這些函式判斷時間時沒有用 now_ms() 或 every_real()。暫停時 game_ms、every、since、cd_ 倒數全部停住，永遠等不到恢復，遊戲會卡死。請在進入時停時記 t_stop = now_ms();，用 if (now_ms() - t_stop >= 毫秒) 判斷時停中的每一步（例如 1500 ms 後塗黑、再過 500 ms 恢復並呼叫 game_pause(0)）。') }
            if ($chain.Contains('app_tick')) {
                $tb = $funcs['app_tick']
                $ret = [regex]::Match($tb, 'if\s*\(\s*game_paused\s*\(\s*\)\s*\)\s*(\{\s*)?return')
                if ($ret.Success) {
                    $firstResume = [regex]::Match($tb, '\bgame_pause\s*\(\s*0\s*\)')
                    if (-not $firstResume.Success -or $ret.Index -lt $firstResume.Index) { $p += 'app_tick 一開頭在 game_paused() 時就 return，後面負責時停結束、呼叫 game_pause(0) 的程式永遠跑不到，遊戲會卡在時停。請把時停等待與恢復的判斷移到這個 return 之前，或把 return 改成只擋玩家移動和子彈。' }
                }
            }
        }
    }
    foreach ($pair in @(@('spawn_due', 'spawn_init', 'ExSpawner', 'spawn_init(&sp, 最短ms, 最長ms)', '\.(lo|hi|wait)\s*='), @('mover_(?:key|tick)', 'mover_init', 'ExMover', 'mover_init(&pl, x, y, 寬, 高, x最小, y最小, x最大, y最大, 每次px, 每幾ms, 模式)', '\.(x0|x1|y0|y1)\s*='), @('shot_(?:fire|tick)', 'shot_init', 'ExShooter', 'shot_init(&gun, 同時幾發, 寬, 高, vx, vy, 每幾ms移1px, 冷卻ms)', '\.(max|cd)\s*='), @('phase_update', 'phase_(?:start|goto)', 'ExPhase', 'phase_start(&ph, 毫秒陣列, 段數, PHASE_REAL 遮罩, 是否循環)', '\.ms\s*='))) {
        if ($clean -match ('\b' + $pair[0] + '\s*\(') -and $clean -notmatch ('\b' + $pair[1] + '\s*\(') -and $clean -notmatch $pair[4]) {
            $p += ('用了 ' + $pair[2] + ' 但從來沒有呼叫 ' + ($pair[1] -replace '\(\?:', '' -replace '[()|?]', ' ').Trim() + '，元件沒初始化就永遠不會動作。請在開局（reset 函式或進入遊戲時）呼叫 ' + $pair[3] + '。')
        }
    }
    if ($funcs.ContainsKey('app_tick') -and $funcs['app_tick'] -match '\bled_(?:count|count_right)\s*\(\s*[1-4]\s*\)') {
        $p += 'app_tick 每次都把 LED 設成固定值（例如 led_count(3)），玩家扣血後 LED 會馬上被蓋回去。LED 要跟著變數：led_count(玩家血量)；固定值只放在開局或重設函式。'
    }
    foreach ($mv in [regex]::Matches($clean, '\bobj_move_all\s*\(')) {
        if (-not (Test-IsTimedAt $clean $mv.Index)) {
            $p += 'obj_move_all 每呼叫一次就移動 vx/vy 一次，直接放在 app_tick 會每幾毫秒就動一次，速度快幾十倍。請放進計時條件裡：if (every(&t_move, 間隔毫秒)) obj_move_all(...);，間隔照題目速度換算（例如 2 秒掉 55 px → 每 36 ms 移 1 px）。'
            break
        }
    }
    if ($small.Count -gt 0) { $p += ('字串陣列太小，sprintf 會寫爆記憶體，板子會當機或亂碼：' + (($small | Select-Object -Unique) -join '；') + '。請把這些 char 陣列都宣告成 char 名稱[24]。') }
    return $p
}

# ------------------------------------------------------------------ Keil
function Find-UV4 {
    if ($env:UV4_EXE -and (Test-Path $env:UV4_EXE)) { return $env:UV4_EXE }
    foreach ($p in @('C:\Keil_v5\UV4\UV4.exe', 'C:\Keil\UV4\UV4.exe', 'D:\Keil_v5\UV4\UV4.exe', 'C:\Program Files\Keil_v5\UV4\UV4.exe', 'C:\Program Files (x86)\Keil_v5\UV4\UV4.exe')) {
        if (Test-Path $p) { return $p }
    }
    foreach ($k in @('HKLM:\SOFTWARE\WOW6432Node\Keil\Products\MDK', 'HKLM:\SOFTWARE\Keil\Products\MDK', 'HKCU:\Software\Keil\Products\MDK')) {
        try { $v = (Get-ItemProperty -Path $k -ErrorAction Stop).Path; if ($v) { $p = Join-Path (Split-Path -Parent $v) 'UV4\UV4.exe'; if (Test-Path $p) { return $p } } } catch {}
    }
    $d = Get-PSDrive -PSProvider FileSystem | ForEach-Object { Join-Path $_.Root 'Keil_v5\UV4\UV4.exe' } | Where-Object { Test-Path $_ } | Select-Object -First 1
    if ($d) { return $d }
    return $null
}

function Invoke-KeilBuild([string]$Code, [string]$Target = 'Answer') {
    $uv = Find-UV4
    if (-not $uv) { return @{ Ok = $false; Tool = $true; Text = '找不到 Keil 的 UV4.exe（可設定環境變數 UV4_EXE）' } }
    $src = Join-Path $script:KeilDir 'answer.c'
    Write-Utf8 $src $Code
    $proj = Join-Path $script:KeilDir 'KEIL\OfflineExam.uvproj'
    $log = Join-Path $env:TEMP ('keil_build_' + [guid]::NewGuid().ToString('N') + '.txt')
    $p = Start-Process -FilePath $uv -ArgumentList @('-b', "`"$proj`"", '-t', $Target, '-j0', '-o', "`"$log`"") -Wait -PassThru -WindowStyle Hidden
    $text = if (Test-Path $log) { [IO.File]::ReadAllText($log, [Text.Encoding]::Default) } else { '' }
    Remove-Item $log -ErrorAction SilentlyContinue
    $m = [regex]::Match($text, '(\d+) Error\(s\), (\d+) Warning\(s\)')
    if (-not $m.Success) { return @{ Ok = $false; Tool = $true; Text = "Keil 沒有產生編譯結果 (exit $($p.ExitCode))`n$text" } }
    $errs = [int]$m.Groups[1].Value
    $lines = $Code -split "`n"
    $msgs = @()
    foreach ($l in ($text -split "`r?`n")) {
        $isErr = $l -match ':\s*error:|: Error:|Error: L\d+E'
        $isBadWarn = $l -match 'warning:\s+#(223|167|144|513|188|68|550|1|174)-D'
        if (-not ($isErr -or $isBadWarn)) { continue }
        $em = [regex]::Match($l, 'answer\.c\((\d+)\)')
        $detail = $l.Trim()
        if ($em.Success) {
            $ln = [int]$em.Groups[1].Value
            if ($ln -ge 1 -and $ln -le $lines.Count) { $detail = $detail + "`n      第 $ln 行內容：" + $lines[$ln - 1].Trim() }
        }
        $msgs += $detail
    }
    $ok = ($errs -eq 0) -and -not ($msgs | Where-Object { $_ -match 'warning:\s+#223-D' })
    return @{ Ok = $ok; Tool = $false; Errors = $errs; Messages = $msgs; Text = $text }
}

# ------------------------------------------------------------------ one round: ask, check, compile, repair
function Invoke-Round($System, $Q, $Assets, [string]$UserPrompt, [string]$Goal, [string]$SaveDir, [string]$Tag, [string]$PrevCode,
    [string]$Prefix, $DesignParts, [int]$Item, [string]$ExampleBlock, $VerificationGuard) {
    # returns @{Ok; Code; Rounds; Log}
    $prompt = $UserPrompt
    if ($VerificationGuard) { $prompt += [Environment]::NewLine + $VerificationGuard.Prompt }
    $guardCandidate = $null
    $simTried = $false
    $coverageChecked = $false
    $repeatAfterLength = $false
    $code = $PrevCode
    $promptCode = $PrevCode
    $attempts = 0
    for ($r = 0; $r -le $script:MaxRepair; $r++) {
        if ($r -gt 1 -and (Test-TokenPressure)) { break }
        $limit = if ($repeatAfterLength) { 12000 } else { Get-CodeRoundTokenLimit $code }
        $label = if ($r -eq 0) { $Tag } else { "$Tag-fix$r" }
        Say ("  [{0}] 送出給 AI，生成上限 {1} tokens ..." -f $label,$limit) 'Cyan'
        $ans = Invoke-Model $System $prompt -TokenLimit $limit
        $attempts++
        Save-ModelMetrics $SaveDir $label $ans
        Write-Utf8 (Join-Path $SaveDir "$label.prompt.txt") $prompt
        Write-Utf8 (Join-Path $SaveDir "$label.answer.md") $ans.Text
        Say ("    回覆 {0} tokens，{1} 秒，結束原因 {2}" -f $ans.Tokens, $ans.Seconds, $ans.Finish)
        $received = Get-CodeFromAnswer $ans.Text
        $patchProblem = $null
        if ($received -and (Test-IsPatch $received) -and $ans.Finish -ne 'length') {
            Write-Utf8 (Join-Path $SaveDir "$label.patch.c") $received
            $mg = Merge-CPatch $promptCode $received
            if ($mg.Ok) {
                $received = $mg.Code
                $script:PatchForceFull = $false
                $chg = if ($mg.Changed.Count -gt 0) { $mg.Changed -join '、' } else { '沒有改動' }
                Say ('    補丁合併成功：' + $chg) 'DarkGray'
            } else {
                $patchProblem = $mg.Error
                $received = $null
                $script:PatchForceFull = $true
                Say ('    補丁無法合併（' + $mg.Error + '），改請 AI 輸出完整程式。') 'Yellow'
            }
        }
        if ($ans.Finish -eq 'length') {
            Write-Utf8 (Join-Path $SaveDir "$label.c") $received
            # 不是生成上限而是 context 滿了（輸出比上限少很多就被切）：拿掉範例程式縮短 prompt 再送
            $ctxFull = ($ans.CompletionTokens -and $ans.CompletionTokens -lt ($limit - 200))
            if ($ctxFull -and $ExampleBlock -and $prompt.Contains($ExampleBlock)) {
                $prompt = $prompt.Replace($ExampleBlock, '')
                $repeatAfterLength = $true
                Say '    輸入太長、記憶空間滿了：拿掉參考範例後重送一次。' 'Yellow'
                continue
            }
            $lastRepair = if (Test-TokenPressure) { 1 } else { $script:MaxRepair }
            if ($guardCandidate -or $repeatAfterLength -or $r -ge $lastRepair) {
                Say '    完整輸出仍截斷，已用完可重送次數，保留上一版。' 'Yellow'
                break
            }
            $repeatAfterLength = $true
            Say '    輸出截斷，原請求以 12000 tokens 上限重送一次。' 'Yellow'
            continue
        }
        $repeatAfterLength = $false
        $code = $received
        $problems = @()
        if ($ans.Finish -eq 'overthink') {
            Say '    AI 想太久還沒開始寫，已打斷，改請它直接輸出程式。' 'Yellow'
            $code = $promptCode
            $problems = @('上一次思考太久沒有輸出程式。這次思考控制在 10 句以內，直接輸出完整的 answer.c。照【問題】逐條修改，其餘程式維持原樣。')
            if ($script:ReuseThought -and $ans.Reasoning) {
                $rt = $ans.Reasoning; if ($rt.Length -gt 4000) { $rt = '…' + $rt.Substring($rt.Length - 4000) }
                $problems = @('上一次你已經分析很久但還沒寫程式。下面是你上一次的分析筆記（後段）。不要重新分析，直接依照這些結論輸出完整的 answer.c：' + "`n<<<`n" + $rt + "`n>>>")
            }
        } elseif ($patchProblem) {
            $code = $promptCode
            $problems = @('上一次的 PATCH 無法合併：' + $patchProblem + '。這次請輸出完整的 answer.c。')
        } elseif (-not $code -or $ans.Finish -eq 'runaway') {
            $problems = @('上一次沒有交付完整的 C 程式。請輸出完整的 answer.c，避免重複內容。')
            if (-not $code -and $ans.Finish -ne 'runaway' -and ([string]$ans.Text).Length -lt 1500) {
                # 只回一句話就結束（例如「這要幾千行，超出範圍」）：換 seed、稍微提高溫度，並說明這是小程式
                Say '    AI 只回了一句話、沒有寫程式（拒答），換一個亂數種子重試。' 'Yellow'
                $script:SeedOverride = Get-Random -Minimum 1 -Maximum 2000000000
                $script:TempOverride = 0.6
                $problems = @('上一次你沒有寫程式，只回了一句話。這是 NUC140 上機考的小遊戲：目前的 answer.c 已經做好前面的功能，用 exam.h 的函式庫只要在上面加這一項，通常增加 30～120 行。不要拒絕、不要說太長，直接輸出完整的 answer.c（前面的功能保持原樣）。')
            }
            if (-not $code) { $code = $PrevCode }
        }
        if ($code) { $code = Repair-CodeText $code }
        if ($problems.Count -eq 0) { $problems = Test-CodeRules $code }
        if ($DesignParts -and -not $coverageChecked -and $received) {
            $coverageChecked = $true
            $missing = @(Test-ReqCoverage $code $DesignParts @($Item))
            $notes = @(Format-CoverageProblems $missing @(Test-NumberCoverage $code $Q.Items[$Item-1]) $Item)
            if ($notes) { Say ('    覆蓋提醒（照常編譯）：' + ($notes -join ' / ')) 'Yellow' }
        }
        Write-Utf8 (Join-Path $SaveDir "$label.c") $code
        if ($problems.Count -eq 0) {
            Say '    Keil 編譯中 ...'
            $b = Invoke-KeilBuild $code
            if ($b.Tool) { Say ('    ' + $b.Text) 'Red'; return @{ Ok = $false; Code = $code; Tool = $true } }
            Write-Utf8 (Join-Path $SaveDir "$label.keil.txt") $b.Text
            if ($b.Ok) {
                Say '    編譯成功 0 Error' 'Green'
                $regression = if ($VerificationGuard) { Test-VerificationGuard $VerificationGuard $code }
                if (-not $regression -or -not $regression.Problems) {
                    if ($guardCandidate) { Say '    回歸檢查重送後通過。' 'Green' }
                    $sim = $null
                    if (-not $simTried -and $PrevCode) {
                        try { $itx = if ($Item -and $Q.Items -and $Item -le $Q.Items.Count) { [string]$Q.Items[$Item - 1] } else { '' }; $sim = Test-SimRegression $PrevCode $code $SaveDir $itx } catch { $sim = $null }
                    }
                    if ($sim -and $sim.Notes) { Say ('    模擬器提醒：' + ($sim.Notes -join ' / ')) 'DarkYellow' }
                    $lastRepair = if (Test-TokenPressure) { 1 } else { $script:MaxRepair }
                    if ($sim -and $sim.Problems -and $r -lt $lastRepair) {
                        $simTried = $true
                        Say ('    模擬器行為檢查：' + ($sim.Problems -join ' / ')) 'Yellow'
                        Say '    模擬器檢查重送一次。' 'Yellow'
                        if (-not $guardCandidate) { $guardCandidate = @{ Code=$code; Items=@('開機／開始／時停'); Round=$r } }
                        $problems = $sim.Problems
                    } else {
                        if ($sim -and $sim.Problems) { Say ('    模擬器提醒（已達修正上限，請上板確認）：' + ($sim.Problems -join ' / ')) 'Yellow' }
                        return @{ Ok=$true; Code=$code; Rounds=$r }
                    }
                } else {
                Say ('    回歸檢查觸發：' + ($regression.Problems -join ' / ')) 'Yellow'
                $lastRepair = if (Test-TokenPressure) { 1 } else { $script:MaxRepair }
                if (-not $guardCandidate -and $r -lt $lastRepair) {
                    $guardCandidate = @{ Code=$code; Items=$regression.Items; Round=$r }
                    $problems = $regression.Problems
                    Say '    回歸檢查重送一次。' 'Yellow'
                } else {
                    Say ('    回歸檢查提醒：這次修改可能動到第 ' + ($regression.Items -join '、') + ' 項，請重測。') 'Yellow'
                    return @{ Ok=$true; Code=$code; Rounds=$r }
                }
                }
            } else {
                Say ("    編譯失敗：{0} 個錯誤" -f $b.Errors) 'Yellow'
                $problems = @('Keil 編譯錯誤（請全部修正）：') + ($b.Messages | Select-Object -First 10)
            }
        } else {
            Say ('    程式規則檢查沒過：' + ($problems -join ' / ')) 'Yellow'
        }
        if ($guardCandidate -and $r -gt $guardCandidate.Round) { break }
        $prompt = Get-RepairPrompt $Q $Assets $code ($problems -join "`n") $Goal (Get-RoundPrefix $Prefix $ExampleBlock) $DesignParts $Item
        $promptCode = $code
        if ($VerificationGuard) { $prompt += [Environment]::NewLine + $VerificationGuard.Prompt }
    }
    if ($guardCandidate) {
        Say ('    回歸檢查重送未產出可用程式。保留可編譯版本，可能動到第 ' + ($guardCandidate.Items -join '、') + ' 項，請重測。') 'Yellow'
        return @{ Ok=$true; Code=$guardCandidate.Code; Rounds=[Math]::Max(0, $attempts - 1) }
    }
    return @{ Ok = $false; Code = $PrevCode; Rounds = [Math]::Max(0, $attempts - 1) }
}
