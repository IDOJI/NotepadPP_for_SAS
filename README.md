# Notepad++ for SAS

**[Download the latest published NotepadSASPortable.exe for Windows x64](https://github.com/IDOJI/NotepadPP_for_SAS/releases/latest/download/NotepadSASPortable.exe)**

Current source version: **3.16**. The download points to the latest published release.

Run the EXE and open a `.sas` file, or choose **SAS > Open Example** to try the editor. The portable includes Notepad++, SAS syntax highlighting, and a searchable outline. Select a section to jump to its code or drag it to reorder it.

[Usage guide](USAGE.md) · [Version history](release/versions.json)

## macOS

SAS Editor runs on Intel and Apple silicon Macs with macOS 13 or later. [Download the latest published macOS app](https://github.com/IDOJI/NotepadPP_for_SAS/releases/latest/download/SASEditor-macOS.zip)

The macOS source version **1.0.1** adds [Korean CP949 and EUC-KR support](USAGE.md#macos).

## Build from source

Codex builds and tests code changes locally. GitHub Actions is disabled. Commits, pushes and tags do not start builds or publish releases. Run these commands from the repository root.

- **macOS** — With Apple Command Line Tools installed, run `./verify-local.sh`. It tests the parser, comment tools and SAS engine, builds and checks the signed Intel and Apple silicon app, runs its self-test and verifies the ZIP. Each run writes to a new `_local/build/mac-check.*` directory. The app uses an ad hoc signature.
- **Windows x64** — Use x64 PowerShell 7.2 or newer, Git, .NET Framework 4.x and Visual Studio with Desktop development with C++. Run `pwsh -File tests/build_windows_candidate.ps1`. It builds the plugin, runs native tests, verifies the pinned Notepad++ downloads and checks both EXEs in `_local/build/candidate-*/package`. The tracked launcher stays unchanged. Add `-PluginOnly` to test the plugin and existing launcher without downloading or rebuilding the editor.
- **Inspect the published EXE** — With PowerShell 7.2 or newer, run `pwsh -File tests/verify_portable_package.ps1` to read the version, embedded files and welcome guide without starting the editor.

Use a clean, isolated Windows test account for the following optional checks. They start editor windows and exercise a test profile.

- Add `-DesktopTests` to the Windows build for extraction and tab tests. With `-PluginOnly`, this tests section typing in the packaged editor using the new DLL.
- For a full candidate, add `-DesktopTests -Preview` for the palette, theme switch and narrow window captures in `windows-preview` under the candidate directory. Add `-BaselineLauncher <path>` with the original versioned 2.71 EXE to test rollback. Its pinned hash is checked before use.

[Third-party notices](THIRD_PARTY_NOTICES.md)
