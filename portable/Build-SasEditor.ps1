param(
    [Parameter(Mandatory)][string]$SourceZip,
    [Parameter(Mandatory)][string]$BuildDirectory,
    [Parameter(Mandatory)][string]$Destination
)
$ErrorActionPreference = 'Stop'
# Build Notepad++ Release x64 with the bundled SAS lexer and save behavior.
$msbuild = (Get-Command msbuild.exe -ErrorAction SilentlyContinue).Source
if (!$msbuild) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    if (Test-Path -LiteralPath $vswhere) {
        $msbuild = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'MSBuild\Current\Bin\MSBuild.exe' | Select-Object -First 1
    }
}
if (!$msbuild) { throw 'Install the Visual Studio Desktop development with C++ workload to build the portable editor.' }
[IO.Compression.ZipFile]::ExtractToDirectory((Resolve-Path -LiteralPath $SourceZip).Path, $BuildDirectory)
$upstream = Join-Path $BuildDirectory 'notepad-plus-plus-8.9.8'
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'LexSAS.cxx') -Destination (Join-Path $upstream 'lexilla/lexers/LexSAS.cxx') -Force
$saveSource = Join-Path $upstream 'PowerEditor/src/NppIO.cpp'
$saveCode = [IO.File]::ReadAllText($saveSource)
$saveGuard = 'if (buf->isReadOnly()) //cannot save if readonly in Notepad++ or in Windows'
$guardIndex = $saveCode.IndexOf($saveGuard, [StringComparison]::Ordinal)
if ($guardIndex -lt 0 -or $guardIndex -ne $saveCode.LastIndexOf($saveGuard, [StringComparison]::Ordinal)) {
    throw 'Expected exactly one Notepad++ fileSave read-only guard.'
}
# Keep the in-app editing lock set throughout saving.
$protectedFileGuard = 'if (buf->getFileReadOnly() || buf->isMonitoringOn() || buf->isInaccessible() ||' +
    "`r`n`t`t`tNppParameters::getInstance().getNppGUI()._isFullReadOnlySavingForbidden)"
[IO.File]::WriteAllText($saveSource, $saveCode.Replace($saveGuard, $protectedFileGuard), [Text.UTF8Encoding]::new($false))

Push-Location -LiteralPath (Join-Path $upstream 'PowerEditor/visual.net')
try {
    & $msbuild notepadPlus.sln /m /nologo /verbosity:minimal /p:Configuration=Release /p:Platform=x64 '/flp:logfile=build-errors.log;errorsonly'
    if ($LASTEXITCODE -ne 0) {
        $errors = Get-Content build-errors.log -TotalCount 3 -ErrorAction SilentlyContinue
        throw "Notepad++ build failed. $($errors -join ' ')"
    }
} finally {
    Pop-Location
}
Copy-Item -LiteralPath (Join-Path $upstream 'PowerEditor/bin64/notepad++.exe') -Destination $Destination -Force
