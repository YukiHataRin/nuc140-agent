param(
    [ValidateSet('primary','gptoss20b','qwen3think','qwen36','backup')][string]$Model = 'gptoss20b',
    [ValidateSet('medium','low')][string]$Reasoning = 'low'
)
. (Join-Path $PSScriptRoot 'AiCore.ps1')
$context = if ($Model -in @('gptoss20b','qwen3think','qwen36')) { 49152 } else { 20480 }
if (Test-Server) { throw "Port 18088 already serves $(Get-ServedModel)." }
$server = Start-ModelServer $Model 18088 $context $Reasoning
try {
    Wait-ModelServer $server $Model
    Write-Host "Ready: $Model on http://127.0.0.1:18088"
    $server.WaitForExit()
    exit $server.ExitCode
} finally {
    if (-not $server.HasExited) { $server.Kill() }
}
