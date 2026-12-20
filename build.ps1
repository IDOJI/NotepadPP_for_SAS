$ErrorActionPreference = 'Stop'
$taskRoot = $PSScriptRoot
$buildRoot = Join-Path $taskRoot '_local\build\windows'
function Stop-Build([string]$message) {
    Write-Host "::error title=Windows build stage failed::$message"
    throw $message
}
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
$tccArchive = Join-Path $taskRoot 'build-tools\tcc-0.9.27-win64-bin.zip'
$headersArchive = Join-Path $taskRoot 'build-tools\winapi-full-for-0.9.27.zip'
if (-not (Test-Path -LiteralPath (Join-Path $buildRoot 'tcc\tcc.exe'))) {
    Expand-Archive -LiteralPath $tccArchive -DestinationPath $buildRoot
}
if (-not (Test-Path -LiteralPath (Join-Path $buildRoot 'winapi-full\winapi-full-for-0.9.27\include\winapi\windows.h'))) {
    $headerStage = Join-Path $buildRoot 'winapi-full'
    New-Item -ItemType Directory -Path $headerStage -Force | Out-Null
    Expand-Archive -LiteralPath $headersArchive -DestinationPath $headerStage
}
$compiler = Join-Path $buildRoot 'tcc\tcc.exe'
$includeRoot = Join-Path $buildRoot 'winapi-full\winapi-full-for-0.9.27\include'
$pluginFile = Join-Path $buildRoot 'SASOutline.dll'
& $compiler -Wall -Werror -o (Join-Path $buildRoot 'parser_test.exe') (Join-Path $taskRoot 'tests\parser_test.c') (Join-Path $taskRoot 'src\sas_outline_parser.c')
if ($LASTEXITCODE -ne 0) { Stop-Build 'Parser test compilation failed.' }
& (Join-Path $buildRoot 'parser_test.exe')
if ($LASTEXITCODE -ne 0) { Stop-Build 'Parser tests failed.' }
& $compiler -Wall -Werror -o (Join-Path $buildRoot 'comment_test.exe') (Join-Path $taskRoot 'tests\comment_test.c') (Join-Path $taskRoot 'src\sas_outline_parser.c')
if ($LASTEXITCODE -ne 0) { Stop-Build 'Comment test compilation failed.' }
& (Join-Path $buildRoot 'comment_test.exe')
if ($LASTEXITCODE -ne 0) { Stop-Build 'Comment tests failed.' }
& $compiler -Wall -Werror -o (Join-Path $buildRoot 'engine_test.exe') (Join-Path $taskRoot 'tests\engine_test.c') (Join-Path $taskRoot 'src\sas_engine.c')
if ($LASTEXITCODE -ne 0) { Stop-Build 'Engine test compilation failed.' }
& (Join-Path $buildRoot 'engine_test.exe')
if ($LASTEXITCODE -ne 0) { Stop-Build 'Engine tests failed.' }
& $compiler -shared -Wall -Werror -I (Join-Path $includeRoot 'winapi') -I $includeRoot -o $pluginFile (Join-Path $taskRoot 'src\SASOutline.c') (Join-Path $taskRoot 'src\sas_templates.c') (Join-Path $taskRoot 'src\sas_workspace.c') (Join-Path $taskRoot 'src\sas_files.c') (Join-Path $taskRoot 'src\sas_outline_parser.c') (Join-Path $taskRoot 'src\sas_engine.c') (Join-Path $taskRoot 'src\sas_library.c') (Join-Path $taskRoot 'src\sas_assist.c') (Join-Path $taskRoot 'src\sas_shortcuts.c') (Join-Path $taskRoot 'build-tools\comctl32.def') -luser32 -lgdi32 -lcomdlg32
if ($LASTEXITCODE -ne 0) { Stop-Build 'Plugin compilation failed.' }
& $compiler -Wall -Werror -I (Join-Path $includeRoot 'winapi') -I $includeRoot -o (Join-Path $buildRoot 'plugin_host_test.exe') (Join-Path $taskRoot 'tests\plugin_host_test.c') (Join-Path $taskRoot 'build-tools\comctl32.def') -luser32 -lgdi32
if ($LASTEXITCODE -ne 0) { Stop-Build 'Native integration test compilation failed.' }
& (Join-Path $buildRoot 'plugin_host_test.exe') $pluginFile
if ($LASTEXITCODE -ne 0) { Stop-Build 'Native integration tests failed.' }
& (Join-Path $buildRoot 'plugin_host_test.exe') $pluginFile --minimal-drag
if ($LASTEXITCODE -ne 0) { Stop-Build 'Minimal outline drag tests failed.' }
& $compiler -Wall -Werror -I (Join-Path $includeRoot 'winapi') -I $includeRoot -DSA_LIBRARY_TESTING -o (Join-Path $buildRoot 'assist_host_test.exe') (Join-Path $taskRoot 'tests\assist_host_test.c') (Join-Path $taskRoot 'src\sas_engine.c') (Join-Path $taskRoot 'src\sas_library.c') (Join-Path $taskRoot 'src\sas_assist.c') (Join-Path $taskRoot 'src\sas_shortcuts.c') (Join-Path $taskRoot 'build-tools\comctl32.def') -luser32 -lgdi32
if ($LASTEXITCODE -ne 0) { Stop-Build 'Assist native compilation failed.' }
New-Item -ItemType Directory -Path (Join-Path $buildRoot 'tests') -Force | Out-Null
Push-Location -LiteralPath $buildRoot
try {
    & (Join-Path $buildRoot 'assist_host_test.exe')
    if ($LASTEXITCODE -ne 0) { Stop-Build 'Assist native tests failed.' }
} finally {
    Pop-Location
}
& $compiler -Wall -Werror -I (Join-Path $includeRoot 'winapi') -I $includeRoot -o (Join-Path $buildRoot 'shortcuts_host_test.exe') (Join-Path $taskRoot 'tests\shortcuts_host_test.c') (Join-Path $taskRoot 'src\sas_shortcuts.c') (Join-Path $taskRoot 'build-tools\comctl32.def') -luser32 -lgdi32
if ($LASTEXITCODE -ne 0) { Stop-Build 'Direct shortcut test compilation failed.' }
& (Join-Path $buildRoot 'shortcuts_host_test.exe')
if ($LASTEXITCODE -ne 0) { Stop-Build 'Direct shortcut tests failed.' }
$releaseRoot = Join-Path $taskRoot 'release'
New-Item -ItemType Directory -Path $releaseRoot -Force | Out-Null
$releasePlugin = Join-Path $releaseRoot 'SASOutline.dll'
Copy-Item -LiteralPath $pluginFile -Destination $releasePlugin
Get-FileHash -LiteralPath $releasePlugin -Algorithm SHA256 | Select-Object Path, Hash
