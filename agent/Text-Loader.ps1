function Read-ExamScript([string]$Name) {
    $dir = $env:NUC140_AI_PATH
    if ($Name -notmatch '^[A-Za-z][A-Za-z0-9-]*\.ps1$') { throw 'Invalid local script name.' }
    $path = Join-Path $dir $Name
    $source = Get-Content -LiteralPath $path -Raw -Encoding UTF8
    $source = $source -creplace '\. \(Join-Path \$PSScriptRoot ''([A-Za-z][A-Za-z0-9-]*\.ps1)''\)', '. (Read-ExamScript ''$1'')'
    $source = $source.Replace('$PSScriptRoot', "'" + $dir.Replace("'", "''") + "'")
    return [ScriptBlock]::Create($source)
}

function Invoke-ExamText {
    Add-Type -Namespace Nuc140 -Name NativeArguments -MemberDefinition @"
[System.Runtime.InteropServices.DllImport("shell32.dll", CharSet=System.Runtime.InteropServices.CharSet.Unicode)]
public static extern System.IntPtr CommandLineToArgvW(string line, out int count);
[System.Runtime.InteropServices.DllImport("kernel32.dll")]
public static extern System.IntPtr LocalFree(System.IntPtr memory);
"@
    $count = 0
    $memory = [Nuc140.NativeArguments]::CommandLineToArgvW(('entry ' + $env:NUC140_SCRIPT_ARGS), [ref]$count)
    if ($memory -eq [IntPtr]::Zero) { throw 'Unable to read launcher arguments.' }
    try {
        $tokens = @(for ($i=1; $i -lt $count; $i++) {
            $p = [Runtime.InteropServices.Marshal]::ReadIntPtr($memory, $i * [IntPtr]::Size)
            [Runtime.InteropServices.Marshal]::PtrToStringUni($p)
        })
    } finally { [void][Nuc140.NativeArguments]::LocalFree($memory) }
    $entry = Read-ExamScript $env:NUC140_SCRIPT
    $params = @{}
    foreach ($param in $entry.Ast.ParamBlock.Parameters) { $params[$param.Name.VariablePath.UserPath] = $param.StaticType }
    $named = @{}
    $positional = @()
    for ($i=0; $i -lt $tokens.Count; $i++) {
        $token = $tokens[$i]
        if ($token -notmatch '^-(\w+)$') { $positional += $token; continue }
        $key = $Matches[1]
        if (-not $params.ContainsKey($key)) { throw "Unknown parameter $token." }
        if ($params[$key] -eq [System.Management.Automation.SwitchParameter]) { $named[$key] = $true; continue }
        if (++$i -ge $tokens.Count) { throw "Missing value after $token." }
        $named[$key] = $tokens[$i]
    }
    & $entry @named @positional
}
