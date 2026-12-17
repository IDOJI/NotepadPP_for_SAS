param(
    [Parameter(Mandatory=$true)][string]$UpstreamZip,
    [Parameter(Mandatory=$true)][string]$SourceZip,
    [Parameter(DontShow)][string]$EnhanceAnyLexerZip,
    [Parameter(DontShow)][string]$VCToolsRedistDir,
    [string]$SourceRepository = $PSScriptRoot,
    [string]$OutputDirectory = (Join-Path $PSScriptRoot 'release')
)
$ErrorActionPreference='Stop'
if ($EnhanceAnyLexerZip -or $VCToolsRedistDir) {
    Write-Verbose 'SAS Outline now provides contextual coloring directly.'
}
Add-Type -AssemblyName System.IO.Compression.FileSystem
$taskRoot=$PSScriptRoot
$historyPath = Join-Path $taskRoot 'release/versions.json'
$history = Get-Content -LiteralPath $historyPath -Raw -Encoding UTF8 | ConvertFrom-Json
$version = $history.versions[0].version
if ($version -isnot [string] -or $version -notmatch '^[0-9]+\.[0-9]+$') {
    throw 'Expected the newest portable version (major.minor) first in release/versions.json.'
}
$launcher=Join-Path $taskRoot 'portable\PortableLauncher.cs'
$profile=Join-Path $taskRoot 'portable\PortableProfile.cs'
$icon=Join-Path $taskRoot 'portable\SASOutline.ico'
$plugin=Join-Path $taskRoot 'release\SASOutline.dll'
if(!(Test-Path -LiteralPath $plugin -PathType Leaf)){throw 'Build release\SASOutline.dll before building the launcher.'}
if(!(Test-Path -LiteralPath $launcher)){throw 'portable\PortableLauncher.cs is missing.'}
if(!(Test-Path -LiteralPath $icon)){throw 'portable\SASOutline.ico is missing.'}
$runName='single-' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff')
$runRoot=Join-Path (Join-Path $taskRoot '_local\build\portable') $runName
$officialRoot=Join-Path $runRoot 'official'
$stageRoot=Join-Path $runRoot 'NotepadSASPortable'
$releaseRoot=[IO.Path]::GetFullPath($OutputDirectory)
New-Item -ItemType Directory -Path $stageRoot,$releaseRoot -Force|Out-Null
Expand-Archive -LiteralPath $UpstreamZip -DestinationPath $officialRoot
Get-ChildItem -LiteralPath $officialRoot -File|ForEach-Object{Copy-Item -LiteralPath $_.FullName -Destination $stageRoot}
foreach($folder in @('autoCompletion','functionList','localization','themes','userDefineLangs')){
    Copy-Item -LiteralPath (Join-Path $officialRoot $folder) -Destination $stageRoot -Recurse
}
& (Join-Path $taskRoot 'portable/Build-SasEditor.ps1') -SourceZip $SourceZip -BuildDirectory (Join-Path $runRoot 'editor') -Destination (Join-Path $stageRoot 'notepad++.exe')
# Notepad++ seeds each fresh portable profile from these model files.
$languagePath = Join-Path $stageRoot 'langs.model.xml'
$languages = [System.Xml.XmlDocument]::new()
$languages.PreserveWhitespace = $true
$languages.Load($languagePath)
$statements = $languages.SelectSingleNode('/NotepadPlus/Languages/Language[@name="sas"]/Keywords[@name="type2"]')
# Use ordinary text for DM aliases. The packaged context rules color DM commands.
$words = @($statements.InnerText -split '\s+' | Where-Object { $_ -and $_ -ne 'dm' })
$sqlWords = @(
    'proc sql quit create table view index as select distinct unique from where group by having order asc desc'
    'inner left right full outer natural cross join on and or not in between is like escape exists'
    'case when then else end calculated into insert values set update delete drop alter add modify'
    'union all except intersect corr corresponding connection connect disconnect to using'
)
$statements.InnerText = (($words + ($sqlWords -split '\s+') | Sort-Object -Unique) -join ' ')
$languages.Save($languagePath)

& (Join-Path $taskRoot 'portable/Build-SasThemes.ps1') -StageDirectory $stageRoot -PaletteFile (Join-Path $taskRoot 'themes/SASThemes.json')

$fontArchive = Join-Path $runRoot 'D2Coding-Ver1.3.3-20260725.zip'
Invoke-WebRequest 'https://github.com/naver/d2-coding-font/releases/download/VER1.3.3/D2Coding-Ver1.3.3-20260725.zip' -OutFile $fontArchive
if ((Get-FileHash -LiteralPath $fontArchive -Algorithm SHA256).Hash -ne 'C2A6E364D4102EB2C4DE52FFE3D76317C1F4C045E3737E022E69EE0BE47F31E2') {
    throw 'The D2Coding font archive did not match the pinned SHA-256.'
}
$fontDirectory = New-Item -ItemType Directory -Path (Join-Path $stageRoot 'fonts')
$fonts = [IO.Compression.ZipFile]::OpenRead($fontArchive)
try {
    $standard = @($fonts.Entries | Where-Object { $_.FullName -match '(^|/)D2Coding/[^/]+\.ttf$' })
    $regular = @($standard | Where-Object { $_.Name -notmatch 'bold' })
    $bold = @($standard | Where-Object { $_.Name -match 'bold' })
    $license = @($fonts.Entries | Where-Object { $_.Name -eq 'OFL.txt' })
    if ($regular.Count -ne 1 -or $bold.Count -ne 1 -or $license.Count -ne 1) {
        throw 'Expected the standard Regular/Bold D2Coding faces and OFL license.'
    }
    [IO.Compression.ZipFileExtensions]::ExtractToFile($regular[0], (Join-Path $fontDirectory.FullName 'D2Coding-Regular.ttf'))
    [IO.Compression.ZipFileExtensions]::ExtractToFile($bold[0], (Join-Path $fontDirectory.FullName 'D2Coding-Bold.ttf'))
    [IO.Compression.ZipFileExtensions]::ExtractToFile($license[0], (Join-Path $fontDirectory.FullName 'OFL.txt'))
} finally { $fonts.Dispose() }

$pluginRoot=Join-Path $stageRoot 'plugins\SASOutline'
$examplesRoot=Join-Path $SourceRepository 'examples'
$configRoot=Join-Path $stageRoot 'plugins\config'
$sourceRoot=Join-Path $stageRoot 'sources\SAS_Notepad_Outline'
New-Item -ItemType Directory -Path $pluginRoot,$configRoot,$sourceRoot -Force|Out-Null
Copy-Item -LiteralPath $plugin -Destination $pluginRoot
Copy-Item -LiteralPath $icon -Destination (Join-Path $stageRoot 'SASOutline.ico')
Copy-Item -LiteralPath (Join-Path $examplesRoot 'Welcome.sas') -Destination (Join-Path $stageRoot 'Welcome.sas')
Copy-Item -LiteralPath (Join-Path $examplesRoot 'Templates') -Destination $stageRoot -Recurse
$ini="[Outline]`r`nSectionMinEquals=4`r`nSubsectionMinStars=4`r`nExpandLimitLevel=0`r`n"
[IO.File]::WriteAllText((Join-Path $configRoot 'SASOutline.ini'),$ini,[Text.UTF8Encoding]::new($false))
$config=@'
<?xml version="1.0" encoding="UTF-8"?>
<NotepadPlus>
  <History nbMaxFile="10" inSubMenu="no" customLength="-1" />
  <GUIConfigs>
    <GUIConfig name="globalOverride" fg="no" bg="no" font="yes" fontSize="yes" bold="no" italic="no" underline="no" sasFontName="D2Coding" sasFontSize="12" />
    <GUIConfig name="DarkMode" enable="yes" enableWindowsMode="no" darkThemeName="Deep Black.xml" lightThemeName="SAS Light.xml" darkTabUseTheme="yes" lightTabUseTheme="yes" />
    <GUIConfig name="TabBar" dragAndDrop="yes" drawTopBar="yes" drawInactiveTab="yes" reduce="no" closeButton="yes" vertical="no" multiLine="no" hide="no" quitOnEmpty="no" tabCompactLabelLen="0" />
    <GUIConfig name="TaskList">no</GUIConfig>
    <GUIConfig name="MRU">no</GUIConfig>
    <GUIConfig name="RememberLastSession">yes</GUIConfig>
    <GUIConfig name="titleBar" short="yes" />
    <GUIConfig name="NewDocDefaultSettings" format="0" encoding="4" lang="93" codepage="-1" openAnsiAsUTF8="yes" />
    <GUIConfig name="DockingManager" leftWidth="200" rightWidth="300" topHeight="200" bottomHeight="200">
      <PluginDlg pluginName="SASOutline.dll" id="0" curr="1" prev="1" isVisible="yes" />
    </GUIConfig>
  </GUIConfigs>
</NotepadPlus>
'@
Set-Content -LiteralPath (Join-Path $stageRoot 'config.xml') -Value $config -Encoding UTF8
Copy-Item -LiteralPath $historyPath -Destination (Join-Path $stageRoot 'versions.json')
$guide=@"
Notepad++ SAS Outline Portable $version (x64)

Share the single EXE NotepadSASPortable.exe for a stable file association.
For future updates, place the newer versioned EXE in the same folder.
Ctrl+Tab selects the next tab. Ctrl+Shift+Tab selects the previous tab.
The tabs wrap at both ends.
Use View > Theme or the Theme button above the outline to choose a SAS palette.
Global Styles > Global override selects the editor font and size across palettes.
The default D2Coding 12 pt is bundled privately; installed fonts are also selectable.
Close the editor and run with --full to use the complete Notepad++ workspace.
It creates no application folder beside the EXE. First launch unpacks into:
%LOCALAPPDATA%\SAS_Notepad_Outline\NotepadSASPortable-8.9.8-$version-data
That local folder holds the program and this Windows account's settings.
Copy the EXE to another computer to create a separate local copy there.
The launcher never deletes files. Drop SAS, Markdown or other text files on the EXE to open them in the current workspace.
The launcher creates Welcome.sas beside the EXE. Open it from SAS > Open Example.
First launch restores earlier tabs when a portable profile is available.
The launcher verifies a local copy of the previous profile before migration.
An existing Welcome.sas is preserved, including when this EXE is moved to another folder.
The unpacked sources folder includes plugin source and matching Notepad++ source.
"@
Set-Content -LiteralPath (Join-Path $stageRoot 'README-Portable.txt') -Value $guide -Encoding UTF8
$sourceNote=@'
SAS Outline 2.47 and PortableLauncher.cs are distributed under GNU GPL version 3.
This folder includes the plugin source, build scripts, and synthetic tests.
The editor is built from notepad-plus-plus-8.9.8-source.zip with the SAS lexer in portable/LexSAS.cxx.
The editor build in portable/Build-SasEditor.ps1 allows saving writable files while in-app Read only is on.
TinyCC and winapi-full retain the notices inside their included archives.
'@
Set-Content -LiteralPath (Join-Path $sourceRoot 'BUILD-AND-NOTICES.txt') -Value $sourceNote -Encoding UTF8
$repoFiles=@(& git -C $SourceRepository ls-files)
if($LASTEXITCODE -ne 0 -or !$repoFiles.Count){throw 'Could not read the selected source repository.'}
foreach($relative in $repoFiles){
    if($relative -match '(^|/)\.git(/|$)|\.exe$|\.dll$|\.log$|installation\.json$|(^|/)release/|(^|/)backups/'){continue}
    $from=Join-Path $SourceRepository ($relative -replace '/', '\')
    if(!(Test-Path -LiteralPath $from -PathType Leaf)){continue}
    $to=Join-Path $sourceRoot ($relative -replace '/', '\')
    New-Item -ItemType Directory -Path (Split-Path -Parent $to) -Force|Out-Null
    Copy-Item -LiteralPath $from -Destination $to
}
New-Item -ItemType Directory -Path (Join-Path $sourceRoot 'portable') -Force|Out-Null
Copy-Item -LiteralPath $launcher -Destination (Join-Path $sourceRoot 'portable\PortableLauncher.cs')
$archive=[IO.Compression.ZipFile]::OpenRead($SourceZip)
try{
    $license=$archive.GetEntry('notepad-plus-plus-8.9.8/LICENSE')
    if(!$license){throw 'Expected upstream GPL license was not found.'}
    [IO.Compression.ZipFileExtensions]::ExtractToFile($license,(Join-Path $sourceRoot 'NOTEPADPP-GPL-LICENSE.txt'),$true)
}finally{$archive.Dispose()}
Copy-Item -LiteralPath $SourceZip -Destination (Join-Path $stageRoot 'sources\notepad-plus-plus-8.9.8-source.zip')
$payload=Join-Path $runRoot 'payload.zip'
[IO.Compression.ZipFile]::CreateFromDirectory($stageRoot,$payload,[IO.Compression.CompressionLevel]::Optimal,$false)
$framework=Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319'
$versionSource = Join-Path $runRoot 'PortableVersion.cs'
@"
using System.Reflection;
[assembly: AssemblyVersion("$version.0.0")]
[assembly: AssemblyFileVersion("$version.0.0")]
[assembly: AssemblyInformationalVersion("$version")]
"@ | Set-Content -LiteralPath $versionSource -Encoding ASCII
$exe=Join-Path $releaseRoot "NotepadSASPortable-$version-x64.exe"
if(Test-Path -LiteralPath $exe){throw 'Versioned EXE already exists; choose a new output name instead of overwriting it.'}
& (Join-Path $framework 'csc.exe') /nologo /target:winexe /platform:x64 /optimize+ "/out:$exe" "/win32icon:$icon" "/resource:$payload,payload.zip" /reference:System.Windows.Forms.dll /reference:System.IO.Compression.dll /reference:System.Xml.dll $launcher $profile $versionSource
if($LASTEXITCODE -ne 0){throw 'Portable launcher compilation failed.'}
$stableExe=Join-Path $releaseRoot 'NotepadSASPortable.exe'
$stableCandidate=Join-Path $runRoot 'NotepadSASPortable.exe'
& (Join-Path $framework 'csc.exe') /nologo /target:winexe /platform:x64 /optimize+ /define:STABLE_LAUNCHER "/out:$stableCandidate" "/win32icon:$icon" "/resource:$payload,payload.zip" /reference:System.Windows.Forms.dll /reference:System.IO.Compression.dll /reference:System.Xml.dll $launcher $profile $versionSource
if($LASTEXITCODE -ne 0){throw 'Stable launcher compilation failed.'}
if(Test-Path -LiteralPath $stableExe){
    $freshRelease=Join-Path $releaseRoot $runName
    New-Item -ItemType Directory -Path $freshRelease | Out-Null
    $stableExe=Join-Path $freshRelease 'NotepadSASPortable.exe'
}
Copy-Item -LiteralPath $stableCandidate -Destination $stableExe
Write-Host "Single portable EXE: $stableExe"
$manifest=[ordered]@{file=(Split-Path -Leaf $exe);bytes=(Get-Item -LiteralPath $exe).Length;sha256=(Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash;stableCandidate=$stableExe}
$manifest|ConvertTo-Json|Set-Content -LiteralPath (Join-Path $runRoot 'build-result.json') -Encoding UTF8
$manifest|ConvertTo-Json
