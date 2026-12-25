#requires -Version 7.2
param(
    [string]$OutputDirectory,
    [string]$BaselineLauncher,
    [switch]$PluginOnly,
    [switch]$DesktopTests,
    [switch]$Preview
)
$ErrorActionPreference = 'Stop'
if (!$IsWindows -or [Runtime.InteropServices.RuntimeInformation]::ProcessArchitecture -ne 'X64') {
    throw 'Use x64 PowerShell on Windows.'
}
if (($Preview -or $BaselineLauncher) -and !$DesktopTests) { throw 'Preview and rollback require -DesktopTests.' }
if ($PluginOnly -and ($Preview -or $BaselineLauncher)) { throw 'Preview and rollback require a full candidate.' }
if ($DesktopTests -and (Test-Path (Join-Path $env:LOCALAPPDATA 'SAS_Notepad_Outline/NotepadSASPortable-*-data'))) {
    throw 'Use a clean Windows test account. An existing portable profile was found.'
}
$root = Split-Path -Parent $PSScriptRoot
if (!$OutputDirectory) { $OutputDirectory = Join-Path $root "_local/build/candidate-$([guid]::NewGuid())" }
$package = Join-Path $OutputDirectory 'package'
if (Test-Path -LiteralPath $package) { throw 'Choose a fresh output directory for this candidate.' }
New-Item -ItemType Directory -Path $package -Force | Out-Null
$package = (Resolve-Path -LiteralPath $package).Path
$launcher = Join-Path $package 'NotepadSASPortable.exe'
$plugin = Join-Path $root 'release/SASOutline.dll'
& (Join-Path $root 'build.ps1')
if ($PluginOnly) {
    $released = Join-Path $root 'release/NotepadSASPortable.exe'
    if ($DesktopTests) { Copy-Item -LiteralPath $released -Destination $launcher }
    else { $launcher = $released }
} else {
    $official = New-Item -ItemType Directory -Path (Join-Path $OutputDirectory 'upstream') -Force
    $binary = Join-Path $official.FullName 'npp.8.9.8.portable.x64.zip'
    $source = Join-Path $official.FullName 'notepad-plus-plus-8.9.8-source.zip'
    Invoke-WebRequest 'https://github.com/notepad-plus-plus/notepad-plus-plus/releases/download/v8.9.8/npp.8.9.8.portable.x64.zip' -OutFile $binary
    Invoke-WebRequest 'https://codeload.github.com/notepad-plus-plus/notepad-plus-plus/zip/refs/tags/v8.9.8' -OutFile $source
    if ((Get-FileHash $binary).Hash -ne 'b269383239464a945d17cfabfccf53935b83d80d907922310fdfd50d80274c66' -or
        (Get-FileHash $source).Hash -ne '6e7d11d563899cb9d997091d60c865ebc69c00c76fe836308d14534977806cbc') {
        throw 'The official Notepad++ archives did not match the pinned checksums.'
    }
    & (Join-Path $root 'build-portable-single.ps1') -UpstreamZip $binary -SourceZip $source -OutputDirectory $package
    $version = (Get-Content (Join-Path $root 'release/versions.json') -Raw -Encoding UTF8 | ConvertFrom-Json).versions[0].version
    $versioned = Join-Path $package "NotepadSASPortable-$version-x64.exe"
    foreach ($exe in @($launcher, $versioned)) {
        & (Join-Path $PSScriptRoot 'verify_portable_package.ps1') -Launcher $exe -Plugin $plugin
        Get-FileHash -LiteralPath $exe -Algorithm SHA256
    }
}
& (Join-Path $PSScriptRoot 'portable_launcher_test.ps1') -Launcher $launcher
if (!$DesktopTests) {
    Write-Host 'Local build complete. Desktop tests and previews were not run.'
    return
}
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
$dll = Join-Path $cache 'plugins/SASOutline/SASOutline.dll'
if ($PluginOnly) { Copy-Item -LiteralPath $plugin -Destination $dll -Force }
if (!(Test-Path -LiteralPath (Join-Path $cache 'notepad++.exe')) -or
    (Get-FileHash $dll).Hash -ne (Get-FileHash $plugin).Hash -or
    (!$PluginOnly -and (Get-FileHash (Join-Path $package 'Welcome.sas')).Hash -ne (Get-FileHash (Join-Path $root 'examples/Welcome.sas')).Hash)) {
    throw 'The extracted editor, plugin or welcome guide did not match the build.'
}
& (Join-Path $PSScriptRoot 'portable_tabs_test.ps1') -Launcher $launcher -CacheDirectory $cache -SectionTypingOnly:$PluginOnly
if ($Preview) {
    $capture = Join-Path $PSScriptRoot 'capture_windows_preview.ps1'
    $output = Join-Path $OutputDirectory 'windows-preview'
    & $capture -Launcher $launcher -OutputDirectory $output
    & $capture -Launcher $launcher -OutputDirectory (Join-Path $output 'theme-switch') -ThemeId light -SwitchFromDark
    & $capture -Launcher $launcher -OutputDirectory (Join-Path $output 'narrow') -ThemeId dawn -Width 855 -SidebarWidth 222
}
