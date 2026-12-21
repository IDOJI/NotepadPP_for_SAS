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

function Set-SasStyles($Document, [bool]$Dark, [string]$Background, [switch]$DeepBlack) {
    $lexer = $Document.SelectSingleNode('/NotepadPlus/LexerStyles/LexerType[@name="sas"]')
    $colors = if ($Dark) {
        @{ 11 = '80AEFF'; 12 = $(if ($DeepBlack) { 'CF34CF' } else { 'E451E4' }); 14 = 'F9E48B'; 16 = '65E0D1' }
    } else {
        @{ 11 = '195DB5'; 12 = '8A147F'; 14 = '795B00'; 16 = '005B54' }
    }
    $headingText = if ($Dark) { 'FFF9ED' } else { '432B10' }
    $headingBackgrounds = if ($Dark) {
        '433677', '764718', '7E4F1D', '865823', '8D6028', '94682D'
    } else {
        'B6B4EC', 'EDC681', 'F0CF90', 'F3D89F', 'F5DDAE', 'F7E3BB'
    }
    $addedStyles = [ordered]@{ '16' = 'MACRO REFERENCE'; '17' = 'SECTION HEADING' }
    foreach ($level in 2..6) { $addedStyles[[string](16 + $level)] = "SECTION HEADING $level" }
    $addedStyles['23'] = 'PROJECT INFORMATION'
    foreach ($id in $addedStyles.Keys) {
        $style = $lexer.SelectSingleNode("WordsStyle[@styleID='$id']")
        if (!$style) { $style = $lexer.AppendChild($Document.CreateElement('WordsStyle')) }
        $style.SetAttribute('name', $addedStyles[$id])
        $style.SetAttribute('styleID', $id)
        $style.SetAttribute('fontName', '')
        $style.SetAttribute('fontSize', '')
        if ($id -eq '23') {
            $style.SetAttribute('fgColor', '123529')
            $style.SetAttribute('bgColor', $(if ($Dark) { '8DDCC9' } else { 'C0EEE2' }))
        } elseif ([int]$id -ge 17) {
            $style.SetAttribute('fgColor', $headingText)
            $style.SetAttribute('bgColor', $headingBackgrounds[[int]$id - 17])
        } else { $style.SetAttribute('bgColor', $Background) }
    }
    $lexer.SelectSingleNode('WordsStyle[@styleID="11"]').SetAttribute('name', 'MACRO CALL')
    foreach ($style in $lexer.SelectNodes('WordsStyle')) {
        $id = [int]$style.GetAttribute('styleID')
        if ($colors.ContainsKey($id)) { $style.SetAttribute('fgColor', $colors[$id]) }
        $style.SetAttribute('fontStyle', $(if ($id -in 1, 2, 3 -or ($id -ge 17 -and $id -le 23)) { '2' } else { '0' }))
    }
}

$lightPath = Join-Path $StageDirectory 'stylers.model.xml'
$themeDirectory = Join-Path $StageDirectory 'themes'
$darkPath = Join-Path $themeDirectory 'DarkModeDefault.xml'
$blackPath = Join-Path $themeDirectory 'Deep Black.xml'
$black = [System.Xml.XmlDocument]::new()
$black.PreserveWhitespace = $true
$black.Load($blackPath)
$sas = $black.SelectSingleNode('/NotepadPlus/LexerStyles/LexerType[@name="sas"]')
$sas.SelectSingleNode('WordsStyle[@styleID="4"]').SetAttribute('fgColor', 'B8E994')
$sas.SelectSingleNode('WordsStyle[@styleID="5"]').SetAttribute('fgColor', 'FFB874')
$sas.SelectSingleNode('WordsStyle[@styleID="13"]').SetAttribute('fgColor', 'CDB2FF')
$sas.SelectSingleNode('WordsStyle[@styleID="7"]').SetAttribute('fgColor', 'FFE2A8')
Set-SasStyles $black $true '000000' -DeepBlack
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
        13 = $theme.function; 15 = $theme.keyword
    }
    $sasStyles = $document.SelectNodes('/NotepadPlus/LexerStyles/LexerType[@name="sas"]/WordsStyle')
    if (!$sasStyles.Count) { throw "SAS lexer styles are missing for $($theme.name)." }
    foreach ($style in $sasStyles) {
        $color = $colors[[int]$style.GetAttribute('styleID')]
        if ($color) { $style.SetAttribute('fgColor', $color) }
        $style.SetAttribute('bgColor', $theme.editor)
    }
    Set-SasStyles $document $theme.dark $theme.editor
    $document.Save((Join-Path $themeDirectory "$($theme.name).xml"))
    if ($theme.id -eq 'light') { $document.Save($lightPath) }
    if ($theme.id -eq 'dark') {
        # Make the stock Dark mode switch pick this palette on fresh profiles.
        $document.Save((Join-Path $themeDirectory 'DarkModeDefault.xml'))
    }
}
