param(
    [Parameter(Mandatory)][IntPtr]$EditorWindow,
    [Parameter(Mandatory)][string]$Document,
    [Parameter(Mandatory)][string]$EditorBackground,
    [switch]$DeepBlack,
    [ref]$ReferenceProbe
)
$ErrorActionPreference = 'Stop'
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class SasStyleProbe {
    [DllImport("user32", CharSet=CharSet.Unicode)]
    public static extern IntPtr FindWindowEx(IntPtr parent, IntPtr after, string className, IntPtr title);
    [DllImport("user32", CharSet=CharSet.Unicode)]
    public static extern IntPtr SendMessage(IntPtr window, uint message, IntPtr wParam, IntPtr lParam);

    public static long WaitForColor(IntPtr view, int indicator, int position, int expected) {
        var clock = System.Diagnostics.Stopwatch.StartNew();
        do {
            if (SendMessage(view, 2507, (IntPtr)indicator, (IntPtr)position).ToInt32() == expected)
                return clock.ElapsedMilliseconds;
            System.Threading.Thread.Sleep(5);
        } while (clock.ElapsedMilliseconds < 2000);
        throw new Exception("Reference foreground did not update at byte " + position);
    }

    public static long[] MeasureDotEdit(IntPtr view, int indicator, int start, int dot, int column) {
        SendMessage(view, 2160, (IntPtr)dot, (IntPtr)dot); // SCI_SETSEL
        SendMessage(view, 2169, IntPtr.Zero, IntPtr.Zero); // SCI_SCROLLCARET
        WaitForColor(view, indicator, start, column);
        SendMessage(view, 2078, IntPtr.Zero, IntPtr.Zero); // SCI_BEGINUNDOACTION
        try {
            var clock = System.Diagnostics.Stopwatch.StartNew();
            SendMessage(view, 2645, (IntPtr)dot, (IntPtr)1); // SCI_DELETERANGE
            WaitForColor(view, indicator, start, 0);
            long removed = clock.ElapsedMilliseconds;
            clock.Restart();
            SendMessage(view, 0x0102, (IntPtr)46, IntPtr.Zero); // WM_CHAR '.'
            WaitForColor(view, indicator, start, column);
            return new long[] { removed, clock.ElapsedMilliseconds };
        } finally {
            SendMessage(view, 2079, IntPtr.Zero, IntPtr.Zero); // SCI_ENDUNDOACTION
            SendMessage(view, 2176, IntPtr.Zero, IntPtr.Zero); // SCI_UNDO
        }
    }

}
'@

$source = [IO.File]::ReadAllText($Document)
$length = [Text.Encoding]::UTF8.GetByteCount($source)
$view = [IntPtr]::Zero
do {
    $view = [SasStyleProbe]::FindWindowEx($EditorWindow, $view, 'Scintilla', [IntPtr]::Zero)
    if ($view -eq [IntPtr]::Zero) { throw 'No editor view contains the SQL fixture.' }
} until ([SasStyleProbe]::SendMessage($view, 2006, 0, 0).ToInt64() -eq $length) # SCI_GETLENGTH
[SasStyleProbe]::SendMessage($view, 4003, 0, -1) | Out-Null # SCI_COLOURISE
$expected = [Convert]::ToInt32($EditorBackground.Substring(4, 2) + $EditorBackground.Substring(2, 2) + $EditorBackground.Substring(0, 2), 16)
$background = [SasStyleProbe]::SendMessage($view, 2482, 32, 0).ToInt32() # SCI_STYLEGETBACK
if ($background -ne $expected) { throw "Expected editor background $EditorBackground, got COLORREF $background." }
if ([SasStyleProbe]::SendMessage($view, 2133, 0, 0).ToInt32() -ne 4) { # SCI_GETINDENTATIONGUIDES
    throw 'SAS should show a guide for every indentation step when guides are enabled.'
}

function Get-TokenPosition([string]$context) {
    $index = $source.IndexOf($context, [StringComparison]::Ordinal)
    if ($index -lt 0) { throw "Missing fixture text '$context'." }
    return [Text.Encoding]::UTF8.GetByteCount($source.Substring(0, $index))
}

function Wait-ForStyle([int]$position, [int]$expectedStyle) {
    $deadline = [DateTime]::UtcNow.AddSeconds(10)
    do {
        $actual = [SasStyleProbe]::SendMessage($view, 2010, $position, 0).ToInt32() # SCI_GETSTYLEAT
        if ($actual -eq $expectedStyle) { return }
        Start-Sleep -Milliseconds 100
    } while ([DateTime]::UtcNow -lt $deadline)
    throw "Expected style $expectedStyle at byte $position, got $actual."
}

function Assert-ContextStyle([string]$context, [int]$count, [int]$expectedStyle, [int]$offset = 0) {
    $start = (Get-TokenPosition $context) + $offset
    for ($position = $start; $position -lt $start + $count; $position++) {
        $actual = [SasStyleProbe]::SendMessage($view, 2010, $position, 0).ToInt32()
        if ($actual -ne $expectedStyle) { throw "Expected style $expectedStyle in '$context' at byte $position, got $actual." }
    }
}

function Assert-TokenStyle([int]$style, [string[]]$tokens) {
    foreach ($token in $tokens) {
        Assert-ContextStyle $token ([Text.Encoding]::UTF8.GetByteCount($token)) $style
    }
}

$table = (Get-TokenPosition 'LIBNAME TABLE') + 8
Wait-ForStyle $table 6
# The native lexer may run again without a text edit.
[SasStyleProbe]::SendMessage($view, 4003, 0, -1) | Out-Null
Wait-ForStyle $table 6
Assert-TokenStyle 15 @('proc', 'sql', 'create', 'table', 'as', 'SeLeCt', 'from', 'LEFT', 'join', 'on', 'and', 'order', 'BY', 'quit', 'label')
Assert-TokenStyle 6 @('work', 'summary', 'DM', 'EN', 'visit', 'subjects', 'id')
Assert-TokenStyle 3 @('/* Query example */', '/* #NoSpace */', '/* # */', '/* # Inline note */', '/* ======= */')
Assert-TokenStyle 17 @('/* # Fold test */')
Assert-TokenStyle 18 @('/* ## Child */')
Assert-TokenStyle 19 @('/* ### Grandchild */')
Assert-TokenStyle 7 @('/* ## Quoted text */')
$border = '/* ' + ('=' * 90) + ' */'
$heading = Get-TokenPosition '/* # Fold test */'
$headingLine = [SasStyleProbe]::SendMessage($view, 2166, $heading, 0).ToInt32() # SCI_LINEFROMPOSITION
$top = [SasStyleProbe]::SendMessage($view, 2167, ($headingLine - 1), 0).ToInt32() # SCI_POSITIONFROMLINE
$bottom = [SasStyleProbe]::SendMessage($view, 2167, ($headingLine + 1), 0).ToInt32()
function Assert-BannerBorders([int]$Expected, [int]$BottomLength = $border.Length) {
    foreach ($start in $top, $bottom) {
        $length = if ($start -eq $bottom) { $BottomLength } else { $border.Length }
        foreach ($offset in 0..($length - 1)) {
            if ([SasStyleProbe]::SendMessage($view, 2010, ($start + $offset), 0).ToInt32() -ne $Expected) {
                throw "Expected banner border style $Expected at byte $($start + $offset)."
            }
        }
    }
}
Assert-BannerBorders 17
$shortBorder = '/* == */'
$changed = $bottom + 5 # Keep two equals signs, below the heading-border minimum.
[SasStyleProbe]::SendMessage($view, 2078, 0, 0) | Out-Null # SCI_BEGINUNDOACTION
try {
    [SasStyleProbe]::SendMessage($view, 2645, $changed, ($border.Length - $shortBorder.Length)) | Out-Null # SCI_DELETERANGE
    [SasStyleProbe]::SendMessage($view, 4003, $changed, ($changed + 1)) | Out-Null
    Assert-BannerBorders 3 $shortBorder.Length
    Assert-TokenStyle 17 @('/* # Fold test */')
} finally {
    [SasStyleProbe]::SendMessage($view, 2079, 0, 0) | Out-Null # SCI_ENDUNDOACTION
    [SasStyleProbe]::SendMessage($view, 2176, 0, 0) | Out-Null # SCI_UNDO
}
[SasStyleProbe]::SendMessage($view, 4003, $changed, ($changed + 1)) | Out-Null
Assert-BannerBorders 17
function Assert-HeadingLineStyle([int]$Line, [int]$Expected) {
    $start = [SasStyleProbe]::SendMessage($view, 2167, $Line, 0).ToInt32() # SCI_POSITIONFROMLINE
    $end = [SasStyleProbe]::SendMessage($view, 2167, ($Line + 1), 0).ToInt32()
    for ($pos = $start; $pos -lt $end; $pos++) {
        if ([SasStyleProbe]::SendMessage($view, 2010, $pos, 0).ToInt32() -ne $Expected) {
            throw "Expected heading style $Expected across line $Line, including whitespace at byte $pos."
        }
    }
}
foreach ($line in ($headingLine - 1)..($headingLine + 1)) { Assert-HeadingLineStyle $line 17 }
Assert-HeadingLineStyle ($headingLine + 2) 18
Assert-HeadingLineStyle ($headingLine + 3) 19
$project = Get-TokenPosition '/* Project: PK summary */'
$projectLine = [SasStyleProbe]::SendMessage($view, 2166, $project, 0).ToInt32()
$projectTop = [SasStyleProbe]::SendMessage($view, 2167, ($projectLine - 2), 0).ToInt32()
$projectBottom = [SasStyleProbe]::SendMessage($view, 2167, ($projectLine + 3), 0).ToInt32()
foreach ($line in ($projectLine - 2)..($projectLine + 3)) { Assert-HeadingLineStyle $line 23 }
$projectBorderLength = '/* ============================ */'.Length
$changed = $projectBottom + 5
[SasStyleProbe]::SendMessage($view, 2078, 0, 0) | Out-Null # SCI_BEGINUNDOACTION
try {
    [SasStyleProbe]::SendMessage($view, 2645, $changed, ($projectBorderLength - $shortBorder.Length)) | Out-Null
    [SasStyleProbe]::SendMessage($view, 4003, $changed, ($changed + 1)) | Out-Null
    Assert-TokenStyle 3 @('/* */', '/* Project: PK summary */', '/* Owner: 통계 팀 */', '/* Output: analysis tables */')
    foreach ($position in $projectTop, $projectBottom) {
        if ([SasStyleProbe]::SendMessage($view, 2010, $position, 0).ToInt32() -ne 3) {
            throw 'A broken project information block must clear the highlight from both borders.'
        }
    }
} finally {
    [SasStyleProbe]::SendMessage($view, 2079, 0, 0) | Out-Null # SCI_ENDUNDOACTION
    [SasStyleProbe]::SendMessage($view, 2176, 0, 0) | Out-Null # SCI_UNDO
}
[SasStyleProbe]::SendMessage($view, 4003, $changed, ($changed + 1)) | Out-Null
foreach ($line in ($projectLine - 2)..($projectLine + 3)) { Assert-HeadingLineStyle $line 23 }
Assert-TokenStyle 7 @('"방문 일자"')
Assert-TokenStyle 4 @('0')
Assert-TokenStyle 13 @('abs')
Assert-TokenStyle 12 @('%let')
# All themes use the identifier style for literal macro values, not number/operator styles.
Assert-TokenStyle 6 @('STUDY-05', '1.Analysis', '2.Demographics', 'V1.0', '50%', '2026-12-10', 'LEFT(Text)', 'DATA=work.literal', '*continued', '3.Followup', 'V2.0', 'Final-09')
Assert-ContextStyle 'Sets & 2.Demographics' 1 6 5
Assert-ContextStyle 'continued & 3.Followup' 1 6 10
Assert-TokenStyle 16 @('&cfg_title.', '&&cfg_indirect.', '&_TFL_PUBLISHED.', '&SYSCC.', '&ready',
    '&&quoted_indirect.', '&quoted_ref.', '&SYSERR.', '&_TFL_CLOSE_RC.')
Assert-TokenStyle 12 @('%IF', '%THEN', '%DO', '%PUT', '%LET', '%MACRO', '%MEND', '%INCLUDE')
Assert-TokenStyle 14 @('%SYSFUNC', '%SUPERQ')
Assert-ContextStyle '%eval(47+6)' 5 14
Assert-TokenStyle 11 @('%RUN_INIT', '%NEXT_TFL', '%CHECK_DATASETS')
Assert-ContextStyle '%MACRO RUN_INIT' 8 6 7
Assert-ContextStyle 'NOT &_TFL_PUBLISHED.' 3 5
Assert-ContextStyle 'OR &SYSCC.>4' 2 5
Assert-ContextStyle 'AND &ready' 3 5
Assert-ContextStyle 'PUBLISHED=&_TFL_PUBLISHED.;' 9 6
Assert-ContextStyle '&&quoted_indirect..' 1 7 '&&quoted_indirect.'.Length
Assert-ContextStyle '&quoted_ref."' 1 7 '&quoted_ref.'.Length
Assert-TokenStyle 7 @('&literal_ref.')
Assert-TokenStyle 3 @('&comment_ref.')
Assert-TokenStyle 3 @('/* value comment */')
Assert-TokenStyle 7 @('"quoted & value"')
Assert-ContextStyle '31+2' 2 4
Assert-ContextStyle '31+2' 1 5 2
Assert-ContextStyle '987 + 4' 3 4
Assert-ContextStyle '987 + 4' 1 5 4
Assert-ContextStyle 'if a & b' 1 5 5
Assert-ContextStyle 'data work.let_followup' 4 15
# Recolour from the middle of a continued %LET value.
$letContinuation = Get-TokenPosition '3.Followup'
[SasStyleProbe]::SendMessage($view, 4003, ($letContinuation + 2), -1) | Out-Null
Assert-TokenStyle 6 @('3.Followup', 'V2.0', 'Final-09')
Assert-ContextStyle 'data work.let_followup' 4 15
Assert-TokenStyle 14 @('%NRSTR')
Assert-TokenStyle 6 @('DLTS-05_TFLs Program(V1.0)_1.Analysis Sets & 2.Demographics_&TEMP_NAME.',
    '(masked &no_expand. &&mask_suffix.. R&D %) literal); 3.Mask')
Assert-ContextStyle '&TEMP_NAME.)' 1 5 '&TEMP_NAME.'.Length
Assert-ContextStyle ')&TEMP_NAME.;' '&TEMP_NAME.'.Length 16 1
Assert-ContextStyle '47+6' 2 4
Assert-ContextStyle '47+6' 1 5 2
Assert-TokenStyle 16 @('&after_mask.')
# Recolour from inside the multiline macro quote, including its escaped parenthesis.
$maskContinuation = (Get-TokenPosition '&&mask_suffix..') + 3
[SasStyleProbe]::SendMessage($view, 4003, $maskContinuation, -1) | Out-Null
Assert-TokenStyle 6 @('(masked &no_expand. &&mask_suffix.. R&D %) literal); 3.Mask')
Assert-TokenStyle 16 @('&after_mask.')
# Compare the SAS identifier and global default foreground colors in the active theme.
if ([SasStyleProbe]::SendMessage($view, 2481, 6, 0) -ne [SasStyleProbe]::SendMessage($view, 2481, 32, 0)) {
    throw 'SAS identifiers do not use the normal text color.'
}
$referenceColor = [SasStyleProbe]::SendMessage($view, 2481, 16, 0).ToInt32()
if ($referenceColor -eq [SasStyleProbe]::SendMessage($view, 2481, 6, 0).ToInt32() -or
    $referenceColor -eq $background) {
    throw 'Macro references must stand out from text and the editor background.'
}
$macroColors = @(11, 12, 14, 16 | ForEach-Object {
    [SasStyleProbe]::SendMessage($view, 2481, $_, 0).ToInt32()
} | Sort-Object -Unique)
if ($macroColors.Count -ne 4) { throw 'Macro calls, commands, functions and references need distinct colors.' }
$headingColor = [SasStyleProbe]::SendMessage($view, 2481, 17, 0).ToInt32()
$commentColor = [SasStyleProbe]::SendMessage($view, 2481, 3, 0).ToInt32()
if ($headingColor -in $commentColor, $background) { throw 'Section headings need a distinct foreground color.' }
if ($DeepBlack -and $commentColor -ne 0x00FF00) { throw 'Deep Black block comments should stay green.' }
if ($DeepBlack -and [SasStyleProbe]::SendMessage($view, 2481, 12, 0).ToInt32() -ne 0xCF34CF) {
    throw 'Deep Black macro keywords should use the original magenta.'
}
$channels = 0, 2, 4 | ForEach-Object { [Convert]::ToInt32($EditorBackground.Substring($_, 2), 16) }
$dark = ($channels[0] * 299 + $channels[1] * 587 + $channels[2] * 114) -lt 128000
$topHeadingFill = if ($dark) { 0x773643 } else { 0xECB4B6 } # BGR COLORREF
if ([SasStyleProbe]::SendMessage($view, 2482, 17, 0).ToInt32() -ne $topHeadingFill) {
    throw 'Top-level sections need the indigo or periwinkle background for the active theme.'
}
$lastBrightness = -1
foreach ($style in 17..22) {
    $fill = [SasStyleProbe]::SendMessage($view, 2482, $style, 0).ToInt32() # SCI_STYLEGETBACK
    if ([SasStyleProbe]::SendMessage($view, 2487, $style, 0) -eq [IntPtr]::Zero) { # SCI_STYLEGETEOLFILLED
        throw "Section heading style $style must fill the line past the text."
    }
    $brightness = 299 * ($fill -band 255) + 587 * (($fill -shr 8) -band 255) + 114 * ($fill -shr 16)
    if ($fill -eq $background -or $brightness -le $lastBrightness) {
        throw "Section heading background must become lighter at each level. Style $style failed."
    }
    $lastBrightness = $brightness
}
if ([SasStyleProbe]::SendMessage($view, 2487, 3, 0) -ne [IntPtr]::Zero) {
    throw 'Ordinary block comments must not fill the full line.'
}
$projectFill = if ($dark) { 0xC9DC8D } else { 0xE2EEC0 } # BGR COLORREF
if ([SasStyleProbe]::SendMessage($view, 2482, 23, 0).ToInt32() -ne $projectFill -or
    [SasStyleProbe]::SendMessage($view, 2487, 23, 0) -eq [IntPtr]::Zero) {
    throw 'Project information must use the mint background across the full line.'
}
foreach ($style in 0..23) {
    $italic = [SasStyleProbe]::SendMessage($view, 2484, $style, 0) -ne [IntPtr]::Zero # SCI_STYLEGETITALIC
    $bold = [SasStyleProbe]::SendMessage($view, 2483, $style, 0) -ne [IntPtr]::Zero # SCI_STYLEGETBOLD
    if ($bold -or $italic -ne ($style -in 1, 2, 3 -or $style -ge 17)) {
        throw "Expected regular SAS code and italic comments. Unexpected font style for SAS style $style."
    }
}
# Replay the continuation of a macro condition after starting inside its reference.
$condition = Get-TokenPosition 'OR &SYSCC.>4'
[SasStyleProbe]::SendMessage($view, 4003, ($condition + 6), -1) | Out-Null
Assert-ContextStyle 'OR &SYSCC.>4' 2 5
Assert-ContextStyle 'OR &SYSCC.>4' 7 16 3

Assert-ContextStyle 'LEFT join' 4 15
Assert-ContextStyle 'RIGHT OUTER' 5 15
Assert-ContextStyle 'LeFt (' 4 13
Assert-ContextStyle 'right(EN' 5 13
Assert-ContextStyle 'left /*' 4 13
Assert-ContextStyle 'Dm ''log;' 2 15
Assert-ContextStyle 'dm output' 2 15
Assert-ContextStyle 'as DM' 2 6 3
Assert-ContextStyle 'DM.id' 2 6
Assert-ContextStyle 'left(comment)' 4 3
Assert-ContextStyle 'right(quoted)' 5 7
Assert-ContextStyle 'left(literal)' 4 7
Assert-TokenStyle 7 @('''"''', '''it''''s a "quoted" value''', '"say ""hello"" to O''Brien"', '"GROUP"')
Assert-ContextStyle "empty = ''" 2 7 8
Assert-TokenStyle 7 @("second ''line'''")
Assert-ContextStyle 'proc contents data=work.example' 4 15
Assert-ContextStyle 'data work.quote_check' 4 15
Assert-ContextStyle 'if name="GROUP"' 2 15
Assert-ContextStyle 'proc print data=work.people' 4 15
Assert-ContextStyle 'vAlUe VISIT' 5 15
Assert-ContextStyle 'vAlUe VISIT' 5 6 6
Assert-ContextStyle 'value value 1' 5 15
Assert-ContextStyle 'value value 1' 5 6 6
Assert-ContextStyle 'invalue visit_in' 7 15
Assert-ContextStyle 'picture visit_pic' 7 15
Assert-TokenStyle 7 @('"등록"', '"VALUE text"')
Assert-ContextStyle 'value = 1;' 5 6
Assert-ContextStyle 'picture = value;' 7 6
Assert-ContextStyle 'DIM(raw_val)' 3 13
Assert-ContextStyle 'UPCASE(STRIP' 6 13
Assert-ContextStyle 'STRIP(raw_val' 5 13
Assert-ContextStyle 'OTHERWISE DO' 9 15
Assert-ContextStyle 'ABORT CANCEL' 6 15 6
Assert-ContextStyle 'otherwise = 0;' 9 6
Assert-ContextStyle 'cancel = 1;' 6 6
Assert-ContextStyle 'dim = strip;' 3 6
Assert-ContextStyle 'dim = strip;' 5 6 6
Assert-TokenStyle 11 @('%CHECK_SUBJID')
Assert-ContextStyle 'BASE=TEMP' 4 6
Assert-ContextStyle 'DATA=RAW.PM' 4 6
Assert-ContextStyle 'VISIT=1' 5 6
Assert-ContextStyle 'VISIT=1' 1 4 6
Assert-ContextStyle 'where=2' 5 6
Assert-ContextStyle 'DaTa /* input */' 4 6
Assert-TokenStyle 11 @('%LEFT_JOIN', '%FULL_JOIN')
$joinArgs = Get-TokenPosition 'BY  = SUBJID'
[SasStyleProbe]::SendMessage($view, 4003, $joinArgs, -1) | Out-Null
Assert-ContextStyle 'X   = TEMPDAT.DATASET_DM' 1 6
Assert-ContextStyle 'Y   = TEMPDAT.DATASET_EN' 1 6
Assert-ContextStyle 'BY  = SUBJID' 2 6
Assert-ContextStyle 'OUT = TEMPDAT.DATASET_DM_EN' 3 6
Assert-ContextStyle 'X   = TEMPDAT.ADCTH_CTHY' 1 6
Assert-ContextStyle 'Y   = RAWDAT.CTH' 1 6
Assert-ContextStyle 'X /* left input */' 1 6
Assert-ContextStyle 'BY %* join keys;' 2 6
Assert-ContextStyle 'DROP=VISIT' 4 15
Assert-ContextStyle 'PP_CONT(VAR, TITLE)' 3 6 8
Assert-ContextStyle 'PP_CONT(VAR, TITLE)' 5 6 13
Assert-ContextStyle 'NAME="&TITLE."' 7 16 6
Assert-ContextStyle 'OX=WHERE PPROTFN' 5 15 3
Assert-ContextStyle 'Table &TABLE_NO.' 5 6
Assert-ContextStyle 'Table &TABLE_NO.' 10 16 6
Assert-ContextStyle 'Set,' 3 6
Assert-ContextStyle 'WHERE GRPNUM IN(1,2)' 5 15
Assert-ContextStyle 'WHERE GRPNUM IN(1,2)' 2 15 13
# A native restyle inside an open caption must recover the enclosing macro call.
$caption = Get-TokenPosition 'Table Set %SYSFUNC(MAX(3,9))'
[SasStyleProbe]::SendMessage($view, 4003, $caption, -1) | Out-Null
Assert-ContextStyle 'Table Set %SYSFUNC(MAX(3,9))' 5 6
Assert-ContextStyle 'Table Set %SYSFUNC(MAX(3,9))' 3 6 6
Assert-ContextStyle 'Table Set %SYSFUNC(MAX(3,9))' 8 14 10
Assert-ContextStyle 'WHERE GRPNUM IN(3,4)' 5 15
Assert-ContextStyle 'TITLE "Output caption"' 5 15
Assert-ContextStyle 'TiTlE,' 5 6
Assert-ContextStyle 'DATA=%STR(note;more)' 4 6
# Restyling near the end of the definition must recover its parameter context.
$formalParameter = Get-TokenPosition 'LABEL=%SYSFUNC(STRIP(&TITLE.))'
[SasStyleProbe]::SendMessage($view, 4003, $formalParameter, -1) | Out-Null # SCI_COLOURISE
Assert-ContextStyle 'LABEL=%SYSFUNC(STRIP(&TITLE.))' 5 6
Assert-ContextStyle 'LABEL=%SYSFUNC(STRIP(&TITLE.))' 8 14 6
Assert-TokenStyle 7 @('"YES"', '"NO"', '"ERROR: Invalid Yes/No value."')
if ($DeepBlack) {
    $colors = @(6, 7, 13, 15 | ForEach-Object {
        [SasStyleProbe]::SendMessage($view, 2481, $_, 0).ToInt32() # SCI_STYLEGETFORE
    } | Sort-Object -Unique)
    if ($colors.Count -ne 4) { throw 'Deep Black needs distinct identifier, string, function and statement colors.' }
}
# Incremental styling restores PROC FORMAT context when it starts inside a statement.
$formatStatement = Get-TokenPosition 'vAlUe VISIT'
[SasStyleProbe]::SendMessage($view, 4003, ($formatStatement + 2), -1) | Out-Null
Assert-ContextStyle 'vAlUe VISIT' 5 15
Assert-ContextStyle 'vAlUe VISIT' 5 6 6
# Re-enter a multiline single-quoted string in the middle of its second line.
$insideLiteral = Get-TokenPosition 'second ''''line'
[SasStyleProbe]::SendMessage($view, 4003, ($insideLiteral + 9), -1) | Out-Null
Assert-TokenStyle 7 @("second ''line'''")
Assert-ContextStyle 'proc contents data=work.example' 4 15
Assert-ContextStyle 'LIBNAME TABLE' 7 15
foreach ($name in 'RAW', 'STAT', 'TEMP', 'TABLE') {
    Assert-ContextStyle "LIBNAME $name" $name.Length 6 8
}
Assert-ContextStyle 'SeLeCt clear' 6 6
Assert-ContextStyle '"&path_table."' 12 16 1
Assert-ContextStyle '"&path_table."' 1 7 13
Assert-ContextStyle 'create table TABLE' 5 15 7
Assert-ContextStyle 'alter table TABLE' 5 15 6
Assert-ContextStyle 'drop table TABLE' 5 15 5
Assert-ContextStyle 'TABLE.results' 5 6
Assert-ContextStyle 'work.TABLE' 5 6 5
# The two reference colors overlay the active theme's identifier font.
$dataset = 0x1000000 -bor $(if ($dark) { 0xD2DA60 } else { 0x606600 }) # BGR COLORREF
$column  = 0x1000000 -bor $(if ($dark) { 0xFFA5C1 } else { 0x8B366A })
$refPos = Get-TokenPosition 'TEMP.ADSL_EN'
$indicator = 0..43 | Where-Object {
    [SasStyleProbe]::SendMessage($view, 2081, $_, 0).ToInt32() -eq 17 -and
    [SasStyleProbe]::SendMessage($view, 2507, $_, $refPos).ToInt32() -eq $dataset
} | Select-Object -First 1
if ($null -eq $indicator) { throw 'Missing dataset foreground on TEMP.ADSL_EN.' }

function Assert-ReferenceColor([string]$context, [int]$expectedValue, [int]$offset = 0) {
    $start = Get-TokenPosition $context
    for ($pos = $start + $offset; $pos -lt $start + $context.Length; $pos++) {
        $actual = [SasStyleProbe]::SendMessage($view, 2507, $indicator, $pos).ToInt32()
        if ($actual -ne $expectedValue) { throw "Unexpected reference color in '$context' at byte $pos." }
    }
}
foreach ($ref in 'TEMP.ADSL_EN', 'TEMP.ADSL_DM', 'RAW.EN', 'work.TABLE', 'TEMP.ADSL_CT', 'RAW.PM',
    'TEMPDAT.DATASET_DM', 'TEMPDAT.DATASET_EN', 'TEMPDAT.DATASET_DM_EN', 'TMPDATA.LEFT_IN',
    'TEMPDAT.ADCTH_CTHY', 'RAWDAT.CTH') { Assert-ReferenceColor $ref $dataset }
Assert-ReferenceColor 'OUT = TEMPDAT.AD' $dataset 6
foreach ($ref in 'BASE.*', 'EN.ICDTC', 'BASE.SUBJID', 'EN.SUBJID', 'EN.VISIT') { Assert-ReferenceColor $ref $column }
foreach ($literal in 'LIBNAME TABLE', 'create table', 'as BASE', '"EN.ICDTC"', '/* BASE.SUBJID */', '1.25', 'BY  = SUBJID', 'DROP=VISIT') {
    Assert-ReferenceColor $literal 0
}

# Removing and retyping the dot changes an ordinary identifier into a column again.
$pos = Get-TokenPosition 'EN.visit'
$removed, $typed = [SasStyleProbe]::MeasureDotEdit($view, $indicator, $pos, ($pos + 2), $column)
if ($removed -ge 500 -or $typed -ge 500) { throw "Reference colors lagged after an edit (remove ${removed}ms, type ${typed}ms)." }
$message = "Visible column on $EditorBackground, dot removed in ${removed}ms and retyped in ${typed}ms."
if ($env:GITHUB_ACTIONS) { Write-Host "::notice::$message" } else { Write-Host $message }
if ($ReferenceProbe) { $ReferenceProbe.Value = @{ View = $view; Indicator = $indicator; Column = $column } }

# Remove the keyword on the preceding line, then undo. TABLE's role must follow each edit.
$keyword = Get-TokenPosition 'LIBNAME /* edit probe */'
$editedTable = Get-TokenPosition 'TABLE clear;'
Wait-ForStyle $editedTable 6
[SasStyleProbe]::SendMessage($view, 2645, $keyword, 7) | Out-Null # SCI_DELETERANGE
try {
    Wait-ForStyle ($editedTable - 7) 15
} finally {
    [SasStyleProbe]::SendMessage($view, 2176, 0, 0) | Out-Null # SCI_UNDO
}
Wait-ForStyle $editedTable 6

# Removing the macro prefix makes the same text an ordinary argument list.
$call = Get-TokenPosition '%CHECK_SUBJID'
$argument = Get-TokenPosition 'DATA=RAW.PM'
[SasStyleProbe]::SendMessage($view, 2645, $call, 1) | Out-Null
try {
    Wait-ForStyle ($argument - 1) 15
} finally {
    [SasStyleProbe]::SendMessage($view, 2176, 0, 0) | Out-Null
}
Wait-ForStyle $argument 6
Write-Host 'Verified dataset and column colors, native SAS styles, recoloring, editing and undo.'
