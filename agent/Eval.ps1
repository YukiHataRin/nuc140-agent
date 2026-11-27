param(
    [Parameter(Mandatory=$true)][string]$Suite,
    [Parameter(Mandatory=$true)][string]$Run,
    [ValidateSet('skeleton','blank')][string]$Base = 'blank',
    [ValidateSet('primary','gptoss20b','qwen3think','qwen36','backup')][string]$Model = 'primary',
    [ValidateSet('medium','low')][string]$Reasoning = 'medium',
    [ValidateRange(1024,65535)][int]$Port = 18088,
    [switch]$ManageServer,
    [ValidateSet('cpu','cuda')][string]$Server = 'cpu',
    [ValidateRange(0,99)][int]$CpuMoe = 12,
    [ValidateSet(24576,32768)][int]$Context = 32768,
    [ValidateSet('v2','next')][string]$Lib = 'v2',
    [ValidateSet('on','off')][string]$Examples = 'off',
    [ValidateSet('on','off')][string]$Design = 'off',
    [string]$RecoverDesignTask,
    [ValidatePattern('^design_attempt_\d+\.md$')][string]$RecoverDesignFile
)
. (Join-Path $PSScriptRoot 'AiCore.ps1')
$script:Url = "http://127.0.0.1:$Port"
$script:ActiveModel = $Model
$tasks = (Read-Utf8 $Suite | ConvertFrom-Json).tasks
$runDir = Join-Path $script:Root ('eval\' + $Run)
New-Item -ItemType Directory -Path $runDir -Force | Out-Null
$ownedServer = $null
$serverMode = ''
$contextSize = if ($Model -in @('gptoss20b','qwen3think','qwen36')) { $Context } else { 20480 }
try {
    foreach ($t in $tasks) {
        $dir = Join-Path $runDir $t.id
        if (Test-Path (Join-Path $dir 'done.txt')) {
            $previous = Join-Path $dir 'minutes.txt'
            if ((Test-Path $previous) -and [double]::Parse((Read-Utf8 $previous),[Globalization.CultureInfo]::InvariantCulture) -gt 70) { $Reasoning = 'low' }
            continue
        }
        $recovered = $null
        $priorSeconds = 0
        if ($RecoverDesignTask -eq $t.id -and $RecoverDesignFile) {
            $recovered = Join-Path $dir $RecoverDesignFile
            if ($Design -ne 'on' -or -not (Test-Path -LiteralPath $recovered -PathType Leaf) -or
                (Get-ChildItem -LiteralPath $dir -Filter 'item*.prompt.txt' -File)) { throw 'Recovery requires a design-only run.' }
            $priorSeconds = (Get-Content -LiteralPath (Join-Path $dir 'metrics.jsonl') -Encoding UTF8 |
                ForEach-Object { ($_ | ConvertFrom-Json).seconds } | Measure-Object -Sum).Sum
            Write-Utf8 (Join-Path $dir 'technical_resume.txt') "Reused $RecoverDesignFile. Preserved prior design metrics ($priorSeconds seconds)."
        } elseif (Test-Path -LiteralPath $dir) {
            $archive = Join-Path $runDir '_interrupted'
            New-Item -ItemType Directory -Path $archive -Force | Out-Null
            Move-Item -LiteralPath $dir -Destination (Join-Path $archive ($t.id + '_' + (Get-Date -Format 'yyyyMMdd_HHmmss_fff')))
        }
        if ($ManageServer -and $serverMode -ne $Reasoning) {
            if ($ownedServer -and -not $ownedServer.HasExited) { $ownedServer.Kill(); $ownedServer.WaitForExit() }
            if (Test-Server) { throw "Port $Port is already serving $(Get-ServedModel)" }
            $ownedServer = Start-ModelServer $Model $Port $contextSize $Reasoning (Join-Path $runDir "server_$Reasoning") $Server $CpuMoe
            Wait-ModelServer $ownedServer $Model
            $serverMode = $Reasoning
            $script:ModelEffort = $Reasoning
            if ($Model -in @('gptoss20b','qwen3think','qwen36')) {
                if ($Model -eq 'gptoss20b') {
                    $body = @{messages=@(@{role='user';content='Reply with OK.'});reasoning_effort=$Reasoning;chat_template_kwargs=@{reasoning_effort=$Reasoning}} | ConvertTo-Json -Depth 6 -Compress
                    $template = Invoke-RestMethod -Uri "$script:Url/apply-template" -Method Post -Body $body -ContentType 'application/json' -TimeoutSec 10
                    if ($template.prompt -notmatch "(?i)reasoning:\s*$Reasoning\b") { throw "The GPT-OSS template did not apply $Reasoning reasoning." }
                }
                $script:MaxTokens = 512
                $smoke = Invoke-Model 'Answer with only the result.' 'What is 17 times 19?' -Quiet
                if ($smoke.Thought -lt 1 -or ($Model -eq 'gptoss20b' -and $smoke.Text -notmatch '323')) {
                    throw "Reasoning smoke test failed for $Model ($Reasoning): $($smoke.Finish), $($smoke.Thought) thought chunks."
                }
                Write-Utf8 (Join-Path $runDir "smoke_$Reasoning.txt") "$Model $Reasoning context=$contextSize server=$Server thought_chunks=$($smoke.Thought) finish=$($smoke.Finish) visible=$($smoke.Text)"
            }
        }
        New-Item -ItemType Directory -Path $dir -Force | Out-Null
        $qtext = $t.title + "`n" + $t.question + "`n"
        if ($t.assets) { $qtext += '圖片: ' + (($t.assets) -join ', ') + "`n" }
        $qf = Join-Path $dir 'q.txt'
        Write-Utf8 $qf $qtext
        Write-Utf8 (Join-Path $dir 'config.txt') "$Model $Reasoning context=$contextSize base=$Base server=$Server cpu_moe=$CpuMoe lib=$Lib examples=$Examples design=$Design"
        $t0 = Get-Date
        $arguments = @('-NoProfile','-ExecutionPolicy','Bypass','-File',(Join-Path $PSScriptRoot 'Ask2.ps1'),
            '-QuestionFile',$qf,'-Auto','-OutDir',$dir,'-Base',$Base,'-Model',$Model,'-Reasoning',$Reasoning,'-Port',$Port,
            '-Server',$Server,'-CpuMoe',$CpuMoe,'-Context',$Context,'-Lib',$Lib,'-Examples',$Examples,'-Design',$Design)
        if ($recovered) { $arguments += @('-ExistingDesign', $recovered) }
        & powershell.exe @arguments *> (Join-Path $dir 'console.txt')
        $mins = ((Get-Date) - $t0).TotalMinutes + $priorSeconds / 60
        Write-Utf8 (Join-Path $dir 'minutes.txt') ($mins.ToString('0.0',[Globalization.CultureInfo]::InvariantCulture))
        if ($LASTEXITCODE -ne 0 -or -not (Test-Path (Join-Path $dir 'done.txt'))) { throw "Ask2 failed for $Model task $($t.id)" }
        if ($mins -gt 70 -and $ManageServer) { $Reasoning = 'low' }
    }
    Write-Utf8 (Join-Path $runDir 'ALL_DONE.txt') (Get-Date -Format o)
} finally {
    if ($ownedServer -and -not $ownedServer.HasExited) { $ownedServer.Kill(); $ownedServer.WaitForExit() }
}
