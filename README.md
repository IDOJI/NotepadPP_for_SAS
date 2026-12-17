# Notepad++ for SAS

**[Download the latest published NotepadSASPortable.exe for Windows x64](https://github.com/IDOJI/NotepadPP_for_SAS/releases/latest/download/NotepadSASPortable.exe)**

Current source version: **3.04**. The download above updates after the release build and verification succeed.

Run the EXE and open a `.sas` file, or choose **SAS > Open Example** to try the editor. The portable includes Notepad++, SAS syntax highlighting, and a searchable outline. Select a section to jump to its code or drag it to reorder it.

[Usage guide](USAGE.md) · [Version history](release/versions.json)

## macOS

SAS Editor runs on Intel and Apple silicon Macs with macOS 13 or later. [Download the latest published macOS app](https://github.com/IDOJI/NotepadPP_for_SAS/releases/latest/download/SASEditor-macOS.zip)

The macOS source version **1.0.1** adds [Korean CP949 and EUC-KR support](USAGE.md#macos).

## Build from source

- **Windows plugin** — Run `.\build.ps1` in PowerShell to build and test. Close Notepad++ and run `.\install.ps1` to install the plugin.
- **macOS app** — Run `./build-macos.sh` with Apple Command Line Tools installed.

[Third-party notices](THIRD_PARTY_NOTICES.md)
