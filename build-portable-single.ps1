param(
    [Parameter(Mandatory=$true)][string]$UpstreamZip,
    [Parameter(Mandatory=$true)][string]$SourceZip,
    [string]$EnhanceAnyLexerZip,
    [string]$VCToolsRedistDir = $env:VCToolsRedistDir,
    [string]$SourceRepository = $PSScriptRoot,
    [string]$OutputDirectory = (Join-Path $PSScriptRoot 'release')
)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$taskRoot=$PSScriptRoot
$historyPath = Join-Path $taskRoot 'release/versions.json'
$history = Get-Content -LiteralPath $historyPath -Raw -Encoding UTF8 | ConvertFrom-Json
$version = $history.versions[0].version
if ($version -isnot [string] -or $version -notmatch '^[0-9]+\.[0-9]+$') {
    throw 'Expected the newest portable version (major.minor) first in release/versions.json.'
}
$launcher=Join-Path $taskRoot 'portable\PortableLauncher.cs'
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

# Use the default theme's text color for ordinary SAS names.
$stylePath = Join-Path $stageRoot 'stylers.model.xml'
$styles = [System.Xml.XmlDocument]::new()
$styles.PreserveWhitespace = $true
$styles.Load($stylePath)
$textColor = $styles.SelectSingleNode('/NotepadPlus/GlobalStyles/WidgetStyle[@name="Default Style"]').GetAttribute('fgColor')
$sasStyles = $styles.SelectSingleNode('/NotepadPlus/LexerStyles/LexerType[@name="sas"]')
foreach ($style in $sasStyles.SelectNodes('WordsStyle[@name="DEFAULT" or @name="IDENTIFIER"]')) {
    $style.SetAttribute('fgColor', $textColor)
}
$styles.Save($stylePath)

$pluginRoot=Join-Path $stageRoot 'plugins\SASOutline'
$examplesRoot=Join-Path $SourceRepository 'examples'
$configRoot=Join-Path $stageRoot 'plugins\config'
$sourceRoot=Join-Path $stageRoot 'sources\SAS_Notepad_Outline'
New-Item -ItemType Directory -Path $pluginRoot,$configRoot,$sourceRoot -Force|Out-Null
Copy-Item -LiteralPath $plugin -Destination $pluginRoot
$enhancerRoot = Join-Path $stageRoot 'plugins/EnhanceAnyLexer'
if (!$EnhanceAnyLexerZip) {
    $EnhanceAnyLexerZip = Join-Path $runRoot 'EnhanceAnyLexer_x64_PluginAdmin.zip'
    Invoke-WebRequest 'https://github.com/Ekopalypse/EnhanceAnyLexer/releases/download/v.1.4.1/EnhanceAnyLexer_x64_PluginAdmin.zip' -OutFile $EnhanceAnyLexerZip
}
if ((Get-FileHash -LiteralPath $EnhanceAnyLexerZip -Algorithm SHA256).Hash -ne '2740ec8ba974c9c40d27045638322ef053ae687257d251a4a891f80c36fe9ed7') {
    throw 'EnhanceAnyLexer 1.4.1 x64 archive checksum mismatch.'
}
Expand-Archive -LiteralPath $EnhanceAnyLexerZip -DestinationPath $enhancerRoot
# The upstream plugin imports vcruntime140.dll. Ship the x64 redistributable
# app-local so a fresh Windows installation can load the plugin.
if (!$VCToolsRedistDir) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    if (!(Test-Path -LiteralPath $vswhere)) { throw 'Set -VCToolsRedistDir to the Visual C++ redistributable directory.' }
    $vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (!$vs) { throw 'Install the x64 Visual C++ build tools or supply -VCToolsRedistDir.' }
    $redistVersion = (Get-Content -LiteralPath (Join-Path $vs 'VC/Auxiliary/Build/Microsoft.VCRedistVersion.default.txt') -Raw).Trim()
    $VCToolsRedistDir = Join-Path $vs "VC/Redist/MSVC/$redistVersion"
}
$runtime = Get-Item -Path (Join-Path $VCToolsRedistDir 'x64/Microsoft.VC*.CRT/vcruntime140.dll') -ErrorAction Stop
Copy-Item -LiteralPath $runtime.FullName -Destination $stageRoot
Copy-Item -LiteralPath (Join-Path $taskRoot 'portable/EnhanceAnyLexer.LICENSE') -Destination $enhancerRoot
$enhancerConfig = New-Item -ItemType Directory -Path (Join-Path $configRoot 'EnhanceAnyLexer') -Force
Copy-Item -LiteralPath (Join-Path $taskRoot 'portable/EnhanceAnyLexerConfig.ini') -Destination $enhancerConfig.FullName
Copy-Item -LiteralPath $icon -Destination (Join-Path $stageRoot 'SASOutline.ico')
Copy-Item -LiteralPath (Join-Path $examplesRoot 'Welcome.sas') -Destination (Join-Path $stageRoot 'Welcome.sas')
$ini="[Outline]`r`nFontSize=14`r`nSectionMinEquals=4`r`nSubsectionMinStars=4`r`nExpandLimitLevel=0`r`n"
[IO.File]::WriteAllText((Join-Path $configRoot 'SASOutline.ini'),$ini,[Text.UTF8Encoding]::new($false))
$config=@'
<?xml version="1.0" encoding="UTF-8"?>
<NotepadPlus>
  <History nbMaxFile="10" inSubMenu="no" customLength="-1" />
  <GUIConfigs>
    <GUIConfig name="TaskList">no</GUIConfig>
    <GUIConfig name="MRU">no</GUIConfig>
    <GUIConfig name="RememberLastSession">yes</GUIConfig>
    <GUIConfig name="NewDocDefaultSettings" format="0" encoding="4" lang="93" codepage="-1" openAnsiAsUTF8="yes" />
    <GUIConfig name="DockingManager" leftWidth="200" rightWidth="420" topHeight="200" bottomHeight="200">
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
It creates no application folder beside the EXE. First launch unpacks into:
%LOCALAPPDATA%\SAS_Notepad_Outline\NotepadSASPortable-8.9.8-$version-data
That local folder holds the program and this Windows account's settings.
Copy the EXE to another computer to create a separate local copy there.
The launcher never deletes files. Drop a .sas file on the EXE to open it.
The first launch creates Welcome.sas beside the EXE and opens that editable copy.
An existing Welcome.sas is preserved, including when this EXE is moved to another folder.
The unpacked sources folder includes plugin source and matching Notepad++ source.
"@
Set-Content -LiteralPath (Join-Path $stageRoot 'README-Portable.txt') -Value $guide -Encoding UTF8
$sourceNote=@'
SAS Outline 2.47 and PortableLauncher.cs are distributed under GNU GPL version 3.
This folder includes the plugin source, build scripts, and synthetic tests.
notepad-plus-plus-8.9.8-source.zip is the matching source for the unmodified official Notepad++ binary.
TinyCC and winapi-full retain the notices inside their included archives.
'@
Set-Content -LiteralPath (Join-Path $sourceRoot 'BUILD-AND-NOTICES.txt') -Value $sourceNote -Encoding UTF8
$repoFiles=@(& git -C $SourceRepository ls-files)
if($LASTEXITCODE -ne 0 -or !$repoFiles.Count){throw 'Could not read the selected public source repository.'}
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
& (Join-Path $framework 'csc.exe') /nologo /target:winexe /platform:x64 /optimize+ "/out:$exe" "/win32icon:$icon" "/resource:$payload,payload.zip" /reference:System.Windows.Forms.dll /reference:System.IO.Compression.dll $launcher $versionSource
if($LASTEXITCODE -ne 0){throw 'Portable launcher compilation failed.'}
$stableExe=Join-Path $releaseRoot 'NotepadSASPortable.exe'
$stableCandidate=Join-Path $runRoot 'NotepadSASPortable.exe'
& (Join-Path $framework 'csc.exe') /nologo /target:winexe /platform:x64 /optimize+ /define:STABLE_LAUNCHER "/out:$stableCandidate" "/win32icon:$icon" "/resource:$payload,payload.zip" /reference:System.Windows.Forms.dll /reference:System.IO.Compression.dll $launcher $versionSource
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
