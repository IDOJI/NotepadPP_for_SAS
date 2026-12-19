# Run on the clean Windows release runner with the packaged editor.
param(
    [Parameter(Mandatory)][string]$Launcher,
    [Parameter(Mandatory)][string]$CacheDirectory,
    [switch]$SectionTypingOnly
)
$ErrorActionPreference = 'Stop'
$editorPath = Join-Path $CacheDirectory 'notepad++.exe'
$palettes = Get-Content -LiteralPath (Join-Path $PSScriptRoot '../themes/SASThemes.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$styleCheck = Join-Path $PSScriptRoot 'portable_sas_styles_test.ps1'
$fixture = New-Item -ItemType Directory -Path (Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid()))
$first = Join-Path $fixture.FullName 'first document.sas'
$second = Join-Path $fixture.FullName '두 번째 문서.sas'
$sqlAfterMacro = Join-Path $fixture.FullName 'SQL after macro.sas'
[IO.File]::WriteAllText($sqlAfterMacro, '%CHECK_SUBJID(BASE=TEMP.ADSL_CT, DATA=RAW.PM, VISIT=1)', [Text.UTF8Encoding]::new($false))
$markdown = Join-Path $fixture.FullName '한글 편집 노트.md'
$longExtension = Join-Path $fixture.FullName 'Meeting notes.markdown'
[IO.File]::WriteAllText($markdown, "# 한글 제목`r`n`r`n**First note**`r`n", [Text.UTF8Encoding]::new($false))
[IO.File]::WriteAllText($longExtension, "# Meeting notes`r`n- Second note`r`n", [Text.UTF8Encoding]::new($false))
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'proc_sql_styles.sas') -Destination $first
$border = '/* ' + ('=' * 90) + ' */'
Add-Content -LiteralPath $first -Value "`n$border`n/* # Fold test */ `t`n$border`n`t/* ## Child */  `n/* ### Grandchild */" -Encoding UTF8
$secondProgram = "proc sql;`n" + ("select A.id from work.example as A;`n" * 4000) + 'quit;'
[IO.File]::WriteAllText($second, $secondProgram, [Text.UTF8Encoding]::new($false))

Add-Type @'
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class WorkspaceProbe {
    [StructLayout(LayoutKind.Sequential)]
    private struct Rect { public int Left, Top, Right, Bottom; }
    [StructLayout(LayoutKind.Sequential)]
    private struct Point { public int X, Y; }
    [DllImport("user32.dll")] private static extern bool GetWindowRect(IntPtr window, out Rect bounds);
    [DllImport("user32.dll")] private static extern bool ClientToScreen(IntPtr window, ref Point point);
    [DllImport("user32.dll")] private static extern bool SetForegroundWindow(IntPtr window);
    [DllImport("user32.dll")] private static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] private static extern void mouse_event(uint flags, uint dx, uint dy, uint data, UIntPtr extra);
    [DllImport("user32.dll")] private static extern bool GetClientRect(IntPtr window, out Rect bounds);
    [DllImport("user32.dll")] private static extern IntPtr GetDC(IntPtr window);
    [DllImport("user32.dll")] private static extern int ReleaseDC(IntPtr window, IntPtr dc);
    [DllImport("gdi32.dll")] private static extern int GetPixel(IntPtr dc, int x, int y);
    [DllImport("gdi32.dll")] private static extern int GetDeviceCaps(IntPtr dc, int index);
    [DllImport("user32.dll")] public static extern IntPtr GetMenu(IntPtr window);
    [DllImport("user32.dll")] public static extern IntPtr GetSubMenu(IntPtr menu, int position);
    [DllImport("user32.dll")] public static extern uint GetMenuItemID(IntPtr menu, int position);
    [DllImport("user32.dll")] public static extern int GetMenuItemCount(IntPtr menu);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern int GetMenuString(IntPtr menu, int position, StringBuilder label, int count, uint flags);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern IntPtr GetProp(IntPtr window, string name);
    [DllImport("user32.dll")]
    public static extern IntPtr SendMessage(IntPtr window, uint message, IntPtr wp, IntPtr lp);
    [DllImport("user32.dll", CharSet = CharSet.Unicode, EntryPoint = "SendMessageW")]
    public static extern IntPtr ReadText(IntPtr window, uint message, IntPtr capacity, StringBuilder text);
    [DllImport("user32.dll", CharSet = CharSet.Unicode, EntryPoint = "SendMessageW")]
    public static extern IntPtr SendText(IntPtr window, uint message, IntPtr start, string text);
    public static int FindCommand(IntPtr menu, string caption) {
        for (int i = 0; i < GetMenuItemCount(menu); i++) {
            IntPtr child = GetSubMenu(menu, i);
            if (child != IntPtr.Zero) {
                int id = FindCommand(child, caption);
                if (id != 0) return id;
            } else {
                var label = new StringBuilder(128);
                GetMenuString(menu, i, label, label.Capacity, 0x400);
                if (label.ToString().Split('\t')[0].Replace("&", "") == caption)
                    return (int)GetMenuItemID(menu, i);
            }
        }
        return 0;
    }
    [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr parent, int id);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern IntPtr FindWindowEx(IntPtr parent, IntPtr after, string className, IntPtr title);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr window);
    [DllImport("user32.dll")] public static extern bool IsWindowEnabled(IntPtr window);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern int GetWindowLong(IntPtr window, int index);
    private delegate bool ChildCallback(IntPtr window, IntPtr parameter);
    [DllImport("user32.dll")] private static extern bool EnumChildWindows(IntPtr parent, ChildCallback callback, IntPtr parameter);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr window, uint message, IntPtr wp, IntPtr lp);
    [DllImport("user32.dll")] private static extern bool EnumWindows(ChildCallback callback, IntPtr parameter);
    [DllImport("user32.dll")] private static extern uint GetWindowThreadProcessId(IntPtr window, out uint pid);
    [DllImport("kernel32.dll", SetLastError=true)] private static extern IntPtr OpenProcess(uint access, bool inherit, uint pid);
    [DllImport("kernel32.dll", SetLastError=true)] private static extern IntPtr VirtualAllocEx(IntPtr process, IntPtr address, UIntPtr size, uint allocationType, uint protect);
    [DllImport("kernel32.dll", SetLastError=true)] private static extern bool VirtualFreeEx(IntPtr process, IntPtr address, UIntPtr size, uint freeType);
    [DllImport("kernel32.dll", SetLastError=true)] private static extern bool ReadProcessMemory(IntPtr process, IntPtr address, byte[] buffer, UIntPtr size, out UIntPtr bytesRead);
    [DllImport("kernel32.dll", SetLastError=true)] private static extern bool WriteProcessMemory(IntPtr process, IntPtr address, byte[] buffer, UIntPtr size, out UIntPtr bytesWritten);
    [DllImport("kernel32.dll")] private static extern bool CloseHandle(IntPtr handle);
    public static string StyleFont(IntPtr view, int style) {
        uint pid;
        GetWindowThreadProcessId(view, out pid);
        IntPtr process = OpenProcess(0x38, false, pid);
        if (process == IntPtr.Zero) throw new Exception("Cannot read editor font.");
        IntPtr memory = IntPtr.Zero;
        try {
            var capacity = new UIntPtr(256);
            memory = VirtualAllocEx(process, IntPtr.Zero, capacity, 0x3000, 4);
            if (memory == IntPtr.Zero) throw new Exception("Cannot allocate editor font buffer.");
            SendMessage(view, 2486, (IntPtr)style, memory); // SCI_STYLEGETFONT
            byte[] buffer = new byte[256];
            UIntPtr count;
            if (!ReadProcessMemory(process, memory, buffer, capacity, out count))
                throw new Exception("Cannot read editor font buffer.");
            int end = Array.IndexOf(buffer, (byte)0);
            return Encoding.UTF8.GetString(buffer, 0, end < 0 ? buffer.Length : end);
        } finally {
            if (memory != IntPtr.Zero) VirtualFreeEx(process, memory, UIntPtr.Zero, 0x8000);
            CloseHandle(process);
        }
    }
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    private static extern int GetWindowText(IntPtr window, StringBuilder title, int capacity);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    private static extern int GetClassName(IntPtr window, StringBuilder name, int capacity);
    public static void ReplaceSelection(IntPtr view, string text) {
        uint pid;
        GetWindowThreadProcessId(view, out pid);
        IntPtr process = OpenProcess(0x28, false, pid); // PROCESS_VM_OPERATION | PROCESS_VM_WRITE
        if (process == IntPtr.Zero) throw new Exception("Cannot open the editor for the outline test.");
        IntPtr memory = IntPtr.Zero;
        try {
            byte[] bytes = Encoding.UTF8.GetBytes(text + "\0");
            var size = new UIntPtr((uint)bytes.Length);
            memory = VirtualAllocEx(process, IntPtr.Zero, size, 0x3000, 4);
            UIntPtr written;
            if (memory == IntPtr.Zero || !WriteProcessMemory(process, memory, bytes, size, out written) || written != size)
                throw new Exception("Cannot write the outline fixture into the editor process.");
            SendMessage(view, 2170, IntPtr.Zero, memory); // SCI_REPLACESEL
        } finally {
            if (memory != IntPtr.Zero) VirtualFreeEx(process, memory, UIntPtr.Zero, 0x8000);
            CloseHandle(process);
        }
    }
    public static IntPtr FileNameEdit(IntPtr dialog) {
        IntPtr edit = GetDlgItem(dialog, 0x0480);
        if (edit != IntPtr.Zero && IsWindowVisible(edit)) return edit;
        IntPtr combo = GetDlgItem(dialog, 0x047c);
        EnumChildWindows(combo == IntPtr.Zero ? dialog : combo, (child, unused) => {
            var name = new StringBuilder(64);
            GetClassName(child, name, name.Capacity);
            if (name.ToString() != "Edit" || !IsWindowVisible(child)) return true;
            edit = child;
            return false;
        }, IntPtr.Zero);
        return edit;
    }
    public static IntPtr FindDialog(IntPtr editor, string caption) {
        uint editorPid;
        GetWindowThreadProcessId(editor, out editorPid);
        IntPtr dialog = IntPtr.Zero;
        EnumWindows((window, unused) => {
            uint pid;
            GetWindowThreadProcessId(window, out pid);
            if (pid != editorPid || !IsWindowVisible(window)) return true;
            StringBuilder title = new StringBuilder(80);
            GetWindowText(window, title, title.Capacity);
            if (title.ToString() != caption) return true;
            dialog = window;
            return false;
        }, IntPtr.Zero);
        return dialog;
    }
    public static IntPtr FindOutline(IntPtr window) {
        IntPtr panel = IntPtr.Zero;
        EnumChildWindows(window, (child, unused) => {
            if (GetDlgItem(child, 100) == IntPtr.Zero || GetDlgItem(child, 108) == IntPtr.Zero)
                return true;
            panel = child;
            return false;
        }, IntPtr.Zero);
        return panel;
    }
    public static void OpenListMenu(IntPtr editor, IntPtr panel, IntPtr list, int row) {
        SetForegroundWindow(editor);
        SendMessage(list, 0x0197, (IntPtr)row, IntPtr.Zero);
        int top = SendMessage(list, 0x018E, IntPtr.Zero, IntPtr.Zero).ToInt32();
        int h = SendMessage(list, 0x01A1, IntPtr.Zero, IntPtr.Zero).ToInt32();
        Point p = new Point { X = 5, Y = (row - top) * h + h / 2 };
        Rect bounds;
        if (!GetClientRect(list, out bounds) || h <= 0 || p.Y < 0 || p.Y >= bounds.Bottom)
            throw new Exception("The context menu target is outside the list.");
        if (!ClientToScreen(list, ref p)) throw new Exception("Could not locate the context menu target.");
        int position = (p.X & 65535) | ((p.Y & 65535) << 16);
        if (!PostMessage(panel, 0x007B, list, (IntPtr)position))
            throw new Exception("Could not request the list context menu.");
    }
    public static IntPtr FindButton(IntPtr dialog, string caption) {
        IntPtr button = IntPtr.Zero;
        EnumChildWindows(dialog, (child, unused) => {
            var name = new StringBuilder(64);
            var label = new StringBuilder(128);
            GetClassName(child, name, name.Capacity);
            ReadText(child, 0x000D, (IntPtr)label.Capacity, label);
            if (!IsWindowVisible(child) || label.ToString().Replace("&", "") != caption) return true;
            button = child;
            return false;
        }, IntPtr.Zero);
        return button;
    }
    public static string DialogContents(IntPtr dialog) {
        var contents = new StringBuilder();
        EnumChildWindows(dialog, (child, unused) => {
            var label = new StringBuilder(8192);
            ReadText(child, 0x000D, (IntPtr)label.Capacity, label);
            contents.Append("[").Append(label).Append("] ");
            return true;
        }, IntPtr.Zero);
        return contents.ToString();
    }
    public static string VisibleWindows(IntPtr editor) {
        uint editorPid;
        GetWindowThreadProcessId(editor, out editorPid);
        var info = new StringBuilder();
        EnumWindows((window, unused) => {
            uint pid;
            GetWindowThreadProcessId(window, out pid);
            if (pid != editorPid || !IsWindowVisible(window)) return true;
            var title = new StringBuilder(256);
            var name = new StringBuilder(64);
            GetWindowText(window, title, title.Capacity);
            GetClassName(window, name, name.Capacity);
            info.AppendFormat("[{0}: {1}: enabled={2}] ", name, title, IsWindowEnabled(window));
            return true;
        }, IntPtr.Zero);
        return info.ToString();
    }
    public static IntPtr FindPopupMenu(IntPtr editor) {
        uint editorPid;
        GetWindowThreadProcessId(editor, out editorPid);
        IntPtr menu = IntPtr.Zero;
        EnumWindows((window, unused) => {
            uint pid;
            GetWindowThreadProcessId(window, out pid);
            if (pid != editorPid || !IsWindowVisible(window)) return true;
            var name = new StringBuilder(64);
            GetClassName(window, name, name.Capacity);
            if (name.ToString() != "#32768") return true;
            menu = window;
            return false;
        }, IntPtr.Zero);
        return menu;
    }
    public static void ClickControl(IntPtr control) {
        Rect bounds;
        if (!IsWindowVisible(control) || !IsWindowEnabled(control) ||
            !GetWindowRect(control, out bounds) || bounds.Right <= bounds.Left || bounds.Bottom <= bounds.Top)
            throw new Exception("The dialog button is not ready.");
        if (!SetCursorPos((bounds.Left + bounds.Right) / 2, (bounds.Top + bounds.Bottom) / 2))
            throw new Exception("Could not target the dialog button.");
        System.Threading.Thread.Sleep(100);
        mouse_event(2, 0, 0, 0, UIntPtr.Zero);
        mouse_event(4, 0, 0, 0, UIntPtr.Zero);
    }
    public static void DragListRow(IntPtr editor, IntPtr list, int row, IntPtr target) {
        SendMessage(list, 0x0197, (IntPtr)row, IntPtr.Zero); // LB_SETTOPINDEX
        int top = SendMessage(list, 0x018E, IntPtr.Zero, IntPtr.Zero).ToInt32();
        int height = SendMessage(list, 0x01A1, IntPtr.Zero, IntPtr.Zero).ToInt32();
        var start = new Point { X = 8, Y = (row - top) * height + height / 2 };
        Rect bounds;
        if (!IsWindowVisible(list) || !IsWindowVisible(target) ||
            !ClientToScreen(list, ref start) || !GetWindowRect(target, out bounds))
            throw new Exception("The drag source or target is unavailable.");
        SetForegroundWindow(editor);
        if (!SetCursorPos(start.X, start.Y)) throw new Exception("Could not target the open file row.");
        System.Threading.Thread.Sleep(100);
        mouse_event(2, 0, 0, 0, UIntPtr.Zero);
        try {
            System.Threading.Thread.Sleep(100);
            if (!SetCursorPos((bounds.Left + bounds.Right) / 2, (bounds.Top + bounds.Bottom) / 2))
                throw new Exception("Could not target the pinned files section.");
            System.Threading.Thread.Sleep(100);
        } finally {
            mouse_event(4, 0, 0, 0, UIntPtr.Zero);
        }
        System.Threading.Thread.Sleep(100);
    }
    public static void ChoosePopupRow(IntPtr menu, int row, int count) {
        Rect bounds;
        if (!IsWindowVisible(menu) || !GetWindowRect(menu, out bounds) ||
            bounds.Right <= bounds.Left || bounds.Bottom <= bounds.Top || row < 0 || row >= count)
            throw new Exception("The visible context menu could not be selected.");
        int x = (bounds.Left + bounds.Right) / 2;
        int y = bounds.Top + (bounds.Bottom - bounds.Top) * (2 * row + 1) / (2 * count);
        if (!SetCursorPos(x, y)) throw new Exception("Could not target the visible menu item.");
        System.Threading.Thread.Sleep(100);
        mouse_event(2, 0, 0, 0, UIntPtr.Zero);
        mouse_event(4, 0, 0, 0, UIntPtr.Zero);
    }
    public static bool NavigationLayout(IntPtr panel) {
        // The two lists need room without obscuring the outline search or tree.
        int[] ids = { 175, 177, 178, 179, 108, 100 };
        Rect previous = new Rect();
        for (int i = 0; i < ids.Length; i++) {
            IntPtr control = GetDlgItem(panel, ids[i]);
            Rect current;
            if (!IsWindowVisible(control) || !GetWindowRect(control, out current) ||
                current.Right <= current.Left || current.Bottom <= current.Top ||
                (i > 0 && current.Top < previous.Bottom)) return false;
            previous = current;
        }
        return true;
    }
    public static bool HasSurface(IntPtr control, int color) {
        Rect bounds;
        if (!IsWindowVisible(control) || !GetClientRect(control, out bounds) ||
            bounds.Right < 12 || bounds.Bottom < 12) return false;
        IntPtr dc = GetDC(control);
        if (dc == IntPtr.Zero) return false;
        try {
            int matching = 0;
            for (int y = 1; y < 6; y++)
                for (int x = 1; x < 8; x++)
                    if (GetPixel(dc, bounds.Right * x / 8, bounds.Bottom * y / 6) == color) matching++;
            return matching >= 5;
        } finally { ReleaseDC(control, dc); }
    }
    private static double LinearChannel(int value) {
        double channel = (value & 255) / 255.0;
        return channel <= 0.04045 ? channel / 12.92 : Math.Pow((channel + 0.055) / 1.055, 2.4);
    }
    public static double Luminance(int colorRef) {
        return 0.2126 * LinearChannel(colorRef) + 0.7152 * LinearChannel(colorRef >> 8)
            + 0.0722 * LinearChannel(colorRef >> 16);
    }
    public static bool HasVisibleOutlineText(IntPtr tree) {
        Rect bounds;
        if (!GetClientRect(tree, out bounds)) return false;
        int background = SendMessage(tree, 0x111f, IntPtr.Zero, IntPtr.Zero).ToInt32(); // TVM_GETBKCOLOR
        if (background < 0) return false;
        int indent = SendMessage(tree, 0x1106, IntPtr.Zero, IntPtr.Zero).ToInt32(); // TVM_GETINDENT
        int rowHeight = SendMessage(tree, 0x111c, IntPtr.Zero, IntPtr.Zero).ToInt32(); // TVM_GETITEMHEIGHT
        IntPtr dc = GetDC(tree);
        if (dc == IntPtr.Zero) return false;
        try {
            double surface = Luminance(background);
            int textLeft = 2 * indent + 4; // Skip the expand buttons and hierarchy guides.
            int textRight = Math.Min(bounds.Right, textLeft + 96);
            int bottom = Math.Min(bounds.Bottom, rowHeight);
            int ink = 0;
            for (int y = 2; y < bottom - 2; ++y)
                for (int x = textLeft; x < textRight; ++x) {
                    int pixel = GetPixel(dc, x, y);
                    if (pixel >= 0 && Math.Abs(Luminance(pixel) - surface) > 0.20) {
                        ++ink;
                        if (ink >= 12) return true;
                    }
                }
            return false;
        } finally {
            ReleaseDC(tree, dc);
        }
    }
    public static bool ReadOnlyHasExpectedPixels(IntPtr button, bool locked) {
        Rect bounds;
        if (!GetClientRect(button, out bounds) || bounds.Right < 48 || bounds.Bottom < 16)
            return false;
        IntPtr dc = GetDC(button);
        if (dc == IntPtr.Zero) return false;
        try {
            const int orange = 0x38AEFF, tick = 0x121B26;
            int mid = bounds.Bottom / 2;
            int left = GetPixel(dc, 0, mid);
            int right = GetPixel(dc, bounds.Right - 1, mid);
            if (!locked) return left >= 0 && left == right && left != orange;
            if (left != orange || right < 0 || right == orange) return false;
            int dpi = GetDeviceCaps(dc, 90); // LOGPIXELSY
            int inset = (4 * dpi + 48) / 96, width = (18 * dpi + 48) / 96;
            int top = (bounds.Bottom - width) / 2;
            int ink = 0;
            for (int y = top + 1; y < top + width - 1; ++y)
                for (int x = inset + 1; x < inset + width - 1; ++x)
                    if (GetPixel(dc, x, y) == tick) ++ink;
            return ink >= 8;
        } finally {
            ReleaseDC(button, dc);
        }
    }
}
'@

# Exercise the shipped menu command on the first PROC SQL in proc_sql_styles.sas.
function Assert-SqlIndentation([IntPtr]$Window, [IntPtr]$View) {
    function Sci([int]$Message, [int]$W = 0, [int]$L = 0) {
        [WorkspaceProbe]::SendMessage($View, $Message, $W, $L).ToInt32()
    }
    $sasMenu = [WorkspaceProbe]::GetSubMenu([WorkspaceProbe]::GetMenu($Window), 4)
    $command = 0
    for ($i = 0; $i -lt [WorkspaceProbe]::GetMenuItemCount($sasMenu); $i++) {
        $label = [Text.StringBuilder]::new(128)
        [WorkspaceProbe]::GetMenuString($sasMenu, $i, $label, 128, 0x400) | Out-Null
        if ($label.ToString() -eq 'Format and Sections') {
            $format = [WorkspaceProbe]::GetSubMenu($sasMenu, $i)
            $command = [WorkspaceProbe]::GetMenuItemID($format, 1) # Format SAS block (indentation)
            break
        }
    }
    if (!$command) { throw 'Missing SAS block formatting command.' }
    $tab = Sci 2121
    $indent = Sci 2123
    $useTabs = Sci 2125
    $tabIndents = Sci 2261
    $caret = Sci 2008
    $anchor = Sci 2009
    $length = Sci 2006
    Sci 2078 | Out-Null # SCI_BEGINUNDOACTION
    try {
        Sci 2036 4 | Out-Null # SCI_SETTABWIDTH
        Sci 2122 8 | Out-Null # SCI_SETINDENT
        Sci 2124 1 | Out-Null # SCI_SETUSETABS
        Sci 2260 1 | Out-Null # SCI_SETTABINDENTS
        $pos = Sci 2128 6 # first FROM
        Sci 2160 $pos $pos | Out-Null
        [WorkspaceProbe]::SendMessage($Window, 0x111, $command, 0) | Out-Null
        $clauseX = Sci 2164 0 (Sci 2128 3)
        foreach ($line in 2, 3, 6, 10) {
            $pos = Sci 2128 $line
            if ((Sci 2129 $pos) -ne 8 -or (Sci 2164 0 $pos) -ne $clauseX) {
                throw "SQL clause on line $line did not align at column 8."
            }
        }
        $firstItemX = Sci 2164 0 ((Sci 2128 3) + 7) # SELECT and one space
        foreach ($line in 4, 5) {
            $pos = Sci 2128 $line
            if ((Sci 2129 $pos) -ne 15 -or (Sci 2164 0 $pos) -ne $firstItemX) {
                throw "SQL field on line $line did not align with the first SELECT item."
            }
        }
        Sci 2122 0 | Out-Null # inherit the four-column tab width
        $pos = Sci 2128 4
        Sci 2160 $pos $pos | Out-Null
        foreach ($expected in 12, 8) {
            Sci 2328 | Out-Null # SCI_BACKTAB
            if ((Sci 2127 4) -ne $expected) { throw "Shift+Tab missed column $expected." }
        }
        Sci 2327 | Out-Null # SCI_TAB
        if ((Sci 2127 4) -ne 12) { throw 'Tab did not return to column 12.' }
    } finally {
        Sci 2079 | Out-Null # SCI_ENDUNDOACTION
        if (Sci 2159) { Sci 2176 | Out-Null } # undo the fixture edits
        Sci 2036 $tab | Out-Null
        Sci 2122 $indent | Out-Null
        Sci 2124 $useTabs | Out-Null
        Sci 2260 $tabIndents | Out-Null
        Sci 2160 $anchor $caret | Out-Null
    }
    if ((Sci 2006) -ne $length -or (Sci 2159)) { throw 'SQL alignment probe did not restore the original fixture.' }
}

function Assert-SqlEnter([IntPtr]$View) {
    function Sci([int]$Message, [int]$W = 0, [int]$L = 0) {
        [WorkspaceProbe]::SendMessage($View, $Message, $W, $L).ToInt32()
    }
    $length = Sci 2006
    $caret = Sci 2008
    $anchor = Sci 2009
    Sci 2078 | Out-Null # SCI_BEGINUNDOACTION
    try {
        Sci 2160 $length $length | Out-Null
        if ($length) { Sci 2329 | Out-Null } # SCI_NEWLINE
        foreach ($ch in 'PROC SQL;'.ToCharArray()) { Sci 0x0102 ([int]$ch) | Out-Null }
        $head = Sci 2166 (Sci 2008) # SCI_LINEFROMPOSITION
        Sci 0x0100 13 | Out-Null # WM_KEYDOWN, VK_RETURN
        Sci 0x0102 13 | Out-Null # WM_CHAR
        $body = $head + 1
        if ((Sci 2166 (Sci 2008)) -ne $body -or (Sci 2008) -ne (Sci 2136 $body) -or (Sci 2127 $body) -le 0) {
            throw 'Enter after PROC SQL; did not place the caret on an indented empty line.'
        }
        $first = Sci 2167 ($body + 1)
        if ($first -lt 0 -or (Sci 2006) -ne ($first + 5)) { throw 'Missing generated QUIT; line.' }
        $closer = -join (0..4 | ForEach-Object { [char](Sci 2007 ($first + $_)) })
        if ($closer -cne 'QUIT;') { throw "Unexpected SQL closer '$closer'." }
    } finally {
        Sci 2079 | Out-Null
        if (Sci 2159) { Sci 2176 | Out-Null }
        Sci 2160 $anchor $caret | Out-Null
    }
    if ((Sci 2006) -ne $length -or (Sci 2159)) { throw 'SQL Enter probe did not restore the fixture.' }
}

function Assert-SectionTyping([IntPtr]$View, [switch]$FirstLine) {
    function Sci([int]$Message, [int]$W = 0, [int]$L = 0) {
        [WorkspaceProbe]::SendMessage($View, $Message, $W, $L).ToInt32()
    }
    function Press-Key([int]$Key, [int]$ScanCode) {
        $before = Sci 2006
        $flags = 1 -bor ($ScanCode -shl 16)
        if (![WorkspaceProbe]::PostMessage($View, 0x0100, $Key, $flags) -or
            ![WorkspaceProbe]::PostMessage($View, 0x0101, $Key, ($flags -bor [int]0xc0000000))) {
            throw "Could not queue key $Key."
        }
        $deadline = [DateTime]::UtcNow.AddSeconds(5)
        while ((Sci 2006) -eq $before) {
            if ([DateTime]::UtcNow -gt $deadline) { throw "Key $Key did not edit the saved SAS file." }
            Start-Sleep -Milliseconds 20
        }
    }
    $length = Sci 2006
    $caret = Sci 2008
    $anchor = Sci 2009
    $eol = @("`r`n", "`r", "`n")[(Sci 2030)] # SCI_GETEOLMODE
    Sci 2078 | Out-Null # Group the typing probe for cleanup.
    try {
        Sci 2101 | Out-Null # Close any completion list before relocating the caret.
        $position = if ($FirstLine) { 0 } else { $length }
        Sci 2160 $position $position | Out-Null
        if ((Sci 2008) -ne $position -or (Sci 2009) -ne $position) {
            throw "Could not place caret at $position of $length (first=$FirstLine): caret=$(Sci 2008), anchor=$(Sci 2009), length=$(Sci 2006)."
        }
        Sci 2329 | Out-Null
        if ((Sci 2006) -ne ($length + $eol.Length)) {
            throw "Preparing a blank line at $position of $length (first=$FirstLine) produced $(Sci 2006) bytes and caret $(Sci 2008)."
        }
        if ($FirstLine) { Sci 2160 0 0 | Out-Null }
        $start = Sci 2008
        $positions = @("start=$start")
        $expectedLines = @()
        foreach ($mark in @('-', '=', '#')) {
            foreach ($ch in ($mark * 4).ToCharArray()) { Sci 0x0102 ([int]$ch) | Out-Null }
            Press-Key 13 0x1c # Enter through the Notepad++ message loop
            $positions += "$mark caret=$(Sci 2008) length=$(Sci 2006)"
            $expectedLines += '*' + ($mark * 196) + ';'
        }
        foreach ($comment in @('*====', '*----', '**** Details')) {
            foreach ($ch in $comment.ToCharArray()) { Sci 0x0102 ([int]$ch) | Out-Null }
            Sci 2101 | Out-Null
            Press-Key 13 0x1c
            $expectedLines += $comment + ';'
        }
        # Exercise the real Enter path in an ordinary saved SAS buffer;
        # the full lexical analysis is intentionally bounded to 4 MB.
        if (!$FirstLine -and $length -lt 4MB) {
            foreach ($statement in @('%INCLUDE FMTREF / ENCODING="&FORMAT_ENCODING."', '%inc "formats.sas"',
                    '%INCLUDE FMTREF / SOURCE2;', '%TFL_SECTION(TYPE=TABLE, LEVEL=1, START=1)')) {
                foreach ($ch in $statement.ToCharArray()) { Sci 0x0102 ([int]$ch) | Out-Null }
                Sci 2101 | Out-Null
                Press-Key 13 0x1c
                $expectedLines += if ($statement.EndsWith(';')) { $statement } else { $statement + ';' }
            }
        }
        foreach ($level in 2..6) {
            $lineStart = Sci 2008
            for ($i = 0; $i -lt $level; $i++) { Sci 0x0102 35 | Out-Null } # '#'
            Press-Key 32 0x39
            if ((Sci 2008) -ne ($lineStart + 4 + $level)) {
                $line = Sci 2166 $lineStart # SCI_LINEFROMPOSITION
                $firstByte = Sci 2167 $line # SCI_POSITIONFROMLINE
                $lastByte = Sci 2136 $line # SCI_GETLINEENDPOSITION
                $result = -join ($firstByte..($lastByte - 1) | ForEach-Object { [char]((Sci 2007 $_) -band 255) })
                throw "Level $level in $length bytes (first=$FirstLine): '$result', start=$lineStart, caret=$(Sci 2008)."
            }
            Sci 0x0102 88 | Out-Null # 'X'
            $expectedLines += '/* ' + ('#' * $level) + ' X */'
            Sci 2101 | Out-Null # Cancel completion before moving out of the title.
            $lineEnd = Sci 2136 (Sci 2166 (Sci 2008)) # SCI_GETLINEENDPOSITION
            Sci 2160 $lineEnd $lineEnd | Out-Null
            Sci 2329 | Out-Null
            if ((Sci 2008) -ne ($lineEnd + $eol.Length)) { throw "Could not start the line after level $level." }
        }
        Sci 0x0102 35 | Out-Null # '#'
        Press-Key 32 0x39 # Space
        foreach ($ch in '===='.ToCharArray()) { Sci 0x0102 ([int]$ch) | Out-Null }
        $border = '/* ' + ('=' * 90) + ' */'
        $expectedLines += $border, '/* # ==== */', $border
        $expected = $expectedLines -join $eol
        $expectedCaret = $expected.LastIndexOf('/* # ====', [StringComparison]::Ordinal) + '/* # ===='.Length
        $inserted = (Sci 2006) - $length - $eol.Length
        $actual = for ($i = 0; $i -lt [Math]::Min($inserted, $expected.Length + 32); $i++) { [char]((Sci 2007 ($start + $i)) -band 255) }
        $actual = -join $actual
        if ($inserted -ne $expected.Length -or $actual -cne $expected -or (Sci 2008) -ne $start + $expectedCaret) {
            $preview = $actual.Replace("`r", '<CR>').Replace("`n", '<LF>') -replace '([-#=])\1{4,}', '$1...'
            throw "Section typing in $length bytes ($positions, inserted=$inserted): '$preview', caret=$((Sci 2008) - $start), expected=$expectedCaret."
        }
    } finally {
        Sci 2101 | Out-Null
        Sci 2079 | Out-Null
        if (Sci 2159) { Sci 2176 | Out-Null }
        Sci 2160 $anchor $caret | Out-Null
    }
    if ((Sci 2006) -ne $length -or (Sci 2159)) { throw 'The section typing probe did not restore the fixture.' }
    Write-Host "Checked all 6 heading levels, 3 divider markers, and 3 decorated comment forms in $length saved bytes (first line: $FirstLine)."
}

function Assert-LargeSectionTyping([IntPtr]$Window, [IntPtr]$View) {
    $large = Join-Path $fixture.FullName 'Large saved program.sas'
    $body = ('*' * 128 + "`r`n") * 33000
    [IO.File]::WriteAllText($large, "/*`r`n$body*/`r`nrun;", [Text.UTF8Encoding]::new($false))
    Start-Process -FilePath $Launcher -ArgumentList ('"' + $large + '"')
    if ((Wait-ForDocument $large).Id -ne $original.Id) { throw 'Section test opened a second editor.' }
    try {
        Assert-SectionTyping $View -FirstLine
        Assert-SectionTyping $View
    } finally { [WorkspaceProbe]::SendMessage($window, 2072, 0, 41003) | Out-Null }
}

function Assert-Workspace([IntPtr]$Window, [int]$Mode) {
    $deadline = [DateTime]::UtcNow.AddSeconds(10)
    do {
        $current = [WorkspaceProbe]::GetProp($Window, 'SASOutline.PortableWorkspace').ToInt32()
        if ($current -ne $Mode) { Start-Sleep -Milliseconds 100 }
    } while ($current -ne $Mode -and [DateTime]::UtcNow -lt $deadline)
    if ($current -ne $Mode) { throw "The portable editor did not enter workspace mode $Mode." }
    $menu = [WorkspaceProbe]::GetMenu($Window)
    $count = [WorkspaceProbe]::GetMenuItemCount($menu)
    if ($Mode -eq 1) {
        $labels = for ($i = 0; $i -lt $count; $i++) {
            $label = [Text.StringBuilder]::new(100)
            [WorkspaceProbe]::GetMenuString($menu, $i, $label, $label.Capacity, 0x400) | Out-Null
            $label.ToString().Replace('&', '')
        }
        if (($labels -join '|') -ne 'File|Edit|Search|View|SAS') { throw "Unexpected minimal menu: $labels" }
        if ([WorkspaceProbe]::SendMessage($Window, 2095, 0, 0) -eq [IntPtr]::Zero) {
            throw 'The native toolbar is visible in the minimal workspace.'
        }
    } elseif ($count -lt 10) { throw 'The full workspace is missing the original application menus.' }
}

function Assert-ReadOnlyHighlight([IntPtr]$button, [bool]$locked) {
    $deadline = [DateTime]::UtcNow.AddSeconds(3)
    do {
        if ([WorkspaceProbe]::ReadOnlyHasExpectedPixels($button, $locked)) { return }
        Start-Sleep -Milliseconds 20
    } while ([DateTime]::UtcNow -lt $deadline)
    throw "Read only did not paint its expected background and check mark (locked=$locked)."
}

function Assert-OutlineReadOnly([IntPtr]$Window, [IntPtr]$View, [string]$Path) {
    $panel = [WorkspaceProbe]::FindOutline($Window)
    $check = [WorkspaceProbe]::GetDlgItem($panel, 167)
    if (![WorkspaceProbe]::IsWindowVisible($check) -or ![WorkspaceProbe]::IsWindowEnabled($check)) {
        throw 'The outline read-only checkbox is missing or disabled for a writable document.'
    }
    function Assert-LockState([int]$Expected) {
        $caption = [Text.StringBuilder]::new(32)
        $expectedCaption = if ($Expected) { 'Read only (on)' } else { 'Read only (off)' }
        $deadline = [DateTime]::UtcNow.AddSeconds(3)
        do {
            [WorkspaceProbe]::ReadText($check, 0x000D, $caption.Capacity, $caption) | Out-Null # WM_GETTEXT
            $locked = [WorkspaceProbe]::SendMessage($View, 2140, 0, 0).ToInt32() # SCI_GETREADONLY
            if ($caption.ToString() -eq $expectedCaption -and $locked -eq $Expected) {
                Assert-ReadOnlyHighlight $check ([bool]$Expected)
                return
            }
            Start-Sleep -Milliseconds 20
        } while ([DateTime]::UtcNow -lt $deadline)
        throw "Expected read-only state $Expected, found '$caption', editor=$locked."
    }
    function Assert-Save([string]$ExpectedText) {
        # Dispatch the same command as Ctrl+S. A rejected save can open a modal dialog.
        if (![WorkspaceProbe]::PostMessage($Window, 0x0111, (0x10000 -bor 41006), 0)) {
            throw 'Could not request Save.'
        }
        $deadline = [DateTime]::UtcNow.AddSeconds(5)
        do {
            $matches = $false
            try { $matches = [IO.File]::ReadAllText($Path) -ceq $ExpectedText } catch [IO.IOException] { }
            if ($matches -and ![WorkspaceProbe]::SendMessage($View, 2159, 0, 0).ToInt32()) { return } # SCI_GETMODIFY
            Start-Sleep -Milliseconds 25
        } while ([DateTime]::UtcNow -lt $deadline)
        throw "Save did not write the expected contents and clear the modified flag for $Path."
    }
    Assert-LockState 0
    $plugins = [WorkspaceProbe]::SendMessage($Window, 2049, 0, 0) # NPPM_GETMENUHANDLE, NPPPLUGINMENU
    $shortcuts = [WorkspaceProbe]::FindCommand($plugins, 'SASOutline Shortcuts')
    $toggle = [WorkspaceProbe]::FindCommand($plugins, 'Toggle read only')
    if (!$shortcuts -or !$toggle) { throw 'The shortcut settings or read-only command is missing.' }
    [WorkspaceProbe]::SendMessage($Window, 2072, 0, $shortcuts) | Out-Null
    $dialog = [WorkspaceProbe]::FindDialog($Window, 'SAS Outline - Shortcuts')
    try {
        $search = [WorkspaceProbe]::GetDlgItem($dialog, 408)
        $table = [WorkspaceProbe]::GetDlgItem($dialog, 401)
        foreach ($query in @('READ ONLY', 'alt+shift+r', 'no such command')) {
            [WorkspaceProbe]::SendText($search, 0x000C, 0, $query) | Out-Null # WM_SETTEXT
            $expected = if ($query -eq 'no such command') { 0 } else { 1 }
            if ([WorkspaceProbe]::SendMessage($table, 0x1004, 0, 0).ToInt32() -ne $expected) {
                throw "Unexpected number of shortcut results for '$query'."
            }
        }
    } finally {
        [WorkspaceProbe]::SendMessage($dialog, 0x0010, 0, 0) | Out-Null # WM_CLOSE
    }
    [WorkspaceProbe]::SendMessage($Window, 0x0111, (0x10000 -bor $toggle), 0) | Out-Null # WM_COMMAND from accelerator
    Assert-LockState 1
    [WorkspaceProbe]::SendMessage($Window, 0x0111, (0x10000 -bor $toggle), 0) | Out-Null
    Assert-LockState 0
    $length = [WorkspaceProbe]::SendMessage($View, 2006, 0, 0).ToInt32()
    $original = [WorkspaceProbe]::SendMessage($Window, 2084, 0, 0) # NPPM_GETCURRENTBUFFERID
    [WorkspaceProbe]::SendMessage($check, 0x00F5, 0, 0) | Out-Null # BM_CLICK
    Assert-LockState 1
    [WorkspaceProbe]::SendMessage($View, 0x0102, 32, 0) | Out-Null # WM_CHAR, space
    if ([WorkspaceProbe]::SendMessage($View, 2006, 0, 0).ToInt32() -ne $length -or
        [WorkspaceProbe]::SendMessage($View, 2159, 0, 0).ToInt32()) { throw 'Typing changed the locked document.' }
    [WorkspaceProbe]::SendMessage($Window, 2072, 0, 41001) | Out-Null # File > New
    Assert-LockState 0
    [WorkspaceProbe]::SendMessage($Window, 2072, 0, 41003) | Out-Null # File > Close
    if ([WorkspaceProbe]::SendMessage($Window, 2084, 0, 0) -ne $original) { throw 'Did not return to the original document.' }
    Assert-LockState 1
    [WorkspaceProbe]::SendMessage($Window, 2072, 0, 42028) | Out-Null # Native read-only command
    Assert-LockState 0
    [WorkspaceProbe]::SendMessage($Window, 2072, 0, 42028) | Out-Null
    Assert-LockState 1
    [WorkspaceProbe]::SendMessage($check, 0x00F5, 0, 0) | Out-Null
    Assert-LockState 0
    $caret = [WorkspaceProbe]::SendMessage($View, 2008, 0, 0)
    $anchor = [WorkspaceProbe]::SendMessage($View, 2009, 0, 0)
    $savedText = [IO.File]::ReadAllText($Path)
    [WorkspaceProbe]::SendMessage($View, 2160, $length, $length) | Out-Null
    [WorkspaceProbe]::SendMessage($View, 0x0102, 32, 0) | Out-Null
    if ([WorkspaceProbe]::SendMessage($View, 2006, 0, 0).ToInt32() -ne $length + 1) { throw 'Typing after unlocking failed.' }
    [WorkspaceProbe]::SendMessage($check, 0x00F5, 0, 0) | Out-Null
    Assert-LockState 1
    Assert-Save ($savedText + ' ')
    Assert-LockState 1
    [WorkspaceProbe]::SendMessage($check, 0x00F5, 0, 0) | Out-Null
    Assert-LockState 0
    [WorkspaceProbe]::SendMessage($View, 2176, 0, 0) | Out-Null # SCI_UNDO
    Assert-Save $savedText
    [WorkspaceProbe]::SendMessage($View, 2160, $anchor, $caret) | Out-Null
    if ([WorkspaceProbe]::SendMessage($View, 2159, 0, 0).ToInt32()) { throw 'Read-only probe left the document modified.' }
}

function Assert-OutlineGuides([IntPtr]$Window) {
    $panel = [WorkspaceProbe]::FindOutline($Window)
    $tree = [WorkspaceProbe]::GetDlgItem($panel, 100)
    if ($tree -eq [IntPtr]::Zero -or ([WorkspaceProbe]::GetWindowLong($tree, -16) -band 0x6) -ne 0x6) {
        throw 'The outline is missing its hierarchy guides.'
    }
    $background = [WorkspaceProbe]::SendMessage($tree, 0x111f, 0, 0).ToInt32() # TVM_GETBKCOLOR
    $line = [WorkspaceProbe]::SendMessage($tree, 0x1129, 0, 0).ToInt32() # TVM_GETLINECOLOR
    if ($line -eq -1 -or $line -eq $background) { throw 'The outline guide color does not follow the active palette.' }
    $mark = [WorkspaceProbe]::SendMessage($tree, 0x1126, 0, 0).ToInt32() # TVM_GETINSERTMARKCOLOR
    $markLight = [WorkspaceProbe]::Luminance($mark) + 0.05
    $bgLight = [WorkspaceProbe]::Luminance($background) + 0.05
    $ratio = [Math]::Max($markLight, $bgLight) / [Math]::Min($markLight, $bgLight)
    if ($mark -lt 0 -or $background -lt 0 -or $ratio -lt 4.5) {
        throw "Outline drag insertion mark $mark on background $background has contrast $ratio (expected at least 4.5)."
    }
}

function Assert-ProtectedFile($Editor) {
    $path = Join-Path $fixture.FullName 'Protected.sas'
    Copy-Item -LiteralPath $first -Destination $path
    $attributes = [IO.File]::GetAttributes($path)
    try {
        [IO.File]::SetAttributes($path, $attributes -bor [IO.FileAttributes]::ReadOnly)
        Start-Process -FilePath $Launcher -ArgumentList ('"' + $path + '"')
        $active = Wait-ForDocument $path
        if ($active.Id -ne $Editor.Id) { throw 'The protected file opened in a different process.' }
        $panel = [WorkspaceProbe]::FindOutline($active.MainWindowHandle)
        $check = [WorkspaceProbe]::GetDlgItem($panel, 167)
        $deadline = [DateTime]::UtcNow.AddSeconds(3)
        while ([WorkspaceProbe]::IsWindowEnabled($check)) {
            if ([DateTime]::UtcNow -ge $deadline) { throw 'The checkbox did not reflect filesystem read-only protection.' }
            Start-Sleep -Milliseconds 20
        }
        Assert-ReadOnlyHighlight $check $true
        [WorkspaceProbe]::SendMessage($active.MainWindowHandle, 2072, 0, 41003) | Out-Null
    } finally {
        [IO.File]::SetAttributes($path, $attributes)
    }
}

function Assert-OutlineFolding([IntPtr]$Window, [IntPtr]$View) {
    $panel = [WorkspaceProbe]::FindOutline($Window)
    $tree = [WorkspaceProbe]::GetDlgItem($panel, 100)
    $expand = [WorkspaceProbe]::GetDlgItem($panel, 110)
    $collapse = [WorkspaceProbe]::GetDlgItem($panel, 109)
    $depth = [WorkspaceProbe]::GetDlgItem($panel, 119)
    $levelCombo = [WorkspaceProbe]::GetDlgItem($panel, 114)
    if ($panel -eq [IntPtr]::Zero -or $tree -eq [IntPtr]::Zero -or $levelCombo -eq [IntPtr]::Zero -or
        ![WorkspaceProbe]::IsWindowVisible($expand) -or
        ![WorkspaceProbe]::IsWindowVisible($collapse) -or
        ![WorkspaceProbe]::IsWindowVisible($depth)) {
        throw 'The minimal outline is missing one of its three visible fold controls.'
    }

    $deadline = [DateTime]::UtcNow.AddSeconds(10)
    do {
        $root = [WorkspaceProbe]::SendMessage($tree, 0x110A, 0, 0) # TVM_GETNEXTITEM, TVGN_ROOT
        $child = [WorkspaceProbe]::SendMessage($tree, 0x110A, 4, $root) # TVGN_CHILD
        $grandchild = [WorkspaceProbe]::SendMessage($tree, 0x110A, 4, $child)
        if ($grandchild -eq [IntPtr]::Zero) { Start-Sleep -Milliseconds 100 }
    } while ($grandchild -eq [IntPtr]::Zero -and [DateTime]::UtcNow -lt $deadline)
    if ($root -eq [IntPtr]::Zero -or $child -eq [IntPtr]::Zero -or $grandchild -eq [IntPtr]::Zero) {
        throw 'The fold fixture did not produce three outline levels.'
    }

    [WorkspaceProbe]::SendMessage($panel, 0x0111, 109, $collapse) | Out-Null # WM_COMMAND, BN_CLICKED
    $root = [WorkspaceProbe]::SendMessage($tree, 0x110A, 0, 0)
    $visible = [WorkspaceProbe]::SendMessage($tree, 0x110A, 6, $root) # TVGN_NEXTVISIBLE
    if ($root -eq [IntPtr]::Zero -or $visible -ne [IntPtr]::Zero) {
        throw "Collapse all did not leave only the root visible (root=$root next=$visible)."
    }
    [WorkspaceProbe]::SendMessage($levelCombo, 0x014e, 2, 0) | Out-Null # CB_SETCURSEL
    [WorkspaceProbe]::SendMessage($panel, 0x0111, 0x10072, $levelCombo) | Out-Null # CBN_SELCHANGE, EXPAND_LIMIT_ID
    $caption = [Text.StringBuilder]::new(32)
    [WorkspaceProbe]::ReadText($depth, 0x000D, $caption.Capacity, $caption) | Out-Null # WM_GETTEXT
    if ($caption.ToString() -ne 'Depth: 2' -or
        [WorkspaceProbe]::SendMessage($tree, 0x110A, 6, $root) -ne [IntPtr]::Zero) {
        throw 'The depth control did not reflect the selected limit, or it changed the tree before Expand all.'
    }
    [WorkspaceProbe]::SendMessage($panel, 0x0111, 110, $expand) | Out-Null
    $root = [WorkspaceProbe]::SendMessage($tree, 0x110A, 0, 0)
    $child = [WorkspaceProbe]::SendMessage($tree, 0x110A, 4, $root)
    if ($root -eq [IntPtr]::Zero -or $child -eq [IntPtr]::Zero -or
        [WorkspaceProbe]::SendMessage($tree, 0x110A, 6, $root) -ne $child -or
        [WorkspaceProbe]::SendMessage($tree, 0x110A, 6, $child) -ne [IntPtr]::Zero) {
        throw 'Expand all did not show through level two.'
    }
    [WorkspaceProbe]::SendMessage($levelCombo, 0x014e, 0, 0) | Out-Null
    [WorkspaceProbe]::SendMessage($panel, 0x0111, 0x10072, $levelCombo) | Out-Null
    [WorkspaceProbe]::SendMessage($panel, 0x0111, 110, $expand) | Out-Null
    $root = [WorkspaceProbe]::SendMessage($tree, 0x110A, 0, 0)
    $child = [WorkspaceProbe]::SendMessage($tree, 0x110A, 4, $root)
    $grandchild = [WorkspaceProbe]::SendMessage($tree, 0x110A, 4, $child)
    if ($grandchild -eq [IntPtr]::Zero -or [WorkspaceProbe]::SendMessage($tree, 0x110A, 6, $child) -ne $grandchild) {
        throw 'Depth: All did not expand the second level.'
    }

    $source = [IO.File]::ReadAllText($first)
    $title = [Text.Encoding]::UTF8.GetByteCount($source.Substring(0, $source.IndexOf('/* # Fold test */', [StringComparison]::Ordinal)))
    $titleLine = [WorkspaceProbe]::SendMessage($View, 2166, $title, 0).ToInt32() # SCI_LINEFROMPOSITION
    [WorkspaceProbe]::SendMessage($tree, 0x110B, 9, $root) | Out-Null # TVM_SELECTITEM, TVGN_CARET
    [WorkspaceProbe]::SendMessage($panel, 0x0111, 1, 0) | Out-Null # WM_COMMAND, IDOK
    $firstDisplayLine = [WorkspaceProbe]::SendMessage($View, 2152, 0, 0) # SCI_GETFIRSTVISIBLELINE
    $firstDocLine = [WorkspaceProbe]::SendMessage($View, 2221, $firstDisplayLine, 0).ToInt32() # SCI_DOCLINEFROMVISIBLE
    $caret = [WorkspaceProbe]::SendMessage($View, 2008, 0, 0).ToInt32() # SCI_GETCURRENTPOS
    if ($firstDocLine -ne $titleLine - 1 -or $caret -ne $title) {
        throw "Expected navigation to show the upper border on line $($titleLine - 1) with the caret on the title. Got top line $firstDocLine and caret byte $caret."
    }
    Write-Host 'Verified the visible fold controls, Collapse all, and Expand all with depth two and all levels.'
}

function Assert-OutlineAfterBlockInsert([IntPtr]$Window, [int]$ProcessID) {
    $path = Join-Path $fixture.FullName 'Outline block insert.sas'
    $originalText = "/* # Set up the analysis */`r`n%let ready=1;`r`n/* # Run the analysis */`r`n/* ## Detailed results */`r`nproc print;`r`nrun;`r`n"
    $insert = "/*=====*/`r`n/* # Import the source file */`r`n/*=====*/`r`n/* ## Prepare the inputs */`r`ndata work.ready;`r`nrun;`r`n"
    [IO.File]::WriteAllText($path, $originalText, [Text.UTF8Encoding]::new($false))
    Start-Process -FilePath $Launcher -ArgumentList ('"' + $path + '"')
    if ((Wait-ForDocument $path).Id -ne $ProcessID) { throw 'The outline fixture opened a second editor.' }
    $view = [WorkspaceProbe]::FindWindowEx($Window, [IntPtr]::Zero, 'Scintilla', [IntPtr]::Zero)
    $tree = [WorkspaceProbe]::GetDlgItem([WorkspaceProbe]::FindOutline($Window), 100)
    function Assert-VisibleOutline([int]$Expected) {
        $deadline = [DateTime]::UtcNow.AddSeconds(8)
        do {
            $count = [WorkspaceProbe]::SendMessage($tree, 0x1105, 0, 0).ToInt32() # TVM_GETCOUNT
            $first = [WorkspaceProbe]::SendMessage($tree, 0x110A, 5, 0) # TVGN_FIRSTVISIBLE
            if ($count -eq $Expected -and $first -ne [IntPtr]::Zero -and [WorkspaceProbe]::IsWindowVisible($tree) -and
                [WorkspaceProbe]::HasVisibleOutlineText($tree)) { return }
            Start-Sleep -Milliseconds 50
        } while ([DateTime]::UtcNow -lt $deadline)
        throw "Outline after editing $path must show title text and $Expected items (found $count, first visible item $first)."
    }
    try {
        Assert-VisibleOutline 3
        foreach ($position in @(0, $originalText.Length)) {
            [WorkspaceProbe]::SendMessage($view, 2160, $position, $position) | Out-Null # SCI_SETSEL
            [WorkspaceProbe]::ReplaceSelection($view, $insert)
            if ([WorkspaceProbe]::SendMessage($view, 2006, 0, 0).ToInt32() -ne $originalText.Length + $insert.Length) {
                throw 'The editor did not insert the complete outline block.'
            }
            Assert-VisibleOutline 5
            [WorkspaceProbe]::SendMessage($view, 2176, 0, 0) | Out-Null # SCI_UNDO
            Assert-VisibleOutline 3
        }
    } finally {
        if ([WorkspaceProbe]::SendMessage($view, 2159, 0, 0).ToInt32()) { # SCI_GETMODIFY
            [WorkspaceProbe]::SendMessage($view, 2176, 0, 0) | Out-Null # SCI_UNDO
        }
        [WorkspaceProbe]::SendMessage($Window, 2072, 0, 41003) | Out-Null # Close the fixture tab.
    }
}

function Assert-OutlineThemeButton([IntPtr]$Window) {
    $panel = [WorkspaceProbe]::FindOutline($Window)
    $button = [WorkspaceProbe]::GetDlgItem($panel, 165)
    if (![WorkspaceProbe]::IsWindowVisible($button) -or ![WorkspaceProbe]::PostMessage($panel, 0x0111, 165, $button)) {
        throw 'The outline Theme button was missing or did not respond.'
    }
    $deadline = [DateTime]::UtcNow.AddSeconds(8)
    do {
        $dialog = [WorkspaceProbe]::FindDialog($Window, 'Style Configurator')
        if ($dialog -eq [IntPtr]::Zero) { Start-Sleep -Milliseconds 100 }
    } while ($dialog -eq [IntPtr]::Zero -and [DateTime]::UtcNow -lt $deadline)
    if ($dialog -eq [IntPtr]::Zero) { throw 'The Theme button did not open the editor theme selector.' }
    try {
        $themes = [WorkspaceProbe]::GetDlgItem($dialog, 2307) # IDC_SWITCH2THEME_COMBO
        if ($themes -eq [IntPtr]::Zero) { throw 'The theme selector is missing its theme list.' }
        foreach ($palette in $palettes) {
            if ([WorkspaceProbe]::SendText($themes, 0x0158, -1, $palette.name).ToInt64() -lt 0) { # CB_FINDSTRINGEXACT
                throw "The outline Theme button did not offer $($palette.name)."
            }
        }
    } finally {
        [WorkspaceProbe]::SendMessage($dialog, 0x0010, 0, 0) | Out-Null # WM_CLOSE
    }
    Write-Host "The outline Theme button offered all $($palettes.Count) SAS themes."
}

function Wait-ForDocument([string]$path) {
    $name = [IO.Path]::GetFileName($path)
    $deadline = [DateTime]::UtcNow.AddSeconds(30)
    do {
        $editor = Get-Process -Name 'notepad++' -ErrorAction SilentlyContinue |
            Where-Object { $_.Path -eq $editorPath -and $_.MainWindowTitle.Contains($name) } |
            Select-Object -First 1
        if ($editor) { return $editor }
        Start-Sleep -Milliseconds 200
    } while ([DateTime]::UtcNow -lt $deadline)
    throw "Timed out waiting for the packaged editor to show $name."
}

function Assert-MarkdownTab($editor, [string]$path) {
    $active = Wait-ForDocument $path
    if ($active.Id -ne $editor.Id -or $active.MainWindowHandle -ne $editor.MainWindowHandle) {
        throw "Markdown opened in another window: $path"
    }
    $window = $editor.MainWindowHandle
    $id = [WorkspaceProbe]::SendMessage($window, 2084, 0, 0) # NPPM_GETCURRENTBUFFERID
    if ([WorkspaceProbe]::SendMessage($window, 2088, $id, 0).ToInt32() -eq 93) {
        throw "The Markdown document was assigned the SAS language: $path"
    }
    $view = [SasStyleProbe]::FindWindowEx($window, [IntPtr]::Zero, 'Scintilla', [IntPtr]::Zero)
    $bytes = [IO.File]::ReadAllBytes($path)
    if ([SasStyleProbe]::SendMessage($view, 2006, 0, 0).ToInt64() -ne $bytes.Length) {
        throw "The editor did not load the complete Markdown document: $path"
    }
    for ($i = 0; $i -lt $bytes.Length; $i++) {
        if (([SasStyleProbe]::SendMessage($view, 2007, $i, 0).ToInt32() -band 255) -ne $bytes[$i]) {
            throw "Markdown text differs at byte $i."
        }
    }
}

function Open-InFileDialog([IntPtr]$window, [string]$path) {
    [WorkspaceProbe]::PostMessage($window, 0x0111, 41002, 0) | Out-Null # File > Open (Ctrl+O)
    $deadline = [DateTime]::UtcNow.AddSeconds(10)
    do {
        $dialog = [WorkspaceProbe]::FindDialog($window, 'Open')
        if ($dialog -ne [IntPtr]::Zero) { break }
        Start-Sleep -Milliseconds 50
    } while ([DateTime]::UtcNow -lt $deadline)
    if ($dialog -eq [IntPtr]::Zero) { throw 'File > Open did not show the file picker.' }
    try {
        $edit = [WorkspaceProbe]::FileNameEdit($dialog)
        if ($edit -eq [IntPtr]::Zero -or [WorkspaceProbe]::SendText($edit, 0x000C, 0, $path) -eq [IntPtr]::Zero) {
            throw 'Could not enter the Markdown path in File > Open.'
        }
        [WorkspaceProbe]::PostMessage($dialog, 0x0111, 1, 0) | Out-Null # IDOK
        [void](Wait-ForDocument $path)
    } finally {
        if ([WorkspaceProbe]::IsWindowVisible($dialog)) { [WorkspaceProbe]::PostMessage($dialog, 0x0111, 2, 0) | Out-Null }
    }
}

function Open-TemplatePicker([IntPtr]$Window) {
    $panel = [WorkspaceProbe]::FindOutline($Window)
    $button = [WorkspaceProbe]::GetDlgItem($panel, 166)
    if (![WorkspaceProbe]::IsWindowVisible($button)) { throw 'The Template button is missing.' }
    [WorkspaceProbe]::PostMessage($button, 0x00F5, 0, 0) | Out-Null # BM_CLICK
    $deadline = [DateTime]::UtcNow.AddSeconds(10)
    do {
        $dialog = [WorkspaceProbe]::FindDialog($Window, 'Choose a SAS template')
        if ($dialog -ne [IntPtr]::Zero) { return $dialog }
        Start-Sleep -Milliseconds 100
    } while ([DateTime]::UtcNow -lt $deadline)
    throw 'The Template button did not open the SAS file picker.'
}

function Assert-TemplateTabs([IntPtr]$Window) {
    $folder = Join-Path (Split-Path -Parent $Launcher) 'Templates'
    foreach ($name in 'DATA step.sas', 'PROC SQL.sas') {
        if (!(Test-Path -LiteralPath (Join-Path $folder $name))) { throw "Missing starter template $name." }
    }
    $text = "/* # 한글 🙂 */`r`nPROC PRINT DATA=sashelp.class;`r`nRUN;`r`n"
    $path = Join-Path $folder '한글 template.sas'
    [IO.File]::WriteAllText($path, $text, [Text.Encoding]::Unicode)
    $originalHash = (Get-FileHash -LiteralPath $path).Hash
    $utf8 = [Text.Encoding]::UTF8.GetBytes($text)
    $activeBuffer = 2084 # NPPM_GETCURRENTBUFFERID
    $originalID = [WorkspaceProbe]::SendMessage($Window, $activeBuffer, 0, 0)
    $lastID = $originalID
    $dialog = Open-TemplatePicker $Window
    [WorkspaceProbe]::SendMessage($dialog, 0x0111, 2, 0) | Out-Null # IDCANCEL
    if ([WorkspaceProbe]::SendMessage($Window, $activeBuffer, 0, 0) -ne $originalID) { throw 'Cancel changed tabs.' }

    foreach ($copy in 1..2) {
        $dialog = Open-TemplatePicker $Window
        $edit = [WorkspaceProbe]::FileNameEdit($dialog)
        if ($edit -eq [IntPtr]::Zero -or
            [WorkspaceProbe]::SendText($edit, 0x000C, 0, $path) -eq [IntPtr]::Zero) { throw 'Could not enter a template file name.' }
        [WorkspaceProbe]::PostMessage($dialog, 0x0111, 1, 0) | Out-Null # IDOK
        $deadline = [DateTime]::UtcNow.AddSeconds(10)
        do {
            Start-Sleep -Milliseconds 100
            $id = [WorkspaceProbe]::SendMessage($Window, $activeBuffer, 0, 0)
        } while ($id -eq $lastID -and [DateTime]::UtcNow -lt $deadline)
        if ($id -eq $lastID -or [WorkspaceProbe]::SendMessage($Window, 2088, $id, 0).ToInt32() -ne 93) {
            throw "Template selection $copy did not create a distinct SAS tab."
        }
        $view = [SasStyleProbe]::FindWindowEx($Window, [IntPtr]::Zero, 'Scintilla', [IntPtr]::Zero)
        if ([WorkspaceProbe]::SendMessage($view, 2006, 0, 0).ToInt32() -ne $utf8.Length) { throw 'Incorrect template length.' }
        for ($i = 0; $i -lt $utf8.Length; $i++) {
            if (([WorkspaceProbe]::SendMessage($view, 2007, $i, 0).ToInt32() -band 255) -ne $utf8[$i]) {
                throw "Template byte $i differs."
            }
        }
        $lastID = $id
    }
    foreach ($copy in 1..2) {
        [WorkspaceProbe]::SendMessage($view, 2176, 0, 0) | Out-Null # SCI_UNDO
        [WorkspaceProbe]::SendMessage($Window, 2072, 0, 41003) | Out-Null # Close the empty untitled tab
    }
    if ([WorkspaceProbe]::SendMessage($Window, $activeBuffer, 0, 0) -ne $originalID -or
        (Get-FileHash -LiteralPath $path).Hash -ne $originalHash) { throw 'Template use changed the source file or original tab.' }
}

# The real outline controls must list open tabs and store only local paths.
function Assert-FileNavigation([IntPtr]$Window) {
    $panel = [WorkspaceProbe]::FindOutline($Window)
    $plus = [WorkspaceProbe]::GetDlgItem($panel, 176)
    $pins = [WorkspaceProbe]::GetDlgItem($panel, 177)
    $open = [WorkspaceProbe]::GetDlgItem($panel, 179)
    $pinHeader = [WorkspaceProbe]::GetDlgItem($panel, 175)
    if (!$plus.ToInt64() -or !$pins.ToInt64() -or !$open.ToInt64()) { throw 'File navigation controls are missing.' }
    function Count-Rows([IntPtr]$list) { [WorkspaceProbe]::SendMessage($list, 0x018B, 0, 0).ToInt32() }
    function Row-Text([IntPtr]$list, [int]$row) {
        $length = [WorkspaceProbe]::SendMessage($list, 0x018A, $row, 0).ToInt32()
        if ($length -lt 0) { return '' }
        $text = [Text.StringBuilder]::new($length + 1)
        [WorkspaceProbe]::ReadText($list, 0x0189, $row, $text) | Out-Null
        $text.ToString()
    }
    function Wait-Rows([IntPtr]$list, [int]$count) {
        $deadline = [DateTime]::UtcNow.AddSeconds(5)
        while ((Count-Rows $list) -ne $count) {
            if ([DateTime]::UtcNow -ge $deadline) { throw "Expected $count rows but saw $(Count-Rows $list)." }
            Start-Sleep -Milliseconds 20
        }
    }
    function Wait-OpenRow([string]$path) {
        $deadline = [DateTime]::UtcNow.AddSeconds(5)
        do {
            for ($row = 0; $row -lt (Count-Rows $open); $row++) {
                if ((Row-Text $open $row).Contains($path)) { return $row }
            }
            Start-Sleep -Milliseconds 20
        } while ([DateTime]::UtcNow -lt $deadline)
        throw "Expected an Open files row for $path."
    }
    function Click-Row([IntPtr]$list, [int]$row) {
        [WorkspaceProbe]::SendMessage($list, 0x0197, $row, 0) | Out-Null # LB_SETTOPINDEX
        $h = [WorkspaceProbe]::SendMessage($list, 0x01A1, 0, 0).ToInt32()
        $topIndex = [WorkspaceProbe]::SendMessage($list, 0x018E, 0, 0).ToInt32()
        $point = 5 -bor (([Math]::Max(1, ($row - $topIndex)*$h + [int]($h/2))) -shl 16)
        [WorkspaceProbe]::SendMessage($list, 0x0201, 1, $point) | Out-Null
        [WorkspaceProbe]::SendMessage($list, 0x0202, 0, $point) | Out-Null
    }
    function Open-PinDialog {
        if (![WorkspaceProbe]::PostMessage($plus, 0x00F5, 0, 0)) { throw 'Could not click the + button.' }
        $deadline = [DateTime]::UtcNow.AddSeconds(5)
        do {
            $dialog = [WorkspaceProbe]::FindDialog($Window, 'Pin a SAS file')
            if ($dialog.ToInt64()) { return $dialog }
            Start-Sleep -Milliseconds 20
        } while ([DateTime]::UtcNow -lt $deadline)
        throw 'The + button did not open a path entry dialog.'
    }
    function Choose-Context([int]$row, [int]$command) {
        [WorkspaceProbe]::OpenListMenu($Window, $panel, $pins, $row)
        $deadline = [DateTime]::UtcNow.AddSeconds(5)
        do {
            $menu = [WorkspaceProbe]::FindPopupMenu($Window)
            if ($menu.ToInt64()) {
                [WorkspaceProbe]::ChoosePopupRow($menu, $command, 3)
                return
            }
            Start-Sleep -Milliseconds 20
        } while ([DateTime]::UtcNow -lt $deadline)
        throw 'The pinned-file context menu did not open.'
    }
    function Wait-Dialog([string]$caption) {
        $deadline = [DateTime]::UtcNow.AddSeconds(5)
        do {
            $dialog = [WorkspaceProbe]::FindDialog($Window, $caption)
            if ($dialog.ToInt64()) { return $dialog }
            Start-Sleep -Milliseconds 20
        } while ([DateTime]::UtcNow -lt $deadline)
        throw "Expected context-menu dialog: $caption"
    }
    function Enter-Pin([IntPtr]$dialog, [string]$path) {
        $field = [WorkspaceProbe]::GetDlgItem($dialog, 180)
        if (!$field.ToInt64()) { throw 'The pin path field is missing.' }
        [WorkspaceProbe]::SendText($field, 0x000C, 0, $path) | Out-Null
        [WorkspaceProbe]::SendMessage($dialog, 0x0111, 1, 0) | Out-Null
    }
    Wait-Rows $pins 0
    # Reject invalid paths in the manual dialog. Pin a real Unicode path from its open tab.
    $d = Open-PinDialog
    Enter-Pin $d (Join-Path $fixture.FullName 'missing.sas')
    if ([WorkspaceProbe]::FindDialog($Window, 'Pin a SAS file') -ne $d) { throw 'An invalid path was silently accepted.' }
    [WorkspaceProbe]::SendMessage($d, 0x0111, 2, 0) | Out-Null
    Start-Process -FilePath $Launcher -ArgumentList ('"' + $second + '"')
    if ((Wait-ForDocument $second).MainWindowHandle -ne $Window) { throw 'The SAS file opened in a different window.' }
    Click-Row $open (Wait-OpenRow $first)
    [void](Wait-ForDocument $first)
    [WorkspaceProbe]::SendMessage($pinHeader, 0x00F5, 0, 0) | Out-Null # Drop onto the collapsed header.
    $activeBefore = [WorkspaceProbe]::SendMessage($Window, 2084, 0, 0) # NPPM_GETCURRENTBUFFERID
    [WorkspaceProbe]::DragListRow($Window, $open, (Wait-OpenRow $second), $pinHeader)
    Wait-Rows $pins 1
    if (!(Row-Text $pins 0).Contains($second) -or ![WorkspaceProbe]::IsWindowVisible($pins) -or
        [WorkspaceProbe]::SendMessage($Window, 2084, 0, 0) -ne $activeBefore) {
        throw 'Dragging the Unicode path did not pin it, open the pinned list and preserve the active tab.'
    }
    [WorkspaceProbe]::DragListRow($Window, $open, (Wait-OpenRow $second), $pins)
    Wait-Rows $pins 1
    $d = Open-PinDialog
    Enter-Pin $d $second
    if ([WorkspaceProbe]::FindDialog($Window, 'Pin a SAS file') -ne $d) { throw 'A duplicate path was accepted.' }
    [WorkspaceProbe]::SendMessage($d, 0x0111, 2, 0) | Out-Null
    Wait-Rows $pins 1
    foreach ($number in 2..5) {
        $path = Join-Path $fixture.FullName "Pinned $number.sas"
        [IO.File]::WriteAllText($path, "/* # Test */", [Text.UTF8Encoding]::new($false))
        $d = Open-PinDialog
        Enter-Pin $d $path
        Wait-Rows $pins $number
    }
    if ([WorkspaceProbe]::IsWindowEnabled($plus)) { throw 'The sixth pin was not prevented.' }
    [WorkspaceProbe]::DragListRow($Window, $open, (Wait-OpenRow $first), $pinHeader)
    Wait-Rows $pins 5
    $hash = (Get-FileHash -LiteralPath $second).Hash
    Click-Row $pins 0
    if ((Wait-ForDocument $second).MainWindowHandle -ne $Window) { throw 'Pinned file did not open in the current editor.' }
    $firstRow = Wait-OpenRow $first
    $active = [WorkspaceProbe]::SendMessage($open, 0x0188, 0, 0).ToInt32()
    if ($active -lt 0 -or !(Row-Text $open $active).Contains($second)) { throw 'The active tab is not selected in Open files.' }
    Click-Row $open $firstRow
    if ((Wait-ForDocument $first).MainWindowHandle -ne $Window -or (Get-FileHash -LiteralPath $second).Hash -ne $hash) {
        throw 'The open-file list failed to activate the original file without modifying the pinned source.'
    }
    # Exercise the native context menu itself, not only the storage helpers.
    $oldPath = Join-Path $fixture.FullName 'Pinned 2.sas'
    $oldHash = (Get-FileHash -LiteralPath $oldPath).Hash
    $newPath = Join-Path $fixture.FullName '변경한 SAS 파일.sas'
    [IO.File]::WriteAllText($newPath, '/* # Changed shortcut */', [Text.UTF8Encoding]::new($false))
    $newHash = (Get-FileHash -LiteralPath $newPath).Hash
    Choose-Context 1 0
    $d = Wait-Dialog 'Pinned SAS file'
    $deadline = [DateTime]::UtcNow.AddSeconds(5)
    do {
        $contents = [WorkspaceProbe]::DialogContents($d)
        $ok = [WorkspaceProbe]::FindButton($d, "OK")
        if ($ok.ToInt64() -and [WorkspaceProbe]::IsWindowVisible($ok) -and
            $contents.IndexOf($oldPath, [StringComparison]::OrdinalIgnoreCase) -ge 0) { break }
        Start-Sleep -Milliseconds 30
    } while ([DateTime]::UtcNow -lt $deadline)
    if (!$ok.ToInt64() -or $contents.IndexOf($oldPath, [StringComparison]::OrdinalIgnoreCase) -lt 0) {
        throw "Show full path did not show the expected path and OK button: $contents (expected $oldPath)."
    }
    [WorkspaceProbe]::ClickControl($ok)
    $deadline = [DateTime]::UtcNow.AddSeconds(5)
    while ([WorkspaceProbe]::IsWindowVisible($d) -or ![WorkspaceProbe]::IsWindowEnabled($Window)) {
        if ([DateTime]::UtcNow -ge $deadline) { throw "Show full path did not dismiss: $([WorkspaceProbe]::VisibleWindows($Window))" }
        Start-Sleep -Milliseconds 20
    }
    Choose-Context 1 1
    $d = Wait-Dialog 'Pin a SAS file'
    $field = [WorkspaceProbe]::GetDlgItem($d, 180)
    $pathText = [Text.StringBuilder]::new(8192)
    [WorkspaceProbe]::ReadText($field, 0x000D, $pathText.Capacity, $pathText) | Out-Null
    if ($pathText.ToString() -cne $oldPath) { throw 'Change path did not prefill the existing shortcut.' }
    [WorkspaceProbe]::SendText($field, 0x000C, 0, $newPath) | Out-Null
    [WorkspaceProbe]::SendMessage($d, 0x0111, 2, 0) | Out-Null
    if (!(Row-Text $pins 1).Contains($oldPath)) { throw 'Cancel changed the registered path.' }
    Choose-Context 1 1
    $d = Wait-Dialog 'Pin a SAS file'
    Enter-Pin $d $newPath
    Wait-Rows $pins 5
    $deadline = [DateTime]::UtcNow.AddSeconds(5)
    while (!(Row-Text $pins 1).Contains($newPath)) {
        if ([DateTime]::UtcNow -ge $deadline) { throw 'The path was not updated.' }
        Start-Sleep -Milliseconds 20
    }
    Choose-Context 1 2
    Wait-Rows $pins 4
    if ((Get-FileHash -LiteralPath $oldPath).Hash -ne $oldHash -or
        (Get-FileHash -LiteralPath $newPath).Hash -ne $newHash -or
        ![WorkspaceProbe]::IsWindowEnabled($plus)) { throw 'Unpin changed a source file or did not free a slot.' }
    $d = Open-PinDialog
    Enter-Pin $d $newPath
    Wait-Rows $pins 5
    Write-Host 'Native context menu passed: show path, change path, cancel, unpin without deleting, and reuse the freed slot.'
    # Read the local settings independently. ASCII UTF-16 code units also protect
    # the Korean path when the Windows system code page cannot represent it.
    $ini = Get-Content -LiteralPath (Join-Path $CacheDirectory 'plugins/config/SASOutline.ini') -Raw
    $expected = -join ($second.ToCharArray() | ForEach-Object { '{0:X4}' -f [int]$_ })
    if ($ini -notmatch [regex]::Escape("File1=$expected")) { throw 'The shortcut did not persist in the local settings.' }
    $openHeader = [WorkspaceProbe]::GetDlgItem($panel,178)
    [WorkspaceProbe]::SendMessage($pinHeader, 0x00F5, 0, 0) | Out-Null
    [WorkspaceProbe]::SendMessage($openHeader, 0x00F5, 0, 0) | Out-Null
    $deadline = [DateTime]::UtcNow.AddSeconds(3)
    while ([WorkspaceProbe]::IsWindowVisible($pins) -or [WorkspaceProbe]::IsWindowVisible($open)) {
        if ([DateTime]::UtcNow -ge $deadline) { throw 'The file lists did not collapse.' }
        Start-Sleep -Milliseconds 20
    }
    [WorkspaceProbe]::SendMessage($pinHeader, 0x00F5, 0, 0) | Out-Null
    [WorkspaceProbe]::SendMessage($openHeader, 0x00F5, 0, 0) | Out-Null
    Write-Host 'File navigation passed: drag to pin a Unicode path, invalid/duplicate rejection, five-pin limit, one-click open, active tab switch and local persistence.'
}
function Assert-NavigationTheme([IntPtr]$Window, [string]$Name) {
    $panel = [WorkspaceProbe]::FindOutline($Window)
    $view = [WorkspaceProbe]::FindWindowEx($Window, [IntPtr]::Zero, 'Scintilla', [IntPtr]::Zero)
    $surface = [WorkspaceProbe]::SendMessage($view, 2482, 32, 0).ToInt32() # SCI_STYLEGETBACK
    $search = [WorkspaceProbe]::GetDlgItem($panel, 108)
    $expand = [WorkspaceProbe]::GetDlgItem($panel, 110)
    $deadline = [DateTime]::UtcNow.AddSeconds(5)
    do {
        $valid = [WorkspaceProbe]::NavigationLayout($panel)
        foreach ($id in 175, 177, 178, 179) {
            $valid = $valid -and [WorkspaceProbe]::HasSurface([WorkspaceProbe]::GetDlgItem($panel, $id), $surface)
        }
        $valid = $valid -and ![WorkspaceProbe]::HasSurface($search, $surface) -and [WorkspaceProbe]::HasSurface($expand, $surface)
        if ($valid) { break }
        Start-Sleep -Milliseconds 50
    } while ([DateTime]::UtcNow -lt $deadline)
    if (!$valid) { throw "$Name navigation did not show themed lists, an accented search field and a regular Expand all button." }
    $styles = [xml](Get-Content -LiteralPath (Join-Path $CacheDirectory "themes/$Name.xml") -Raw)
    $tab = $styles.SelectSingleNode('//GlobalStyles/WidgetStyle[@name="Inactive tabs"]')
    function ColorRef([string]$rgb) {
        $r = [Convert]::ToInt32($rgb.Substring(0,2), 16)
        $g = [Convert]::ToInt32($rgb.Substring(2,2), 16)
        $b = [Convert]::ToInt32($rgb.Substring(4,2), 16)
        return $r -bor ($g -shl 8) -bor ($b -shl 16)
    }
    $fg = [WorkspaceProbe]::Luminance((ColorRef $tab.fgColor)) + 0.05
    $bg = [WorkspaceProbe]::Luminance((ColorRef $tab.bgColor)) + 0.05
    $contrast = [Math]::Max($fg,$bg) / [Math]::Min($fg,$bg)
    if ($contrast -lt 4.5) { throw "$Name inactive tab contrast was $contrast." }
    Write-Host "$Name navigation rendered with themed surfaces, non-overlapping lists, and inactive tab palette contrast $([Math]::Round($contrast,2)):1."
}
function Close-NavigationEditor($Editor, [IntPtr]$Window) {
    # The process object may still cache a modal dialog as its main window.
    # Close the known main editor HWND using the normal WM_CLOSE path.
    $deadline = [DateTime]::UtcNow.AddSeconds(5)
    while (![WorkspaceProbe]::IsWindowEnabled($Window)) {
        if ([DateTime]::UtcNow -ge $deadline) {
            throw "Editor remained disabled: $([WorkspaceProbe]::VisibleWindows($Window))"
        }
        Start-Sleep -Milliseconds 20
    }
    if (![WorkspaceProbe]::PostMessage($Window, 0x0010, 0, 0)) { throw 'Could not send the editor its normal Close message.' }
    if (!$Editor.WaitForExit(15000)) {
        throw "Editor did not close normally: $([WorkspaceProbe]::VisibleWindows($Window))"
    }
}
function Assert-PinsRestored([IntPtr]$Window) {
    $panel = [WorkspaceProbe]::FindOutline($Window)
    $pins = [WorkspaceProbe]::GetDlgItem($panel,177)
    $count = [WorkspaceProbe]::SendMessage($pins, 0x018B, 0, 0).ToInt32()
    $text = [Text.StringBuilder]::new(8192)
    [WorkspaceProbe]::ReadText($pins, 0x0189, 0, $text) | Out-Null
    if ($count -ne 5 -or !$text.ToString().Contains($second)) { throw 'The pinned paths did not survive restart.' }
    $text.Clear() | Out-Null
    [WorkspaceProbe]::ReadText($pins, 0x0189, 1, $text) | Out-Null
    if (!$text.ToString().Contains('변경한 SAS 파일.sas')) { throw 'The changed shortcut did not survive restart.' }
    Write-Host 'Five local SAS paths restored after a normal restart.'
}

Start-Process -FilePath $Launcher -ArgumentList ('"' + $first + '"')
$original = Wait-ForDocument $first
$window = $original.MainWindowHandle
try {
    Assert-Workspace $window 1
    Assert-OutlineAfterBlockInsert $window $original.Id
    if ($SectionTypingOnly) {
        $view = [WorkspaceProbe]::FindWindowEx($window, [IntPtr]::Zero, 'Scintilla', [IntPtr]::Zero)
        if (!$view.ToInt64()) { throw 'Missing editor view.' }
        Assert-SectionTyping $view -FirstLine
        Assert-SectionTyping $view
        Assert-LargeSectionTyping $window $view
        Assert-FileNavigation $window
        Close-NavigationEditor $original $window
        Start-Process -FilePath $Launcher -ArgumentList ('"' + $first + '"')
        $reopened = Wait-ForDocument $first
        try { Assert-PinsRestored $reopened.MainWindowHandle } finally {
            $reopened.CloseMainWindow() | Out-Null
            if (!$reopened.WaitForExit(15000)) { throw 'The reopened editor did not close normally.' }
        }
        return
    }
    $deepBlack = $true
    $initialBackground = '000000' # Default on a fresh install
    if (Test-Path -LiteralPath (Join-Path $CacheDirectory '.migrated-from')) {
        $config = [xml](Get-Content -LiteralPath (Join-Path $CacheDirectory 'config.xml') -Raw)
        $mode = $config.SelectSingleNode('/NotepadPlus/GUIConfigs/GUIConfig[@name="DarkMode"]')
        $file = if ($mode.enable -eq 'yes') { $mode.darkThemeName } else { $mode.lightThemeName }
        $deepBlack = $file -eq 'Deep Black.xml'
        $stylePath = if ($file) { Join-Path $CacheDirectory "themes/$file" } else { Join-Path $CacheDirectory 'stylers.xml' }
        $styles = [xml](Get-Content -LiteralPath $stylePath -Raw)
        $initialBackground = $styles.SelectSingleNode('//GlobalStyles/WidgetStyle[@name="Default Style"]').bgColor
    }
    $reference = $null
    & $styleCheck -EditorWindow $window -Document $first -EditorBackground $initialBackground -DeepBlack:$deepBlack -ReferenceProbe ([ref]$reference)
    if (!(Test-Path -LiteralPath (Join-Path $CacheDirectory '.migrated-from'))) {
        $font = [WorkspaceProbe]::GetDlgItem([WorkspaceProbe]::FindOutline($window), 101)
        $points = 8 + [WorkspaceProbe]::SendMessage($font, 0x0147, 0, 0).ToInt32() # CB_GETCURSEL
        if ($points -ne 15) { throw "A fresh portable outline opened at $points points." }
    }
    Assert-SqlIndentation $window $reference.View
    [WorkspaceProbe]::SendMessage($window, 2072, 0, 41001) | Out-Null # File > New
    try { Assert-SqlEnter $reference.View }
    catch { Write-Host "::error::$($_.Exception.Message) (new SAS tab)"; throw }
    finally { [WorkspaceProbe]::SendMessage($window, 2072, 0, 41003) | Out-Null } # File > Close
    Start-Process -FilePath $Launcher -ArgumentList ('"' + $sqlAfterMacro + '"')
    if ((Wait-ForDocument $sqlAfterMacro).Id -ne $original.Id) { throw 'SQL test opened a second editor.' }
    try { Assert-SqlEnter $reference.View }
    catch { Write-Host "::error::$($_.Exception.Message) (after a macro call)"; throw }
    finally { [WorkspaceProbe]::SendMessage($window, 2072, 0, 41003) | Out-Null }
    Assert-SectionTyping $reference.View
    Assert-LargeSectionTyping $window $reference.View
    Assert-OutlineReadOnly $window $reference.View $first
    Assert-ProtectedFile $original
    Assert-OutlineGuides $window
    Assert-OutlineFolding $window $reference.View
    Assert-OutlineThemeButton $window
    try { Assert-TemplateTabs $window } catch { Write-Host "::error::$($_.Exception.Message)"; throw }
    $conflicting = Start-Process -FilePath $Launcher -ArgumentList '--full' -PassThru
    $deadline = [DateTime]::UtcNow.AddSeconds(10)
    do {
        $conflicting.Refresh()
        if ($conflicting.HasExited -or $conflicting.CloseMainWindow()) { break }
        Start-Sleep -Milliseconds 100
    } while ([DateTime]::UtcNow -lt $deadline)
    if (!$conflicting.WaitForExit(3000) -or $conflicting.ExitCode -eq 0) {
        throw 'Opening the other workspace did not require a clean close.'
    }
    Start-Process -FilePath $Launcher -ArgumentList ('"' + $second + '"')
    $deadline = [DateTime]::UtcNow.AddSeconds(10)
    while ([SasStyleProbe]::SendMessage($reference.View, 2006, 0, 0).ToInt64() -ne $secondProgram.Length) {
        if ([DateTime]::UtcNow -ge $deadline) { throw 'The new file did not appear in the editor.' }
        Start-Sleep -Milliseconds 5
    }
    $opened = [SasStyleProbe]::WaitForColor($reference.View, $reference.Indicator, $secondProgram.IndexOf('A.id'), $reference.Column)
    if ($opened -ge 500) { throw "Reference colors lagged after opening a new file (${opened}ms)." }
    $message = "Visible column after the new document became active in the existing window: ${opened}ms."
    if ($env:GITHUB_ACTIONS) { Write-Host "::notice::$message" } else { Write-Host $message }
    $tail = $secondProgram.LastIndexOf('A.id')
    $removed, $typed = [SasStyleProbe]::MeasureDotEdit($reference.View, $reference.Indicator, $tail, ($tail + 1), $reference.Column)
    if ($removed -ge 500 -or $typed -ge 500) { throw "Large-file reference edit lagged (remove ${removed}ms, type ${typed}ms)." }
    $message = "Column in the last of 4,000 SELECT statements, dot removed in ${removed}ms and retyped in ${typed}ms."
    if ($env:GITHUB_ACTIONS) { Write-Host "::notice::$message" } else { Write-Host $message }
    $active = Wait-ForDocument $second
    if ($active.Id -ne $original.Id -or $active.MainWindowHandle -ne $window) {
        throw 'The second document opened in a different editor window.'
    }
    Open-InFileDialog $window $markdown
    Assert-MarkdownTab $original $markdown
    Start-Process -FilePath $Launcher -ArgumentList ('"' + $longExtension + '"')
    Assert-MarkdownTab $original $longExtension
    Start-Process -FilePath $Launcher -ArgumentList ('"' + $first + '"')
    [void](Wait-ForDocument $first)
    Assert-FileNavigation $window
    if (!(Test-Path -LiteralPath (Join-Path $CacheDirectory '.migrated-from'))) {
        $freshConfig = [xml](Get-Content -LiteralPath (Join-Path $CacheDirectory 'config.xml') -Raw)
        $mode = $freshConfig.SelectSingleNode('/NotepadPlus/GUIConfigs/GUIConfig[@name="DarkMode"]')
        if ($mode.darkTabUseTheme -ne 'yes') { throw 'Fresh dark themes do not enable their tab colors.' }
        Assert-NavigationTheme $window 'Deep Black'
    }
} catch {
    Write-Host "::error::Original editor test failure: $($_.Exception.Message) at line $($_.InvocationInfo.ScriptLineNumber)"
    throw
} finally {
    if (!$original.HasExited) { Close-NavigationEditor $original $window }
}
if (!$original.WaitForExit(15000)) { throw 'The test editor did not finish saving its session.' }
$session = [xml](Get-Content -LiteralPath (Join-Path $CacheDirectory 'session.xml') -Raw -Encoding UTF8)
$tabs = $session.SelectNodes('//File/@filename') | ForEach-Object { $_.Value }
if ($tabs -notcontains $first -or $tabs -notcontains $second) {
    throw 'The editor session did not retain both documents as tabs.'
}
Write-Host 'Two separate portable launches opened both SAS documents as tabs in the same window.'


$configPath = Join-Path $CacheDirectory 'config.xml'
$originalConfig = [IO.File]::ReadAllBytes($configPath)
function Assert-EditorFont([IntPtr]$Window, [string]$Family, [int]$Size) {
    $view = [WorkspaceProbe]::FindWindowEx($Window, [IntPtr]::Zero, 'Scintilla', [IntPtr]::Zero)
    foreach ($style in 32, 6, 12, 15) {
        $actual = [WorkspaceProbe]::StyleFont($view, $style)
        $actualSize = [WorkspaceProbe]::SendMessage($view, 2485, $style, 0).ToInt32()
        if ($actual -cne $Family -or $actualSize -ne $Size) {
            throw "Style $style expected ${Family} ${Size}pt, got ${actual} ${actualSize}pt."
        }
    }
    if ($Family -eq 'D2Coding' -and [WorkspaceProbe]::SendMessage($view, 2631, 0, 0).ToInt32() -ne 0) {
        throw 'The process-private D2Coding font requires the GDI renderer.'
    }
}

function Open-EditorTheme([IntPtr]$Window) {
    [WorkspaceProbe]::SendMessage($Window, 2072, 0, 46001) | Out-Null
    $dialog = [WorkspaceProbe]::FindDialog($Window, 'Style Configurator')
    if ($dialog -eq [IntPtr]::Zero) { throw 'Theme dialog did not open.' }
    return $dialog
}

function Select-ThemeCombo([IntPtr]$Dialog, [int]$Id, [string]$Value) {
    $combo = [WorkspaceProbe]::GetDlgItem($Dialog, $Id)
    $index = [WorkspaceProbe]::SendText($combo, 0x158, -1, $Value) # CB_FINDSTRINGEXACT
    if ($index.ToInt32() -lt 0) { throw "Missing theme setting '$Value'." }
    [WorkspaceProbe]::SendMessage($combo, 0x14E, $index, 0) | Out-Null
    [WorkspaceProbe]::SendMessage($Dialog, 0x111, ($Id -bor (1 -shl 16)), $combo) | Out-Null
}

function Assert-BoldPreview([IntPtr]$Window) {
    $view = [WorkspaceProbe]::FindWindowEx($Window, [IntPtr]::Zero, 'Scintilla', [IntPtr]::Zero)
    function Assert-Bold([bool]$Expected, [int[]]$Styles) {
        foreach ($style in $Styles) {
            $bold = [WorkspaceProbe]::SendMessage($view, 2483, $style, 0) -ne [IntPtr]::Zero # SCI_STYLEGETBOLD
            if ($bold -ne $Expected) { throw "SAS style $style expected bold=$Expected, got $bold." }
        }
    }

    $dialog = Open-EditorTheme $Window
    try {
        $bold = [WorkspaceProbe]::GetDlgItem($dialog, 2204)
        $force = [WorkspaceProbe]::GetDlgItem($dialog, 2230)
        [WorkspaceProbe]::SendMessage($bold, 0x00F5, 0, 0) | Out-Null # BM_CLICK
        if ([WorkspaceProbe]::SendMessage($force, 0x00F0, 0, 0).ToInt32() -ne 1) {
            throw 'Global Bold did not enable the bold override.'
        }
        Assert-Bold $true @(0, 3, 6, 11, 12, 14, 15, 16, 17, 32)
        [WorkspaceProbe]::SendMessage($force, 0x00F5, 0, 0) | Out-Null
        Select-ThemeCombo $dialog 2304 'SAS'
        $styles = [WorkspaceProbe]::GetDlgItem($dialog, 2305)
        $index = [WorkspaceProbe]::SendText($styles, 0x01A2, -1, 'IDENTIFIER') # LB_FINDSTRINGEXACT
        if ($index.ToInt32() -lt 0) { throw 'The SAS identifier style is missing.' }
        [WorkspaceProbe]::SendMessage($styles, 0x0186, $index, 0) | Out-Null # LB_SETCURSEL
        [WorkspaceProbe]::SendMessage($dialog, 0x111, (2305 -bor (1 -shl 16)), $styles) | Out-Null # LBN_SELCHANGE
        [WorkspaceProbe]::SendMessage($bold, 0x00F5, 0, 0) | Out-Null
        Assert-Bold $true @(6)
        Assert-Bold $false @(0, 3, 11, 12, 14, 15, 16, 17, 32)
    } finally {
        [WorkspaceProbe]::SendMessage($dialog, 0x111, 2, 0) | Out-Null # IDCANCEL
    }
    Assert-Bold $false @(0, 3, 6, 11, 12, 14, 15, 16, 17, 32)
}

try {
    foreach ($file in 'D2Coding-Regular.ttf', 'D2Coding-Bold.ttf', 'OFL.txt') {
        if (!(Test-Path -LiteralPath (Join-Path $CacheDirectory "fonts/$file") -PathType Leaf)) {
            throw "Missing bundled font component: $file"
        }
    }
    $testThemes = @($palettes)
    if (!$deepBlack) {
        $testThemes += [PSCustomObject]@{ name = 'Deep Black'; editor = '000000'; dark = $true }
    }
    foreach ($palette in $testThemes) {
        $config = [Xml.XmlDocument]::new()
        $config.Load($configPath)
        $gui = $config.SelectSingleNode('/NotepadPlus/GUIConfigs')
        $mode = $gui.SelectSingleNode('GUIConfig[@name="DarkMode"]')
        if (!$mode) {
            $mode = $gui.AppendChild($config.CreateElement('GUIConfig'))
            $mode.SetAttribute('name', 'DarkMode')
        }
        $mode.SetAttribute('enable', $(if ($palette.dark) { 'yes' } else { 'no' }))
        $mode.SetAttribute('enableWindowsMode', 'no')
        $themeProperty = if ($palette.dark) { 'darkThemeName' } else { 'lightThemeName' }
        $mode.SetAttribute($themeProperty, "$($palette.name).xml")
        $config.Save($configPath)
        Start-Process -FilePath $Launcher -ArgumentList ('"' + $first + '"')
        $editor = Wait-ForDocument $first
        try {
            & $styleCheck -EditorWindow $editor.MainWindowHandle -Document $first -EditorBackground $palette.editor -DeepBlack:($palette.name -eq 'Deep Black')
            Assert-OutlineGuides $editor.MainWindowHandle
            Assert-NavigationTheme $editor.MainWindowHandle $palette.name
            Assert-EditorFont $editor.MainWindowHandle 'D2Coding' 12
        } finally {
            $editor.CloseMainWindow() | Out-Null
            if (!$editor.WaitForExit(15000)) { throw "Timed out closing the $($palette.name) test editor." }
        }
    }

    # A choice in the actual Theme dialog previews immediately, survives a
    # palette switch and restart, and is restored by Cancel.
    Start-Process -FilePath $Launcher -ArgumentList ('"' + $first + '"')
    $editor = Wait-ForDocument $first
    try {
        $window = $editor.MainWindowHandle
        Assert-BoldPreview $window
        $dialog = Open-EditorTheme $window
        Select-ThemeCombo $dialog 2304 'Global Styles'
        Select-ThemeCombo $dialog 2202 'Consolas'
        Select-ThemeCombo $dialog 2203 '14'
        Assert-EditorFont $window 'Consolas' 14
        Select-ThemeCombo $dialog 2307 'SAS Sand'
        Assert-EditorFont $window 'Consolas' 14
        [WorkspaceProbe]::SendMessage($dialog, 0x111, 2301, [WorkspaceProbe]::GetDlgItem($dialog, 2301)) | Out-Null
        $dialog = Open-EditorTheme $window
        Select-ThemeCombo $dialog 2202 'D2Coding'
        Select-ThemeCombo $dialog 2203 '12'
        Assert-EditorFont $window 'D2Coding' 12
        [WorkspaceProbe]::SendMessage($dialog, 0x111, 2, 0) | Out-Null # IDCANCEL
        Assert-EditorFont $window 'Consolas' 14
    } finally {
        $editor.CloseMainWindow() | Out-Null
        if (!$editor.WaitForExit(15000)) { throw 'Timed out closing the font test editor.' }
    }
    Start-Process -FilePath $Launcher -ArgumentList ('"' + $first + '"')
    $editor = Wait-ForDocument $first
    try {
        Assert-EditorFont $editor.MainWindowHandle 'Consolas' 14
    } finally {
        $editor.CloseMainWindow() | Out-Null
        if (!$editor.WaitForExit(15000)) { throw 'Timed out closing the restarted font test editor.' }
    }
} finally {
    [IO.File]::WriteAllBytes($configPath, $originalConfig)
}
Write-Host "Verified SAS token styles, editor backgrounds, outline guides and common font selection in Deep Black and all $($palettes.Count) SAS themes."

# New paths distinguish a fresh open from reactivating tabs restored from the last session.
$startupMarkdown = Join-Path $fixture.FullName 'Startup.md'
$forwardedMarkdown = Join-Path $fixture.FullName '다른 문서.md'
Copy-Item -LiteralPath $markdown -Destination $startupMarkdown
Copy-Item -LiteralPath $longExtension -Destination $forwardedMarkdown
Start-Process -FilePath $Launcher -ArgumentList ('--full "' + $startupMarkdown + '"')
$full = Wait-ForDocument $startupMarkdown
try {
    Assert-Workspace $full.MainWindowHandle 2
    Assert-MarkdownTab $full $startupMarkdown
    $fullView = [SasStyleProbe]::FindWindowEx($full.MainWindowHandle, [IntPtr]::Zero, 'Scintilla', [IntPtr]::Zero)
    Assert-OutlineReadOnly $full.MainWindowHandle $fullView $startupMarkdown
    Start-Process -FilePath $Launcher -ArgumentList ('"' + $forwardedMarkdown + '"')
    Assert-MarkdownTab $full $forwardedMarkdown
    Assert-Workspace $full.MainWindowHandle 2
    Start-Process -FilePath $Launcher -ArgumentList ('--full "' + $second + '"')
    if ((Wait-ForDocument $second).Id -ne $full.Id) { throw 'A full-mode launch opened a second editor.' }
} finally {
    $full.CloseMainWindow() | Out-Null
    if (!$full.WaitForExit(15000)) { throw 'The full workspace could not close normally.' }
}
Write-Host 'Verified minimal and full workspace menus, safe mode switching and same-window file forwarding.'
