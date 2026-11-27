param(
    [string]$NotepadDirectory = (Join-Path $env:LOCALAPPDATA 'Programs\Notepad++'),
    [switch]$StageForRestart
)
$ErrorActionPreference = 'Stop'
$taskRoot = $PSScriptRoot
$installState = Join-Path $taskRoot '_local\install'
$backupRoot = Join-Path $installState 'backups'
$notepadRoot = [IO.Path]::GetFullPath($NotepadDirectory).TrimEnd('\')
if ($notepadRoot -notmatch '^C:\\') { throw 'Only a C: installation directory is supported by this installer.' }
$notepadExe = Join-Path $notepadRoot 'notepad++.exe'
if (-not (Test-Path -LiteralPath $notepadExe -PathType Leaf)) { throw 'Notepad++ executable not found.' }
$running = @(Get-Process -Name 'notepad++' -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $notepadExe })
if ($running.Count -and -not $StageForRestart) { throw 'Close the installed Notepad++ before installing. No process was closed by this installer.' }
$sourceFile = Join-Path $taskRoot 'release\SASOutline.dll'
if (-not (Test-Path -LiteralPath $sourceFile -PathType Leaf)) { throw 'Build release\SASOutline.dll first.' }
$pluginDirectory = Join-Path $notepadRoot 'plugins\SASOutline'
$installedFile = Join-Path $pluginDirectory 'SASOutline.dll'
$backupFile = $null
$loadedBackupFile = $null
if (Test-Path -LiteralPath $installedFile) {
    $backupDirectory = Join-Path $backupRoot (Get-Date -Format 'yyyyMMdd-HHmmss-fff')
    New-Item -ItemType Directory -Path $backupDirectory -Force | Out-Null
    $backupFile = Join-Path $backupDirectory 'SASOutline.dll'
    Copy-Item -LiteralPath $installedFile -Destination $backupFile
}
New-Item -ItemType Directory -Path $pluginDirectory -Force | Out-Null
if ($running.Count) {
    # Loaded DLLs can commonly be renamed while their image remains mapped.
    # Keep that exact file, plus the copy above. Do not unload or stop the app.
    if (-not $backupFile) { throw 'A running installation must have an existing plugin to preserve.' }
    $stagedFile = Join-Path $pluginDirectory ('SASOutline-pending-' + [guid]::NewGuid().ToString('N') + '.dll')
    $loadedBackupFile = Join-Path $backupDirectory 'loaded-SASOutline.dll'
    $allowedPluginRoot = [IO.Path]::GetFullPath($pluginDirectory).TrimEnd('\') + '\'
    $allowedBackupRoot = [IO.Path]::GetFullPath($backupRoot).TrimEnd('\') + '\'
    if (-not [IO.Path]::GetFullPath($installedFile).StartsWith($allowedPluginRoot, [StringComparison]::OrdinalIgnoreCase) -or
        -not [IO.Path]::GetFullPath($stagedFile).StartsWith($allowedPluginRoot, [StringComparison]::OrdinalIgnoreCase) -or
        -not [IO.Path]::GetFullPath($loadedBackupFile).StartsWith($allowedBackupRoot, [StringComparison]::OrdinalIgnoreCase)) {
        throw 'Update paths are outside the intended plugin/backup directories.'
    }
    Copy-Item -LiteralPath $sourceFile -Destination $stagedFile
    if ((Get-FileHash -LiteralPath $stagedFile).Hash -ne (Get-FileHash -LiteralPath $sourceFile).Hash) { throw 'Staged plugin checksum mismatch.' }
    Move-Item -LiteralPath $installedFile -Destination $loadedBackupFile -ErrorAction Stop
    try {
        Move-Item -LiteralPath $stagedFile -Destination $installedFile -ErrorAction Stop
    } catch {
        if (-not (Test-Path -LiteralPath $installedFile)) {
            Move-Item -LiteralPath $loadedBackupFile -Destination $installedFile -ErrorAction Stop
        }
        throw
    }
} else {
    Copy-Item -LiteralPath $sourceFile -Destination $installedFile
}
$sourceHash = (Get-FileHash -LiteralPath $sourceFile -Algorithm SHA256).Hash
$installedHash = (Get-FileHash -LiteralPath $installedFile -Algorithm SHA256).Hash
if ($sourceHash -ne $installedHash) { throw 'Installed plugin hash does not match the built plugin.' }
$record = [ordered]@{
    installedAt = (Get-Date).ToString('o')
    notepadVersion = (Get-Item -LiteralPath $notepadExe).VersionInfo.ProductVersion
    installedFile = $installedFile
    sha256 = $installedHash
    previousPluginBackup = $backupFile
    previousLoadedPluginBackup = $loadedBackupFile
    restartRequired = [bool]$running.Count
}
New-Item -ItemType Directory -Path $installState -Force | Out-Null
$record | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $installState 'installation.json') -Encoding UTF8
$record | ConvertTo-Json
