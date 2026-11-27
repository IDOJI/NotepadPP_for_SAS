# Run on the clean Windows release runner with the packaged editor.
param(
    [Parameter(Mandatory)][string]$Launcher,
    [Parameter(Mandatory)][string]$CacheDirectory
)
$ErrorActionPreference = 'Stop'
$editorPath = Join-Path $CacheDirectory 'notepad++.exe'
$palettes = Get-Content -LiteralPath (Join-Path $PSScriptRoot '../themes/SASThemes.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$styleCheck = Join-Path $PSScriptRoot 'portable_sas_styles_test.ps1'
$fixture = New-Item -ItemType Directory -Path (Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid()))
$first = Join-Path $fixture.FullName 'first document.sas'
$second = Join-Path $fixture.FullName '두 번째 문서.sas'
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'proc_sql_styles.sas') -Destination $first
Set-Content -LiteralPath $second -Value '/* portable tab test */'

function Wait-ForDocument([string]$path) {
    $name = [IO.Path]::GetFileName($path)
    $deadline = [DateTime]::UtcNow.AddSeconds(30)
    do {
        $editor = Get-Process -Name 'notepad++' -ErrorAction SilentlyContinue |
            Where-Object { $_.Path -eq $editorPath -and $_.MainWindowTitle.Contains($name) } |
            Select-Object -First 1
        if ($editor) { return $editor }
        Start-Sleep -Milliseconds 200
    } while ([DateTime]::UtcNow -lt $deadline)
    throw "Timed out waiting for the packaged editor to show $name."
}

Start-Process -FilePath $Launcher -ArgumentList ('"' + $first + '"')
$original = Wait-ForDocument $first
$window = $original.MainWindowHandle
try {
    & $styleCheck -EditorWindow $window -Document $first -EditorBackground ($palettes | Where-Object id -eq 'light').editor
    Start-Process -FilePath $Launcher -ArgumentList ('"' + $second + '"')
    $active = Wait-ForDocument $second
    if ($active.Id -ne $original.Id -or $active.MainWindowHandle -ne $window) {
        throw 'The second document opened in a different editor window.'
    }
} finally {
    $original.CloseMainWindow() | Out-Null
}
if (!$original.WaitForExit(15000)) { throw 'The test editor did not finish saving its session.' }
$session = [xml](Get-Content -LiteralPath (Join-Path $CacheDirectory 'session.xml') -Raw -Encoding UTF8)
$tabs = $session.SelectNodes('//File/@filename') | ForEach-Object { $_.Value }
if ($tabs -notcontains $first -or $tabs -notcontains $second) {
    throw 'The editor session did not retain both documents as tabs.'
}
Write-Host 'Two separate portable launches opened both SAS documents as tabs in the same window.'


$configPath = Join-Path $CacheDirectory 'config.xml'
$originalConfig = [IO.File]::ReadAllBytes($configPath)
try {
    foreach ($palette in ($palettes | Where-Object dark)) {
        $config = [Xml.XmlDocument]::new()
        $config.Load($configPath)
        $gui = $config.SelectSingleNode('/NotepadPlus/GUIConfigs')
        $mode = $gui.SelectSingleNode('GUIConfig[@name="DarkMode"]')
        if (!$mode) {
            $mode = $gui.AppendChild($config.CreateElement('GUIConfig'))
            $mode.SetAttribute('name', 'DarkMode')
        }
        $mode.SetAttribute('enable', 'yes')
        $mode.SetAttribute('enableWindowsMode', 'no')
        $mode.SetAttribute('darkThemeName', "$($palette.name).xml")
        $config.Save($configPath)
        Start-Process -FilePath $Launcher -ArgumentList ('"' + $first + '"')
        $editor = Wait-ForDocument $first
        try {
            & $styleCheck -EditorWindow $editor.MainWindowHandle -Document $first -EditorBackground $palette.editor
        } finally {
            $editor.CloseMainWindow() | Out-Null
            if (!$editor.WaitForExit(15000)) { throw "Timed out closing the $($palette.name) test editor." }
        }
    }
} finally {
    [IO.File]::WriteAllBytes($configPath, $originalConfig)
}
Write-Host 'Verified context colors and editor backgrounds in SAS Light, SAS Dark, and SAS Dawn.'
