param(
    [Parameter(Mandatory)][string]$StageDirectory,
    [Parameter(Mandatory)][string]$PaletteFile
)
$ErrorActionPreference = 'Stop'

function Set-WidgetStyle($Document, [string]$Name, [string]$Foreground, [string]$Background) {
    $widget = $Document.SelectSingleNode("/NotepadPlus/GlobalStyles/WidgetStyle[@name='$Name']")
    if (!$widget) { return }
    if ($Foreground) { $widget.SetAttribute('fgColor', $Foreground) }
    if ($Background) { $widget.SetAttribute('bgColor', $Background) }
}

$lightPath = Join-Path $StageDirectory 'stylers.model.xml'
$themeDirectory = Join-Path $StageDirectory 'themes'
$darkPath = Join-Path $themeDirectory 'DarkModeDefault.xml'
$blackPath = Join-Path $themeDirectory 'Deep Black.xml'
$black = [System.Xml.XmlDocument]::new()
$black.PreserveWhitespace = $true
$black.Load($blackPath)
$sas = $black.SelectSingleNode('/NotepadPlus/LexerStyles/LexerType[@name="sas"]')
$sas.SelectSingleNode('WordsStyle[@styleID="13"]').SetAttribute('fgColor', 'CDB2FF')
$sas.SelectSingleNode('WordsStyle[@styleID="7"]').SetAttribute('fgColor', 'FFE2A8')
$blackDefault = $black.SelectSingleNode('/NotepadPlus/GlobalStyles/WidgetStyle[@name="Default Style"]')
$blackDefault.SetAttribute('fontName', 'D2Coding')
$blackDefault.SetAttribute('fontSize', '12')
Set-WidgetStyle $black 'Active tab text' 'FFFFFF' ''
Set-WidgetStyle $black 'Inactive tabs' 'FFFFFF' '333333'
$black.Save($blackPath)

foreach ($theme in (Get-Content -LiteralPath $PaletteFile -Raw -Encoding UTF8 | ConvertFrom-Json)) {
    $document = [System.Xml.XmlDocument]::new()
    $document.PreserveWhitespace = $true
    if ($theme.dark) { $document.Load($darkPath) } else { $document.Load($lightPath) }

    $default = $document.SelectSingleNode('/NotepadPlus/GlobalStyles/WidgetStyle[@name="Default Style"]')
    $oldBackground = $default.GetAttribute('bgColor')
    foreach ($style in $document.SelectNodes("//*[@bgColor='$oldBackground']")) {
        $style.SetAttribute('bgColor', $theme.editor)
    }
    $default.SetAttribute('fontName', 'D2Coding')
    $default.SetAttribute('fontSize', '12')
    Set-WidgetStyle $document 'Default Style' $theme.text $theme.editor
    Set-WidgetStyle $document 'Current line background colour' '' $theme.line
    Set-WidgetStyle $document 'Selected text colour' $theme.text $theme.selection
    Set-WidgetStyle $document 'Multi-selected text color' '' $theme.selection
    Set-WidgetStyle $document 'Caret colour' $theme.accent ''
    Set-WidgetStyle $document 'Line number margin' $theme.muted $theme.sidebar
    Set-WidgetStyle $document 'Bookmark margin' '' $theme.sidebar
    Set-WidgetStyle $document 'Change History margin' '' $theme.sidebar
    Set-WidgetStyle $document 'Fold' $theme.muted $theme.sidebar
    Set-WidgetStyle $document 'Fold active' $theme.accent ''
    Set-WidgetStyle $document 'Fold margin' $theme.sidebar $theme.sidebar
    Set-WidgetStyle $document 'Indent guideline style' $theme.border $theme.editor
    Set-WidgetStyle $document 'White space symbol' $theme.muted ''
    Set-WidgetStyle $document 'Active tab text' $theme.text ''
    Set-WidgetStyle $document 'Active tab focused indicator' $theme.accent ''
    Set-WidgetStyle $document 'Inactive tabs' $theme.text $theme.sidebar

    $colors = @{
        0 = $theme.text; 1 = $theme.comment; 2 = $theme.comment; 3 = $theme.comment
        4 = $theme.number; 5 = $theme.muted; 6 = $theme.text; 7 = $theme.string
        11 = $theme.macro; 12 = $theme.macro; 13 = $theme.function
        14 = $theme.macro; 15 = $theme.keyword
    }
    $sasStyles = $document.SelectNodes('/NotepadPlus/LexerStyles/LexerType[@name="sas"]/WordsStyle')
    if (!$sasStyles.Count) { throw "SAS lexer styles are missing for $($theme.name)." }
    foreach ($style in $sasStyles) {
        $color = $colors[[int]$style.GetAttribute('styleID')]
        if ($color) { $style.SetAttribute('fgColor', $color) }
        $style.SetAttribute('bgColor', $theme.editor)
        $style.SetAttribute('fontStyle', '0')
    }
    $document.Save((Join-Path $themeDirectory "$($theme.name).xml"))
    if ($theme.id -eq 'light') { $document.Save($lightPath) }
    if ($theme.id -eq 'dark') {
        # Make the stock Dark mode switch pick this palette on fresh profiles.
        $document.Save((Join-Path $themeDirectory 'DarkModeDefault.xml'))
    }
}
