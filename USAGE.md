# Usage guide

SAS Outline shows section comments in a dockable Notepad++ panel. It recognizes separator comments, star banners, and `#` hierarchy markers inside SAS block comments. The marker syntax remains valid SAS comments and is hidden from the displayed outline labels.

The following single SAS statement comment also creates a level-one (`#`) section named `2. DATA IMPORTING`. Both borders must meet the configured minimum equals count, and the semicolon belongs only on the final border:

```sas
*===========================================================================================================================*
*   2. DATA IMPORTING
*===========================================================================================================================*;
```

Use the panel controls to search headings, change outline font size and recognition thresholds, collapse or expand sections, and set a maximum expanded hierarchy level. Right-click a heading to rename/delete it, exclude it from Expand All, or copy its complete code block including descendants. Drag headings to reorder code blocks.

The plugin also offers optional editing aids. Select text and press **Ctrl+Shift+C** to comment it; press the same shortcut again with that selection to uncomment it. Open **Settings** in the panel for macro completion, snippets, comment toggling, indentation, structural completion, and related controls. Press **Ctrl+Alt+Shift+S** or click **Shortcuts** to open the shortcut assignment window. It shows current assignments and accepts new key combinations by double-clicking a shortcut cell and pressing and releasing the desired keys. These are default shortcuts; use the current assignments if you have changed them.

To create a named SAS source file, choose **Plugins > SAS Outline > New SAS file...**, select a folder and name, and the plugin creates and opens it with a `.sas` extension. It refuses to overwrite an existing file.

For the portable app, use Windows Open with to associate `.sas` files with `NotepadSASPortable.exe` once. Keep this fixed-name EXE in the same location. To update, place a newer versioned EXE such as `NotepadSASPortable-2.53-x64.exe` beside it; the fixed launcher opens the highest newer version. The fixed EXE works by itself when no newer version is present. Each version has separate settings and keeps earlier settings intact.

See [README.md](README.md) for building and installing the plugin.
