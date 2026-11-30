param(
    [Parameter(Mandatory)][IntPtr]$EditorWindow,
    [Parameter(Mandatory)][string]$Document,
    [Parameter(Mandatory)][string]$EditorBackground
)
$ErrorActionPreference = 'Stop'
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class SasStyleProbe {
    [DllImport("user32", CharSet=CharSet.Unicode)]
    public static extern IntPtr FindWindowEx(IntPtr parent, IntPtr after, string className, IntPtr title);
    [DllImport("user32", CharSet=CharSet.Unicode)]
    public static extern IntPtr SendMessage(IntPtr window, uint message, IntPtr wParam, IntPtr lParam);
}
'@

$source = [IO.File]::ReadAllText($Document)
$length = [Text.Encoding]::UTF8.GetByteCount($source)
$view = [IntPtr]::Zero
do {
    $view = [SasStyleProbe]::FindWindowEx($EditorWindow, $view, 'Scintilla', [IntPtr]::Zero)
    if ($view -eq [IntPtr]::Zero) { throw 'No editor view contains the SQL fixture.' }
} until ([SasStyleProbe]::SendMessage($view, 2006, 0, 0).ToInt64() -eq $length) # SCI_GETLENGTH
[SasStyleProbe]::SendMessage($view, 4003, 0, -1) | Out-Null # SCI_COLOURISE
$expected = [Convert]::ToInt32($EditorBackground.Substring(4, 2) + $EditorBackground.Substring(2, 2) + $EditorBackground.Substring(0, 2), 16)
$background = [SasStyleProbe]::SendMessage($view, 2482, 32, 0).ToInt32() # SCI_STYLEGETBACK
if ($background -ne $expected) { throw "Expected editor background $EditorBackground, got COLORREF $background." }


function Assert-TokenStyle([int]$style, [string[]]$tokens) {
    foreach ($token in $tokens) {
        $index = $source.IndexOf($token, [StringComparison]::Ordinal)
        if ($index -lt 0) { throw "Missing fixture token: $token" }
        $start = [Text.Encoding]::UTF8.GetByteCount($source.Substring(0, $index))
        $end = $start + [Text.Encoding]::UTF8.GetByteCount($token)
        for ($position = $start; $position -lt $end; $position++) {
            $actual = [SasStyleProbe]::SendMessage($view, 2010, $position, 0).ToInt32() # SCI_GETSTYLEAT
            if ($actual -ne $style) { throw "Expected style $style for '$token' at byte $position, got $actual." }
        }
    }
}
Assert-TokenStyle 15 @('proc', 'sql', 'create', 'table', 'as', 'SeLeCt', 'from', 'LEFT', 'join', 'on', 'and', 'order', 'BY', 'quit', 'label')
Assert-TokenStyle 6 @('work', 'summary', 'DM', 'EN', 'visit', 'subjects', 'id')
Assert-TokenStyle 3 @('/* Query example */')
Assert-TokenStyle 7 @('"방문 일자"')
Assert-TokenStyle 4 @('0')
Assert-TokenStyle 13 @('abs')
Assert-TokenStyle 12 @('%let')
# Compare the SAS identifier and global default foreground colors in the active theme.
if ([SasStyleProbe]::SendMessage($view, 2481, 6, 0) -ne [SasStyleProbe]::SendMessage($view, 2481, 32, 0)) {
    throw 'SAS identifiers do not use the normal text color.'
}

function Get-TokenPosition([string]$context) {
    $index = $source.IndexOf($context, [StringComparison]::Ordinal)
    if ($index -lt 0) { throw "Missing fixture text '$context'." }
    return [Text.Encoding]::UTF8.GetByteCount($source.Substring(0, $index))
}

# SCI_GETSTYLEAT only reports the underlying lexer style. SAS Outline adds
# INDIC_TEXTFORE to each byte whose foreground should change.
$call = Get-TokenPosition 'LeFt ('
$deadline = [DateTime]::UtcNow.AddSeconds(10)
$indicator = $null
do {
    foreach ($id in 0..43) {
        if ([SasStyleProbe]::SendMessage($view, 2081, $id, 0).ToInt32() -eq 17 -and
            [SasStyleProbe]::SendMessage($view, 2507, $id, $call).ToInt32() -ne 0) {
            $indicator = $id
            break
        }
    }
    if ($null -eq $indicator) { Start-Sleep -Milliseconds 100 }
} while ($null -eq $indicator -and [DateTime]::UtcNow -lt $deadline)
if ($null -eq $indicator) { throw 'The packaged editor did not color the LEFT function call.' }

function Assert-ContextColor([string]$context, [int]$count, [int]$expectedStyle, [int]$offset = 0) {
    $start = (Get-TokenPosition $context) + $offset
    for ($position = $start; $position -lt ($start + $count); $position++) {
        $overlay = [SasStyleProbe]::SendMessage($view, 2507, $indicator, $position).ToInt32()
        if ($expectedStyle -lt 0) {
            if ($overlay -ne 0) { throw "Unexpected color override in '$context' at byte $position." }
            continue
        }
        $style = [SasStyleProbe]::SendMessage($view, 2010, $position, 0).ToInt32()
        $color = [SasStyleProbe]::SendMessage($view, 2481, $style, 0).ToInt32()
        if ($overlay -band 0x1000000) { $color = $overlay -band 0xFFFFFF }
        $expected = [SasStyleProbe]::SendMessage($view, 2481, $expectedStyle, 0).ToInt32()
        if ($color -ne $expected) { throw "Unexpected foreground in '$context' at byte $position (expected $expected, got $color)." }
    }
}
Assert-ContextColor 'LEFT join' 4 15
Assert-ContextColor 'RIGHT OUTER' 5 15
Assert-ContextColor 'LeFt (' 4 13
Assert-ContextColor 'right(EN' 5 13
Assert-ContextColor 'left /*' 4 13
Assert-ContextColor 'Dm ''log;' 2 15
Assert-ContextColor 'dm output' 2 15
Assert-ContextColor 'as DM' 2 6 3
Assert-ContextColor 'DM.id' 2 6
Assert-ContextColor 'left(comment)' 4 -1
Assert-ContextColor 'right(quoted)' 5 -1
Assert-ContextColor 'left(literal)' 4 -1
Assert-ContextColor 'LIBNAME TABLE' 7 15
Assert-ContextColor 'LIBNAME TABLE' 5 6 8
Assert-ContextColor 'LIBNAME RAW' 3 6 8
Assert-ContextColor 'SeLeCt clear' 6 6
Assert-ContextColor '"&path_table."' 14 7
Assert-ContextColor 'create table TABLE' 5 15 7
Assert-ContextColor 'alter table TABLE' 5 15 6
Assert-ContextColor 'drop table TABLE' 5 15 5
Assert-ContextColor 'TABLE.results' 5 6
Assert-ContextColor 'work.TABLE' 5 6 5
Write-Host 'Verified SQL clauses, library names, function calls, aliases, DM commands and quoted examples in the packaged editor.'
