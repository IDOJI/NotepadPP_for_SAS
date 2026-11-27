param(
    [Parameter(Mandatory)][string]$Previous,
    [Parameter(Mandatory)][string]$Candidate
)
$ErrorActionPreference = 'Stop'
$old = Get-Item -LiteralPath $Previous
$new = Get-Item -LiteralPath $Candidate
$oldCache = Join-Path $env:LOCALAPPDATA "SAS_Notepad_Outline/NotepadSASPortable-8.9.8-$($old.VersionInfo.ProductVersion)-data"
$newCache = Join-Path $env:LOCALAPPDATA "SAS_Notepad_Outline/NotepadSASPortable-8.9.8-$($new.VersionInfo.ProductVersion)-data"
$fixture = New-Item -ItemType Directory -Path (Join-Path ([IO.Path]::GetTempPath()) ([Guid]::NewGuid()))
$first = Join-Path $fixture.FullName 'migration first.sas'
$second = Join-Path $fixture.FullName 'migration 두 번째.sas'
Set-Content -LiteralPath $first -Value '/* # First tab */'
Set-Content -LiteralPath $second -Value '/* # Second tab */'

function Wait-ForEditor([string]$Profile) {
    $editorPath = Join-Path $Profile 'notepad++.exe'
    $deadline = [DateTime]::UtcNow.AddSeconds(30)
    do {
        $editor = Get-Process -Name 'notepad++' -ErrorAction SilentlyContinue |
            Where-Object { $_.Path -eq $editorPath -and $_.MainWindowTitle.Contains('migration ') } |
            Select-Object -First 1
        if ($editor) { return $editor }
        Start-Sleep -Milliseconds 100
    } while ([DateTime]::UtcNow -lt $deadline)
    throw "The editor did not open a migration fixture from $Profile."
}

function Close-Editor($Editor) {
    $Editor.CloseMainWindow() | Out-Null
    if (!$Editor.WaitForExit(15000)) { throw 'The fixture editor did not close normally.' }
}

function Get-MigrationTabs([string]$Profile) {
    $session = [xml](Get-Content -LiteralPath (Join-Path $Profile 'session.xml') -Raw -Encoding UTF8)
    $fixturePrefix = $fixture.FullName + [IO.Path]::DirectorySeparatorChar
    $session.SelectNodes('//File/@filename') | ForEach-Object Value |
        Where-Object { $_.StartsWith($fixturePrefix, [StringComparison]::OrdinalIgnoreCase) }
}

Start-Process -FilePath $old.FullName -ArgumentList ('"' + $first + '" "' + $second + '"')
$editor = Wait-ForEditor $oldCache
Close-Editor $editor
$expected = @(Get-MigrationTabs $oldCache)
if ($expected.Count -ne 2) { throw 'The published previous version did not retain both fixture tabs.' }
$oldSession = Join-Path $oldCache 'session.xml'
$before = (Get-FileHash -LiteralPath $oldSession).Hash

Start-Process -FilePath $new.FullName
$editor = Wait-ForEditor $newCache
try {
    if ($editor.MainWindowTitle.Contains('Welcome.sas')) { throw 'The candidate opened the example instead of the migrated session.' }
} finally {
    Close-Editor $editor
}
$current = @(Get-MigrationTabs $newCache)
$backup = Get-Content -LiteralPath (Join-Path $newCache '.migrated-from') -Raw -Encoding UTF8
if (($current -join '|') -ne ($expected -join '|') -or
    (Get-FileHash -LiteralPath $oldSession).Hash -ne $before -or
    (Get-FileHash -LiteralPath (Join-Path $backup 'profile/session.xml')).Hash -ne $before) {
    throw 'The candidate did not preserve the previous session order and backup.'
}

Start-Process -FilePath $old.FullName
$editor = Wait-ForEditor $oldCache
Close-Editor $editor
if ((@(Get-MigrationTabs $oldCache) -join '|') -ne ($expected -join '|')) {
    throw 'The published previous executable could not reopen its original tabs.'
}
Write-Host "Opened, migrated, and rolled back a synthetic session from the released $($old.VersionInfo.ProductVersion) EXE to the actual $($new.VersionInfo.ProductVersion) candidate."
