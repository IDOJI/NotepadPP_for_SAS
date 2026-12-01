/* Real Win32 modal dialog lifecycle, own hidden process only. Native mapper
   controls/messages follow the checked-in Notepad++ 8.9.8 source contract. */
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <commctrl.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include "../src/sas_shortcuts.h"
#define GRID 2601
#define MODIFY 2602
#define TAB 2604
#define FILTER 2608
#define GETCELL (WM_USER + 7004)
#define SETCURSOR (WM_USER + 7008)
#define GETROWS (WM_USER + 7023)
#define GETCOLS (WM_USER + 7024)
#define GETROW (WM_USER + 7027)
#define USER_EDIT (WM_APP + 21)
static HINSTANCE module;
static HWND host, overview, grid;
static FuncItem commands[17];
static ShortcutKey keys[17];
static int checks, failures, mapper_calls, editor_calls, selected, expected_index;
static int bad_grid, duplicate_row, wrong_module, timeouts, visibility_leaks, source_writes, last_edited = -1;
static int force_conflict, invalid_key, wrong_name, missing_conflict, duplicate_key, mismatched_key;
static ShortcutKey draft;
static unsigned char mapper_template[2048], editor_template[2048];
static void check(int ok, const char *message) { ++checks; if (!ok) { ++failures; printf("FAIL direct shortcuts: %s\n", message); } }
static unsigned char *word(unsigned char *p, WORD value) { memcpy(p, &value, 2); return p + 2; }
static unsigned char *string(unsigned char *p, const wchar_t *s) { size_t n = (wcslen(s) + 1) * 2; memcpy(p, s, n); return p + n; }
static unsigned char *dialog(unsigned char *p, int count) {
    DLGTEMPLATE d; memset(&d, 0, sizeof(d)); d.style = WS_POPUP | WS_CAPTION | WS_SYSMENU; d.cdit = (WORD)count; d.cx = 360; d.cy = 220;
    memcpy(p, &d, sizeof(d)); p += sizeof(d); p = word(p, 0); p = word(p, 0); return string(p, L"Isolated shortcut fixture");
}
static unsigned char *item(unsigned char *p, int id, const wchar_t *cls, DWORD style, const wchar_t *label) {
    DLGITEMTEMPLATE d; p = (unsigned char *)(((UINT_PTR)p + 3) & ~(UINT_PTR)3);
    memset(&d, 0, sizeof(d)); d.style = WS_CHILD | WS_VISIBLE | style; d.x = 10; d.y = 10; d.cx = 130; d.cy = 20; d.id = (WORD)id;
    memcpy(p, &d, sizeof(d)); p += sizeof(d); p = string(p, cls); p = string(p, label); return word(p, 0);
}
static void templates(void) {
    unsigned char *p = dialog(mapper_template, 5);
    p = item(p, TAB, WC_TABCONTROLW, 0, L""); p = item(p, FILTER, L"Edit", ES_AUTOHSCROLL, L"");
    p = item(p, MODIFY, L"Button", BS_PUSHBUTTON, L"Modify"); p = item(p, 2605, L"Static", 0, L"Menu command: Existing action"); item(p, IDCANCEL, L"Button", BS_PUSHBUTTON, L"Close");
    p = dialog(editor_template, 8);
    p = item(p, 5001, L"Button", BS_AUTOCHECKBOX, L"Ctrl"); p = item(p, 5002, L"Button", BS_AUTOCHECKBOX, L"Alt");
    p = item(p, 5003, L"Button", BS_AUTOCHECKBOX, L"Shift"); p = item(p, 5004, L"ComboBox", CBS_DROPDOWNLIST, L"");
    p = item(p, 5005, L"Edit", ES_READONLY, L""); p = item(p, 5012, L"Static", 0, L"Conflict"); p = item(p, IDOK, L"Button", BS_PUSHBUTTON, L"OK"); item(p, IDCANCEL, L"Button", BS_PUSHBUTTON, L"Cancel");
}
static void keep_test_hidden(LPARAM lp) {
    WINDOWPOS *p = (WINDOWPOS *)lp;
    /* A test failure must never put a window on the user's screen. Count any
       visibility request that the production subclass failed to suppress. */
    if (p->flags & SWP_SHOWWINDOW) ++visibility_leaks;
    p->flags &= ~SWP_SHOWWINDOW; p->flags |= SWP_NOACTIVATE;
}
static int row_command(int row) { return row >= 2 && row <= 18 ? 18 - row : expected_index; }
static LRESULT CALLBACK grid_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == GETROWS) return duplicate_row ? 19 : 18;
    if (msg == GETCOLS) return 3;
    if (msg == SETCURSOR) { selected = (int)wp; return 0; }
    if (msg == GETROW) return selected;
    if (msg == GETCELL) {
        struct { int row, col; } *cell = (void *)wp;
        int index = row_command(cell->row);
        if (cell->col == 1) wcscpy((wchar_t *)lp, commands[index].name);
        else if (cell->col == 3) wcscpy((wchar_t *)lp, cell->row == 1 || wrong_module ? L"OtherPlugin.dll" : L"SASOutline.dll");
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static INT_PTR CALLBACK editor_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INITDIALOG) {
        static const struct { const wchar_t *name; BYTE key; } choices[] = {
            {L"None",0},{L"F9",VK_F9},{L"F10",VK_F10},{L"F11",VK_F11},{L"C",'C'},
            {L"A",'A'},{L"Tab",VK_TAB},{L"Enter",VK_RETURN},{L"Left",VK_LEFT},{L"DEL",VK_DELETE}
        };
        size_t i;
        ShortcutKey *key = &keys[row_command(selected)]; ++editor_calls;
        draft = *key;
        SetDlgItemTextW(w, 5005, wrong_name ? L"Wrong command" : commands[row_command(selected)].name);
        if (missing_conflict) SetWindowLongPtrW(GetDlgItem(w, 5012), GWLP_ID, 5013);
        ShowWindow(GetDlgItem(w, 5012), SW_HIDE);
        SendDlgItemMessageW(w, 5001, BM_SETCHECK, key->ctrl ? BST_CHECKED : BST_UNCHECKED, 0);
        SendDlgItemMessageW(w, 5002, BM_SETCHECK, key->alt ? BST_CHECKED : BST_UNCHECKED, 0);
        SendDlgItemMessageW(w, 5003, BM_SETCHECK, key->shift ? BST_CHECKED : BST_UNCHECKED, 0);
        for (i = 0; i < sizeof(choices)/sizeof(choices[0]); ++i) {
            LRESULT row = SendDlgItemMessageW(w, 5004, CB_ADDSTRING, 0, (LPARAM)choices[i].name);
            SendDlgItemMessageW(w, 5004, CB_SETITEMDATA, row, mismatched_key && choices[i].key == VK_F9 ? VK_F10 : choices[i].key);
            if (choices[i].key == key->key) SendDlgItemMessageW(w, 5004, CB_SETCURSEL, row, 0);
        }
        if (duplicate_key) SendDlgItemMessageW(w, 5004, CB_ADDSTRING, 0, (LPARAM)L"F9");
        SetTimer(w, 1, 2000, NULL);
        SetWindowPos(w, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_SHOWWINDOW);
        check(row_command(selected) == expected_index, "hidden native editor targets the exact selected command despite reordered and foreign rows");
        return TRUE;
    }
    if (msg == WM_WINDOWPOSCHANGING) { keep_test_hidden(lp); return TRUE; }
    if (msg == WM_COMMAND && LOWORD(wp) >= 5001 && LOWORD(wp) <= 5004) {
        unsigned char conflict = 0;
        LRESULT choice = SendDlgItemMessageW(w, 5004, CB_GETCURSEL, 0, 0);
        draft.ctrl = SendDlgItemMessageW(w, 5001, BM_GETCHECK, 0, 0) == BST_CHECKED;
        draft.alt = SendDlgItemMessageW(w, 5002, BM_GETCHECK, 0, 0) == BST_CHECKED;
        draft.shift = SendDlgItemMessageW(w, 5003, BM_GETCHECK, 0, 0) == BST_CHECKED;
        if (choice >= 0) draft.key = (BYTE)SendDlgItemMessageW(w, 5004, CB_GETITEMDATA, choice, 0);
        SendMessageW(GetWindow(w, GW_OWNER), WM_USER + 43, (WPARAM)&draft, (LPARAM)&conflict);
        ShowWindow(GetDlgItem(w, 5012), conflict ? SW_SHOW : SW_HIDE);
        EnableWindow(GetDlgItem(w, IDOK), !invalid_key); return TRUE;
    }
    if (msg == WM_TIMER) { ++timeouts; EndDialog(w, IDCANCEL); return TRUE; }
    if (msg == WM_COMMAND && (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL)) { EndDialog(w, LOWORD(wp)); return TRUE; }
    return FALSE;
}
static INT_PTR CALLBACK mapper_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_USER + 43 && wp && lp) { *(unsigned char *)lp = force_conflict && ((ShortcutKey *)wp)->key; return TRUE; }
    if (msg == WM_INITDIALOG) {
        int i; TCITEMW tab = {0}; tab.mask = TCIF_TEXT; tab.pszText = L"Localized tab";
        for (i = 0; i < 5; ++i) SendDlgItemMessageW(w, TAB, TCM_INSERTITEMW, i, (LPARAM)&tab);
        grid = CreateWindowW(bad_grid ? L"Static" : L"BABYGRID", L"", WS_CHILD, 0, 0, 1, 1, w, (HMENU)GRID, module, NULL);
        selected = 1; SetTimer(w, 1, 2000, NULL);
        SetWindowPos(w, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_SHOWWINDOW); return TRUE;
    }
    if (msg == WM_WINDOWPOSCHANGING) { keep_test_hidden(lp); return TRUE; }
    if (msg == WM_TIMER) { ++timeouts; EndDialog(w, -1); return TRUE; }
    if (msg == WM_COMMAND && LOWORD(wp) == MODIFY) {
        INT_PTR result; NotificationPrefix changed = {0}; int index = row_command(selected);
        check(SendDlgItemMessageW(w, TAB, TCM_GETCURSEL, 0, 0) == 3, "direct editing switches to the Plugin commands category");
        check(selected >= 2 && selected <= 18, "mapper selects an owned command, not the foreign duplicate");
        KillTimer(w, 1); result = DialogBoxIndirectParamW(module, (DLGTEMPLATE *)editor_template, w, editor_proc, 0);
        if (result == IDOK) {
            keys[index] = draft;
            last_edited = index;
            changed.header.code = NPPN_SHORTCUTREMAPPED; changed.header.idFrom = commands[index].command_id; changed.header.hwndFrom = (HWND)&keys[index];
            sa_shortcuts_notify(&changed);
        }
        SetTimer(w, 1, 2000, NULL); return TRUE;
    }
    if (msg == WM_COMMAND && LOWORD(wp) == IDCANCEL) { EndDialog(w, -1); return TRUE; }
    return FALSE;
}
static LRESULT CALLBACK host_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == NPPM_GETSHORTCUTBYCMDID && wp >= 51000 && wp < 51017 && lp) { *(ShortcutKey *)lp = keys[wp - 51000]; return TRUE; }
    if (msg == NPPM_MENUCOMMAND && lp == IDM_SETTING_SHORTCUT_MAPPER) {
        ++mapper_calls; DialogBoxIndirectParamW(module, (DLGTEMPLATE *)mapper_template, host, mapper_proc, 0); return TRUE;
    }
    if (msg == NPPM_MODELESSDIALOG) { if (!wp) overview = (HWND)lp; return TRUE; }
    if (msg >= 2000 && msg < 3000) ++source_writes;
    return DefWindowProcW(w, msg, wp, lp);
}
static void click(int row, int column) {
    NMITEMACTIVATE n; memset(&n, 0, sizeof(n)); n.hdr.hwndFrom = GetDlgItem(overview, 401); n.hdr.idFrom = 401; n.hdr.code = NM_DBLCLK; n.iItem = row; n.iSubItem = column;
    SendMessageW(overview, WM_NOTIFY, 401, (LPARAM)&n);
}
static int cell_is(int row, const wchar_t *text) {
    wchar_t actual[128] = L""; LVITEMW cell = {0}; cell.iSubItem = 1; cell.pszText = actual; cell.cchTextMax = 128;
    SendMessageW(GetDlgItem(overview, 401), LVM_GETITEMTEXTW, row, (LPARAM)&cell); return !wcscmp(actual, text);
}
static HWND recorder(void) { return GetDlgItem(GetDlgItem(overview, 401), 406); }
static int leaked_keys;
static void pump(void) {
    MSG msg;
    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
        /* A host handles accelerators before dispatch; the recording hook
           must consume the original key before it reaches this point. */
        if (msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN) ++leaked_keys;
        TranslateMessage(&msg); DispatchMessageW(&msg);
    }
}
static void stroke(UINT key, int ctrl, int alt, int shift, int queued) {
    BYTE old[256], state[256] = {0}; HWND input = recorder();
    GetKeyboardState(old); state[VK_CONTROL] = ctrl ? 0x80 : 0; state[VK_MENU] = alt ? 0x80 : 0; state[VK_SHIFT] = shift ? 0x80 : 0;
    SetKeyboardState(state);
    if (queued) { PostMessageW(input, alt ? WM_SYSKEYDOWN : WM_KEYDOWN, key, 0); pump(); }
    else SendMessageW(input, alt ? WM_SYSKEYDOWN : WM_KEYDOWN, key, 0);
    if (queued) { PostMessageW(input, alt ? WM_SYSKEYUP : WM_KEYUP, key, (LPARAM)1 << 31); pump(); }
    else { SendMessageW(input, alt ? WM_SYSKEYUP : WM_KEYUP, key, (LPARAM)1 << 31); pump(); }
    SetKeyboardState(old);
}
int main(void) {
    WNDCLASSW cls = {0}; NppData data = {0}; int i, calls; ShortcutKey before[17]; LVITEMW state = {0};
    INITCOMMONCONTROLSEX controls = {sizeof(controls), ICC_LISTVIEW_CLASSES | ICC_TAB_CLASSES}; InitCommonControlsEx(&controls);
    module = GetModuleHandleW(NULL); templates(); cls.hInstance = module; cls.lpfnWndProc = host_proc; cls.lpszClassName = L"DirectShortcutHost"; RegisterClassW(&cls);
    host = CreateWindowW(cls.lpszClassName, L"", WS_OVERLAPPED, 0, 0, 1, 1, NULL, NULL, module, NULL);
    cls.lpfnWndProc = grid_proc; cls.lpszClassName = L"BABYGRID"; RegisterClassW(&cls);
    for (i = 0; i < 17; ++i) { _snwprintf(commands[i].name, 64, L"SAS function %d", i); commands[i].command_id = 51000 + i; }
    keys[5].ctrl = keys[5].shift = 1; keys[5].key = 'C'; data.npp = host;
    sa_shortcuts_init(data, module, commands, 17); sa_shortcuts_show();
    check(overview && !IsWindowVisible(overview), "overview stays hidden with its background host");
    check(!IsWindowEnabled(GetDlgItem(overview, 402)) && !IsWindowEnabled(GetDlgItem(overview, 407)), "record and clear buttons are disabled without a selection");
    calls = mapper_calls; click(-1, 1); click(17, 1); click(5, 0); check(mapper_calls == calls, "blank space invalid rows and function-name cells do not open an editor");
    check(!recorder(), "invalid double-clicks never start keyboard capture");
    {
        HWND table = GetDlgItem(overview, 401); RECT cell; LPARAM point;
        cell.top = 1; cell.left = LVIR_BOUNDS; SendMessageW(table, LVM_GETSUBITEMRECT, 12, (LPARAM)&cell);
        point = MAKELPARAM(cell.left + 20, (cell.top + cell.bottom) / 2);
        /* Queue the complete gesture before dispatch, so the control's
           mouse-tracking loop can consume the corresponding release. */
        PostMessageW(table, WM_LBUTTONDOWN, MK_LBUTTON, point); PostMessageW(table, WM_LBUTTONUP, 0, point);
        PostMessageW(table, WM_LBUTTONDBLCLK, MK_LBUTTON, point); PostMessageW(table, WM_LBUTTONUP, 0, point); pump();
        check(recorder() && GetFocus() == recorder() && mapper_calls == calls,
            "real list-view double-click messages leave the inline recorder focused after the final mouse release");
        stroke(VK_ESCAPE, 0, 0, 0, 0);
    }
    expected_index = 12; click(12, 1);
    check(recorder() && GetFocus() == recorder() && mapper_calls == calls && cell_is(12, L"Not assigned"),
        "double-clicking Not assigned focuses an inline recorder without opening a native dialog");
    stroke(VK_F9, 1, 1, 0, 1);
    check(!recorder() && last_edited == 12 && cell_is(12, L"Ctrl+Alt+F9") && !leaked_keys,
        "pressing and releasing Ctrl Alt F9 assigns immediately without leaking keys to host accelerators");
    expected_index = 5; memcpy(before, keys, sizeof(keys)); click(5, 1); stroke(VK_F10, 1, 0, 1, 1);
    check(editor_calls == 2 && last_edited == 5 && cell_is(5, L"Ctrl+Shift+F10"), "an assigned cell records a new combination directly and refreshes immediately");
    for (i = 0; i < 17; ++i) if (i != 5) check(!memcmp(&keys[i], &before[i], sizeof(keys[i])), "editing one shortcut preserves each other assignment");
    memcpy(before, keys, sizeof(keys)); calls = mapper_calls; click(5, 1);
    SendMessageW(recorder(), WM_KEYDOWN, VK_F11, 0); stroke(VK_ESCAPE, 0, 0, 0, 0);
    check(!recorder() && mapper_calls == calls && !memcmp(before, keys, sizeof(keys)), "Esc before releasing the recorded key cancels without changing any assignment");
    click(5, 1); SendMessageW(recorder(), WM_KILLFOCUS, (WPARAM)GetDlgItem(overview, 403), 0);
    check(!recorder() && mapper_calls == calls && !memcmp(before, keys, sizeof(keys)), "leaving the cell cancels recording and preserves the current shortcut");
    click(5, 1); stroke(VK_CONTROL, 1, 0, 0, 0); stroke('A', 0, 0, 0, 0); stroke(VK_RETURN, 0, 0, 0, 0);
    check(recorder() && mapper_calls == calls && !memcmp(before, keys, sizeof(keys)), "modifier-only and unsupported bare text keys stay in recording mode without assigning");
    stroke('A', 1, 0, 1, 1); check(cell_is(5, L"Ctrl+Shift+A"), "typing a valid combination after a rejected key assigns without OK");
    click(5, 1); stroke(VK_F11, 0, 0, 0, 1); check(cell_is(5, L"F11"), "single function keys are recorded without modifiers");
    SendMessageW(overview, WM_COMMAND, 407, 0); check(!keys[5].key && cell_is(5, L"Not assigned"), "Clear selected removes the assignment through native persistence");
    state.stateMask = LVIS_SELECTED; state.state = LVIS_SELECTED; SendMessageW(GetDlgItem(overview, 401), LVM_SETITEMSTATE, 7, (LPARAM)&state);
    expected_index = 7; SendMessageW(overview, WM_COMMAND, 402, 0); check(recorder() != NULL, "Record shortcut button starts inline capture for the selected row");
    stroke(VK_RETURN, 1, 0, 0, 1); check(keys[7].ctrl && keys[7].key == VK_RETURN, "Ctrl Enter is assigned rather than activating a dialog default button");
    {
        NMLVKEYDOWN key; memset(&key, 0, sizeof(key)); key.hdr.hwndFrom = GetDlgItem(overview, 401); key.hdr.code = LVN_KEYDOWN; key.wVKey = VK_RETURN;
        calls = editor_calls; SendMessageW(overview, WM_NOTIFY, 401, (LPARAM)&key); check(recorder() && editor_calls == calls, "Enter on a list row starts inline recording without a native chooser");
        stroke(VK_TAB, 1, 0, 1, 1); check(keys[7].ctrl && keys[7].shift && keys[7].key == VK_TAB, "Ctrl Shift Tab is recorded rather than moving focus out of the input");
    }
    calls = editor_calls; memcpy(before, keys, sizeof(keys));
    bad_grid = 1; click(7, 1); stroke(VK_F9, 1, 1, 0, 0); bad_grid = 0;
    duplicate_row = 1; click(7, 1); stroke(VK_F9, 1, 1, 0, 0); duplicate_row = 0;
    wrong_module = 1; click(7, 1); stroke(VK_F9, 1, 1, 0, 0); wrong_module = 0;
    check(editor_calls == calls && !memcmp(before, keys, sizeof(keys)), "unsupported grid ambiguous row and missing plugin abort without changing shortcuts");
    force_conflict = 1; click(7, 1); stroke(VK_F9, 1, 1, 0, 0); force_conflict = 0;
    { wchar_t guide[512]; GetDlgItemTextW(overview, 404, guide, 512); check(!memcmp(before, keys, sizeof(keys)) && wcsstr(guide, L"Already used") && wcsstr(guide, L"Existing action"), "native conflicts preserve assignments and explain which command already uses the shortcut"); }
    invalid_key = 1; click(7, 1); stroke(VK_F9, 1, 1, 0, 0); invalid_key = 0;
    wrong_name = 1; click(7, 1); stroke(VK_F9, 1, 1, 0, 0); wrong_name = 0;
    missing_conflict = 1; click(7, 1); stroke(VK_F9, 1, 1, 0, 0); missing_conflict = 0;
    duplicate_key = 1; click(7, 1); stroke(VK_F9, 1, 1, 0, 0); duplicate_key = 0;
    mismatched_key = 1; click(7, 1); stroke(VK_F9, 1, 1, 0, 0); mismatched_key = 0;
    check(!memcmp(before, keys, sizeof(keys)), "disabled OK wrong function missing validation ambiguous labels and mismatched native virtual keys never commit");
    click(7, 1); stroke(VK_F9, 0, 1, 1, 1);
    { wchar_t guide[512]; GetDlgItemTextW(overview, 404, guide, 512); check(cell_is(7, L"Alt+Shift+F9") && wcsstr(guide, L"Double-click") != NULL, "a successful retry saves the exact modifiers and restores normal instructions"); }
    calls = mapper_calls; click(7, 1); SendMessageW(GetDlgItem(overview, 401), WM_VSCROLL, SB_LINEDOWN, 0);
    check(!recorder() && mapper_calls == calls, "scrolling cancels the recorder instead of leaving it over a different row");
    click(7, 1); SendMessageW(overview, WM_CLOSE, 0, 0);
    check(!recorder() && mapper_calls == calls, "closing the overview cancels capture without saving");
    {
        HWND table = GetDlgItem(overview, 401);
        sa_shortcuts_show();
        SetDlgItemTextW(overview, 408, L"FUNCTION 12");
        check(SendMessageW(table, LVM_GETITEMCOUNT, 0, 0) == 1 && cell_is(0, L"Ctrl+Alt+F9"),
            "search matches part of the function name without regard to case");
        expected_index = 12; click(0, 1); stroke(VK_F10, 1, 0, 1, 1);
        check(last_edited == 12 && cell_is(0, L"Ctrl+Shift+F10") && !keys[0].key,
            "recording in the first filtered row changes the original command");
        SetDlgItemTextW(overview, 408, L"sHiFt+F10");
        check(SendMessageW(table, LVM_GETITEMCOUNT, 0, 0) == 1 && cell_is(0, L"Ctrl+Shift+F10"),
            "search matches the current assignment after remapping");
        SendMessageW(overview, WM_COMMAND, 407, 0);
        check(!keys[12].key && SendMessageW(table, LVM_GETITEMCOUNT, 0, 0) == 0 &&
            !IsWindowEnabled(GetDlgItem(overview, 402)) && !IsWindowEnabled(GetDlgItem(overview, 407)),
            "clearing a matching shortcut removes it from key search and disables row actions");
        SetDlgItemTextW(overview, 408, L"");
        check(SendMessageW(table, LVM_GETITEMCOUNT, 0, 0) == 17 && cell_is(12, L"Not assigned"),
            "clearing search restores all commands in their original order");
    }
    sa_shortcuts_show(); click(7, 1);
    check(!timeouts && !visibility_leaks && !source_writes && !leaked_keys, "native dialogs close automatically without visible windows document edits or accelerator key leaks");
    sa_shortcuts_shutdown(); check(!IsWindow(overview), "shutdown removes overview and temporary routing hooks");
    DestroyWindow(host); UnregisterClassW(L"BABYGRID", module); UnregisterClassW(L"DirectShortcutHost", module);
    printf("Direct shortcut checks: %d passed, %d failed\n", checks - failures, failures); return failures ? 1 : 0;
}
