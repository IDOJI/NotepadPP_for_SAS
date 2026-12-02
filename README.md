# SAS Outline and SAS Editor

SAS Outline is a 64-bit Notepad++ plugin for Windows. SAS Editor is the native macOS companion. Both use the same parser to build a navigable outline from SAS section comments.

**Windows x64 portable 2.84** · [Download the EXE](https://github.com/IDOJI/NotepadPP_for_SAS/releases/latest/download/NotepadSASPortable.exe) · [Version history](release/versions.json)

The Windows portable starts with a minimal menu, document tabs, and a searchable SAS outline. Use **Depth**, **Expand all**, or **Collapse all** below outline search. Press **Alt+Shift+R** or check **Read only** to lock the current tab while you browse or copy code. Drag a section to the edge of a sibling row to reorder it with its child sections. The **⋯** menu contains view, outline font, and current-section actions. In a local checkout, open `release/NotepadSASPortable.exe`. In Windows Explorer, look under **Properties > Details > Product version** to check the EXE.

To preview the actual Windows interface from any platform, run **Capture Windows portable preview** in GitHub Actions and download its PNG artifact. Select **candidate** to build, test, and capture the selected revision before release. The workflow opens the checked-in portable executable on Windows and captures each SAS theme.

In the Windows outline, click **Template…** beside **Theme…**. Choose a saved `.sas` file to start a new, untitled SAS tab with a copy of its code. The `Templates` folder beside the EXE starts with **DATA step.sas** and **PROC SQL.sas**. Save your own SAS files there to include them in the picker.

## Themes

New Windows portable profiles start in **Deep Black**. Updates import the theme saved in the previous profile.

**SAS Light** uses a cool white editor with blue accents. **SAS Dark** uses ink blue with lavender and mint syntax colors. **SAS Dawn** uses muted plum with peach highlights. **SAS Sand** pairs a warm ivory editor with clay and olive accents. **SAS Forest** pairs deep green with sage and amber syntax colors.

In the Windows minimal workspace, choose a palette with the **Theme** button next to outline search or under **View > Theme**. To darken the window chrome, open **View > Theme > Window Appearance…** and enable Dark Mode. On macOS, choose a palette from **View > Appearance** or the Appearance toolbar button.

## macOS

**SAS Editor 1.0** · [Download the macOS app](https://github.com/IDOJI/NotepadPP_for_SAS/releases/latest/download/SASEditor-macOS.zip)

SAS Editor runs on Apple silicon and Intel Macs with macOS 13 or later. It opens and saves `.sas` files, with native document tabs, line numbers, SAS syntax highlighting, a filterable outline with drag-to-reorder, structural diagnostics, comment toggling, indentation formatting, and keyword and current-file macro completion. Choose **Help > Open SAS Example** to try the editor.

Build with the Apple Command Line Tools:

```sh
./build-macos.sh
```

Open `release/SAS Editor.app` in Finder. The build script creates an ad hoc signature for local use. The Mac app uses its own macOS menus and shortcuts. See [the macOS usage guide](USAGE.md#macos) for its commands and file encodings.

## Windows features

- Qualified dataset names such as `TEMP.ADSL_EN` in `CREATE TABLE` or `FROM` appear in teal. Qualified columns such as `EN.ICDTC`, `BASE.SUBJID` and `BASE.*` appear in purple. Light themes use darker shades of both colors. The Windows editor updates visible references as you type and when you switch tabs.
- In Deep Black, the library name in `LIBNAME TABLE` appears in bold, just like `RAW`. The keyword in `CREATE TABLE` keeps its SQL keyword style.
- Hierarchical sections from configurable `=` separators, star banners, and SAS block comments containing `#` headings. Three-line statement comments framed by `*===*` and `*===*;` also form level-one (`#`) sections. A two-line banner using `*===*` or a stars-only comment above a terminated single-star title forms a level-two (`##`) section. The `#` markers stay inside SAS comments; the outline hides them from displayed titles.
- In PROC SQL, `LEFT JOIN` and `RIGHT OUTER JOIN` use the keyword color. Calls such as `left (name)` and `right(name)` use the function color. The alias declaration in `AS DM` uses ordinary text. The `dm` in `dm 'log; clear';` uses the statement color. The plugin reads these colors from the active SAS lexer styles.
- In PROC FORMAT, `VALUE`, `INVALUE`, and `PICTURE` use the statement color. User-defined format and informat names use the identifier color.
- Click-to-jump, search, current-section marker, hierarchy guides, fold controls, level-limited expand-all, per-section expand exclusion, drag reorder, rename/delete, and copy section code including descendants.
- Toggle the SAS Outline panel with **Ctrl+Shift+O**, including reopening it after closing it. Change the **Show/hide SAS Outline** assignment in Shortcuts if desired.
- Pop-color highlights keyed by `@` count; the markers remain in source and are hidden in outline titles.
- SAS editing assistance for comment toggling (`Ctrl+Shift+C`), macro library lookup/completion, snippets, indentation, structural pairs, diagnostics, and shortcut configuration (`Ctrl+Alt+Shift+S`).
- Press Enter after `PROC SQL;` to start typing on an indented line above `QUIT;`. DATA steps and common procedures also insert their closer. Completing a macro function such as `%SCAN` gives you argument fields with Tab navigation.
- Macro suggestions survive competing native completion during typing. Select `%MACRO` to insert a definition with `%MEND` and Tab stops for name, parameters, and body; `%DO`, `%IF`, and `%LET` also have templates. Generated SAS keywords, snippets, and closing statements use uppercase. Indexed macro calls preserve their defined names, parameter names, and default values.
- Recognition thresholds are available under **Settings > 고급 옵션...** (Advanced options); the portable outline options menu keeps navigation, outline font size, and fold controls.
- Choose **SAS > New SAS file...** in the minimal workspace to create a named `.sas` file. The full workspace also has this command under **File** and **Plugins > SAS Outline**.
- The single-file launcher uses a SAS code-editor icon. It creates `Welcome.sas` beside the launcher. **SAS > Open Example** opens that editable SAS file with a runnable `SASHELP.CLASS` example and a tutorial covering outline syntax, navigation, folding, code-block reordering/copying, settings, macro tools, shortcuts, typing shortcuts for framed titles and separator lines, and `@` colors.

## Windows requirements

- Windows x64 and Notepad++ 8.9.8 or a compatible x64 release.
- PowerShell 7 or Windows PowerShell 5.1.

## Build and test

Clone the repository, then run from its root:

```powershell
.\build.ps1
```

On first run, the script extracts the included TinyCC and Windows API header archives, builds the plugin, and runs the parser, editor-assist, outline-host, and shortcut checks. After the checks pass, the plugin is available at `release/SASOutline.dll`. Build tools and intermediate outputs go under `_local/build/`. Git tracks the portable EXE and its version history under `release/`.

## Install

Close Notepad++ before installing, or stage an update while it is open:

```powershell
.\install.ps1
# or, to apply after restarting Notepad++:
.\install.ps1 -StageForRestart
```

For a non-default Notepad++ location, pass `-NotepadDirectory 'C:\Path\To\Notepad++'`. The installer uses `release/SASOutline.dll`, checks the installed DLL hash, and stores the installation record and any backups under `_local/install/`.

## Single-file portable build

Packaging uses Windows .NET Framework and the official Notepad++ binary and source archives. The SAS palettes are generated from the shared theme file.

Download the [latest NotepadSASPortable.exe for Windows x64](https://github.com/IDOJI/NotepadPP_for_SAS/releases/latest/download/NotepadSASPortable.exe). Versioned downloads are listed under [Releases](https://github.com/IDOJI/NotepadPP_for_SAS/releases).

Install Visual Studio Build Tools with the **Desktop development with C++** workload. Download the official Notepad++ 8.9.8 x64 portable ZIP and matching source ZIP, build `release/SASOutline.dll`, then run `build-portable-single.ps1` with `-UpstreamZip` and `-SourceZip`. Packaging builds the x64 editor from the pinned Notepad++ source with the bundled SAS lexer. Share `release/NotepadSASPortable.exe`: it is a self-contained portable app. Associate `.sas` files with this fixed path once. For updates, place a newer `NotepadSASPortable-<major>.<minor>-x64.exe` alongside it; the fixed launcher chooses the highest newer version without overwriting existing files. Keep the fixed launcher and update EXEs together in the same folder. Each version stores its unpacked app and separate settings under `%LOCALAPPDATA%\SAS_Notepad_Outline`. The launcher creates an editable `Welcome.sas` beside the EXE, available from **SAS > Open Example**. It preserves existing example content and restores the last session, or starts with a blank SAS tab. An explicit document argument opens that document; `--extract-only` prepares the app and welcome file without opening the editor. The EXE includes the plugin source, synthetic tests, and matching Notepad++ source archive. Use `-OutputDirectory` to build into a separate folder while preserving earlier releases. When a fixed launcher already exists in `release`, the build preserves it and prints the path to the refreshed single EXE in a timestamped subfolder of the output directory. Portable build intermediates go under `_local/build/portable/`.
For the full workspace, close the running portable editor normally and run `NotepadSASPortable.exe --full`. The two modes share the current version’s profile. Open Markdown (`.md` or `.markdown`) and other text files with **File > Open** or by dropping them on the EXE. A document launched from Explorer joins the current portable window in either workspace. The SAS outline shows sections for SAS documents. If your fixed launcher is older than 2.68, invoke the newer versioned EXE directly to use `--full`.

On first launch, the new portable verifies a complete local copy of the most recent earlier profile under `%LOCALAPPDATA%\SAS_Notepad_Outline\Backups`. It imports SAS settings, shortcuts, the selected theme, and session tabs with their recovery files. Close the previous editor before migration. The local backup contains a SHA-256 manifest and remains available if migration fails. To roll back to 2.83, close 2.84 and run the [versioned 2.83 executable](https://github.com/IDOJI/NotepadPP_for_SAS/releases/download/portable-v2.83/NotepadSASPortable-2.83-x64.exe) from a separate folder. It uses its original profile. Keep any unsaved source in its original session until you have verified recovery.

The first entry in `release/versions.json` sets the portable version for the build. Each entry records the version, date, and changes, newest first. Historical dates come from the versioned source commits. For a new release, add an entry, update the version at the top of this README, and push the source to `main` before the matching `portable-build-v<major>.<minor>` tag. The workflow publishes the changes as release notes and commits the verified release EXE to `main` at `release/NotepadSASPortable.exe`. Running **Publish Windows portable** manually syncs the latest published EXE again.

## Documentation

See [USAGE.md](USAGE.md) for feature usage and [COMPLETION.md](COMPLETION.md) for the public-source research, completion behavior, and regression coverage.

## Third-party components

Build archives are TinyCC 0.9.27 and winapi-full 0.9.27. Their license and notice files are inside the respective archives. The portable EXE bundles Notepad++ and its editor components. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Private repository and local development

Private origin: https://github.com/IDOJI/NotepadPP_for_SAS.git

Develop in D:\github\NotepadPP_for_SAS on Windows or in ~/Documents/github/NotepadPP_for_SAS on macOS. The previous working copy, local builds, installation records and backups are preserved under the ignored _local/SAS_Notepad_Outline folder. The installed Notepad++ application remains separate from this source repository.

Macro library scanning accepts existing ordinary folders on C: and D:. Other drives, network paths and reparse points remain excluded.
