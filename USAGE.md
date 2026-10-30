# Usage guide

SAS Outline shows section comments in a dockable Notepad++ panel. It recognizes separator comments, star banners, and `#` hierarchy markers inside SAS block comments. The marker syntax remains valid SAS comments and is hidden from the displayed outline labels.

Use the panel controls to search headings, change outline font size and recognition thresholds, collapse or expand sections, and set a maximum expanded hierarchy level. Right-click a heading to rename/delete it, exclude it from Expand All, or copy its complete code block including descendants. Drag headings to reorder code blocks.

The plugin also offers optional editing aids. Open **Settings** in the panel for macro completion, snippets, comment toggling, indentation, structural completion, and related controls. The **Shortcuts** button shows current assignments and accepts new key combinations by double-clicking a shortcut cell.

To create a named SAS source file, choose **Plugins > SAS Outline > New SAS file...**, select a folder and name, and the plugin creates and opens it with a `.sas` extension. It refuses to overwrite an existing file.

For the portable app, use Windows Open with to associate `.sas` files with `NotepadSASPortable.exe` once. Keep this fixed-name EXE in the same location. To update, place a newer versioned EXE such as `NotepadSASPortable-2.51-x64.exe` beside it; the fixed launcher opens the highest newer version. The fixed EXE works by itself when no newer version is present. Each version has separate settings and keeps earlier settings intact.

See [README.md](README.md) for building and installing the plugin.
