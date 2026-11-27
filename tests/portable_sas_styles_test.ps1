param(
    [Parameter(Mandatory)][IntPtr]$EditorWindow,
    [Parameter(Mandatory)][string]$Document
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
# Compare the SAS identifier and global default foreground colors in the packaged light theme.
if ([SasStyleProbe]::SendMessage($view, 2481, 6, 0) -ne [SasStyleProbe]::SendMessage($view, 2481, 32, 0)) {
    throw 'SAS identifiers do not use the normal text color.'
}
Write-Host 'Verified SQL, identifier, comment, string, number, function and macro styles in Notepad++.'
