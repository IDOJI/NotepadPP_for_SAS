# Third-party notices

This project includes the upstream TinyCC 0.9.27 binary distribution archive and the winapi-full 0.9.27 header archive under `build-tools/` to make the Windows build reproducible. Retain and consult the license and notice files inside each archive when redistributing those components.

The portable EXE includes Notepad++ 8.9.8, its upstream source archive, the modified Lexilla SAS lexer in `portable/LexSAS.cxx`, and the licenses supplied by Notepad++ and Scintilla. The build script `portable/Build-SasEditor.ps1` modifies the editor to allow saving writable files while the in-app editing lock is on.

Windows portable versions 2.66 and earlier included EnhanceAnyLexer 1.4.1 by Ekopalypse under the MIT license. [Source and releases](https://github.com/Ekopalypse/EnhanceAnyLexer) · [License](portable/EnhanceAnyLexer.LICENSE)

Those releases also included the x64 Microsoft Visual C++ runtime required by EnhanceAnyLexer. [Microsoft Visual C++ redistributable files](https://learn.microsoft.com/en-us/visualstudio/releases/2022/redistribution)

The distinction between SQL join keywords and SAS function calls follows the SAS extension for Visual Studio Code. The portable supplies its own Notepad++ highlighting rules. [SAS SQL grammar](https://github.com/sassoftware/vscode-sas-extension/blob/main/syntaxes/sassql.tmLanguage.json)

The Windows portable includes the unmodified non-ligature D2Coding Regular and Bold faces, version 1.3.3, published by NAVER Corporation under the SIL Open Font License 1.1. The build verifies the official release archive's SHA-256, and packages its OFL.txt with the font files. [Official release](https://github.com/naver/d2-coding-font/releases/tag/VER1.3.3) · [License](https://github.com/naver/d2-coding-font/blob/VER1.3.3/OFL.txt).
