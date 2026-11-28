# Run in an isolated Windows CI desktop. This starts the editor once per requested palette.
param(
    [Parameter(Mandatory)][string]$Launcher,
    [Parameter(Mandatory)][string]$OutputDirectory,
    [int]$Width = 1240,
    [int]$SidebarWidth,
    [string]$ThemeId
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing.Common
Add-Type @'
using System;
using System.Runtime.InteropServices;

public static class WindowPreview {
    [StructLayout(LayoutKind.Sequential)]
    public struct Rect {
        public int Left, Top, Right, Bottom;
    }
    [DllImport("user32.dll")]
    public static extern bool GetWindowRect(IntPtr window, out Rect bounds);
    [DllImport("user32.dll")]
    public static extern bool MoveWindow(IntPtr window, int x, int y, int width, int height, bool repaint);
    [DllImport("user32.dll")]
    public static extern bool ShowWindow(IntPtr window, int command);
    [DllImport("user32.dll")]
    public static extern bool PrintWindow(IntPtr window, IntPtr dc, uint flags);
    [DllImport("user32.dll")]
    public static extern bool SetForegroundWindow(IntPtr window);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern IntPtr FindWindowEx(IntPtr parent, IntPtr after, string className, IntPtr title);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern IntPtr SendMessage(IntPtr window, uint message, IntPtr wParam, IntPtr lParam);
}
'@

function Get-ColorRef([string]$hex) {
    [Convert]::ToInt32($hex.Substring(4, 2) + $hex.Substring(2, 2) + $hex.Substring(0, 2), 16)
}

function Test-PalettePixels([Drawing.Bitmap]$Image, [Drawing.Color]$EditorColor, [Drawing.Color]$SidebarColor) {
    $matches = @(0, 0)
    for ($y = 160; $y -lt ($Image.Height - 30); $y += 24) {
        for ($x = 32; $x -lt ($Image.Width - 32); $x += 20) {
            $pixel = $Image.GetPixel($x, $y).ToArgb()
            if ($pixel -eq $EditorColor.ToArgb()) { $matches[0]++ }
            if ($pixel -eq $SidebarColor.ToArgb()) { $matches[1]++ }
        }
    }
    return $matches[0] -gt 100 -and $matches[1] -gt 40
}

function Save-EditorWindow([IntPtr]$Window, $Palette, [string]$Path) {
    $bounds = [WindowPreview+Rect]::new()
    if (![WindowPreview]::GetWindowRect($Window, [ref]$bounds)) { throw 'Cannot locate the editor window.' }
    $bitmap = [Drawing.Bitmap]::new($bounds.Right - $bounds.Left, $bounds.Bottom - $bounds.Top)
    $graphics = [Drawing.Graphics]::FromImage($bitmap)
    $editorColor = [Drawing.ColorTranslator]::FromHtml('#' + $Palette.editor)
    $sidebarColor = [Drawing.ColorTranslator]::FromHtml('#' + $Palette.sidebar)
    try {
        $captured = $false
        foreach ($flag in @(2, 0)) {
            $graphics.Clear([Drawing.Color]::Black)
            $context = $graphics.GetHdc()
            try { $printed = [WindowPreview]::PrintWindow($Window, $context, $flag) }
            finally { $graphics.ReleaseHdc($context) }
            if ($printed -and (Test-PalettePixels $bitmap $editorColor $sidebarColor)) {
                $captured = $true
                break
            }
        }
        if (!$captured) {
            [WindowPreview]::SetForegroundWindow($Window) | Out-Null
            Start-Sleep -Milliseconds 400
            $graphics.CopyFromScreen($bounds.Left, $bounds.Top, 0, 0, $bitmap.Size)
            if (!(Test-PalettePixels $bitmap $editorColor $sidebarColor)) {
                throw "The captured window does not contain the $($Palette.name) editor and outline."
            }
        }
        $bitmap.Save($Path, [Drawing.Imaging.ImageFormat]::Png)
    } finally {
        $graphics.Dispose()
        $bitmap.Dispose()
    }
}

$binary = Get-Item -LiteralPath $Launcher
$version = $binary.VersionInfo.ProductVersion
if ($version -notmatch '^[0-9]+\.[0-9]+$') { throw 'Invalid portable product version.' }
Write-Host "Capturing portable $version, SHA-256 $((Get-FileHash -LiteralPath $binary.FullName).Hash)"
$fixture = New-Item -ItemType Directory -Path (Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid()))
$output = New-Item -ItemType Directory -Path $OutputDirectory -Force
$launcherPath = Join-Path $fixture.FullName 'NotepadSASPortable.exe'
Copy-Item -LiteralPath $binary.FullName -Destination $launcherPath
$document = Join-Path $fixture.FullName 'SAS Preview.sas'
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'windows_preview.sas') -Destination $document
$extract = Start-Process -FilePath $launcherPath -ArgumentList '--extract-only' -Wait -PassThru
if ($extract.ExitCode -ne 0) { throw 'The portable launcher failed to extract.' }
$cache = Join-Path $env:LOCALAPPDATA "SAS_Notepad_Outline/NotepadSASPortable-8.9.8-$version-data"
$editorPath = Join-Path $cache 'notepad++.exe'
$configPath = Join-Path $cache 'config.xml'
$baseConfig = [IO.File]::ReadAllBytes($configPath)
$palettes = Get-Content -LiteralPath (Join-Path $PSScriptRoot '../themes/SASThemes.json') -Raw -Encoding UTF8 | ConvertFrom-Json

try {
    foreach ($palette in ($palettes | Where-Object { !$ThemeId -or $_.id -eq $ThemeId })) {
        $config = [Xml.XmlDocument]::new()
        $config.Load($configPath)
        $gui = $config.SelectSingleNode('/NotepadPlus/GUIConfigs')
        $remember = $gui.SelectSingleNode('GUIConfig[@name="RememberLastSession"]')
        if ($remember) { $remember.InnerText = 'no' }
        if ($SidebarWidth) {
            $docking = $gui.SelectSingleNode('GUIConfig[@name="DockingManager"]')
            $docking.SetAttribute('rightWidth', [string]$SidebarWidth)
        }
        $mode = $gui.SelectSingleNode('GUIConfig[@name="DarkMode"]')
        if (!$mode) {
            $mode = $gui.AppendChild($config.CreateElement('GUIConfig'))
            $mode.SetAttribute('name', 'DarkMode')
        }
        $mode.SetAttribute('enableWindowsMode', 'no')
        $mode.SetAttribute('enable', $(if ($palette.dark) { 'yes' } else { 'no' }))
        $themeProperty = if ($palette.dark) { 'darkThemeName' } else { 'lightThemeName' }
        $mode.SetAttribute($themeProperty, "$($palette.name).xml")
        $config.Save($configPath)

        Start-Process -FilePath $launcherPath -ArgumentList ('"' + $document + '"')
        $deadline = [DateTime]::UtcNow.AddSeconds(30)
        $editor = $null
        do {
            $editor = Get-Process -Name notepad++ -ErrorAction SilentlyContinue |
                Where-Object { $_.Path -eq $editorPath -and $_.MainWindowTitle.Contains('SAS Preview.sas') } |
                Select-Object -First 1
            if (!$editor) { Start-Sleep -Milliseconds 200 }
        } while (!$editor -and [DateTime]::UtcNow -lt $deadline)
        if (!$editor) { throw "The portable editor did not open for $($palette.name)." }

        try {
            $window = $editor.MainWindowHandle
            [WindowPreview]::ShowWindow($window, 9) | Out-Null
            if (![WindowPreview]::MoveWindow($window, 12, 12, $Width, 760, $true)) { throw 'Cannot size the editor window.' }
            $view = [WindowPreview]::FindWindowEx($window, [IntPtr]::Zero, 'Scintilla', [IntPtr]::Zero)
            $deadline = [DateTime]::UtcNow.AddSeconds(8)
            $expected = Get-ColorRef $palette.editor
            do {
                $actual = [WindowPreview]::SendMessage($view, 2482, 32, 0).ToInt32() # SCI_STYLEGETBACK
                if ($actual -ne $expected) { Start-Sleep -Milliseconds 100 }
            } while ($actual -ne $expected -and [DateTime]::UtcNow -lt $deadline)
            if ($actual -ne $expected) { throw "The active editor did not load $($palette.name)." }
            Start-Sleep -Milliseconds 700
            $file = Join-Path $output.FullName "Windows-$version-$($palette.id).png"
            Save-EditorWindow $window $palette $file
            Write-Host "Captured $file"
        } finally {
            $editor.CloseMainWindow() | Out-Null
            if (!$editor.WaitForExit(15000)) { throw 'The editor did not close after capture.' }
        }
    }
} finally {
    [IO.File]::WriteAllBytes($configPath, $baseConfig)
}
