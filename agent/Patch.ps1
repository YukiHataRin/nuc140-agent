# Patch mode: the model outputs only the changed top-level parts of answer.c
# (first line /* PATCH */), and Merge-CPatch puts them into the previous code.
# Needs Remove-CommentsStrings from AiCore.ps1. Windows PowerShell 5.1 compatible.

$script:PatchMarker = '^\s*/\*\s*PATCH\s*\*/'

function Test-IsPatch([string]$Code) {
    return ($Code -and $Code -match $script:PatchMarker)
}

function Get-DeclNames([string]$CleanText) {
    # identifiers declared by one top-level declaration (globals, prototypes, typedef, enum, struct)
    $t = $CleanText.Trim()
    $t = [regex]::Replace($t, '\s+', ' ')
    $names = New-Object System.Collections.ArrayList
    if ($t -match '^typedef\b') {
        $m = [regex]::Match($t, '([A-Za-z_]\w*)\s*(\[[^\]]*\]\s*)*;\s*$')
        if ($m.Success) { [void]$names.Add('type:' + $m.Groups[1].Value) }
        return $names
    }
    if ($t -match '^(?:static\s+|const\s+)*(enum|struct|union)\b') {
        $kw = $Matches[1]
        $tag = [regex]::Match($t, '^(?:static\s+|const\s+)*(?:enum|struct|union)\s+([A-Za-z_]\w*)\s*\{')
        $brace = $t.IndexOf('{')
        if ($brace -ge 0) {
            $close = $t.LastIndexOf('}')
            $after = $t.Substring($close + 1)
            if ($tag.Success) { [void]$names.Add($kw + ':' + $tag.Groups[1].Value) }
            if ($kw -eq 'enum') {
                $body = $t.Substring($brace + 1, $close - $brace - 1)
                foreach ($e in ($body -split ',')) { $em = [regex]::Match($e.Trim(), '^([A-Za-z_]\w*)'); if ($em.Success) { [void]$names.Add('const:' + $em.Groups[1].Value) } }
            }
            foreach ($v in [regex]::Matches($after, '(?:^|,)\s*\**\s*([A-Za-z_]\w*)')) { [void]$names.Add('var:' + $v.Groups[1].Value) }
            return $names
        }
    }
    # prototype: type name(args);
    $pm = [regex]::Match($t, '([A-Za-z_]\w*)\s*\([^()]*(?:\([^()]*\)[^()]*)*\)\s*;\s*$')
    if ($pm.Success -and $t -notmatch '=') { [void]$names.Add('proto:' + $pm.Groups[1].Value); return $names }
    # variables: drop initializers, then split declarators
    $s = $t.TrimEnd(';').Trim()
    $sb = New-Object Text.StringBuilder
    $depth = 0; $skip = $false
    foreach ($ch in $s.ToCharArray()) {
        if ($ch -eq '{' -or $ch -eq '(' -or $ch -eq '[') { $depth++ }
        elseif ($ch -eq '}' -or $ch -eq ')' -or $ch -eq ']') { $depth--; continue }
        if ($depth -gt 0) { continue }
        if ($ch -eq '=') { $skip = $true; continue }
        if ($ch -eq ',') { $skip = $false; [void]$sb.Append(','); continue }
        if (-not $skip) { [void]$sb.Append($ch) }
    }
    $parts = $sb.ToString() -split ','
    for ($i = 0; $i -lt $parts.Count; $i++) {
        $vm = [regex]::Match($parts[$i].Trim(), '([A-Za-z_]\w*)\s*$')
        if ($vm.Success) { [void]$names.Add('var:' + $vm.Groups[1].Value) }
    }
    return $names
}

function Split-CUnits([string]$Code) {
    # top-level units in order: @{Kind=include|define|func|decl|tail; Name; Names; Text}
    $code = $Code -replace "`r`n", "`n"
    $clean = Remove-CommentsStrings $code
    $units = New-Object System.Collections.ArrayList
    $n = $clean.Length; $i = 0; $start = 0
    while ($i -lt $n) {
        # skip whitespace (leading comments stay with the next unit because clean has spaces there)
        while ($i -lt $n -and [char]::IsWhiteSpace($clean[$i])) { $i++ }
        if ($i -ge $n) { break }
        if ($clean[$i] -eq '#') {
            $j = $i
            while ($j -lt $n) {
                $e = $clean.IndexOf("`n", $j)
                if ($e -lt 0) { $e = $n; break }
                $lineText = $code.Substring($j, $e - $j).TrimEnd()
                if ($lineText.EndsWith('\')) { $j = $e + 1; continue }
                break
            }
            $hdr = $clean.Substring($i, [Math]::Min($n, $e) - $i)
            $kind = 'define'; $name = ''
            if ($hdr -match '^#\s*include') { $kind = 'include'; $name = 'inc:' + ($code.Substring($i, [Math]::Min($n, $e) - $i) -replace '\s', '') }
            elseif ($hdr -match '^#\s*define\s+([A-Za-z_]\w*)') { $name = 'def:' + $Matches[1] }
            elseif ($hdr -match '^#\s*undef\s+([A-Za-z_]\w*)') { $name = 'undef:' + $Matches[1] }
            else { $name = 'pp:' + $i }
            $end = [Math]::Min($n, $e)
            [void]$units.Add(@{ Kind = $kind; Name = $name; Names = @($name); Text = $code.Substring($start, $end - $start) })
            $i = $end; $start = $i
            continue
        }
        # declaration or function: read until ';' at depth 0, or end of a function body
        $j = $i; $depth = 0; $isFunc = $false; $end = -1
        while ($j -lt $n) {
            $c = $clean[$j]
            if ($c -eq '{') {
                if ($depth -eq 0) {
                    $head = $clean.Substring($i, $j - $i)
                    if ($head -match '\)\s*$' -and $head -notmatch '=\s*$' -and $head -notmatch '^\s*(typedef|enum|struct|union)\b[^()]*$') { $isFunc = $true }
                }
                $depth++
            } elseif ($c -eq '}') {
                $depth--
                if ($depth -eq 0 -and $isFunc) { $end = $j + 1; break }
            } elseif ($c -eq ';' -and $depth -eq 0) { $end = $j + 1; break }
            $j++
        }
        if ($end -lt 0) {
            [void]$units.Add(@{ Kind = 'tail'; Name = 'tail'; Names = @('tail'); Text = $code.Substring($start) })
            $i = $n; $start = $n
            break
        }
        $piece = $clean.Substring($i, $end - $i)
        if ($isFunc) {
            $hm = [regex]::Match($piece.Substring(0, $piece.IndexOf('{')), '([A-Za-z_]\w*)\s*\([^{}]*\)\s*$')
            $fname = if ($hm.Success) { $hm.Groups[1].Value } else { 'f' + $i }
            [void]$units.Add(@{ Kind = 'func'; Name = 'func:' + $fname; Names = @('func:' + $fname); Text = $code.Substring($start, $end - $start) })
        } else {
            $nm = @(Get-DeclNames $piece)
            $key = if ($nm.Count -gt 0) { $nm[0] } else { 'decl:' + $i }
            [void]$units.Add(@{ Kind = 'decl'; Name = $key; Names = $nm; Text = $code.Substring($start, $end - $start) })
        }
        $i = $end; $start = $i
    }
    if ($start -lt $code.Length) {
        $rest = $code.Substring($start)
        if ($rest.Trim()) { [void]$units.Add(@{ Kind = 'tail'; Name = 'tail'; Names = @('tail'); Text = $rest }) }
    }
    return $units
}

function Join-CUnits($Units) {
    $sb = New-Object Text.StringBuilder
    foreach ($u in $Units) {
        $t = $u.Text
        if ($sb.Length -gt 0 -and -not $t.StartsWith("`n")) { [void]$sb.Append("`n") }
        [void]$sb.Append($t)
    }
    return $sb.ToString().TrimEnd() + "`n"
}

function Merge-CPatch([string]$Base, [string]$Patch) {
    # returns @{Ok; Code; Error; Changed}
    $p = ($Patch -replace "`r`n", "`n")
    $p = [regex]::Replace($p, $script:PatchMarker, '')
    $deletes = @()
    foreach ($m in [regex]::Matches($p, '/\*\s*DELETE\s*[:：]\s*([A-Za-z_]\w*)\s*\*/')) { $deletes += $m.Groups[1].Value }
    $p = [regex]::Replace($p, '/\*\s*DELETE\s*[:：]\s*[A-Za-z_]\w*\s*\*/', '')
    $pclean = Remove-CommentsStrings $p
    if ($pclean -match '(?m)^\s*\.\.\.\s*;?\s*$' -or $pclean -match '\{\s*\.\.\.\s*\}' -or
        $p -match '(?m)^\s*(//|/\*).*(\.\.\.|…|既有|原有|其餘|省略|同上|照舊|保持原樣|不變|略\s*\*/|unchanged|same as)') {
        return @{ Ok = $false; Error = '補丁裡有「...」「既有內容」「其餘不變」之類的省略，函式必須完整寫出' }
    }
    if (([regex]::Matches($p, '(?m)^[+-][ \t]{2,}\S')).Count -ge 2) {
        return @{ Ok = $false; Error = '補丁用了 + / - 的 diff 格式，系統看不懂；要輸出完整的函式' }
    }
    $baseUnits = New-Object System.Collections.ArrayList
    foreach ($u in (Split-CUnits $Base)) { [void]$baseUnits.Add($u) }
    $patchUnits = @(Split-CUnits $p)
    if ($patchUnits.Count -eq 0 -and $deletes.Count -eq 0) { return @{ Ok = $false; Error = 'PATCH 裡沒有任何程式，這一輪要求的功能還沒寫' } }
    foreach ($u in $patchUnits) { if ($u.Kind -eq 'tail') { return @{ Ok = $false; Error = '補丁最後有沒寫完的程式（括號沒有配對）' } } }
    $changed = New-Object System.Collections.ArrayList
    foreach ($d in $deletes) {
        if ($d -like 'app_*') { continue }   # 函式庫一定會呼叫 app_ 函式，不能刪
        for ($k = $baseUnits.Count - 1; $k -ge 0; $k--) {
            $u = $baseUnits[$k]
            if ($u.Names -contains ('func:' + $d) -or $u.Names -contains ('var:' + $d) -or $u.Names -contains ('def:' + $d) -or $u.Names -contains ('proto:' + $d)) {
                $baseUnits.RemoveAt($k); [void]$changed.Add('刪 ' + $d)
            }
        }
    }
    $insertedDecl = 0
    foreach ($u in $patchUnits) {
        $text = $u.Text.Trim("`n")
        $u.Text = "`n" + $text
        if ($u.Kind -eq 'include') {
            $has = $false
            foreach ($b in $baseUnits) { if ($b.Name -eq $u.Name) { $has = $true } }
            if (-not $has) {
                $pos = 0
                for ($k = 0; $k -lt $baseUnits.Count; $k++) { if ($baseUnits[$k].Kind -eq 'include') { $pos = $k + 1 } }
                $baseUnits.Insert($pos, $u); [void]$changed.Add('加 include')
            }
            continue
        }
        # replace same-named unit(s)
        $hit = -1
        for ($k = 0; $k -lt $baseUnits.Count; $k++) {
            $b = $baseUnits[$k]
            if ($b.Kind -ne $u.Kind -and -not ($b.Kind -eq 'decl' -and $u.Kind -eq 'decl')) { continue }
            $overlap = $false
            foreach ($nm in $u.Names) { if ($b.Names -contains $nm) { $overlap = $true; break } }
            if ($overlap) {
                if ($u.Kind -eq 'decl') {
                    # an old declaration with names the patch does not redeclare would lose them: refuse
                    foreach ($bn in $b.Names) {
                        if ($bn -like 'var:*' -and $u.Names -notcontains $bn) {
                            $still = $false
                            foreach ($pu in $patchUnits) { if ($pu.Names -contains $bn) { $still = $true } }
                            if (-not $still) { return @{ Ok = $false; Error = ('全域宣告「' + ((Remove-CommentsStrings $b.Text).Trim() -replace '\s+', ' ') + '」被補丁改掉一部分，請把這一整行宣告完整輸出') } }
                        }
                    }
                }
                if ($hit -lt 0) { $baseUnits[$k] = $u; $hit = $k } else { $baseUnits.RemoveAt($k); $k-- }
            }
        }
        if ($hit -ge 0) { [void]$changed.Add('改 ' + ($u.Name -replace '^\w+:', '')); continue }
        # new unit: choose a position
        $firstFunc = $baseUnits.Count
        for ($k = 0; $k -lt $baseUnits.Count; $k++) { if ($baseUnits[$k].Kind -eq 'func') { $firstFunc = $k; break } }
        if ($u.Kind -eq 'define') {
            $pos = 0
            for ($k = 0; $k -lt $firstFunc; $k++) { if ($baseUnits[$k].Kind -eq 'include' -or $baseUnits[$k].Kind -eq 'define') { $pos = $k + 1 } }
            $baseUnits.Insert($pos, $u)
        } elseif ($u.Kind -eq 'decl') {
            $baseUnits.Insert($firstFunc, $u); $insertedDecl++
        } else {
            # new function: before the first existing function that calls it, else before the first app_ function, else at the end
            $fname = $u.Name -replace '^func:', ''
            $pos = -1
            for ($k = 0; $k -lt $baseUnits.Count; $k++) {
                $b = $baseUnits[$k]
                if ($b.Kind -eq 'func' -and ((Remove-CommentsStrings $b.Text) -match ('\b' + [regex]::Escape($fname) + '\s*\('))) { $pos = $k; break }
            }
            if ($pos -lt 0) { for ($k = 0; $k -lt $baseUnits.Count; $k++) { if ($baseUnits[$k].Name -like 'func:app_*') { $pos = $k; break } } }
            if ($pos -lt 0) { $pos = $baseUnits.Count }
            $baseUnits.Insert($pos, $u)
        }
        [void]$changed.Add('加 ' + ($u.Name -replace '^\w+:', ''))
    }
    $merged = Join-CUnits $baseUnits
    # sanity: every function defined once
    $seen = @{}
    foreach ($b in (Split-CUnits $merged)) {
        if ($b.Kind -eq 'func') { if ($seen.ContainsKey($b.Name)) { return @{ Ok = $false; Error = ('合併後函式 ' + ($b.Name -replace '^func:', '') + ' 出現兩次') } }; $seen[$b.Name] = 1 }
        if ($b.Kind -eq 'tail') { return @{ Ok = $false; Error = '合併後有沒配對的括號' } }
    }
    return @{ Ok = $true; Code = $merged; Changed = @($changed) }
}

function Get-PatchInstruction {
    return "【輸出格式：PATCH】只輸出這次有新增或修改的部分，沒改的不要輸出。用 ```c 程式碼區塊包起來，區塊第一行寫 /* PATCH */，接著列出：新增或修改的 #define、enum、struct、全域變數（改到一行宣告時，把那一整行完整輸出，同一行宣告的其他變數也要保留）、以及新增或修改的整個函式（從回傳型別寫到最後的 }，函式內容必須完整，不可以寫 ...、/* 既有內容 */ 或「其餘不變」，也不要用 + / - 的 diff 格式）。函式裡用到新的全域變數、常數或輔助函式時，補丁裡一定要包含它們的宣告或定義。要刪掉的函式或變數寫一行 /* DELETE: 名稱 */。系統會把它們合併進目前的 answer.c，同名的整段替換。"
}
