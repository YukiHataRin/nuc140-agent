# 11/27 fix14（佇列項目）：AiCore 新增 EEPROM int 位址重疊檢查、1A2B 對戰「分辨對方猜測／結果」提示；exam.h 註明 eeprom_*_int 是 byte 位址。
#  先檢查 PowerShell 語法、備份，再用 Keil 編一份參考解確認 exam.h；任何一步失敗就還原。
$sop = Split-Path $PSScriptRoot; $live = Split-Path (Split-Path $sop)
$prog = Join-Path $sop 'progress.txt'; $st = Join-Path $live 'eval\exam3\fix14'
if (Test-Path (Join-Path $st 'deployed.txt')) { return }
$targets = @(@('AiCore.ps1', 'ai\AiCore.ps1'), @('exam.h', 'Keil\v2\next\exam.h'), @('exam.h', 'Keil\v2\exam.h'))
try {
    $err = $null; [void][System.Management.Automation.Language.Parser]::ParseFile((Join-Path $st 'AiCore.ps1'), [ref]$null, [ref]$err)
    if ($err.Count) { "fix14 parse FAIL: $($err[0].Message) line $($err[0].Extent.StartLineNumber)" | Out-File -Append -Encoding utf8 $prog; return }
    foreach ($t in $targets) { $d = Join-Path $live $t[1]; Copy-Item $d ($d + '.bak_fix14') -Force; Copy-Item (Join-Path $st $t[0]) $d -Force }
    . (Join-Path $live 'ai\AiCore.ps1')
    $ok = $true
    foreach ($r in @('exam3l_flow_ref.c', 'exam3i_duel_ref.c')) {
        $kb = Invoke-KeilBuild ([IO.File]::ReadAllText((Join-Path $live "eval\exam3\ref\$r"), [Text.Encoding]::UTF8))
        "fix14 keil $r ok=$($kb.Ok)" | Out-File -Append -Encoding utf8 $prog; if (-not $kb.Ok) { $ok = $false }
    }
    $bad = Test-CodeRules "#include ""exam.h""`r`nvoid app_init(void) { eeprom_write_int(0, 1); eeprom_write_int(1, 2); }"
    $good = Test-CodeRules "#include ""exam.h""`r`nvoid app_init(void) { eeprom_write_int(0, 1); eeprom_write_int(4, 2); }"
    $rule = (@($bad | Where-Object { $_ -match 'eeprom' }).Count -eq 1) -and (@($good | Where-Object { $_ -match 'eeprom' }).Count -eq 0)
    "fix14 eeprom rule ok=$rule" | Out-File -Append -Encoding utf8 $prog; if (-not $rule) { $ok = $false }
    if (-not $ok) { foreach ($t in $targets) { $d = Join-Path $live $t[1]; Copy-Item ($d + '.bak_fix14') $d -Force }; "fix14 RESTORED" | Out-File -Append -Encoding utf8 $prog }
    else { "fix14 end ok $(Get-Date -Format o)" | Out-File -Append -Encoding utf8 $prog; "ok" | Out-File -Encoding ascii (Join-Path $st 'deployed.txt') }
} catch {
    foreach ($t in $targets) { $d = Join-Path $live $t[1]; if (Test-Path ($d + '.bak_fix14')) { Copy-Item ($d + '.bak_fix14') $d -Force } }
    "fix14 error (restored): $_" | Out-File -Append -Encoding utf8 $prog
}
