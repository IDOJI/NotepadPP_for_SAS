$ErrorActionPreference = 'Stop'
$taskRoot = $PSScriptRoot
$tccArchive = Join-Path $taskRoot 'build-tools\tcc-0.9.27-win64-bin.zip'
$headersArchive = Join-Path $taskRoot 'build-tools\winapi-full-for-0.9.27.zip'
if (-not (Test-Path -LiteralPath (Join-Path $taskRoot 'build-tools\tcc\tcc.exe'))) {
    Expand-Archive -LiteralPath $tccArchive -DestinationPath (Join-Path $taskRoot 'build-tools')
}
if (-not (Test-Path -LiteralPath (Join-Path $taskRoot 'build-tools\winapi-full\winapi-full-for-0.9.27\include\winapi\windows.h'))) {
    $headerStage = Join-Path $taskRoot 'build-tools\winapi-full'
    New-Item -ItemType Directory -Path $headerStage -Force | Out-Null
    Expand-Archive -LiteralPath $headersArchive -DestinationPath $headerStage
}
$compiler = Join-Path $taskRoot 'build-tools\tcc\tcc.exe'
$includeRoot = Join-Path $taskRoot 'build-tools\winapi-full\winapi-full-for-0.9.27\include'
$pluginFile = Join-Path $taskRoot 'dist\SASOutline.dll'
New-Item -ItemType Directory -Path (Join-Path $taskRoot 'dist') -Force | Out-Null
& $compiler -Wall -Werror -o (Join-Path $taskRoot 'tests\parser_test.exe') (Join-Path $taskRoot 'tests\parser_test.c') (Join-Path $taskRoot 'src\sas_outline_parser.c')
if ($LASTEXITCODE -ne 0) { throw 'Parser test compilation failed.' }
& (Join-Path $taskRoot 'tests\parser_test.exe')
if ($LASTEXITCODE -ne 0) { throw 'Parser tests failed.' }
& $compiler -Wall -Werror -o (Join-Path $taskRoot 'tests\comment_test.exe') (Join-Path $taskRoot 'tests\comment_test.c') (Join-Path $taskRoot 'src\sas_outline_parser.c')
if ($LASTEXITCODE -ne 0) { throw 'Comment test compilation failed.' }
& (Join-Path $taskRoot 'tests\comment_test.exe')
if ($LASTEXITCODE -ne 0) { throw 'Comment tests failed.' }
& $compiler -Wall -Werror -o (Join-Path $taskRoot 'tests\engine_test.exe') (Join-Path $taskRoot 'tests\engine_test.c') (Join-Path $taskRoot 'src\sas_engine.c')
if ($LASTEXITCODE -ne 0) { throw 'Engine test compilation failed.' }
& (Join-Path $taskRoot 'tests\engine_test.exe')
if ($LASTEXITCODE -ne 0) { throw 'Engine tests failed.' }
& $compiler -shared -Wall -Werror -I (Join-Path $includeRoot 'winapi') -I $includeRoot -o $pluginFile (Join-Path $taskRoot 'src\SASOutline.c') (Join-Path $taskRoot 'src\sas_outline_parser.c') (Join-Path $taskRoot 'src\sas_engine.c') (Join-Path $taskRoot 'src\sas_library.c') (Join-Path $taskRoot 'src\sas_assist.c') (Join-Path $taskRoot 'src\sas_shortcuts.c') (Join-Path $taskRoot 'build-tools\comctl32.def') -luser32 -lgdi32 -lcomdlg32
if ($LASTEXITCODE -ne 0) { throw 'Plugin compilation failed.' }
& $compiler -Wall -Werror -I (Join-Path $includeRoot 'winapi') -I $includeRoot -o (Join-Path $taskRoot 'tests\plugin_host_test.exe') (Join-Path $taskRoot 'tests\plugin_host_test.c') (Join-Path $taskRoot 'build-tools\comctl32.def') -luser32 -lgdi32
if ($LASTEXITCODE -ne 0) { throw 'Native integration test compilation failed.' }
& (Join-Path $taskRoot 'tests\plugin_host_test.exe') $pluginFile
if ($LASTEXITCODE -ne 0) { throw 'Native integration tests failed.' }
& $compiler -Wall -Werror -I (Join-Path $includeRoot 'winapi') -I $includeRoot -DSA_LIBRARY_TESTING -o (Join-Path $taskRoot 'tests\assist_host_test.exe') (Join-Path $taskRoot 'tests\assist_host_test.c') (Join-Path $taskRoot 'src\sas_engine.c') (Join-Path $taskRoot 'src\sas_library.c') (Join-Path $taskRoot 'src\sas_assist.c') (Join-Path $taskRoot 'src\sas_shortcuts.c') (Join-Path $taskRoot 'build-tools\comctl32.def') -luser32 -lgdi32
if ($LASTEXITCODE -ne 0) { throw 'Assist native compilation failed.' }
& (Join-Path $taskRoot 'tests\assist_host_test.exe')
if ($LASTEXITCODE -ne 0) { throw 'Assist native tests failed.' }
& $compiler -Wall -Werror -I (Join-Path $includeRoot 'winapi') -I $includeRoot -o (Join-Path $taskRoot 'tests\shortcuts_host_test.exe') (Join-Path $taskRoot 'tests\shortcuts_host_test.c') (Join-Path $taskRoot 'src\sas_shortcuts.c') (Join-Path $taskRoot 'build-tools\comctl32.def') -luser32 -lgdi32
if ($LASTEXITCODE -ne 0) { throw 'Direct shortcut test compilation failed.' }
& (Join-Path $taskRoot 'tests\shortcuts_host_test.exe')
if ($LASTEXITCODE -ne 0) { throw 'Direct shortcut tests failed.' }
Get-FileHash -LiteralPath $pluginFile -Algorithm SHA256 | Select-Object Path, Hash
