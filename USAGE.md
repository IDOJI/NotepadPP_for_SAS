# Usage guide

## Windows

The portable opens in the minimal workspace. The right panel has **Outline** and **Macro** tabs. In **Outline**, type a section name in the highlighted **Find a section** field; **Depth**, **Expand all**, and **Collapse all** sit below. In **Macro**, the same field searches macro definitions in source order; click a result to move the editor to its `%MACRO` line. Use **⋯** for structure, diagnostics, references, the macro library, expanding the current section, outline font size, docking, settings, and shortcuts. Use **SAS** for editor commands. Choose a palette from **View → Theme** or the **Theme** button next to search, then select **Save & Close**. **SAS Light** and **SAS Sand** use a light editor, tabs, menu, and title bar. **SAS Dark**, **SAS Dawn**, and **SAS Forest** use a dark window. After closing the app, run `NotepadSASPortable.exe --full` to use the complete Notepad++ workspace with the same profile.

Right-click a macro name and choose **매크로 코드 복사** to copy its definition from `%MACRO` through `%MEND;`.

Press **Alt+Shift+R** or click **Read only** in the Windows outline to lock the current document. A large check mark and an orange highlight show that the current tab is locked. Windows High Contrast uses the system highlight color. You can still navigate sections, search, and copy code. Use the same shortcut or click **Read only** again to resume editing. Files marked read-only by Windows show the same highlight with the control disabled.

In the Windows portable, press **Ctrl+S** to save pending edits while **Read only** is on. The editor stays locked after saving. Windows file permissions still apply.

SAS Outline shows section comments in a dockable Notepad++ panel. It recognizes separator comments, star banners, and `#` hierarchy markers inside SAS block comments. The marker syntax remains valid SAS comments and is hidden from the displayed outline labels.

On a blank SAS line in Windows, type `#` and press **Space**. The editor adds two borders of 90 equals signs and places the caret inside the middle comment. Type the title there. Clicking that section in the outline shows its upper border at the top of the editor and moves the caret to the title. Use `##` through `######` followed by **Space** for single-line subheadings.

For a separator, type four or more copies of `-`, `=`, or `#` on their own line between statements and press **Enter**. The editor uses at least 196 of the typed character in a SAS statement comment and starts the next line at the same indentation. If you type `# ====` from a blank line, **Space** opens the heading and the equals signs go in its title.

Heading and separator shortcuts also work in existing SAS files over 4 MB. When automatic semicolons are enabled, pressing **Enter** after a decorated statement comment such as `*====`, `*----`, or `**** Title` adds the closing semicolon.

The following single SAS statement comment also creates a level-one (`#`) section named `2. DATA IMPORTING`. Both borders must meet the configured minimum equals count, and the semicolon belongs only on the final border:

```sas
*===========================================================================================================================*
*   2. DATA IMPORTING
*===========================================================================================================================*;
```

All three lines use the same full-line highlight as a `/* # Title */` section. The opening `*===*` border stays open when you press **Enter** so you can type the title and finish the comment on the lower border.

Both two-line formats below create level-two (`##`) sections. The equals border uses the section minimum equals count; the stars-only border uses the subsection minimum stars count. A space after the title's initial `*` is optional. End the title with a semicolon; the equals border has no semicolon, while the stars-only border does:

```sas
*===========================================================================================================================*
*기초정보: 분석대상자군 정보, 임상시험 현황 정보, 선정제외기준, 기초정보 등;

****************************************************************************************************;
* 부모의 키 SDS 계산 위한 IMPORT;
```

These headings nest below the preceding level-one section. Thin branches in the outline connect each parent to its nested sections. Selecting, copying, or moving a section includes its border and descendants and stops before the next same-or-higher-level heading.

Outline headings default to 15 points. Choose **⋯ > Outline Font Size** to change the size. Windows keeps the saved size when you update. Right-click a heading to rename/delete it, exclude it from Expand All, or copy its complete code block including descendants.

Hold **Shift** while turning the mouse wheel to scroll long headings or pinned file paths horizontally. Turning the wheel up moves left, and turning it down moves right.

Type part of a heading in **Find a section** to see matching titles in document order, including titles inside collapsed branches. The results area is empty when there are no matches. Press **Enter** in the search field to select the next result or click a result to jump to its code. Clear the field or press **Esc** to restore the hierarchy and its fold state. Clear the search to drag sections or use the fold controls.

In the minimal workspace, drag a hash subsection (`##` through `######`) to the top or bottom edge of a same-level row to move it before or after that section. Its descendants move with it. Press **Ctrl+Z** to undo the move.

Drop a subsection onto a shallower heading to move it directly under that heading while keeping its level. For example, drop a `##` subsection onto a `#` heading to move it under that parent as `##`. The target row is highlighted. For moves between headings of the same level, the insertion line indicates before or after.

Right-click a hash heading and choose **# 추가 (한 단계 아래)** or **# 제거 (한 단계 위)** to change its level in place. Moving from level 1 to level 2 removes the banner borders and the title's edge color markers. Moving from level 2 to level 1 adds 90-character equals borders and prefixes the title with `@@@@`. The commands adjust descendants by default. Clear **Adjust Child Heading Levels** in the **⋯** menu to change only the selected title. A change is refused if it would push any affected title outside levels 1–6 or require changing a legacy heading's level. Each successful change can be undone in one step.

Dragging in the Windows outline preserves heading levels. In the full workspace and standalone plugin, the **하위 섹션 함께 이동** checkbox controls whether descendants are included in drag and level changes.

### Outline collapse and expansion

These controls show or hide descendant titles in the outline list. They do not delete or change SAS source.

| Control | What it does |
| --- | --- |
| 전체 접기 (Collapse All) | Collapses every branch, leaving the top-level `#` headings visible. |
| 전체 펼치기 (Expand All) | Expands branches according to the dropdown below the buttons. |
| 현재 섹션 펼치기 (Expand Current Section) | Expands the section containing the code cursor and all its descendants, regardless of the dropdown limit or its Expand All exclusion. |

Click the open or closed padlock beside a heading to keep its current expanded or collapsed state when you use **Expand all** or **Collapse all**. Click it again to unlock that heading. You can still use the heading's arrow to change a locked heading manually; the new state becomes the state the bulk controls preserve. Locks are kept separately for each open document during the current session.

In the minimal workspace, choose **Depth: All** or a level from 1 to 6 and click **Expand all**. The full workspace shows the same setting as a dropdown. Changing the depth alone saves the setting without changing the current outline. The selected level's headings remain visible; their descendants are hidden:

| Dropdown value | Titles shown after Expand All |
| --- | --- |
| 전체 펼치기 제한: 없음 | All heading levels. |
| # (1단계)부터 접기 | `#` titles only. |
| ## (2단계)부터 접기 | `#` and `##` titles; `###` and deeper titles are hidden. |
| ### (3단계)부터 접기 | `#`, `##`, and `###` titles. |

Levels 4–6 follow the same rule. Use a heading's arrow to expand or collapse just that branch. An item checked **전체 펼치기에서 제외** in the context menu remains collapsed during Expand All, even with no level limit. Uncheck the item to include it again, or use Expand Current Section to open it explicitly.

### Editing aids and shortcuts

### File navigation (Windows portable)

The top of the outline contains **Pinned SAS files** and **Open files**. Click **+**, paste the full drive path of an existing `.sas` file, and choose **Register**. You can pin up to 10 files. Click a shortcut or press **Enter** to open the original file in the editor. Right-click a shortcut to change its path, show its full path, or unpin it; unpinning never deletes the file. Duplicate paths and invalid or non-SAS files are rejected. If a pinned path becomes unavailable, its shortcut stays registered and the row is highlighted in red until the file is accessible again or you correct the path. Shortcuts are retained in the local SASOutline settings across sessions and portable upgrades.

**Pinned SAS files** sorts automatically by file name, regardless of capitalization. Numbers sort by value, so `Report 9.sas` appears before `Report 10.sas`. For matching names, the full path determines the order.

The **Open files** list shows the current number of tabs and highlights the active file; click a row to activate that tab. Long file names and paths are horizontally scrollable, with the file name first. If both editor views are open, L/R identifies the view. Click either section header to collapse its list and reclaim outline space. The normal horizontal tab strip remains available.

To pin an open `.sas` file, drag its row from **Open files** onto the **Pinned SAS files** heading or the list below it. The heading also accepts drops when the list is empty or collapsed. A successful drop opens the pinned list and leaves the current editor tab in place. The same limit of 10 files and duplicate checks apply. Press **Esc** to cancel a drag.

In the portable app, **Ctrl+Tab** selects the next tab in tab-bar order and **Ctrl+Shift+Tab** selects the previous tab. In a single editor view, the last tab wraps to the first and the first wraps to the last. In an existing Notepad++ installation, open **Settings > Preferences > MISC.** and clear **Enable** under **Document Switcher (Ctrl+TAB)** to use the same behavior.

Drag a document tab outside the editor window and release it to move it into a new window. Restore the editor from maximized mode to make room for the drop on a single monitor. An unsaved tab prompts you to save before moving. The new window uses its own copy of the current settings, and the original window stays open.

Press **Ctrl+Shift+O** to show or hide the SAS Outline panel. The same shortcut reopens a hidden or closed panel and keeps its docked or floating placement. Change the **Show/hide SAS Outline** entry in **Shortcuts** to assign another key. The command is also available under **Plugins > SAS Outline > Show/hide SAS Outline**.

To realign an existing query, place the caret on its `FROM` line and open **SAS > Format and Sections > Format SAS block (indentation)**. The clause keywords line up vertically. Fields on subsequent lines align under the first field after `SELECT`. When `SELECT` is on its own line, fields start one indent level farther in. One Undo restores the original whitespace.

In leading whitespace, **Tab** moves to the next indent stop and **Shift+Tab** moves back to the previous one. For example, with four-column stops, two presses of **Shift+Tab** from column 15 move to columns 12 and 8 (counting from zero). Enter after a block opener and the built-in snippets use the active editor’s tab and indent settings.

The plugin also offers optional editing aids. Select text and press **Ctrl+Shift+C** to comment it; press the same shortcut again with that selection to uncomment it. Open **Settings** in the panel for macro completion, snippets, comment toggling, indentation, structural completion, and related controls. Press **Ctrl+Alt+Shift+S** or click **Shortcuts** to open the shortcut assignment window. Type part of a function name or key combination in **Search** to filter the list. Clear the search to see every command. To change the read-only shortcut, search for **read only**, double-click the shortcut beside **Toggle read only**, then press and release your preferred keys. These are default shortcuts; use the current assignments if you have changed them.

Select adjacent `%LET name = value;` lines or named arguments inside a macro call, then press **Shift+Alt+A** to align the assignment signs. Multiple named arguments on the same line move to separate lines. The command preserves existing indentation and argument values, including commas inside quotes and parentheses. New lines use the editor's indentation and line-ending settings. In the minimal workspace, choose **SAS > Format and Sections > Align Macro Assignments**. One Undo restores the original text.

### Macro completion and templates

On Windows, the default **Smart semicolon** setting adds `;` when you press **Enter** at the end of a complete single-line `%PUT`, `%LET`, `LIBNAME libref "path"`, `FILENAME fileref "path"`, or `ODS RTF CLOSE` statement. For `FILENAME`, the optional `DISK` keyword can precede the quoted path. Select **Off** in **Settings** to disable automatic semicolons.

The setting also completes a `DATA` header with one dataset name, including names with macro references such as `DATA TEMPDAT.&TEMP_NAME.`. Enter adds the semicolon after the name and starts an indented body line. In an empty step, structural completion adds `RUN;` below the caret.

Inside a DATA step, press **Enter** after `DROP VISIT` or `DROP(VISIT)` to produce `DROP VISIT;`. This applies to a single-line DROP statement. Dataset options such as `SET RAWDAT.DM(DROP=VISIT);` retain their own syntax.

The same setting completes standalone macro calls, for example `%TFL_SECTION(TYPE=TABLE, LEVEL=1, START=1)` becomes `%TFL_SECTION(TYPE=TABLE, LEVEL=1, START=1);` when you press **Enter** after the closing parenthesis. Multiline calls are completed only after the outer closing parenthesis. Existing semicolons, macro functions such as `%SYSFUNC`, calls inside expressions, and unfinished argument lists are not changed. One Undo removes the inserted semicolon and newline together.

It also completes `%INCLUDE` (or `%INC`) statements with quoted paths, file references, or aggregate file lists, including supported options such as `/ ENCODING="&FORMAT_ENCODING."` and `/ SOURCE2`. A continued `%INCLUDE` can be completed at the end of its last option. A missing source, unfinished option, unclosed quote, or existing semicolon is left unchanged.

In a call such as `%CHECK_SUBJID(BASE=TEMP.ADSL_CT, DATA=RAW.PM, VISIT=1)`, all three argument names use the theme’s identifier style. The dataset names and numeric value keep their own colors.
Custom macro arguments also use the theme’s dataset color for a standalone `libref.member` value, including values followed by dataset options such as `Y=TEMPDAT.DATASET_CT(DROP=VISIT)`. Caption arguments such as `TITLE` keep their text color.

In a SAS file, type `%ma` and select **%MACRO** using the arrow keys and **Tab / Enter**, or click the candidate. On an otherwise empty line this inserts:

```sas
%MACRO ();

%MEND;
```

The caret starts at the macro name. Type the name, then use **Tab** to move to the parameter list and again to the body. **Shift+Tab** moves back; **Esc** ends parameter navigation. `%DO` inserts a paired `%END`; `%IF` adds a condition and a `%THEN %DO` / `%END` block; `%LET` adds name and value fields. The older `pmacro` + Tab shortcut offers the same definition template. Generated keywords, PROC/DATA snippets, and automatically inserted closing statements use uppercase regardless of the trigger's case. Existing text, user names, and macro parameter defaults keep their original case. Existing indentation and line endings are preserved. One Undo restores the text before template insertion.

On Windows, type `PROC SQL;` and press **Enter**. The caret lands on an indented blank line with `QUIT;` below it, including after a standalone macro call without a semicolon. `PROC DATASETS` also uses `QUIT;`. A DATA step and PROC CONTENTS, FREQ, MEANS, PRINT, REPORT, SORT, SUMMARY and TRANSPOSE use `RUN;`. This applies to a completed opening statement in an empty step. If the step already has a body or closing statement, Enter opens a line for editing. A completed `%MACRO name;` header pairs with `%MEND name;`. A `%DO;` block, including `%IF … %THEN %DO;` and iterative `%DO` loops, pairs with `%END;`.

### PROC templates on Windows

Type `PROC` and a supported procedure name on its own line **without a semicolon**, then press **Enter**. With structural completion enabled, the editor fills in the arguments of an empty step and places the caret in the first field. Use **Tab** and **Shift+Tab** to move between fields. Fill in the values and remove optional statements you don't need before running the SAS program.

For example, `proc sort` followed by **Enter** keeps the case you typed. Fill in the input dataset, output dataset and sort keys in order.

```sas
proc sort
    DATA=
    OUT=;
    BY ;
RUN;
```

For `PROC SQL`, **Enter** creates `SELECT`, `FROM` and `WHERE` fields followed by `QUIT;`. Use `PROC SQL;` with the semicolon for a blank SQL body.

| Task | Supported procedures |
| --- | --- |
| Files and datasets | APPEND, CONTENTS, DATASETS, EXPORT, IMPORT, SORT, SQL, TRANSPOSE |
| Formatting and reporting | FORMAT, PRINT, REPORT, TABULATE |
| Descriptive statistics | FREQ, MEANS, SUMMARY, UNIVARIATE |
| Modeling and statistical tests | GLM, LIFETEST, LOESS, LOGISTIC, MIXED, NPAR1WAY, PHREG |

The IMPORT and EXPORT templates include spreadsheet options. Check `REPLACE` before running them, and remove `SHEET=` for file types such as CSV. For `PROC IMPORT`, the fields start at `DATAFILE=` and continue through `OUT=`, `DBMS=`, `SHEET=` and `GETNAMES=`.

```sas
PROC IMPORT
    DATAFILE=
    OUT=
    DBMS=
    REPLACE;
    SHEET=;
    GETNAMES=;
RUN;
```

### Macro functions

In a SAS expression, type `%SCAN` and press **Enter** to insert `%SCAN(, )`. Type the text argument, then press **Tab** for its position. `%SUBSTR` and `%INDEX` also start with two fields. `%SYSFUNC`, `%UPCASE`, `%LENGTH`, `%EVAL` and `%SYSEVALF` start with one. The Q variants of SYSFUNC, UPCASE, SCAN and SUBSTR use the same fields. You can also select the function from the completion list. Existing arguments stay in place.

For your own macros, add ordinary C: or D: folders in **Settings**, then choose **Apply and rescan**. Choosing an indexed macro inserts its parsed positional and keyword parameters. Identical duplicate signatures are accepted; conflicting definitions insert only the name. Existing arguments after the caret are preserved. Other builtin macro keywords complete their names.

The **SAS keyword / PROC / function completion** option controls builtin candidates. **Complete SAS blocks and macro templates** controls block closers and builtin templates. **Current file and library macro completion** and **Insert macro parameter skeleton** control indexed macro calls. **Tab through snippet parameters** controls field navigation. Comments, strings, inline data, read-only files, multiple selections, and non-SAS files are excluded.

Macro candidates are restored after native character processing and retain the selected item when still valid. Immediate updates reuse a safe cached context without reading the entire document on each character; changed preceding context is checked after a short idle delay. Use **Plugins > SAS Outline > Complete SAS code / macro** to request completion manually. See [COMPLETION.md](COMPLETION.md) for the public GitHub references.

### Editor font and theme

By default, the Windows portable SAS palettes use regular text for code and italic text for comments. Macro commands such as `%LET` use magenta, built-in macro functions such as `%SYSFUNC` use a yellow or gold shade, and user-defined calls such as `%RUN_INIT` are blue. Complete macro variable references such as `&SYSCC.` are teal, including inside double-quoted strings. The shades adapt to light and dark backgrounds.
Parameter names in a `%MACRO` declaration use the regular identifier color, even when they share a name with a SAS statement such as `TITLE`.
In macro calls, plain words in `NAME=`, `TITLE=`, and `LABEL=` values use the same color, including words such as `Set` inside a parenthesized caption.
Inside `%NRSTR(...)`, SAS masks references such as `&TEMP_NAME.`. The editor uses the theme's ordinary text color for the whole argument, including these masked references.
Hash headings are highlighted across the full editor line, including the space beyond the comment. Top-level `#` headings use indigo in dark themes and periwinkle in light themes. Headings from `##` through `######` use progressively lighter amber shades. When a heading has an equals-sign comment border immediately above and below it, both borders share the heading's background. In Deep Black, regular comments and unpaired borders are green.
In the Windows editor, surround two or more consecutive `/* ... */` information lines with `/* ===== */` borders to give the entire block a mint background. Both borders and the space to the right of each comment share the fill.
When indentation guides are enabled, the Windows SAS editor draws a line for each complete indentation step, including immediately before the code.

Open **View > Theme** (or the **Theme** button beside section search). The dialog initially selects **Global Styles > Global override**. Use **Font name** and **Font size** to preview a different editor font, then choose **Save & Close**. **Cancel** restores the original selection. The default is the bundled non-ligature **D2Coding, 12 pt**. The font dropdown also contains fonts installed on the Windows account, such as Monoplex KR, Sarasa Fixed K, JetBrains Mono NL, Cascadia Mono or Consolas when available. The bundled font is registered privately by the editor, without installing a system font.

Under **Global override**, selecting **Font Style > Bold** immediately enables **Force bold choice for all styles** and previews bold across the editor. Use **Save & Close** to save the setting for the selected palette. To set the weight of a single SAS style, turn off **Force bold choice for all styles**, select **SAS** and the style you want to change, then set **Bold**.

Keep **Force font choice for all styles** and **Force font size choice for all styles** enabled to retain the selection when switching palettes, restarting or upgrading the portable. Disable either force option to use the corresponding theme-specific styles. If the selected family is not available, the editor tries D2Coding, then Consolas. The bundled private D2Coding uses GDI rendering; other families use the configured renderer. Outline font size remains a separate setting.

### Advanced recognition settings

The main panel recognizes supported comment headings automatically. For occasional adjustment, open **Settings → 고급 옵션...** (Advanced options). **등호 구분선의 최소 = 개수** sets the minimum equals count (3–30); **별표 제목·구분선의 최소 * 개수** sets the minimum stars count (2–30). Click **적용** (Apply) to save both values and refresh the outline. Closing without Apply discards edits to these controls. Existing saved values are retained; fresh installations default to 4 and 4. Explicit `#` heading levels are independent of these counts. The main panel keeps the **Font** control for text size.

To create a named SAS source file, choose **SAS > New SAS file...** in the minimal workspace or **File > New SAS file...** in the full workspace. Select a folder and name, and the plugin creates and opens it with a `.sas` extension. It refuses to overwrite an existing file. The same command remains available under **Plugins > SAS Outline > New SAS file...**.

For the portable app, use Windows Open with to associate `.sas` files with `NotepadSASPortable.exe` once. Keep this fixed-name EXE in the same location. To update, place a newer versioned EXE such as `NotepadSASPortable-2.60-x64.exe` beside it; the fixed launcher opens the highest newer version. The fixed EXE works by itself when no newer version is present. Each version has separate settings and keeps earlier settings intact.

See [README.md](README.md) for building and installing the plugin.


## macOS

Open one or more `.sas` files with **File > Open**. macOS can group document windows into tabs using the **Window** menu and your tab preferences.

SAS Editor 1.0.1 opens UTF-8 and UTF-16 files with a byte-order mark. For files without a mark, it tries UTF-8 first, then Korean Windows CP949, which includes common EUC-KR text. New documents use UTF-8.

Save and autosave keep the detected encoding, byte-order mark and line endings. If you add a character that CP949 cannot represent, the editor stops the save and identifies the character and line. Replace the character and save again. Your changes stay in the editor until you save or discard them.

- **View > Appearance** switches between SAS Light, Dark, Dawn, Sand, and Forest and remembers the choice.
- **Outline** uses comments such as `/* # Section */` and `/* ## Subsection */`. The filter matches titles and shows each matching item’s ancestry. Clear the filter before dragging headings to reorder sections, or drop a hash heading on another hash heading to nest it. Right-click a heading to copy its code.
- **Structure** lists DATA, PROC, and macro blocks. **Diagnostics** shows static parser findings. Select a row to jump to its source.
- **⌘⇧O** toggles the navigator, **⌘⇧F** filters it, and **⌘F** finds text in the document.
- **⌘/** toggles a SAS comment on the current line or selection. **Edit > Format SAS Indentation** reformats indentation. **Edit > Complete** suggests keywords and macros defined in the current document.

The Mac app supports the editing and navigation commands above. The macro library index and custom shortcut editor are Windows plug-in features.
