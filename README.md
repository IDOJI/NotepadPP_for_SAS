# SAS Outline for Notepad++

SAS Outline is a 64-bit Notepad++ plugin for navigating and editing SAS source. It builds an outline from SAS comments and provides optional SAS-aware editing helpers.

## Features

- Hierarchical sections from configurable `=` separators, star banners, and SAS block comments containing `#` headings. The `#` markers stay inside SAS comments; the outline hides them from displayed titles.
- Click-to-jump, search, current-section marker, fold controls, level-limited expand-all, per-section expand exclusion, drag reorder, rename/delete, and copy section code including descendants.
- Pop-color highlights keyed by `@` count; the markers remain in source and are hidden in outline titles.
- SAS editing assistance for comment toggling, macro library lookup/completion, snippets, indentation, structural pairs, diagnostics, and shortcut configuration.
- This repository contains plugin source, tests, docs, and build tools. It does not contain the bundled Notepad++ application or a prebuilt portable executable.

## Requirements

- Windows x64 and Notepad++ 8.9.8 or a compatible x64 release.
- PowerShell 7 or Windows PowerShell 5.1.

## Build and test

Clone the repository, then run from its root:

```powershell
.\build.ps1
```

On first run, the script extracts the included TinyCC and Windows API header archives, builds the plugin, and runs the parser, editor-assist, outline-host, and shortcut checks. Build outputs are ignored by Git.

## Install

Close Notepad++ before installing, or stage an update while it is open:

```powershell
.\install.ps1
# or, to apply after restarting Notepad++:
.\install.ps1 -StageForRestart
```

For a non-default Notepad++ location, pass `-NotepadDirectory 'C:\Path\To\Notepad++'`. The installer keeps a copy of the previous plugin under the local `backups` directory and checks the installed DLL hash.

## Single-file portable build`r`n`r`nTo create a shareable self-extracting EXE from the official Notepad++ 8.9.8 x64 portable and matching source archives, build the plugin first and run `build-portable-single.ps1`. Supply `-UpstreamZip` and `-SourceZip`. The resulting `release/NotepadSASPortable-2.40-x64.exe` is the only file to share. On each PC it stores the unpacked app and settings under `%LOCALAPPDATA%\\SAS_Notepad_Outline`, away from the EXE directory. The EXE embeds plugin source, synthetic tests, and the matching Notepad++ source archive.`r`n`r`n## Documentation

See [USAGE.md](USAGE.md) for feature usage.

## Third-party components

Build archives are TinyCC 0.9.27 and winapi-full 0.9.27. Their license and notice files are inside the respective archives. Notepad++ and Scintilla are not bundled here; the plugin uses their public plugin and editor message interfaces. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).


