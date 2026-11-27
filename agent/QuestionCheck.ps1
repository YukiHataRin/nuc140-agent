# 題目缺漏檢查：不用 AI，只用固定規則，馬上找出「本地 AI 一定要知道、但題目文字沒寫」的地方。
# 轉換題目（05）和開始寫程式（04）時都會跑。補的方法：在那一項下面另起一行寫清楚（會自動併到那一項）。

function Get-QuestionGaps([string]$Text) {
    # 回傳這段文字（一個得分項目，含它下面補的行）缺了哪些資訊
    $g = New-Object System.Collections.ArrayList
    $t = $Text -replace '\s+', ' '
    $num = '\d+(?:\.\d+)?'
    if ($t -match '(顯示程式合格|程式流暢度|助教親自)') { return ,$g }   # 人工評分項目不用檢查
    $tm = $t -replace '(不可|不能|不會|停止|停下|不再)\s*(移動|走動|前進)', ''

    # 1. 移動沒有速度
    if ($tm -match '(移動|走動|前進|下落|掉落|往下掉|飛行|滑動|往[上下左右](移|走|飛|跑)|向[上下左右](移|走)|朝.{0,8}前進)' -and
        $tm -notmatch "(每秒\s*(移動|走|掉|落|前進)?\s*$num\s*(格|px|點|像素)|每\s*$num\s*(ms|毫秒|秒).{0,8}(移|走|掉|落|動|前進)|$num\s*(秒|ms|毫秒)(內|左右|鐘)?\s*(就|會)?\s*(移|走|掉|落|飛|到)|速度\s*(為|是|=|：|:)?\s*\S{0,6}$num|速度\s*[*×xX]\s*$num|$num\s*倍|每次\s*(移動|移|走)?\s*$num\s*(格|px|像素)|每按一下)") {
        [void]$g.Add('有東西會移動，但沒寫速度。要寫成「每幾 ms 移 1 px」或「每秒幾格」；影片可以用 題目檢視.html 的「量座標／算速度」量兩點算出來。')
    }
    # 2. 閃爍沒有週期
    if ($t -match '閃爍|閃動|一閃|亮暗交替' -and $t -notmatch "(閃爍|閃動|閃|亮|暗).{0,24}$num\s*(秒|ms|毫秒)|$num\s*(秒|ms|毫秒).{0,12}(閃|亮|暗)|每秒\s*$num\s*次") {
        [void]$g.Add('有閃爍，但沒寫亮多久、暗多久（例如亮 0.3 秒、暗 0.3 秒）。')
    }
    # 3. LCD 上的東西沒有位置
    $lcdThing = '(LCD|畫面|螢幕|列印|印出|印一條|畫出|畫一|顯示.{0,12}(文字|字|圖|方塊|線|血條|"|”|“))'
    $pos = "(Line\s*$num|第\s*$num\s*(行|列)|文字\s*$num|y\s*[=:：]\s*$num|x\s*[=:：]\s*$num|[\(（]\s*$num\s*,\s*$num\s*[\)）]|座標|左上|右上|左下|右下|置中|正中|中央|中間|最下方|最上方|最左|最右|上方|下方|左側|右側|左邊|右邊|靠左|靠右|底部|頂部|下面|上面|全畫面|整個畫面)"
    if ($t -match $lcdThing -and $t -notmatch $pos) {
        [void]$g.Add('LCD 上要顯示東西，但沒寫位置。寫出座標（左上角 x,y）或 Line 幾、靠左／置中；圖片可以用「量座標」量。')
    }
    # 4. 方塊、範圍、物件沒有大小
    if ($t -match '(方塊|子彈|敵人|障礙|物件|角色|血條|框|攻擊範圍|區域|範圍內)' -and $t -notmatch "($num\s*[*×xX]\s*$num|大小|寬\s*$num|高\s*$num|$num\s*px|圖片|圖\s*$num|bitmap|BMP|bmp|\b[A-Za-z_]+\d\b|間距\s*\S{0,4}$num|x\s*軸|y\s*軸|$num\s*格)") {
        [void]$g.Add('有方塊／物件／範圍，但沒寫大小（寬×高）或邊界座標。')
    }
    # 5. 先後順序或持續時間沒有秒數
    if ($t -match '(之後|以後|結束後|後(進入|開始|恢復|消失|清除)|期間|持續|預告|倒數|等待|延遲|停頓)' -and $t -notmatch "$num\s*(秒|ms|毫秒|s\b)") {
        [void]$g.Add('有「之後／期間／等待」這種時間順序，但沒寫幾秒。')
    }
    # 6. 模糊的數值
    $vague = [regex]::Matches($t, '(某個|某些|適當|一段時間|一些|若干|叫一下|響一下|快一點|慢一點|一點點|等等)')
    if ($vague.Count -gt 0) {
        $w = ($vague | ForEach-Object { $_.Value } | Select-Object -Unique) -join '、'
        [void]$g.Add("「$w」沒有具體數字。自己決定一個合理值寫上去（例如蜂鳴 0.1 秒、門檻 10 分），AI 才不會亂猜。")
    }
    # 7. 「變快」「變慢」「加速」沒有數字
    if ($t -match '(變快|變慢|加速|減速|越來越快)' -and $t -notmatch "(變快|變慢|加速|減速|越來越快).{0,30}$num|$num.{0,30}(變快|變慢|加速|減速)") {
        [void]$g.Add('有變快／變慢，但沒寫變成多少（例如間隔從 1500 ms 變 1000 ms）。')
    }
    # 8. 聲音沒有頻率或長度
    if ($t -match '(蜂鳴|Buzzer|buzzer|音效|叫一下|響)' -and $t -notmatch "($num\s*Hz|Do|Re|Mi|Fa|Sol|La|Si|$num\s*(秒|ms|毫秒))") {
        [void]$g.Add('有蜂鳴器，但沒寫頻率（Hz 或音名）和響多久。')
    }
    # 9. 「第 N 行」「文字 2、3 行」：不知道是 Line N（從 0 數）還是第 N 列（從 1 數），AI 常常差一行
    if ($t -match '(第\s*[一二三四1-4]\s*行|文字\s*[1-4]\s*[、,和與~～-]\s*[1-4]\s*行|[1-4]\s*[、,]\s*[1-4]\s*行)' -and $t -notmatch '(Line\s*[0-3]|行\s*[\(（]?\s*y\s*[=:：]\s*\d)') {
        [void]$g.Add('寫了「第幾行」，但沒寫是 Line 幾。LCD 由上到下是 Line 0（y=0）、Line 1（y=16）、Line 2（y=32）、Line 3（y=48）；看圖確認後寫成「Line 2（y=32）」這種形式。')
    }
    return ,$g
}

function Get-QuestionGapReport($Items, [string]$KeyLine, $ItemSlides, $SlideMedia) {
    # $Items：每項文字；$ItemSlides：每項在第幾頁（可為 $null）；$SlideMedia：每頁的媒體清單（可為 $null）
    $rep = New-Object System.Collections.ArrayList
    if ($KeyLine -and $KeyLine -match '請填寫') { [void]$rep.Add(@{ Item = 0; Label = '按鍵對應'; Msg = '還沒填。把題目上的按鍵名稱對應到按鍵 1~9（例如 S=按鍵5）。' }) }
    for ($i = 0; $i -lt $Items.Count; $i++) {
        $label = ([string]$Items[$i] -replace '^\*\s*', '') -replace '[；;].*$', ''
        if ($label.Length -gt 18) { $label = $label.Substring(0, 18) + '…' }
        foreach ($m in (Get-QuestionGaps ([string]$Items[$i]))) { [void]$rep.Add(@{ Item = $i + 1; Label = $label; Msg = $m }) }
        if ($ItemSlides -and $SlideMedia -and $i -lt $ItemSlides.Count) {
            $sn = [int]$ItemSlides[$i]
            if ($sn -ge 1 -and $sn -le $SlideMedia.Count) {
                $ms = @($SlideMedia[$sn - 1])
                $nv = @($ms | Where-Object { $_.Kind -eq 'video' }).Count; $ni = @($ms | Where-Object { $_.Kind -eq 'image' }).Count
                if ($nv -gt 0 -or $ni -gt 0) {
                    $what = @(); if ($nv) { $what += "$nv 段影片" }; if ($ni) { $what += "$ni 張圖" }
                    [void]$rep.Add(@{ Item = $i + 1; Label = $label; Msg = ("投影片第 $sn 頁有 " + ($what -join '、') + '，文字可能沒寫完。在 題目檢視.html 看那一頁：畫面怎麼變、東西在哪（量座標）、怎麼動（算速度），文字沒寫的都補上。') })
                }
            }
        }
    }
    return ,$rep
}

function Format-QuestionGapReport($Rep) {
    if (-not $Rep -or $Rep.Count -eq 0) { return '沒有發現缺漏。' }
    $sb = New-Object System.Text.StringBuilder
    $last = -1
    foreach ($r in $Rep) {
        if ($r.Item -ne $last) { [void]$sb.AppendLine(''); $hdr = if ($r.Item -eq 0) { '【全題】' + $r.Label } else { '【第 ' + $r.Item + ' 項】' + $r.Label }; [void]$sb.AppendLine($hdr); $last = $r.Item }
        [void]$sb.AppendLine('  ? ' + $r.Msg)
    }
    return $sb.ToString().Trim()
}
