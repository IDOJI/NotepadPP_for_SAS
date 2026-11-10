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
& $csc /nologo /target:winexe "/out:$(Join-Path $fixture 'NotepadSASPortable-2.53-x64.exe')" $fakeSource
if ($LASTEXITCODE -ne 0) { throw 'Could not compile the fake version.' }
Copy-Item -LiteralPath (Join-Path $fixture 'NotepadSASPortable-2.53-x64.exe') -Destination (Join-Path $fixture 'NotepadSASPortable-2.100-x64.exe')
$assembly = [Reflection.Assembly]::LoadFile((Join-Path $fixture 'NotepadSASPortable.exe'))
$type = $assembly.GetType('PortableLauncher')
$find = $type.GetMethod('FindNewerBuild', [Reflection.BindingFlags]'Static,NonPublic')
$parameters = [object[]]::new(2)
$parameters[0] = [string]$fixture
$parameters[1] = [Version]'2.52'
$selected = $find.Invoke($null, $parameters)
if ((Split-Path -Leaf $selected) -ne 'NotepadSASPortable-2.100-x64.exe') { throw 'Newest version was not selected numerically.' }
$parameters[1] = [Version]'2.100'
if ($null -ne $find.Invoke($null, $parameters)) { throw 'The current version must not be selected.' }
$env:SAS_LAUNCH_TEST_OUTPUT = Join-Path $fixture 'forwarded.txt'
$document = Join-Path $fixture '한글 이름 example.sas'
$process = Start-Process -FilePath (Join-Path $fixture 'NotepadSASPortable.exe') -ArgumentList ('"' + $document + '"') -WindowStyle Hidden -PassThru -Wait
if ($process.ExitCode -ne 0) { throw 'Forwarding process failed.' }
$forwarded = [IO.File]::ReadAllLines($env:SAS_LAUNCH_TEST_OUTPUT)
if ($forwarded.Count -ne 1 -or $forwarded[0] -ne $document) { throw 'Document path was not forwarded intact.' }
Write-Host 'Stable launcher: numeric version selection, fallback, and Unicode document forwarding passed.'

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
$editorSource = 'using System; using System.IO; class FakeEditor { static int Main(string[] args) { File.WriteAllLines(Environment.GetEnvironmentVariable("SAS_LAUNCH_TEST_OUTPUT"), args); return 0; } }'
$editorCode = Join-Path $fixture 'editor.cs'
[IO.File]::WriteAllText($editorCode, $editorSource)
& $csc /nologo /target:winexe "/out:$(Join-Path $payloadRoot 'notepad++.exe')" $editorCode
if ($LASTEXITCODE -ne 0) { throw 'Could not compile the fake editor.' }
[IO.File]::WriteAllText((Join-Path $pluginFolder 'SASOutline.dll'), 'synthetic plugin marker')
[IO.File]::WriteAllBytes((Join-Path $payloadRoot 'Welcome.sas'), $template)
Add-Type -AssemblyName System.IO.Compression.FileSystem
$payload = Join-Path $fixture 'payload.zip'
[IO.Compression.ZipFile]::CreateFromDirectory($payloadRoot, $payload)
$isolatedCache = Join-Path $fixture 'isolated-appdata'
$launcherCode = [IO.File]::ReadAllText((Join-Path $root 'portable\PortableLauncher.cs'))
$localDataLine = 'string localData = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);'
if (!$launcherCode.Contains($localDataLine)) { throw 'Isolated cache substitution did not match.' }
$launcherCode = $launcherCode.Replace($localDataLine, ('string localData = @"' + $isolatedCache + '";'))
$syntheticSource = Join-Path $fixture 'launcher.cs'
[IO.File]::WriteAllText($syntheticSource, $launcherCode)
$launchFolder = Join-Path $fixture '실제 실행 경로'
New-Item -ItemType Directory -Path $launchFolder | Out-Null
$syntheticLauncher = Join-Path $launchFolder 'NotepadSASPortable.exe'
& $csc /nologo /target:winexe /define:STABLE_LAUNCHER "/out:$syntheticLauncher" "/resource:$payload,payload.zip" /reference:System.Windows.Forms.dll /reference:System.IO.Compression.dll $syntheticSource
if ($LASTEXITCODE -ne 0) { throw 'Could not compile the isolated launcher.' }
$env:SAS_LAUNCH_TEST_OUTPUT = Join-Path $fixture 'editor-arguments.txt'
$process = Start-Process -FilePath $syntheticLauncher -WorkingDirectory $fixture -WindowStyle Hidden -PassThru -Wait
if ($process.ExitCode -ne 0) { throw 'Initial synthetic launch failed.' }
$expectedWelcome = Join-Path $launchFolder 'Welcome.sas'
$opened = [IO.File]::ReadAllLines($env:SAS_LAUNCH_TEST_OUTPUT)
if ($opened.Count -ne 2 -or $opened[0] -ne '-multiInst' -or $opened[1] -ne $expectedWelcome) { throw 'Initial launch opened the wrong welcome path.' }
[IO.File]::WriteAllText($expectedWelcome, '/* Changed locally */')
$process = Start-Process -FilePath $syntheticLauncher -WorkingDirectory $fixture -WindowStyle Hidden -PassThru -Wait
if ($process.ExitCode -ne 0) { throw 'Repeat synthetic launch failed.' }
$opened = [IO.File]::ReadAllLines($env:SAS_LAUNCH_TEST_OUTPUT)
if ($opened.Count -ne 1 -or $opened[0] -ne '-multiInst' -or [IO.File]::ReadAllText($expectedWelcome) -ne '/* Changed locally */') { throw 'Repeat launch changed the welcome file or normal session behavior.' }
$movedFolder = Join-Path $fixture '캐시 생성 후 다른 폴더'
New-Item -ItemType Directory -Path $movedFolder | Out-Null
$movedLauncher = Join-Path $movedFolder 'NotepadSASPortable.exe'
Copy-Item -LiteralPath $syntheticLauncher -Destination $movedLauncher
$process = Start-Process -FilePath $movedLauncher -WorkingDirectory $fixture -WindowStyle Hidden -PassThru -Wait
if ($process.ExitCode -ne 0) { throw 'Warm-cache synthetic launch failed.' }
$opened = [IO.File]::ReadAllLines($env:SAS_LAUNCH_TEST_OUTPUT)
if ($opened.Count -ne 2 -or $opened[1] -ne (Join-Path $movedFolder 'Welcome.sas')) { throw 'Warm-cache launch did not create and open the adjacent welcome file.' }
$process = Start-Process -FilePath $movedLauncher -ArgumentList '"한글 문서.sas"' -WorkingDirectory $fixture -WindowStyle Hidden -PassThru -Wait
if ($process.ExitCode -ne 0) { throw 'Explicit-document synthetic launch failed.' }
$opened = [IO.File]::ReadAllLines($env:SAS_LAUNCH_TEST_OUTPUT)
if ($opened.Count -ne 2 -or $opened[1] -ne (Join-Path $fixture '한글 문서.sas')) { throw 'Explicit document arguments were not preserved.' }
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
