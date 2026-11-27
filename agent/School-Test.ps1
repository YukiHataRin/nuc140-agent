# 考場電腦測速：電腦資訊、USB 讀取速度、兩個模型在不同執行緒數的速度、長題目時的速度、Keil 編譯，結果存到 考場測試結果\
param([switch]$Quick)
$ErrorActionPreference = 'Continue'
$root = Split-Path $PSScriptRoot -Parent
$bin = Join-Path $root 'bin'
$outDir = Join-Path $root '考場測試結果'
New-Item -ItemType Directory -Force -Path $outDir | Out-Null
$stamp = Get-Date -Format 'MMdd_HHmm'
$txt = Join-Path $outDir ("測速_" + $env:COMPUTERNAME + "_" + $stamp + ".txt")
$json = [ordered]@{ time = (Get-Date -Format o); computer = $env:COMPUTERNAME }
function W([string]$s, [string]$c = 'Gray') { Write-Host $s -ForegroundColor $c; Add-Content -LiteralPath $txt -Value $s -Encoding UTF8 }
W "==== NUC140 考場測速  $(Get-Date -Format 'yyyy-MM-dd HH:mm')  電腦名稱 $env:COMPUTERNAME ====" 'Cyan'
W "（整個測試約 15～25 分鐘，期間不要開其他程式；結果會存在 $txt）" 'Yellow'

# ---------- 1. 電腦資訊
W "`n[1] 電腦資訊" 'Cyan'
try {
    $cpu = Get-CimInstance Win32_Processor | Select-Object -First 1
    $os = Get-CimInstance Win32_OperatingSystem
    $cores = [int](Get-CimInstance Win32_Processor | Measure-Object -Property NumberOfCores -Sum).Sum
    $logical = [int](Get-CimInstance Win32_Processor | Measure-Object -Property NumberOfLogicalProcessors -Sum).Sum
    $ramT = [math]::Round($os.TotalVisibleMemorySize / 1MB, 1); $ramF = [math]::Round($os.FreePhysicalMemory / 1MB, 1)
    W ("CPU：{0}（實體核心 {1}、執行緒 {2}）" -f $cpu.Name.Trim(), $cores, $logical)
    W ("記憶體：總共 {0} GB，目前可用 {1} GB" -f $ramT, $ramF)
    W ("系統：{0} {1}" -f $os.Caption, $os.Version)
    W ("顯示卡：" + ((Get-CimInstance Win32_VideoController | ForEach-Object { $_.Name }) -join '、'))
    $json.cpu = $cpu.Name.Trim(); $json.cores = $cores; $json.logical = $logical; $json.ram_total_gb = $ramT; $json.ram_free_gb = $ramF
} catch { W "電腦資訊讀取失敗：$_" 'Red' }
try {
    $drv = (Split-Path -Qualifier $root).TrimEnd(':')
    $vol = Get-Volume -DriveLetter $drv -ErrorAction Stop
    $dt = (Get-CimInstance Win32_LogicalDisk -Filter "DeviceID='$($drv):'").DriveType
    W ("工具所在磁碟：{0}:（{1}，{2}，剩 {3} GB）" -f $drv, $(if ($dt -eq 2) { '隨身碟／可移除' } else { '本機硬碟' }), $vol.FileSystem, [math]::Round($vol.SizeRemaining / 1GB, 1))
    $json.drive = "$($drv):"; $json.drive_removable = ($dt -eq 2)
} catch { W "磁碟資訊讀取失敗：$_" 'Yellow' }
$net = $false; try { $net = Test-Connection 8.8.8.8 -Count 1 -Quiet -ErrorAction Stop } catch { }
W ("網路：" + $(if ($net) { '有網路（考試時通常會斷網）' } else { '沒有網路（正常，工具全部離線可用）' }))
W ("PowerShell 執行原則：" + (Get-ExecutionPolicy))
$json.network = $net

# ---------- 2. 模型檔與讀取速度
W "`n[2] 模型檔與讀取速度" 'Cyan'
$models = @()
foreach ($m in @(@('qwen36', 'Qwen3.6-35B-A3B（主力候選）'), @('gptoss20b', 'gpt-oss-20b（備援）'))) {
    $f = Join-Path $root ("models\" + $m[0] + ".gguf")
    if (Test-Path $f) { $gb = [math]::Round((Get-Item $f).Length / 1GB, 1); W ("{0}：{1} GB" -f $m[1], $gb); $models += , @($m[0], $m[1], $f) }
    else { W ("{0}：找不到 {1}" -f $m[1], $f) 'Yellow' }
}
if ($models.Count) {
    try {
        $f = $models[0][2]; $buf = New-Object byte[] (8MB); $fs = [IO.File]::OpenRead($f); $sw = [Diagnostics.Stopwatch]::StartNew(); $tot = 0
        while ($tot -lt 1GB) { $n = $fs.Read($buf, 0, $buf.Length); if ($n -le 0) { break }; $tot += $n }
        $sw.Stop(); $fs.Close()
        $mbps = [math]::Round($tot / 1MB / $sw.Elapsed.TotalSeconds)
        $sizeGb = (Get-Item $f).Length / 1GB
        W ("讀取速度：約 {0} MB/s → 載入 {1} 約需 {2} 秒（第二次載入會快很多，因為已經在記憶體快取裡）" -f $mbps, $models[0][1], [math]::Round($sizeGb * 1024 / [math]::Max($mbps, 1)))
        $json.read_mbps = $mbps
    } catch { W "讀取速度測試失敗：$_" 'Yellow' }
}

# ---------- 3. 模型速度（純 CPU）
W "`n[3] 模型速度（純 CPU，不用顯示卡）" 'Cyan'
$bench = Join-Path $bin 'llama-bench.exe'
$threadList = if ($Quick) { "8,$($json.cores)" } else { (@(8, 12, 16, $json.cores, $json.logical) | Where-Object { $_ -gt 0 } | Sort-Object -Unique) -join ',' }
function Run-Bench([string]$model, [string[]]$extra, [int]$timeoutMin) {
    $args2 = @('-m', ('"' + $model + '"'), '-ngl', '0', '-r', '1', '-o', 'md') + $extra
    $o = Join-Path $env:TEMP ("bench_" + [guid]::NewGuid().ToString('N') + ".txt")
    $p = Start-Process -FilePath $bench -ArgumentList $args2 -NoNewWindow -PassThru -RedirectStandardOutput $o -RedirectStandardError ($o + '.err')
    if (-not $p.WaitForExit($timeoutMin * 60000)) { try { $p.Kill() } catch { }; return @('（超過 ' + $timeoutMin + ' 分鐘，停止）') }
    $lines = @(Get-Content $o -Encoding UTF8 -ErrorAction SilentlyContinue) + @(Get-Content ($o + '.err') -Encoding UTF8 -ErrorAction SilentlyContinue | Where-Object { $_ -match 'CPU backend' })
    return $lines
}
$json.bench = @{}
foreach ($m in $models) {
    W ("-- {0}：執行緒 {1}（每種約 1 分鐘）" -f $m[1], $threadList) 'White'
    $lines = Run-Bench $m[2] @('-p', '512', '-n', '128', '-t', $threadList) 25
    $best = $null; $rows = @()
    foreach ($l in $lines) {
        W $l
        if ($l -match '\|\s*(\d+)\s*\|\s*(pp512|tg128)\s*\|\s*([\d.]+)') { $rows += [pscustomobject]@{ t = [int]$Matches[1]; test = $Matches[2]; v = [double]$Matches[3] } }
    }
    $tg = @($rows | Where-Object { $_.test -eq 'tg128' } | Sort-Object v -Descending)
    $pp = @($rows | Where-Object { $_.test -eq 'pp512' } | Sort-Object v -Descending)
    if ($tg.Count) {
        $best = $tg[0].t
        W ("最快的執行緒數：{0}（生成 {1} tok/s；讀題最快 {2} tok/s @ {3} 執行緒）" -f $best, $tg[0].v, $pp[0].v, $pp[0].t) 'Green'
        $json.bench[$m[0]] = @{ rows = $rows; best_threads = $best; tg = $tg[0].v; pp = $pp[0].v }
        if (-not $Quick) {
            W ("-- {0}：長題目（前面已經有 16000 字）時的速度，約 3～5 分鐘" -f $m[1]) 'White'
            $l2 = Run-Bench $m[2] @('-p', '512', '-n', '64', '-d', '16384', '-t', "$best") 15
            foreach ($l in $l2) { W $l; if ($l -match '(pp512|tg64)\s*@\s*d16384\s*\|\s*([\d.]+)') { $json.bench[$m[0]][$Matches[1] + '_d16k'] = [double]$Matches[2] } }
        }
    }
}

# ---------- 4. Keil 編譯
W "`n[4] Keil 編譯測試" 'Cyan'
try {
    . (Join-Path $PSScriptRoot 'AiCore.ps1')
    $code = "#include ""exam.h""`r`nstatic int n;`r`nvoid app_key(int k) { n += k; }`r`nvoid app_draw(void) { print_line(0, ""Keil OK""); seg_show(n); }`r`n"
    $sw = [Diagnostics.Stopwatch]::StartNew(); $kb = Invoke-KeilBuild $code; $sw.Stop()
    W ("Keil：" + $(if ($kb.Ok) { '編譯成功' } else { '失敗：' + $kb.Text }) + ("（{0:N1} 秒）" -f $sw.Elapsed.TotalSeconds)) $(if ($kb.Ok) { 'Green' } else { 'Red' })
    $json.keil_ok = [bool]$kb.Ok; $json.keil_sec = [math]::Round($sw.Elapsed.TotalSeconds, 1)
} catch { W "Keil 測試失敗：$_" 'Red'; $json.keil_ok = $false }

# ---------- 5. 換算考試時間
W "`n[5] 換算成一整題的時間（用家裡模擬的平均字數：Qwen 生成約 4.5 萬、讀題約 12 萬；gpt-oss 生成約 5 萬、讀題約 20 萬）" 'Cyan'
$need = @{ qwen36 = @(45000, 120000); gptoss20b = @(50000, 200000) }
foreach ($k in @($json.bench.Keys)) {
    $b = $json.bench[$k]; $g = $(if ($b['tg64_d16k']) { $b['tg64_d16k'] } else { $b.tg * 0.8 }); $p = $(if ($b['pp512_d16k']) { $b['pp512_d16k'] } else { $b.pp })
    $min = [math]::Round(($need[$k][0] / $g + $need[$k][1] / $p) / 60)
    $b.est_min = $min
    W ("{0}：生成 {1:N1} tok/s、讀題 {2:N0} tok/s → 估計 {3} 分鐘（18:00 前大約有 160 分鐘）" -f $k, $g, $p, $min) $(if ($min -le 120) { 'Green' } elseif ($min -le 160) { 'Yellow' } else { 'Red' })
}
$bt = $null
foreach ($k in @('qwen36', 'gptoss20b')) { if ($json.bench[$k]) { $bt = $json.bench[$k].best_threads; break } }
if ($bt) {
    Set-Content -LiteralPath (Join-Path $PSScriptRoot 'exam_threads.txt') -Value $bt -Encoding ASCII
    W ("已把最快的執行緒數 {0} 存到 ai\exam_threads.txt，之後 AI 會自動用這個設定。" -f $bt) 'Green'
}
($json | ConvertTo-Json -Depth 6) | Set-Content -LiteralPath ($txt -replace '\.txt$', '.json') -Encoding UTF8
W "`n完成。請把整個「考場測試結果」資料夾帶回家（或拍照這個視窗），Claude 會用它決定考試時用哪個模型、幾個執行緒。" 'Cyan'
