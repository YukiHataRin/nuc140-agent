param(
    [ValidateRange(1024,65535)][int]$Port = 18088,
    [string]$RuntimeOutput,
    [switch]$StopAfterTest
)

. (Join-Path $PSScriptRoot 'AiCore.ps1')
$script:Url = "http://127.0.0.1:$Port"
$script:ActiveModel = 'gptoss20b'
if (-not $RuntimeOutput) { $RuntimeOutput = Join-Path $script:AiDir 'exam_runtime.json' }
$report = [Collections.Generic.List[string]]::new()
function Result([string]$State, [string]$Name, [string]$Detail) {
    $line = "[$State] $Name　$Detail"
    $report.Add($line)
    Write-Host $line -ForegroundColor (@{通過='Green';警告='Yellow';失敗='Red'}[$State])
}

function Get-ArmccInstallations([string]$Uv4) {
    $homePath = Split-Path -Parent (Split-Path -Parent $Uv4)
    $ini = Join-Path $homePath 'TOOLS.INI'
    $paths = @()
    if (Test-Path -LiteralPath $ini) {
        foreach ($line in (Get-Content -LiteralPath $ini -Encoding UTF8)) {
            if ($line -match '^ARMCCPATH\d+\s*=\s*"([^"]+)"') {
                $folder = $Matches[1]
                if (-not [IO.Path]::IsPathRooted($folder)) { $folder = Join-Path "$homePath\ARM" $folder }
                $paths += Join-Path $folder 'bin\armcc.exe'
            }
        }
    }
    $arm = Join-Path $homePath 'ARM'
    if (Test-Path -LiteralPath $arm) {
        $paths += @(Get-ChildItem -LiteralPath $arm -Directory | ForEach-Object { Join-Path $_.FullName 'bin\armcc.exe' })
    }
    foreach ($file in ($paths | Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } | ForEach-Object { (Resolve-Path -LiteralPath $_).Path } | Sort-Object -Unique)) {
        try { $version = (& $file --vsn 2>&1 | Out-String).Trim() } catch { $version = '' }
        $tag = $null
        if ($version -match '5\.(\d+)\s+update\s+(\d+)\s+\(build\s+(\d+)\)') {
            $tag = ('5{0:D2}{1:D4}::V5.{0:D2} update {2} (build {1})::ARMCC' -f [int]$Matches[1],[int]$Matches[3],[int]$Matches[2])
        }
        [pscustomobject]@{Path=$file; Version=$version; Tag=$tag}
    }
}

function Set-AnswerCompiler([string]$Path, [AllowEmptyString()][string]$Value) {
    $source = Read-Utf8 $Path
    $pattern = '(?s)(<Target>\s*<TargetName>Answer</TargetName>)(.*?)(</Target>)'
    $found = [regex]::Match($source, $pattern)
    if (-not $found.Success) { throw '工程找不到 Answer target。' }
    $body = $found.Groups[2].Value
    $node = '<pCCUsed>' + [Security.SecurityElement]::Escape($Value) + '</pCCUsed>'
    if ($body -match '<pCCUsed(?:\s*/>|>.*?</pCCUsed>)') {
        $body = $body -replace '<pCCUsed(?:\s*/>|>.*?</pCCUsed>)', $node
    } else {
        $body = $body -replace '(?=      <uAC6>)', ("      $node`r`n")
    }
    Write-Utf8 $Path ($source.Substring(0, $found.Index) + $found.Groups[1].Value + $body + $found.Groups[3].Value + $source.Substring($found.Index + $found.Length))
}

function Test-Keil([string]$Uv4, $Compilers, [string]$Scratch) {
    $copy = Join-Path $Scratch 'Keil'
    New-Item -ItemType Directory -Path "$copy\KEIL" -Force | Out-Null
    foreach ($name in 'v2','Library','Common','board','core','assets') {
        Copy-Item -LiteralPath (Join-Path $script:KeilDir $name) -Destination $copy -Recurse
    }
    $original = Join-Path $script:KeilDir 'KEIL\OfflineExam.uvproj'
    $project = Join-Path $copy 'KEIL\OfflineExam.uvproj'
    Copy-Item -LiteralPath $original -Destination $project
    Copy-Item -LiteralPath (Join-Path $script:KeilDir 'KEIL\MCU_init.h') -Destination "$copy\KEIL"
    Copy-Item -LiteralPath (Join-Path $copy 'v2\board_check.c') -Destination (Join-Path $copy 'answer.c')
    $preferred = @($Compilers | Where-Object Tag | Sort-Object Tag -Descending | Select-Object -First 1)
    $attempts = @($null)
    if ($preferred.Count) { $attempts += $preferred[0].Tag }
    $attempts += ''
    $log = Join-Path $Scratch 'board_check.log'
    foreach ($tag in $attempts) {
        if ($null -ne $tag) { Set-AnswerCompiler $project $tag }
        $proc = Start-Process -FilePath $Uv4 -ArgumentList @('-r',"`"$project`"",'-t','Answer','-j0','-o',"`"$log`"") -PassThru -WindowStyle Hidden
        if (-not $proc.WaitForExit(45000)) { $proc.Kill(); $proc.WaitForExit(); throw 'Answer 測試編譯超過 45 秒。' }
        $text = if (Test-Path -LiteralPath $log) { [IO.File]::ReadAllText($log, [Text.Encoding]::Default) } else { '' }
        if ($text -match '(?m) - 0 Error\(s\)' -and $text -match "Compiler '?V5") {
            $desktop = [IO.Path]::GetFullPath([Environment]::GetFolderPath('DesktopDirectory')).TrimEnd('\') + '\'
            if ($null -ne $tag) {
                if (-not $original.StartsWith($desktop, [StringComparison]::OrdinalIgnoreCase)) { throw '編譯器可用。先把整份資料複製到桌面，再執行環境檢查套用編譯器設定。' }
                $projectLock = [Threading.Mutex]::new($false, 'Local\NUC140_Offline_AI_Keil')
                $locked = $false
                try {
                    try { $locked = $projectLock.WaitOne(0) } catch [Threading.AbandonedMutexException] { $locked = $true }
                    if (-not $locked) { throw '另一個答題程序正在使用工程。等它完成再套用編譯器。' }
                    Copy-Item -LiteralPath $original -Destination "$original.before-compiler-change" -Force
                    Set-AnswerCompiler $original $tag
                } finally { if ($locked) { $projectLock.ReleaseMutex() }; $projectLock.Dispose() }
            }
            return ($text -split "`r?`n" | Where-Object { $_ -match "Compiler '?V5| - 0 Error\(s\)" }) -join ' '
        }
    }
    throw ('Answer 編譯未通過。紀錄：' + $log)
}

$report.Add('NUC140 考場環境檢查　' + (Get-Date -Format 'yyyy-MM-dd HH:mm'))
$scratch = Join-Path ([IO.Path]::GetTempPath()) ('nuc140-exam-' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $scratch | Out-Null
$policy = Get-ExecutionPolicy -List
$group = @($policy | Where-Object { $_.Scope -in @('MachinePolicy','UserPolicy') -and $_.ExecutionPolicy -ne 'Undefined' })
$policyNote = '有效原則 ' + (Get-ExecutionPolicy) + '，執行方式 ' + $(if ($env:NUC140_TEXT_LAUNCH -eq '1') { 'ScriptBlock' } else { '-File' })
if ($group) { Result 警告 PowerShell ($policyNote + '，群組原則 ' + (($group | ForEach-Object { "$($_.Scope)=$($_.ExecutionPolicy)" }) -join '、')) }
else { Result 通過 PowerShell $policyNote }

try {
    Add-Type -AssemblyName System.IO.Compression.FileSystem -ErrorAction Stop
    Result 通過 'PPTX 轉文字' '已載入 System.IO.Compression.FileSystem。'
} catch {
    Result 失敗 'PPTX 轉文字' '無法載入 System.IO.Compression.FileSystem。可以先複製題目文字至 題目.txt。'
}

try {
    $desktop = [Environment]::GetFolderPath('DesktopDirectory')
    $probe = Join-Path $desktop ('.nuc140-write-' + [Guid]::NewGuid().ToString('N'))
    [IO.File]::WriteAllText($probe, 'ok')
    Remove-Item -LiteralPath $probe
    Result 通過 桌面寫入 $desktop
} catch { Result 失敗 桌面寫入 '請用有寫入權限的本機資料夾，或開啟備用網頁路線。' }

try {
    $os = Get-CimInstance Win32_OperatingSystem
    $cpu = (Get-CimInstance Win32_Processor | Select-Object -First 1).Name.Trim()
    $free = $os.FreePhysicalMemory / 1MB
    $ram = $os.TotalVisibleMemorySize / 1MB
    $state = if ($free -ge 13) { '通過' } else { '警告' }
    Result $state 'CPU／記憶體' ('{0}，{1} 執行緒，實體 {2:F1} GiB／可用 {3:F1} GiB。模型約需 13 GiB，可用不足時先關其他應用程式。' -f $cpu,[Environment]::ProcessorCount,$ram,$free)
} catch { Result 警告 'CPU／記憶體' ("$env:PROCESSOR_IDENTIFIER，$([Environment]::ProcessorCount) 執行緒。系統未提供記憶體查詢。") }

$uv = Find-UV4
if (-not $uv) {
    Result 失敗 Keil '找不到 UV4.exe。PowerShell 可執行 $env:UV4_EXE = "C:\Keil_v5\UV4\UV4.exe"，改成實際路徑後再執行本檢查。'
} else {
    $compilers = @(Get-ArmccInstallations $uv)
    $detail = ($compilers | ForEach-Object { "$($_.Path) $($_.Version)" }) -join '；'
    try { Result 通過 Keil ("$uv；$detail；" + (Test-Keil $uv $compilers $scratch)) }
    catch { Result 失敗 Keil ("$uv；$detail；" + $_.Exception.Message + ' 請在 Keil 選 ARM Compiler 5，再按 F7 檢查。') }
}

$owned = $null
try {
    $clock = [Diagnostics.Stopwatch]::StartNew()
    $alreadyRunning = Test-Server
    if (-not $alreadyRunning) {
        $owned = Start-ModelServer 'gptoss20b' $Port 32768 'low' (Join-Path $scratch 'llama-server')
        Wait-ModelServer $owned 'gptoss20b'
    }
    if ((Get-ServedModel) -ne 'gptoss20b') { throw '連接埠已載入其他模型。關閉原服務後重試。' }
    $load = if ($alreadyRunning) { '沿用已載入的服務' } else { '載入 {0:F1} 秒' -f $clock.Elapsed.TotalSeconds }
    Result 通過 'CPU 模型' ("$load，$script:Url")
    $script:MaxTokens = 256
    $context = ('A game loop holds position, score, and a timer. The display is drawn from current state. ' * 85)
    $measurement = Invoke-Model 'Write compact C99. Keep generating until the output limit.' ($context + "`nImplement an example countdown with pause, resume, and reset. Include examples of usage.") -Quiet -Effort low
    $pp = [double]$measurement.Timings.prompt_per_second
    $tg = [double]$measurement.Timings.predicted_per_second
    if ($tg -le 0 -or $pp -le 0) { throw '模型未回傳完整速度資料。' }
    $tiers = @(
        @{AllowDesign=$true; DesignEffort='medium'; ExampleCount=2; MaxTokens=12000; Completion=26000; Prompt=35000},
        @{AllowDesign=$true; DesignEffort='low'; ExampleCount=1; MaxTokens=8192; Completion=20000; Prompt=28000},
        @{AllowDesign=$false; DesignEffort='low'; ExampleCount=0; MaxTokens=4096; Completion=15000; Prompt=20000}
    )
    foreach ($tier in $tiers) {
        $minutes = (($tier.Completion / $tg + $tier.Prompt / $pp + 60) * 1.5) / 60
        if ($minutes -le 45) { break }
    }
    $runtime = [ordered]@{Model='gptoss20b'; CodeEffort='low'; DesignEffort=$tier.DesignEffort; AllowDesign=$tier.AllowDesign;
        ExampleCount=$tier.ExampleCount; MaxTokens=$tier.MaxTokens; PromptTokPerSec=[Math]::Round($pp,2);
        GenerationTokPerSec=[Math]::Round($tg,2); ConservativeMinutes=[Math]::Round($minutes,1); Checked=(Get-Date -Format o)}
    Write-Utf8 $RuntimeOutput ($runtime | ConvertTo-Json)
    $rc1 = $tiers[0]
    $rc1Minutes = (($rc1.Completion / $tg + $rc1.Prompt / $pp + 60) * 1.5) / 60
    $speedState = if ($rc1Minutes -le 60) { '通過' } else { '警告' }
    Result $speedState 速度 ('提示 {0:F1} tok/s、生成 {1:F1} tok/s。以 26,000 生成與 35,000 提示 tokens 估算 {2:F1} 分鐘（×1.5），實際依題目而定。04 啟動使用 RC1 設定，程式輪上限依檔案長度調整。' -f $pp,$tg,$rc1Minutes)
} catch {
    Result 失敗 '模型／速度' ($_.Exception.Message + "。查看 $scratch\llama-server.err。缺 DLL 時請核對 USB 的 bin 完整性或請助教確認 Visual C++ Runtime。可依考場 SOP 改用手冊。")
} finally {
    if ($StopAfterTest -and $owned -and -not $owned.HasExited) { $owned.Kill(); $owned.WaitForExit() }
}

$reportPath = Join-Path $script:Root '環境檢查結果.txt'
[IO.File]::WriteAllLines($reportPath, $report, [Text.UTF8Encoding]::new($true))
Write-Host "結果已存至 $reportPath。請開啟 00_考場步驟.html。"
