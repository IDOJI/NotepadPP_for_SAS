param(
    [Parameter(Mandatory)][string]$OutputDirectory,
    [string]$BaselineLauncher
)
$ErrorActionPreference = 'Stop'
trap {
    if ($env:GITHUB_ACTIONS) { Write-Host "::error::$($_.Exception.Message) at $($_.InvocationInfo.ScriptName):$($_.InvocationInfo.ScriptLineNumber)" }
    throw $_
}
$root = Split-Path -Parent $PSScriptRoot
$official = New-Item -ItemType Directory -Path (Join-Path $OutputDirectory 'upstream') -Force
$binary = Join-Path $official.FullName 'npp.8.9.8.portable.x64.zip'
$source = Join-Path $official.FullName 'notepad-plus-plus-8.9.8-source.zip'
Invoke-WebRequest 'https://github.com/notepad-plus-plus/notepad-plus-plus/releases/download/v8.9.8/npp.8.9.8.portable.x64.zip' -OutFile $binary
Invoke-WebRequest 'https://codeload.github.com/notepad-plus-plus/notepad-plus-plus/zip/refs/tags/v8.9.8' -OutFile $source
if ((Get-FileHash $binary).Hash -ne 'b269383239464a945d17cfabfccf53935b83d80d907922310fdfd50d80274c66' -or
    (Get-FileHash $source).Hash -ne '6e7d11d563899cb9d997091d60c865ebc69c00c76fe836308d14534977806cbc') {
    throw 'The official Notepad++ archives did not match the pinned checksums.'
}
& (Join-Path $root 'build.ps1')
$package = Join-Path $OutputDirectory 'package'
& (Join-Path $root 'build-portable-single.ps1') -UpstreamZip $binary -SourceZip $source -OutputDirectory $package
$launcher = Join-Path $package 'NotepadSASPortable.exe'
$version = (Get-Item -LiteralPath $launcher).VersionInfo.ProductVersion
if ($BaselineLauncher) {
    if ((Get-FileHash -LiteralPath $BaselineLauncher).Hash -ne 'a58b8c6f56fa915d5b17b1490688de3ab2d56f12b200666899a1566c735e9e38') {
        throw 'The released 2.71 rollback executable did not match its checksum.'
    }
    & (Join-Path $PSScriptRoot 'portable_rollback_test.ps1') -Previous $BaselineLauncher -Candidate $launcher
}
$verified = Start-Process -FilePath $launcher -ArgumentList '--extract-only' -Wait -PassThru
if ($verified.ExitCode -ne 0) { throw 'Could not extract the candidate portable editor.' }
$cache = Join-Path $env:LOCALAPPDATA "SAS_Notepad_Outline/NotepadSASPortable-8.9.8-$version-data"
& (Join-Path $PSScriptRoot 'portable_launcher_test.ps1') -Launcher $launcher
& (Join-Path $PSScriptRoot 'portable_tabs_test.ps1') -Launcher $launcher -CacheDirectory $cache
