$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$stable = Join-Path $root 'release\NotepadSASPortable.exe'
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
& $csc /nologo /target:winexe "/out:$(Join-Path $fixture 'NotepadSASPortable-2.51-x64.exe')" $fakeSource
if ($LASTEXITCODE -ne 0) { throw 'Could not compile the fake version.' }
Copy-Item -LiteralPath (Join-Path $fixture 'NotepadSASPortable-2.51-x64.exe') -Destination (Join-Path $fixture 'NotepadSASPortable-2.100-x64.exe')
$assembly = [Reflection.Assembly]::LoadFile((Join-Path $fixture 'NotepadSASPortable.exe'))
$type = $assembly.GetType('PortableLauncher')
$find = $type.GetMethod('FindNewerBuild', [Reflection.BindingFlags]'Static,NonPublic')
$parameters = [object[]]::new(2)
$parameters[0] = [string]$fixture
$parameters[1] = [Version]'2.50'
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
