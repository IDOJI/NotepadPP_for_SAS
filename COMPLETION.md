# Macro completion implementation notes

Reviewed on 2026-11-13 for portable 2.60 / plugin 2.47. Research used public repositories and editor documentation. No external implementation or macro collection was copied, and no runtime network service or dependency was added.

## Public references

- The [official SAS extension completion provider](https://github.com/sassoftware/vscode-sas-extension/blob/8f3cb0fa5bb7cf221d348f1ce2c5045d205e2a77/server/src/sas/CompletionProvider.ts) separates completion candidates by SAS context. Its [macro statement metadata](https://github.com/sassoftware/vscode-sas-extension/blob/8f3cb0fa5bb7cf221d348f1ce2c5045d205e2a77/server/data/SASMacroStatements.json) describes `%MACRO` / `%MEND`, `%DO` / `%END`, `%IF`, and `%LET`. Its [procedure snippets](https://github.com/sassoftware/vscode-sas-extension/blob/8f3cb0fa5bb7cf221d348f1ce2c5045d205e2a77/snippets/proc-snippets.json) demonstrate templates with editable fields.
- The [SASjs extension README](https://github.com/sasjs/vscode-extension/blob/f9b78a2cf4b9155e9433ffdbd23a7165cc2befd7/README.md#snippets) describes Base SAS and SASjs Core snippets generated from public sources. This supports keeping language keywords, reusable templates, and user macro signatures distinct. This plugin continues to parse locally configured macro definitions rather than importing a third-party macro library.
- [Scintilla autocompletion](https://scintilla.org/ScintillaDoc.html#Autocompletion) supplies popup selection and cancellation APIs. [SCN_AUTOCSELECTION](https://scintilla.org/ScintillaDoc.html#SCN_AUTOCSELECTION) occurs before insertion; canceling inside that notification lets the plugin replace the prefix with a complete template without native duplicate insertion.

## Resulting behavior

Builtin macro keywords join current-document and published library candidates. Safe macro prefixes update after the complete native input operation, with a posted fallback for direct notifications. A matching popup is retained when its candidate list and selected item are still valid. Whole-document parsing remains deferred for ordinary typing; a bounded prefix read and the unchanged lexical context before the first outstanding edit allow immediate macro updates. If preceding text changed, the existing 180 ms idle analysis validates that context instead.

Selection uses the notification's actual candidate text. `%MACRO`, `%DO`, `%IF`, and `%LET` insert independent templates only on standalone lines and only when structural completion is enabled. Builtin function templates also work inside expressions and preserve an existing argument list. A native popup's `macro` candidate is also recognized after a `%` prefix. Indexed macro calls retain actual signature expansion, duplicate-signature checks, and asynchronous snapshot publication. Existing arguments and code surrounding a prefix are preserved.

Builtin templates preserve line endings and indentation, form one undo action, and expose editable fields through Tab / Shift+Tab. Generated keywords, PROC/DATA snippets, and automatic closing statements use uppercase, including fallback selections from a native lowercase macro popup. Original text, user identifiers, and indexed macro signature defaults retain their case. Comments, quoted strings, inline data, read-only files, multiple carets, rectangular selections, inactive buffers, and non-SAS files retain their guards. Other builtin macro keywords complete names only. SAS is neither compiled nor executed by completion.

## Regression evidence

Synthetic hidden-host checks reproduced missing immediate candidates and missing definition skeletons before the fix. Tests cover each character of mixed-case `%mAcRo` while native completion overwrites the popup, no whole-document reads during those immediate updates, stable selection across idle refresh, keyboard and mouse acceptance, native keyword fallback, one undo group, field navigation, CRLF/tab indentation, preserved arguments, context guards, and disabled options. Existing external-signature, duplicate-definition, background-scan, focus, caret, buffer-switch, and large-document performance tests remain enabled.

Run `build.ps1` for the parser, engine, native plugin-host, assist-host, and shortcut checks. Host simulations validate message handling and edits; they do not claim interactive testing in an existing user session.
