param([string]$Launcher = (Join-Path (Split-Path -Parent $PSScriptRoot) 'release\NotepadSASPortable.exe'))
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$stable = $Launcher
$fixture = Join-Path $root ('_local\launcher-test-' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $fixture | Out-Null
Copy-Item -LiteralPath $stable -Destination (Join-Path $fixture 'NotepadSASPortable.exe')
$source = @'
using System;
using System.IO;
class FakeNewVersion {
    static int Main(string[] args) {
        File.WriteAllLines(Environment.GetEnvironmentVariable("SAS_LAUNCH_TEST_OUTPUT"), args);
        return 0;
    }
}
'@
$fakeSource = Join-Path $fixture 'fake.cs'
[IO.File]::WriteAllText($fakeSource, $source)
$csc = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
# Both fixtures must be newer than the real launcher. Otherwise the forwarding
# test opens the interactive editor and waits for someone to close it.
$assembly = [Reflection.Assembly]::LoadFile((Join-Path $fixture 'NotepadSASPortable.exe'))
$major = $assembly.GetName().Version.Major + 1
$older = Join-Path $fixture "NotepadSASPortable-$major.53-x64.exe"
$newest = Join-Path $fixture "NotepadSASPortable-$major.100-x64.exe"
& $csc /nologo /target:winexe "/out:$older" $fakeSource
if ($LASTEXITCODE -ne 0) { throw 'Could not compile the fake version.' }
Copy-Item -LiteralPath $older -Destination $newest
$type = $assembly.GetType('PortableLauncher')
$find = $type.GetMethod('FindNewerBuild', [Reflection.BindingFlags]'Static,NonPublic')
$parameters = [object[]]::new(2)
$parameters[0] = [string]$fixture
$parameters[1] = [Version]"$major.52"
$selected = $find.Invoke($null, $parameters)
if ($selected -ne $newest) { throw 'Newest version was not selected numerically.' }
$parameters[1] = [Version]"$major.100"
if ($null -ne $find.Invoke($null, $parameters)) { throw 'The current version must not be selected.' }
$env:SAS_LAUNCH_TEST_OUTPUT = Join-Path $fixture 'forwarded.txt'
$document = Join-Path $fixture '한글 이름 example.sas'
$process = Start-Process -FilePath (Join-Path $fixture 'NotepadSASPortable.exe') -ArgumentList ('"' + $document + '"') -WindowStyle Hidden -PassThru
if (!$process.WaitForExit(30000)) { throw 'Timed out forwarding the document to the newer launcher.' }
if ($process.ExitCode -ne 0) { throw 'Forwarding process failed.' }
$forwarded = [IO.File]::ReadAllLines($env:SAS_LAUNCH_TEST_OUTPUT)
if ($forwarded.Count -ne 1 -or $forwarded[0] -ne $document) { throw 'Document path was not forwarded intact.' }
$process = Start-Process -FilePath (Join-Path $fixture 'NotepadSASPortable.exe') -ArgumentList ('--full "' + $document + '"') -WindowStyle Hidden -PassThru
if (!$process.WaitForExit(30000)) { throw 'Timed out forwarding the document to the newer launcher.' }
$forwarded = [IO.File]::ReadAllLines($env:SAS_LAUNCH_TEST_OUTPUT)
if ($process.ExitCode -ne 0 -or $forwarded.Count -ne 2 -or $forwarded[0] -ne '--full' -or $forwarded[1] -ne $document) {
    throw 'Full mode and its document were not forwarded intact.'
}
Write-Host 'Stable launcher: numeric version selection, fallback, full mode, and Unicode document forwarding passed.'


# Inspect the rebuilt artifact with synthetic welcome text and local fixtures.
$ensure = $type.GetMethod('EnsureWelcome', [Reflection.BindingFlags]'Static,NonPublic')
if ($null -eq $ensure) { throw 'The launcher has no adjacent welcome support.' }
$cache = Join-Path $fixture 'synthetic-cache'
$firstFolder = Join-Path $fixture '첫 실행 폴더'
$secondFolder = Join-Path $fixture '다른 실행 폴더'
New-Item -ItemType Directory -Path $cache,$firstFolder,$secondFolder | Out-Null
$template = [Text.Encoding]::UTF8.GetBytes('/* Welcome: 한글 example */')
[IO.File]::WriteAllBytes((Join-Path $cache 'Welcome.sas'), $template)
$parameters = [object[]]::new(3)
$parameters[0] = [string]$cache
$parameters[1] = [string]$firstFolder
$parameters[2] = $false
$welcome = $ensure.Invoke($null, $parameters)
if (!$parameters[2] -or $welcome -ne (Join-Path $firstFolder 'Welcome.sas')) { throw 'Welcome was not created beside the launcher.' }
if ([Convert]::ToBase64String([IO.File]::ReadAllBytes($welcome)) -ne [Convert]::ToBase64String($template)) { throw 'Welcome bytes changed.' }
[IO.File]::WriteAllText($welcome, '/* User edits must survive */')
$parameters[2] = $false
$ensure.Invoke($null, $parameters) | Out-Null
if ($parameters[2] -or [IO.File]::ReadAllText($welcome) -ne '/* User edits must survive */') { throw 'Existing welcome content was replaced.' }
$parameters[0] = [string]$cache
$parameters[1] = [string]$secondFolder
$parameters[2] = $false
$ensure.Invoke($null, $parameters) | Out-Null
if (!$parameters[2] -or !(Test-Path -LiteralPath (Join-Path $secondFolder 'Welcome.sas'))) { throw 'A warm cache prevented creation in a new launcher folder.' }

# Exercise Main with a fake editor and an isolated cache on D:.
$payloadRoot = Join-Path $fixture 'payload'
$pluginFolder = Join-Path $payloadRoot 'plugins\SASOutline'
New-Item -ItemType Directory -Path $pluginFolder | Out-Null
$editorSource = 'using System; using System.IO; class FakeEditor { static int Main(string[] args) { string output = Environment.GetEnvironmentVariable("SAS_LAUNCH_TEST_OUTPUT"); File.WriteAllLines(output, args); File.WriteAllText(output + ".mode", Environment.GetEnvironmentVariable("SAS_OUTLINE_PORTABLE_MODE")); return 0; } }'
$editorCode = Join-Path $fixture 'editor.cs'
[IO.File]::WriteAllText($editorCode, $editorSource)
& $csc /nologo /target:winexe "/out:$(Join-Path $payloadRoot 'notepad++.exe')" $editorCode
if ($LASTEXITCODE -ne 0) { throw 'Could not compile the fake editor.' }
[IO.File]::WriteAllText((Join-Path $pluginFolder 'SASOutline.dll'), 'synthetic plugin marker')
[IO.File]::WriteAllBytes((Join-Path $payloadRoot 'Welcome.sas'), $template)
$templateRoot = New-Item -ItemType Directory -Path (Join-Path $payloadRoot 'Templates')
[IO.File]::WriteAllText((Join-Path $templateRoot.FullName 'Starter.sas'), '/* Starter */')
Set-Content -LiteralPath (Join-Path $payloadRoot 'config.xml') -Value '<NotepadPlus><GUIConfigs/></NotepadPlus>' -Encoding UTF8

Add-Type -AssemblyName System.IO.Compression.FileSystem
$payload = Join-Path $fixture 'payload.zip'
[IO.Compression.ZipFile]::CreateFromDirectory($payloadRoot, $payload)
$isolatedCache = Join-Path $fixture 'isolated-appdata'
$dataRoot = Join-Path $isolatedCache 'SAS_Notepad_Outline'
$oldProfile = Join-Path $dataRoot 'NotepadSASPortable-8.9.8-2.67-data'
$oldPluginConfig = Join-Path $oldProfile 'plugins/config'
$oldRecovery = Join-Path $oldProfile 'backup'
$oldThemes = Join-Path $oldProfile 'themes'
New-Item -ItemType Directory -Path $oldPluginConfig,$oldRecovery,$oldThemes -Force | Out-Null
Set-Content -LiteralPath (Join-Path $oldProfile '.portable-complete') -Value 'old profile'
Set-Content -LiteralPath (Join-Path $oldProfile 'config.xml') -Value '<NotepadPlus><GUIConfigs><GUIConfig name="DarkMode" enable="yes" darkThemeName="SAS Dawn.xml"/></GUIConfigs></NotepadPlus>'
Set-Content -LiteralPath (Join-Path $oldPluginConfig 'SASOutline.ini') -Value "[Outline]`r`nFontSize=17"
Set-Content -LiteralPath (Join-Path $oldProfile 'shortcuts.xml') -Value '<NotepadPlus><PluginCommands><PluginCommand moduleName="SASOutline.dll" internalID="5" Ctrl="yes" Shift="yes" Key="67"/></PluginCommands></NotepadPlus>'
Set-Content -LiteralPath (Join-Path $oldThemes 'SAS Dawn.xml') -Value '<NotepadPlus modelDate="20261127"/>'
$unsaved = Join-Path $oldRecovery 'new 1@2026-11-27_120000'
$oldSession = Join-Path $oldProfile 'session.xml'
$safeUnsaved = [Security.SecurityElement]::Escape($unsaved)
Set-Content -LiteralPath $oldSession -Value ('<NotepadPlus><Session activeView="0"><mainView activeIndex="1"><File filename="first.sas"/><File filename="new 1" backupFilePath="' + $safeUnsaved + '"/></mainView><subView activeIndex="0"/></Session></NotepadPlus>') -Encoding UTF8
$priorSessionHash = (Get-FileHash -LiteralPath $oldSession).Hash

$launcherCode = [IO.File]::ReadAllText((Join-Path $root 'portable\PortableLauncher.cs'))
$localDataLine = 'string localData = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);'
if (!$launcherCode.Contains($localDataLine)) { throw 'Isolated cache substitution did not match.' }
$launcherCode = $launcherCode.Replace($localDataLine, ('string localData = @"' + $isolatedCache + '";'))
$syntheticSource = Join-Path $fixture 'launcher.cs'
[IO.File]::WriteAllText($syntheticSource, $launcherCode)
$launchFolder = Join-Path $fixture '실제 실행 경로'
New-Item -ItemType Directory -Path $launchFolder | Out-Null
$syntheticLauncher = Join-Path $launchFolder 'NotepadSASPortable.exe'
$versionSource = Join-Path $fixture 'version.cs'
Set-Content -LiteralPath $versionSource -Value '[assembly: System.Reflection.AssemblyVersion("3.01.0.0")][assembly: System.Reflection.AssemblyInformationalVersion("3.01")]'
& $csc /nologo /target:winexe /define:"STABLE_LAUNCHER,LAUNCHER_TEST" "/out:$syntheticLauncher" "/resource:$payload,payload.zip" /reference:System.Windows.Forms.dll /reference:System.IO.Compression.dll /reference:System.Xml.dll $syntheticSource (Join-Path $root 'portable/PortableProfile.cs') $versionSource
if ($LASTEXITCODE -ne 0) { throw 'Could not compile the isolated launcher.' }
$env:SAS_LAUNCH_TEST_OUTPUT = Join-Path $fixture 'editor-arguments.txt'
$newProfile = Join-Path $dataRoot 'NotepadSASPortable-8.9.8-3.01-data'
$failed = Start-Process -FilePath $syntheticLauncher -ArgumentList '--extract-only' -WorkingDirectory $fixture -WindowStyle Hidden -PassThru -Wait
if ($failed.ExitCode -eq 0 -or (Test-Path -LiteralPath $newProfile) -or
    (Get-FileHash -LiteralPath $oldSession).Hash -ne $priorSessionHash) {
    throw 'A missing recovery file did not leave the previous profile and final cache intact.'
}
Set-Content -LiteralPath $unsaved -Value '/* unsaved source */' -Encoding UTF8

$launchError = Join-Path $fixture 'initial-error.txt'
$process = Start-Process -FilePath $syntheticLauncher -WorkingDirectory $fixture -WindowStyle Hidden -PassThru -Wait -RedirectStandardError $launchError
if ($process.ExitCode -ne 0) { throw ('Initial synthetic launch failed: ' + (Get-Content -LiteralPath $launchError -Raw)) }
$expectedWelcome = Join-Path $launchFolder 'Welcome.sas'
$opened = [IO.File]::ReadAllLines($env:SAS_LAUNCH_TEST_OUTPUT)
if ($opened.Count -ne 1 -or $opened[0] -ne '-multiInst' -or !(Test-Path -LiteralPath $expectedWelcome)) {
    throw 'Initial launch did not leave the SAS example closed.'
}
if ((Get-Content -LiteralPath ($env:SAS_LAUNCH_TEST_OUTPUT + '.mode') -Raw) -ne 'minimal') {
    throw 'The normal portable launch did not request the minimal workspace.'
}
$backup = Get-Content -LiteralPath (Join-Path $newProfile '.migrated-from') -Raw
if (!(Test-Path -LiteralPath (Join-Path $backup 'SHA256SUMS')) -or
    (Get-FileHash -LiteralPath $oldSession).Hash -ne $priorSessionHash -or
    (Get-FileHash -LiteralPath (Join-Path $backup 'profile/session.xml')).Hash -ne $priorSessionHash) {
    throw 'The source session and verified backup do not match.'
}
$config = [xml](Get-Content -LiteralPath (Join-Path $newProfile 'config.xml') -Raw)
if ($config.SelectSingleNode('//GUIConfig[@name="DarkMode"]').darkThemeName -ne 'SAS Dawn.xml' -or
    !(Test-Path -LiteralPath (Join-Path $newProfile 'themes/SAS Dawn.xml')) -or
    (Get-FileHash -LiteralPath (Join-Path $newProfile 'shortcuts.xml')).Hash -ne (Get-FileHash -LiteralPath (Join-Path $oldProfile 'shortcuts.xml')).Hash -or
    (Get-FileHash -LiteralPath (Join-Path $newProfile 'plugins/config/SASOutline.ini')).Hash -ne (Get-FileHash -LiteralPath (Join-Path $oldPluginConfig 'SASOutline.ini')).Hash) {
    throw 'SAS settings, shortcut, or selected theme migration did not match.'
}
$session = [xml](Get-Content -LiteralPath (Join-Path $newProfile 'session.xml') -Raw)
$tabs = $session.SelectNodes('//mainView/File')
$recovered = Join-Path $newProfile 'backup/new 1@2026-11-27_120000'
if ($tabs.Count -ne 2 -or $tabs[0].filename -ne 'first.sas' -or $tabs[1].filename -ne 'new 1' -or
    $tabs[1].backupFilePath -ne $recovered -or (Get-FileHash -LiteralPath $recovered).Hash -ne (Get-FileHash -LiteralPath $unsaved).Hash) {
    throw 'Session order or unsaved document recovery did not survive migration.'
}
Write-Host 'A missing recovery file failed safely, then migration succeeded with a verified local backup, settings, theme, tabs and unsaved document.'

[IO.File]::WriteAllText($expectedWelcome, '/* Changed locally */')
$personalTemplate = Join-Path (Split-Path -Parent $syntheticLauncher) 'Templates/Starter.sas'
if ([IO.File]::ReadAllText($personalTemplate) -ne '/* Starter */') { throw 'The starter template was not copied.' }
[IO.File]::WriteAllText($personalTemplate, '/* My template */')
$process = Start-Process -FilePath $syntheticLauncher -WorkingDirectory $fixture -WindowStyle Hidden -PassThru -Wait
if ($process.ExitCode -ne 0) { throw 'Repeat synthetic launch failed.' }
if ([IO.File]::ReadAllText($personalTemplate) -ne '/* My template */') { throw 'An existing template was overwritten.' }
$opened = [IO.File]::ReadAllLines($env:SAS_LAUNCH_TEST_OUTPUT)
if ($opened.Count -ne 1 -or $opened[0] -ne '-multiInst' -or [IO.File]::ReadAllText($expectedWelcome) -ne '/* Changed locally */') { throw 'Repeat launch changed the welcome file or normal session behavior.' }
$movedFolder = Join-Path $fixture '캐시 생성 후 다른 폴더'
New-Item -ItemType Directory -Path $movedFolder | Out-Null
$movedLauncher = Join-Path $movedFolder 'NotepadSASPortable.exe'
Copy-Item -LiteralPath $syntheticLauncher -Destination $movedLauncher
$process = Start-Process -FilePath $movedLauncher -WorkingDirectory $fixture -WindowStyle Hidden -PassThru -Wait
if ($process.ExitCode -ne 0) { throw 'Warm-cache synthetic launch failed.' }
$opened = [IO.File]::ReadAllLines($env:SAS_LAUNCH_TEST_OUTPUT)
if ($opened.Count -ne 1 -or $opened[0] -ne '-multiInst' -or !(Test-Path -LiteralPath (Join-Path $movedFolder 'Welcome.sas'))) { throw 'Warm-cache launch did not create the example without opening it.' }
$process = Start-Process -FilePath $movedLauncher -ArgumentList '--full "한글 문서.sas"' -WorkingDirectory $fixture -WindowStyle Hidden -PassThru -Wait
if ($process.ExitCode -ne 0) { throw 'Explicit-document synthetic launch failed.' }
$opened = [IO.File]::ReadAllLines($env:SAS_LAUNCH_TEST_OUTPUT)
if ($opened.Count -ne 2 -or $opened[0] -ne '-multiInst' -or $opened[1] -ne (Join-Path $fixture '한글 문서.sas') -or
    (Get-Content -LiteralPath ($env:SAS_LAUNCH_TEST_OUTPUT + '.mode') -Raw) -ne 'full') {
    throw 'Full mode and its explicit document were not passed correctly.'
}
if ((Get-ChildItem -Directory -LiteralPath (Join-Path $dataRoot 'Backups')).Count -ne 2) {
    throw 'Repeated launches created another migration backup.'
}
Write-Host 'Adjacent welcome: first launch, warm cache, Unicode paths, user edits, repeat sessions, and explicit document launch passed.'
$extractFolder = Join-Path $fixture '압축 해제 전용'
New-Item -ItemType Directory -Path $extractFolder | Out-Null
$extractLauncher = Join-Path $extractFolder 'NotepadSASPortable.exe'
Copy-Item -LiteralPath $syntheticLauncher -Destination $extractLauncher
$beforeExtract = (Get-FileHash -LiteralPath $env:SAS_LAUNCH_TEST_OUTPUT -Algorithm SHA256).Hash
$process = Start-Process -FilePath $extractLauncher -ArgumentList '--extract-only' -WorkingDirectory $fixture -WindowStyle Hidden -PassThru -Wait
if ($process.ExitCode -ne 0 -or !(Test-Path -LiteralPath (Join-Path $extractFolder 'Welcome.sas'))) { throw 'Extract-only did not prepare the adjacent welcome file.' }
if ((Get-FileHash -LiteralPath $env:SAS_LAUNCH_TEST_OUTPUT -Algorithm SHA256).Hash -ne $beforeExtract) { throw 'Extract-only launched the editor.' }
Write-Host 'Extract-only: adjacent welcome prepared without opening the editor.'

# A release may carry the version number of a test build that already ran.
$previousMarker = Get-Content -LiteralPath (Join-Path $newProfile '.portable-complete') -Raw
Set-Content -LiteralPath (Join-Path $payloadRoot 'release-build.txt') -Value 'Repackaged release'
$releasePayload = Join-Path $fixture 'release-payload.zip'
[IO.Compression.ZipFile]::CreateFromDirectory($payloadRoot, $releasePayload)
$releaseFolder = New-Item -ItemType Directory -Path (Join-Path $fixture 'repackaged-release')
$releaseLauncher = Join-Path $releaseFolder.FullName 'NotepadSASPortable.exe'
& $csc /nologo /target:winexe /define:"STABLE_LAUNCHER,LAUNCHER_TEST" "/out:$releaseLauncher" "/resource:$releasePayload,payload.zip" /reference:System.Windows.Forms.dll /reference:System.IO.Compression.dll /reference:System.Xml.dll $syntheticSource (Join-Path $root 'portable/PortableProfile.cs') $versionSource
if ($LASTEXITCODE -ne 0) { throw 'Could not compile the repackaged launcher.' }
$releaseProfile = Join-Path $dataRoot 'NotepadSASPortable-8.9.8-3.01.0-data'
$process = Start-Process -FilePath $releaseLauncher -ArgumentList '--extract-only' -WindowStyle Hidden -PassThru -Wait
if ($process.ExitCode -ne 0 -or !(Test-Path -LiteralPath (Join-Path $releaseProfile 'release-build.txt')) -or
    (Get-Content -LiteralPath (Join-Path $newProfile '.portable-complete') -Raw) -ne $previousMarker) {
    throw 'The release did not open a separate profile while preserving the same-version test build.'
}
$releaseSession = [xml](Get-Content -LiteralPath (Join-Path $releaseProfile 'session.xml') -Raw)
$releaseTabs = $releaseSession.SelectNodes('//mainView/File')
$releaseRecovery = Join-Path $releaseProfile 'backup/new 1@2026-11-27_120000'
if ($releaseTabs.Count -ne 2 -or $releaseTabs[1].backupFilePath -ne $releaseRecovery -or
    (Get-FileHash -LiteralPath $releaseRecovery).Hash -ne (Get-FileHash -LiteralPath $unsaved).Hash -or
    (Get-FileHash -LiteralPath (Join-Path $releaseProfile 'shortcuts.xml')).Hash -ne (Get-FileHash -LiteralPath (Join-Path $newProfile 'shortcuts.xml')).Hash) {
    throw 'The repackaged release did not restore the same-version session and settings.'
}
$process = Start-Process -FilePath $releaseLauncher -ArgumentList '--extract-only' -WindowStyle Hidden -PassThru -Wait
if ($process.ExitCode -ne 0 -or (Get-ChildItem -Directory -LiteralPath (Join-Path $dataRoot 'Backups')).Count -ne 3) {
    throw 'The repackaged release did not reuse its migrated profile.'
}
Write-Host 'Same-version release: preserved the test build and restored its settings, tabs and recovery files.'
