#requires -Version 7.2
# Inspect the managed PE resource as data, even on a non-Windows host.
param(
    [string]$Launcher = (Join-Path $PSScriptRoot '../release/NotepadSASPortable.exe'),
    [string]$Plugin
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$history = Get-Content -LiteralPath (Join-Path $root 'release/versions.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$entry = $history.versions[0]
if ($entry.version -notmatch '^[0-9]+\.[0-9]+$' -or $entry.changes -isnot [array] -or !$entry.changes.Count) {
    throw 'Expected a version and nonempty changes at the start of release/versions.json.'
}
foreach ($change in $entry.changes) {
    if ($change -isnot [string] -or [string]::IsNullOrWhiteSpace($change)) { throw 'Empty release note.' }
}
if ($history.versions.Count -gt 1 -and [version]$entry.version -le [version]$history.versions[1].version) {
    throw 'The first version must be newer than the preceding release.'
}
$file = Get-Item -LiteralPath $Launcher
if ($file.VersionInfo.ProductVersion -cne $entry.version) { throw "Wrong product version in $file." }
$zip = $payload = $null
$pe = [System.Reflection.PortableExecutable.PEReader]::new([IO.File]::OpenRead($file.FullName))
try {
    $metadata = [System.Reflection.Metadata.PEReaderExtensions]::GetMetadataReader($pe)
    foreach ($handle in $metadata.ManifestResources) {
        $resource = $metadata.GetManifestResource($handle)
        if ($metadata.GetString($resource.Name) -cne 'payload.zip') { continue }
        $address = $pe.PEHeaders.CorHeader.ResourcesDirectory.RelativeVirtualAddress + $resource.Offset
        $reader = $pe.GetSectionData([int]$address).GetReader()
        $size = $reader.ReadInt32()
        $payload = [IO.MemoryStream]::new($reader.ReadBytes($size))
        break
    }
    if (!$payload) { throw 'Missing embedded payload.zip.' }
    $zip = [IO.Compression.ZipArchive]::new($payload)
    $files = @{
        'notepad++.exe' = $null
        'plugins/SASOutline/SASOutline.dll' = $Plugin
        'Welcome.sas' = Join-Path $root 'examples/Welcome.sas'
    }
    foreach ($name in $files.Keys) {
        $item = $zip.GetEntry($name)
        if (!$item -or !$item.Length) { throw "Missing or empty payload file: $name" }
        if (!$files[$name]) { continue }
        $stream = $item.Open()
        # A published Windows EXE may contain CRLF while this checkout uses LF.
        # Fresh builds always supply a DLL and require identical input bytes.
        if (!$Plugin -and $name -eq 'Welcome.sas') {
            $text = [IO.StreamReader]::new($stream)
            try { $guide = $text.ReadToEnd() } finally { $text.Dispose() }
            $source = [IO.File]::ReadAllText($files[$name])
            if ($guide.Replace("`r`n", "`n") -cne $source.Replace("`r`n", "`n")) {
                throw 'Bundled Welcome.sas differs from the source.'
            }
            continue
        }
        try { $hash = (Get-FileHash -InputStream $stream -Algorithm SHA256).Hash }
        finally { $stream.Dispose() }
        if ($hash -ne (Get-FileHash -LiteralPath $files[$name] -Algorithm SHA256).Hash) {
            throw "Packaged file differs from build input: $name"
        }
    }
    Write-Host "Verified $($file.Name) $($entry.version) and embedded editor files."
} finally {
    if ($zip) { $zip.Dispose() }
    if ($payload) { $payload.Dispose() }
    $pe.Dispose()
}
