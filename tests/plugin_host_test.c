/* Isolated native host for SASOutline.dll: creates only this process's hidden
 * windows and editor buffers. It never opens or controls Notepad++ itself. */
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "../src/npp_api.h"
#include "../src/sas_scintilla.h"
#include "../src/sas_heading.h"
#include "comment_fixture.h"
#include "block_banner_fixture.h"
#include "statement_banner_fixture.h"
#include "two_line_banner_fixture.h"
#include "../src/sas_assist.h"
#include "../src/sas_files.h"

#define FONT_SIZE_ID 101
#define SECTION_MIN_ID 102
#define SUBSECTION_MIN_ID 103
#define INCREASE_SECTION_LEVEL_ID 116
#define DECREASE_SECTION_LEVEL_ID 117
#define TEST_COMMAND_COUNT 25
#ifndef NPPM_GETPLUGINSCONFIGDIR
#define NPPM_GETPLUGINSCONFIGDIR (NPPMSG + 46)
#endif

typedef void (__cdecl *SetInfoFn)(NppData);
typedef FuncItem *(__cdecl *GetFuncsFn)(int *);
typedef void (__cdecl *NotifyFn)(NotificationPrefix *);
typedef BOOL (__cdecl *UnicodeFn)(void);
typedef const wchar_t *(__cdecl *NameFn)(void);
typedef LRESULT (__cdecl *MessageFn)(UINT, WPARAM, LPARAM);

static HWND host, views[2], captured_panel, captured_tree;
static DockData captured_dock;
static const char *source = "";
static const wchar_t *filename = L"fixture.sas";
static int language = SAS_LANGUAGE_ID, current_view, modeless_registered;
static int source_write_attempts, registrations, checks, failures;
static int dark_editor;
static UINT codepage = CP_UTF8;
static LRESULT buffer_id = 1, last_jump = -1, last_ensure = -1;
static LRESULT previous_ensure = -1;
static HWND last_jump_view;
static FuncItem *commands;
static NotifyFn notify_plugin;
static wchar_t settings_directory[MAX_PATH], settings_file[MAX_PATH];
static int config_directory_requests;
static HMENU main_menu, view_menu, file_menu;
static HWND right_container, right_client, floating_container, floating_client, floating_tab;
static WNDPROC original_tab_proc;
static int dock_calls;
static LRESULT caret_positions[2];
static int full_buffer_reads;
static WNDPROC drag_probe_previous;
static int drag_insert_marks, drag_highlights;
static LRESULT CALLBACK drag_probe(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    if(msg==TVM_SETINSERTMARK) ++drag_insert_marks;
    if(msg==TVM_SELECTITEM && wp==TVGN_DROPHILITE) ++drag_highlights;
    return CallWindowProcW(drag_probe_previous,w,msg,wp,lp);
}
static LRESULT top_document_line = -1, top_subline = -1;
static HWND last_scroll_view;
static int end_at_last_line[2] = {1, 1};
static int vertical_scroll_calls, incorrect_scroll_order;
static LRESULT selection_anchor;
static int selection_count = 1, rectangular, read_only, editing_enabled;
static int undo_depth, undo_groups, replacement_calls, edit_group_errors;
static char copied_code[8192];
static int copy_range_calls;
static char edit_text[8192], undo_text[8192];
static ShortcutKey mapped_shortcuts[TEST_COMMAND_COUNT];
static HWND shortcuts_window;
static HWND settings_window, advanced_window;
static int mapper_calls, shortcut_queries;
static BOOL CALLBACK capture_shortcuts(HWND w, LPARAM unused) {
    wchar_t cls[80]; (void)unused;
    if (GetWindow(w, GW_OWNER) == host && GetClassNameW(w, cls, 80) && !wcscmp(cls, L"SASOutlineShortcuts")) shortcuts_window = w;
    return TRUE;
}
static int shortcut_cell_is(int row, const wchar_t *expected) {
    wchar_t text[128] = L""; LVITEMW item = {0}; item.iSubItem = 1; item.pszText = text; item.cchTextMax = 128;
    SendMessageW(GetDlgItem(shortcuts_window, 401), LVM_GETITEMTEXTW, row, (LPARAM)&item);
    return !wcscmp(text, expected);
}

static LRESULT position_at_line(int line)
{
    size_t i = 0;
    while (source[i] && line > 0) {
        if (source[i] == '\r') { --line; if (source[i + 1] == '\n') ++i; }
        else if (source[i] == '\n') --line;
        ++i;
    }
    return (LRESULT)i;
}

static LRESULT CALLBACK dock_tab_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_LBUTTONDBLCLK) {
        ++dock_calls;
        SetParent(captured_panel, right_client);
        return 0;
    }
    return CallWindowProcW(original_tab_proc, hwnd, msg, wp, lp);
}

static void check(int condition, const char *name)
{
    ++checks;
    if (!condition) {
        ++failures;
        printf("FAIL %02d: %s\n", checks, name);
        printf("::error title=Plugin host assertion failed::%s\n", name);
    } else {
        printf("PASS %02d: %s\n", checks, name);
    }
}

static LRESULT CALLBACK mock_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (hwnd == host) {
        switch (msg) {
        case NPPM_GETMENUHANDLE: return wp == 1 ? (LRESULT)main_menu : 0;
        case WM_COMMAND:
            if (commands && LOWORD(wp) >= 50000 && LOWORD(wp) < 50000 + TEST_COMMAND_COUNT) {
                commands[LOWORD(wp) - 50000].function(); return 0;
            }
            break;
        case NPPM_GETCURRENTSCINTILLA: *(int *)lp = current_view; return TRUE;
        case NPPM_GETCURRENTLANGTYPE: *(int *)lp = language; return TRUE;
        case NPPM_GETCURRENTBUFFERID: return buffer_id;
        case NPPM_GETSHORTCUTBYCMDID:
            ++shortcut_queries;
            if (wp >= 50000 && wp < 50000 + TEST_COMMAND_COUNT && lp) { *(ShortcutKey *)lp = mapped_shortcuts[wp - 50000]; return mapped_shortcuts[wp - 50000].key != 0; }
            return FALSE;
        case NPPM_MENUCOMMAND:
            if (lp == IDM_EDIT_TOGGLEREADONLY) { read_only = !read_only; return TRUE; }
            if (lp == IDM_SETTING_SHORTCUT_MAPPER) {
                NotificationPrefix remapped = {0}; ++mapper_calls;
                mapped_shortcuts[7].ctrl = 1; mapped_shortcuts[7].alt = 0; mapped_shortcuts[7].shift = 1; mapped_shortcuts[7].key = VK_F10;
                remapped.header.code = NPPN_SHORTCUTREMAPPED; remapped.header.idFrom = 50007; remapped.header.hwndFrom = (HWND)&mapped_shortcuts[7];
                notify_plugin(&remapped); return TRUE;
            }
            return FALSE;
        case NPPM_GETPLUGINSCONFIGDIR:
            ++config_directory_requests;
            if (wp && lp) lstrcpynW((wchar_t *)lp, settings_directory, (int)wp);
            return lstrlenW(settings_directory);
        case NPPM_GETFILENAME:
            if (wp && lp) lstrcpynW((wchar_t *)lp, filename, (int)wp);
            return TRUE;
        case NPPM_MODELESSDIALOG: {
            wchar_t cls[80];
            if (!wp && GetClassNameW((HWND)lp, cls, 80)) {
                if (!wcscmp(cls, L"SASOutlineAssistSettings")) settings_window = (HWND)lp;
                if (!wcscmp(cls, L"SASOutlineAdvancedSettings")) advanced_window = (HWND)lp;
            }
            modeless_registered = wp == 0; return (LRESULT)lp;
        }
        case NPPM_DMMREGASDCKDLG:
            captured_dock = *(DockData *)lp;
            captured_panel = captured_dock.client;
            captured_tree = GetDlgItem(captured_panel, 100);
            SetParent(captured_panel, right_client);
            ++registrations;
            return TRUE;
        case NPPM_DMMSHOW: ShowWindow((HWND)lp, SW_SHOW); return TRUE;
        case NPPM_DMMHIDE: ShowWindow((HWND)lp, SW_HIDE); return TRUE;
        }
    } else if (hwnd == views[0] || hwnd == views[1]) {
        switch (msg) {
        case SCI_GETLENGTH: return (LRESULT)strlen(source);
        case SCI_GETCODEPAGE: return codepage;
        case SCI_STYLEGETFORE: return dark_editor ? RGB(224,232,245) : RGB(33,48,71);
        case SCI_STYLEGETBACK:
            if (wp == 33) return dark_editor ? RGB(23,30,43) : RGB(240,244,249);
            return dark_editor ? RGB(16,21,31) : RGB(251,252,254);
        case SCI_GETCURRENTPOS: return caret_positions[hwnd == views[1]];
        case SCI_GETANCHOR: return selection_anchor;
        case SCI_COPYRANGE:
            if((size_t)wp<=(size_t)lp && (size_t)lp<=strlen(source) && (size_t)lp-(size_t)wp<sizeof(copied_code)) {
                memcpy(copied_code,source+(size_t)wp,(size_t)lp-(size_t)wp);
                copied_code[(size_t)lp-(size_t)wp]=0;++copy_range_calls;
            }
            return 0;
        case SCI_GETREADONLY: return read_only;
        case SCI_GETSELECTIONS: return selection_count;
        case SCI_SELECTIONISRECTANGLE: return rectangular;
        case SCI_BEGINUNDOACTION:
            if (!editing_enabled || undo_depth) ++edit_group_errors;
            strcpy(undo_text, source); ++undo_depth; return 0;
        case SCI_ENDUNDOACTION:
            if (undo_depth != 1) ++edit_group_errors;
            --undo_depth; ++undo_groups; return 0;
        case SCI_REPLACESEL: {
            LRESULT caret = caret_positions[hwnd == views[1]];
            size_t start = (size_t)(caret < selection_anchor ? caret : selection_anchor);
            size_t end = (size_t)(caret > selection_anchor ? caret : selection_anchor);
            size_t new_length = strlen((const char *)lp), old_length = strlen(source);
            if (!editing_enabled || read_only || source != edit_text || undo_depth != 1 ||
                end > old_length || old_length - (end - start) + new_length >= sizeof(edit_text)) {
                ++source_write_attempts; return 0;
            }
            memmove(edit_text + start + new_length, edit_text + end, old_length - end + 1);
            memcpy(edit_text + start, (const void *)lp, new_length);
            caret_positions[hwnd == views[1]] = (LRESULT)(start + new_length);
            selection_anchor = caret_positions[hwnd == views[1]];
            ++replacement_calls; return 0;
        }
        case SCI_SETSEL:
            if (!editing_enabled) ++source_write_attempts;
            selection_anchor = (LRESULT)wp; caret_positions[hwnd == views[1]] = (LRESULT)lp; return 0;
        case SCI_LINEFROMPOSITION: {
            size_t i = 0;
            LRESULT line = 0;
            while (source[i] && i < (size_t)wp) {
                if (source[i] == '\r') { ++line; if (source[i + 1] == '\n') ++i; }
                else if (source[i] == '\n') ++line;
                ++i;
            }
            return line;
        }
        case SCI_GETTEXT: {
            size_t length = strlen(source);
            ++full_buffer_reads;
            if (!wp || !lp) return 0;
            if (length >= (size_t)wp) length = (size_t)wp - 1;
            memcpy((void *)lp, source, length);
            ((char *)lp)[length] = 0;
            return (LRESULT)length;
        }
        case SCI_ENSUREVISIBLE:
            previous_ensure = last_ensure; last_ensure = (LRESULT)wp; return 0;
        case SCI_SCROLLCARET: return 0;
        case SCI_GOTOLINE:
            caret_positions[hwnd == views[1]] = position_at_line((int)wp);
            last_jump = (LRESULT)wp; last_jump_view = hwnd; return 0;
        case SCI_SETENDATLASTLINE:
            end_at_last_line[hwnd == views[1]] = wp != 0; return 0;
        case SCI_SCROLLVERTICAL:
            if (last_ensure != last_jump || last_jump_view != hwnd ||
                (last_jump != (LRESULT)wp && previous_ensure != (LRESULT)wp) ||
                end_at_last_line[hwnd == views[1]]) ++incorrect_scroll_order;
            ++vertical_scroll_calls;
            top_document_line = (LRESULT)wp; top_subline = (LRESULT)lp; last_scroll_view = hwnd;
            return 0;
        default:
            /* No other Scintilla operation is expected from this outline. */
            if (msg >= 2000 && msg < 3000) ++source_write_attempts;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void event(UINT code, int modification)
{
    NotificationPrefix notification;
    memset(&notification, 0, sizeof(notification));
    notification.header.hwndFrom = code == SCN_MODIFIED || code == SCN_UPDATEUI || code == SCN_FOCUSIN ? views[current_view] : host;
    notification.header.idFrom = (UINT_PTR)buffer_id;
    notification.header.code = code;
    notification.modification_type = modification;
    notify_plugin(&notification);
}

static HTREEITEM root_at(int index)
{
    HTREEITEM item = (HTREEITEM)SendMessageW(captured_tree, TVM_GETNEXTITEM, TVGN_ROOT, 0);
    while (item && index-- > 0)
        item = (HTREEITEM)SendMessageW(captured_tree, TVM_GETNEXTITEM, TVGN_NEXT, (LPARAM)item);
    return item;
}

static HTREEITEM child_of(HTREEITEM parent)
{
    return (HTREEITEM)SendMessageW(captured_tree, TVM_GETNEXTITEM, TVGN_CHILD, (LPARAM)parent);
}

static int label_is(HTREEITEM handle, const wchar_t *expected)
{
    TVITEMW item;
    wchar_t label[512];
    memset(&item, 0, sizeof(item));
    label[0] = 0;
    item.mask = TVIF_TEXT;
    item.hItem = handle;
    item.pszText = label;
    item.cchTextMax = 512;
    return handle && SendMessageW(captured_tree, TVM_GETITEMW, 0, (LPARAM)&item) &&
        lstrcmpW(label, expected) == 0;
}

static UINT item_state(HTREEITEM handle)
{
    TVITEMW item;
    memset(&item, 0, sizeof(item));
    item.mask = TVIF_STATE;
    item.stateMask = TVIS_BOLD | TVIS_EXPANDED;
    item.hItem = handle;
    SendMessageW(captured_tree, TVM_GETITEMW, 0, (LPARAM)&item);
    return item.state;
}

static void select_item(HTREEITEM item)
{
    SendMessageW(captured_tree, TVM_SELECTITEM, TVGN_CARET, (LPARAM)item);
}

static int highlighted(HTREEITEM item)
{
    HWND column=GetDlgItem(captured_panel,111); RECT row,bounds; HDC dc,memory;
    HBITMAP bitmap;HGDIOBJ old;int result;
    if(!item || !column) return 0;
    *(HTREEITEM *)&row=item;
    if(!SendMessageW(captured_tree,TVM_GETITEMRECT,FALSE,(LPARAM)&row)) return 0;
    MapWindowPoints(captured_tree,column,(POINT *)&row,2);GetClientRect(column,&bounds);
    if(row.bottom<=0 || row.top>=bounds.bottom || bounds.right<1 || bounds.bottom<1) return 0;
    dc=GetDC(column);memory=CreateCompatibleDC(dc);bitmap=CreateCompatibleBitmap(dc,bounds.right,bounds.bottom);
    old=SelectObject(memory,bitmap);SendMessageW(column,WM_PRINTCLIENT,(WPARAM)memory,PRF_CLIENT);
    result=GetPixel(memory,bounds.right/2,(row.top+row.bottom)/2)==RGB(220,35,45);
    SelectObject(memory,old);DeleteObject(bitmap);DeleteDC(memory);ReleaseDC(column,dc);return result;
}

static int read_only_paints_highlight(HWND checkbox, int checked)
{
    HIGHCONTRASTW contrast = {0};
    COLORREF background, expected;
    RECT bounds;
    HDC dc, memory;
    HBITMAP bitmap;
    HGDIOBJ previous;
    int result;
    wchar_t name[32] = {0};
    DRAWITEMSTRUCT item = {0};

    contrast.cbSize = sizeof(contrast);
    GetClientRect(checkbox, &bounds);
    if (bounds.right < 2 || bounds.bottom < 1) return 0;
    dc = GetDC(checkbox);
    memory = CreateCompatibleDC(dc);
    bitmap = CreateCompatibleBitmap(dc, bounds.right, bounds.bottom);
    previous = SelectObject(memory, bitmap);
    item.CtlType = ODT_BUTTON;
    item.CtlID = GetDlgCtrlID(checkbox);
    item.itemAction = ODA_DRAWENTIRE;
    item.itemState = IsWindowEnabled(checkbox) ? 0 : ODS_DISABLED;
    item.hwndItem = checkbox;
    item.hDC = memory;
    item.rcItem = bounds;
    SendMessageW(GetParent(checkbox), WM_DRAWITEM, item.CtlID, (LPARAM)&item);
    background = GetPixel(memory, bounds.right - 1, bounds.bottom / 2);
    expected = background;
    if (checked) {
        expected = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
            (contrast.dwFlags & HCF_HIGHCONTRASTON) ? GetSysColor(COLOR_HIGHLIGHT) : RGB(255, 174, 56);
    }
    GetWindowTextW(checkbox, name, sizeof(name) / sizeof(name[0]));
    result = background != CLR_INVALID && GetPixel(memory, 0, bounds.bottom / 2) == expected &&
        !wcscmp(name, checked ? L"Read only (on)" : L"Read only (off)");
    SelectObject(memory, previous);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(checkbox, dc);
    return result;
}

static int legacy_blue_highlight(HTREEITEM item)
{
    NMTVCUSTOMDRAW draw;
    LRESULT result;
    memset(&draw, 0, sizeof(draw));
    draw.nmcd.hdr.hwndFrom = captured_tree;
    draw.nmcd.hdr.idFrom = 100;
    draw.nmcd.hdr.code = NM_CUSTOMDRAW;
    draw.nmcd.dwDrawStage = CDDS_ITEMPREPAINT;
    draw.nmcd.dwItemSpec = (DWORD_PTR)item;
    draw.nmcd.uItemState = CDIS_SELECTED | CDIS_FOCUS;
    draw.clrTextBk = CLR_DEFAULT;
    result = SendMessageW(captured_panel, WM_NOTIFY, 100, (LPARAM)&draw);
    return item && result == CDRF_NEWFONT && draw.clrTextBk == GetSysColor(COLOR_HIGHLIGHT) &&
        draw.clrText == GetSysColor(COLOR_HIGHLIGHTTEXT) &&
        !(draw.nmcd.uItemState & (CDIS_SELECTED | CDIS_FOCUS));
}

static void caret_at_line(int line)
{
    caret_positions[current_view] = position_at_line(line);
    event(SCN_UPDATEUI, 0);
}

static int item_colors(HTREEITEM item, COLORREF foreground, COLORREF background)
{
    NMTVCUSTOMDRAW draw = {0}; LRESULT result;
    draw.nmcd.hdr.hwndFrom = captured_tree; draw.nmcd.hdr.idFrom = 100;
    draw.nmcd.hdr.code = NM_CUSTOMDRAW;
    draw.nmcd.dwDrawStage = CDDS_ITEMPREPAINT;
    draw.nmcd.dwItemSpec = (DWORD_PTR)item;
    draw.clrText = draw.clrTextBk = CLR_DEFAULT;
    result = SendMessageW(captured_panel, WM_NOTIFY, 100, (LPARAM)&draw);
    return result == CDRF_NEWFONT && draw.clrText == foreground && draw.clrTextBk == background;
}

static void pump_messages(void)
{
    MSG message;
    while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
}

static void reset_jump(void)
{
    last_jump = -1;
    last_ensure = -1;
    previous_ensure = -1;
    last_jump_view = NULL;
    top_document_line = -1;
    top_subline = -1;
    last_scroll_view = NULL;
}

static void mouse_click(int x, int y)
{
    reset_jump();
    SendMessageW(captured_tree, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, y));
    SendMessageW(captured_tree, WM_LBUTTONUP, 0, MAKELPARAM(x, y));
    pump_messages();
}

static int item_rectangle(HTREEITEM item, RECT *rect)
{
    memset(rect, 0, sizeof(*rect));
    *(HTREEITEM *)rect = item;
    return item && (int)SendMessageW(captured_tree, TVM_GETITEMRECT, TRUE, (LPARAM)rect);
}

static void click_item(HTREEITEM item)
{
    RECT rect;
    if (item_rectangle(item, &rect))
        mouse_click(rect.left + 2, (rect.top + rect.bottom) / 2);
    else reset_jump();
}

enum { DROP_BOTTOM, DROP_CENTER, DROP_TOP };

static void drag_items(HTREEITEM from, HTREEITEM to, int mode, int position)
{
    RECT a, b;
    LPARAM target;
    int y;
    if (!item_rectangle(from, &a) || !item_rectangle(to, &b)) {
        check(0, "drag endpoints are visible"); return;
    }
    SendMessageW(captured_tree, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(a.left + 2, a.top + 2));
    y = b.bottom - 2;
    if (position == DROP_CENTER) y = (b.top + b.bottom) / 2;
    if (position == DROP_TOP) y = b.top + 2;
    target = MAKELPARAM(b.left + 2, y);
    SendMessageW(captured_tree, WM_MOUSEMOVE, MK_LBUTTON, target);
    if (mode == 1) SendMessageW(captured_tree, WM_KEYDOWN, VK_ESCAPE, 0);
    if (mode == 3) event(SCN_MODIFIED, SC_MOD_INSERTTEXT);
    SendMessageW(captured_tree, WM_LBUTTONUP, 0,
        mode == 2 ? MAKELPARAM(-10, -10) : target);
    pump_messages();
}

static int click_toggle(HTREEITEM item)
{
    RECT rect;
    TVHITTESTINFO hit;
    int x;
    if (!item_rectangle(item, &rect)) return 0;
    for (x = 0; x < rect.left; ++x) {
        memset(&hit, 0, sizeof(hit));
        hit.pt.x = x; hit.pt.y = (rect.top + rect.bottom) / 2;
        SendMessageW(captured_tree, TVM_HITTEST, 0, (LPARAM)&hit);
        if (hit.hItem == item && (hit.flags & TVHT_ONITEMBUTTON)) {
            mouse_click(x, hit.pt.y);
            return 1;
        }
    }
    return 0;
}

static HWND combo_parent(int id)
{
    if (id != SECTION_MIN_ID && id != SUBSECTION_MIN_ID) return captured_panel;
    if (!IsWindow(advanced_window)) {
        commands[6].function();
        if (settings_window) SendMessageW(settings_window, WM_COMMAND, 335, 0);
    }
    return advanced_window;
}

static int combo_value(int id)
{
    wchar_t text[32];
    if (!GetDlgItemTextW(combo_parent(id), id, text, 32)) return -1;
    return _wtoi(text);
}

static int change_combo(int id, int value)
{
    HWND parent = combo_parent(id), combo = GetDlgItem(parent, id);
    wchar_t text[16];
    LRESULT index;
    wsprintfW(text, L"%d", value);
    index = SendMessageW(combo, CB_FINDSTRINGEXACT, (WPARAM)-1, (LPARAM)text);
    if (index == CB_ERR) return 0;
    SendMessageW(combo, CB_SETCURSEL, (WPARAM)index, 0);
    if (parent == captured_panel)
        SendMessageW(parent, WM_COMMAND, MAKEWPARAM(id, CBN_SELCHANGE), (LPARAM)combo);
    else SendMessageW(parent, WM_COMMAND, 336, 0);
    pump_messages();
    return combo_value(id) == value;
}

static int font_height(void)
{
    LOGFONTW font;
    HFONT handle = (HFONT)SendMessageW(captured_tree, WM_GETFONT, 0, 0);
    memset(&font, 0, sizeof(font));
    return handle && GetObjectW(handle, sizeof(font), &font) ? font.lfHeight : 0;
}

static int create_settings_fixture(void)
{
    wchar_t executable_path[MAX_PATH], base[MAX_PATH];
    wchar_t *separator;
    DWORD length = GetModuleFileNameW(NULL, executable_path, MAX_PATH);
    if (!length || length >= MAX_PATH || lstrlenW(executable_path) > MAX_PATH - 80 ||
        (executable_path[0] != L'C' && executable_path[0] != L'c' && executable_path[0] != L'D' && executable_path[0] != L'd') ||
        executable_path[1] != L':' || executable_path[2] != L'\\') return 0;
    separator = wcsrchr(executable_path, L'\\');
    if (!separator) return 0;
    *separator = 0;
    wsprintfW(base, L"%s\\settings-fixture", executable_path);
    if (!CreateDirectoryW(base, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return 0;
    wsprintfW(settings_directory, L"%s\\run-%lu-%lu", base, GetCurrentProcessId(), GetTickCount());
    if (!CreateDirectoryW(settings_directory, NULL)) return 0;
    wsprintfW(settings_file, L"%s\\SASOutline.ini", settings_directory);
    return 1;
}

static void activate_selection(int keyboard)
{
    last_jump = -1;
    last_ensure = -1;
    last_jump_view = NULL;
    if (keyboard) {
        NMTVKEYDOWN key;
        memset(&key, 0, sizeof(key));
        key.hdr.hwndFrom = captured_tree;
        key.hdr.idFrom = 100;
        key.hdr.code = TVN_KEYDOWN;
        key.wVKey = VK_RETURN;
        SendMessageW(captured_panel, WM_NOTIFY, 100, (LPARAM)&key);
    } else {
        NMHDR click;
        memset(&click, 0, sizeof(click));
        click.hwndFrom = captured_tree;
        click.idFrom = 100;
        click.code = NM_DBLCLK;
        SendMessageW(captured_panel, WM_NOTIFY, 100, (LPARAM)&click);
    }
}

static void test_shift_wheel(void)
{
    static char document[4096];
    static const wchar_t pin_title[] = L"A long pinned SAS program name and local file path that requires horizontal scrolling.sas";
    HWND pins = GetDlgItem(captured_panel, SA_PIN_LIST);
    size_t length = 0;
    check(pins != NULL, "minimal workspace creates the pinned list");
    if (!pins) return;
    for (int i = 0; i < 20; ++i) {
        length += (size_t)sprintf(document + length,
            "/* # A long SAS section title that requires horizontal scrolling and remains visible while navigating row %d */\n", i);
        if (i < 10) SendMessageW(pins, LB_ADDSTRING, 0, (LPARAM)pin_title);
    }
    source = document;
    event(SCN_MODIFIED, SC_MOD_INSERTTEXT);
    commands[0].function();
    SendMessageW(pins, LB_SETHORIZONTALEXTENT, 650, 0);
    for (int i = 0; i < 2; ++i) {
        HWND list = i ? pins : captured_tree;
        SetWindowPos(list, NULL, 0, 0, 225, 108, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        SendMessageW(list, WM_HSCROLL, SB_LEFT, 0);
        SendMessageW(list, WM_VSCROLL, SB_TOP, 0);
        int first = GetScrollPos(list, SB_VERT);
        SendMessageW(list, WM_MOUSEWHEEL, MAKEWPARAM(MK_SHIFT, -60), 0);
        check(GetScrollPos(list, SB_HORZ) == 0 && GetScrollPos(list, SB_VERT) == first,
            i ? "pinned list accumulates a partial shifted wheel step" : "outline accumulates a partial shifted wheel step");
        SendMessageW(list, WM_MOUSEWHEEL, MAKEWPARAM(MK_SHIFT, -60), 0);
        int offset = GetScrollPos(list, SB_HORZ);
        check(offset > 0 && GetScrollPos(list, SB_VERT) == first,
            i ? "Shift-wheel moves the pinned list to the right without moving down" : "Shift-wheel moves outline headings to the right without moving down");
        SendMessageW(list, WM_MOUSEWHEEL, MAKEWPARAM(0, -120), 0);
        int scrolled = GetScrollPos(list, SB_VERT);
        check(scrolled > first && GetScrollPos(list, SB_HORZ) == offset,
            i ? "plain wheel scrolls the pinned list vertically" : "plain wheel scrolls the outline vertically");
        SendMessageW(list, WM_MOUSEWHEEL, MAKEWPARAM(MK_SHIFT, 120), 0);
        check(GetScrollPos(list, SB_HORZ) == 0 && GetScrollPos(list, SB_VERT) == scrolled,
            i ? "reversing the shifted wheel moves the pinned list to the left" : "reversing the shifted wheel moves outline headings to the left");
    }
}

static void test_minimal_drag(void)
{
    const char *original = "/* # First */\n/* ### Skipped level */\n"
        "/* ## Sub A */\n/* ### Child */\nx=1;\n/* ## Sub B */\ny=2;\n"
        "/* # Second */\n/* ## Other */\nz=3;\n";
    const char *reordered = "/* # First */\n/* ### Skipped level */\n"
        "/* ## Sub B */\ny=2;\n/* ## Sub A */\n/* ### Child */\nx=1;\n"
        "/* # Second */\n/* ## Other */\nz=3;\n";
    const char *across = "/* # First */\n/* ### Skipped level */\n/* ## Sub B */\ny=2;\n"
        "/* # Second */\n/* ## Other */\nz=3;\n/* ## Sub A */\n/* ### Child */\nx=1;\n";
    HTREEITEM first, second, skipped, a, b;
    editing_enabled = 1;
    source = edit_text;
    strcpy(edit_text, original);
    event(SCN_MODIFIED, SC_MOD_INSERTTEXT);
    commands[0].function();
    commands[1].function();
    first = root_at(0);
    second = root_at(1);
    skipped = child_of(first);
    a = (HTREEITEM)SendMessageW(captured_tree, TVM_GETNEXTITEM, TVGN_NEXT, (LPARAM)skipped);
    b = (HTREEITEM)SendMessageW(captured_tree, TVM_GETNEXTITEM, TVGN_NEXT, (LPARAM)a);
    drag_probe_previous = (WNDPROC)SetWindowLongPtrW(captured_tree, GWLP_WNDPROC, (LONG_PTR)drag_probe);

    drag_items(first, second, 0, 1);
    check(!strcmp(edit_text, original) && replacement_calls == 0 && drag_highlights == 0 && drag_insert_marks == 0,
        "top-level sections use row edges for reordering in the minimal workspace");
    drag_items(a, skipped, 0, 0);
    check(!strcmp(edit_text, original) && replacement_calls == 0 && drag_highlights == 0 && drag_insert_marks == 0,
        "a row edge at a different depth is not a sibling insertion point");

    SendDlgItemMessageW(captured_panel, 205, BM_SETCHECK, BST_UNCHECKED, 0);
    drag_items(a, b, 0, 0);
    check(!strcmp(edit_text, reordered) && replacement_calls == 1 && undo_groups == 1 &&
        !strcmp(undo_text, original) && drag_highlights == 0 && drag_insert_marks == 2,
        "minimal workspace reorders a sibling and its subtree together in one undo group");
    skipped = child_of(root_at(0));
    b = TreeView_GetNextSibling(captured_tree, skipped);
    a = TreeView_GetNextSibling(captured_tree, b);
    drag_items(a, b, 0, DROP_TOP);
    check(!strcmp(edit_text, original) && !strcmp(undo_text, reordered) && undo_groups == 2,
        "dropping on the upper edge of the previous level-two peer moves the subtree above it");

    a = TreeView_GetNextSibling(captured_tree, child_of(root_at(0)));
    drag_items(a, child_of(root_at(1)), 0, DROP_BOTTOM);
    a = TreeView_GetNextSibling(captured_tree, child_of(root_at(1)));
    check(!strcmp(edit_text, across) && !strcmp(undo_text, original) && undo_groups == 3 &&
        label_is(a, L"Sub A") && label_is(child_of(a), L"Child"),
        "dropping on a later level-two peer moves the section and its child across parents");

    first = root_at(0);
    SendMessageW(captured_tree, TVM_EXPAND, TVE_COLLAPSE, (LPARAM)first);
    {
        int highlights = drag_highlights, marks = drag_insert_marks;
        drag_items(a, first, 0, DROP_CENTER);
        check(drag_highlights == highlights + 2 && drag_insert_marks == marks,
            "dropping under a parent shows and clears its highlight without a sibling insertion line");
    }
    first = root_at(0);
    b = TreeView_GetNextSibling(captured_tree, child_of(first));
    a = TreeView_GetNextSibling(captured_tree, b);
    check(!strcmp(edit_text, reordered) && !strcmp(undo_text, across) && undo_groups == 4 &&
        (item_state(first) & TVIS_EXPANDED) && label_is(a, L"Sub A") && label_is(child_of(a), L"Child"),
        "a center drop appends the level-two subtree under a collapsed level-one section");
    {
        const char *empty_parent = "/* # Empty */\r\n/* # Filled */\r\n"
            "/* ## Move */\r\nx=1;\r\n/* ## Stay */\r\ny=2;";
        const char *moved_under = "/* # Empty */\r\n/* ## Move */\r\nx=1;\r\n"
            "/* # Filled */\r\n/* ## Stay */\r\ny=2;";
        const char *reordered_empty = "/* # Empty */\r\n/* # Filled */\r\n"
            "/* ## Stay */\r\ny=2;\r\n/* ## Move */\r\nx=1;\r\n";
        HTREEITEM move, stay;
        strcpy(edit_text, empty_parent);
        event(SCN_MODIFIED, SC_MOD_INSERTTEXT);
        commands[0].function();
        commands[1].function();
        drag_items(child_of(root_at(1)), root_at(0), 0, DROP_CENTER);
        check(!strcmp(edit_text, moved_under) && undo_groups == 5 &&
            !strcmp(undo_text, empty_parent) && label_is(child_of(root_at(0)), L"Move"),
            "a center drop moves a subsection under an empty level-one section");
        move=child_of(root_at(0));stay=child_of(root_at(1));
        drag_items(move, stay, 0, DROP_BOTTOM);
        check(!strcmp(edit_text,reordered_empty),"row-edge drag reorders same-level source text without changing levels");
        check(!strcmp(undo_text,moved_under) && undo_groups == 6,"row-edge reorder remains one undo action");
        check(label_is(child_of(root_at(1)),L"Stay") &&
            label_is(TreeView_GetNextSibling(captured_tree,child_of(root_at(1))),L"Move"),
            "row-edge reorder rebuilds the outline in the new sibling order");
    }
    SetWindowLongPtrW(captured_tree, GWLP_WNDPROC, (LONG_PTR)drag_probe_previous);
}

static void test_minimal_nesting_disabled(void)
{
    const char *original = "/* # Left */\r\n/* ## Move @@@@@ */\r\nm=1;\r\n/* ### Detail */\r\nd=2;\r\n"
        "/* # Right */\r\n/* ## Target */\r\n/* ### Existing */\r\ne=3;\r\n";
    const char *reordered = "/* # Left */\r\n/* # Right */\r\n/* ## Move @@@@@ */\r\nm=1;\r\n/* ### Detail */\r\nd=2;\r\n"
        "/* ## Target */\r\n/* ### Existing */\r\ne=3;\r\n";
    const char *reordered_back = "/* # Left */\r\n/* # Right */\r\n/* ## Target */\r\n/* ### Existing */\r\ne=3;\r\n"
        "/* ## Move @@@@@ */\r\nm=1;\r\n/* ### Detail */\r\nd=2;\r\n";
    int groups = undo_groups;
    HTREEITEM move, target;
    editing_enabled = 1;
    source = edit_text;
    strcpy(edit_text, original);
    event(SCN_MODIFIED, SC_MOD_INSERTTEXT);
    commands[0].function();
    commands[1].function();
    move = child_of(root_at(0));
    target = child_of(root_at(1));
    drag_items(move, child_of(move), 0, DROP_CENTER);
    check(!strcmp(edit_text, original) && undo_groups == groups, "cannot nest a subsection inside its own descendant");
    drag_items(move, target, 0, DROP_CENTER);
    check(!strcmp(edit_text, original) && undo_groups == groups,
        "center drop does not change subsection nesting");
    drag_items(move, target, 0, DROP_TOP);
    move=child_of(root_at(1));target=TreeView_GetNextSibling(captured_tree,move);
    check(!strcmp(edit_text, reordered) && !strcmp(undo_text, original) && undo_groups == groups + 1 &&
        label_is(move,L"Move") && label_is(child_of(move),L"Detail") && label_is(target,L"Target"),
        "row-edge drag reorders a subsection while retaining its original level and descendants");
    drag_items(move, target, 0, DROP_BOTTOM);
    move=TreeView_GetNextSibling(captured_tree,child_of(root_at(1)));
    check(!strcmp(edit_text, reordered_back) && !strcmp(undo_text, reordered) && undo_groups == groups + 2 &&
        label_is(move,L"Move") && label_is(child_of(move),L"Detail"),
        "the opposite row edge moves the subsection back without changing its level");

    {
        const char *branches = "/* # Left */\n/* ## One */\n/* ### A */\na=1;\n"
            "/* # Right */\n/* ## Two */\n/* ### B */\n/* ###### Leaf */\nb=2;\n";
        const char *after_peer = "/* # Left */\n/* ## One */\n"
            "/* # Right */\n/* ## Two */\n/* ### B */\n/* ###### Leaf */\nb=2;\n/* ### A */\na=1;\n";
        strcpy(edit_text, branches);
        event(SCN_MODIFIED, SC_MOD_INSERTTEXT);
        commands[0].function();
        commands[1].function();
        move = child_of(child_of(root_at(0)));
        target = child_of(child_of(root_at(1)));
        drag_items(move, child_of(target), 0, DROP_CENTER);
        check(!strcmp(edit_text, branches) && undo_groups == groups + 2,
            "a center drop cannot change a deep subsection into a deeper child");
        drag_items(move, target, 0, DROP_BOTTOM);
        check(!strcmp(edit_text, after_peer) && !strcmp(undo_text, branches) && undo_groups == groups + 3,
            "the bottom edge reorders a level-three peer after another parent's whole branch");
    }
}

static void test_subsection_depths(void)
{
    const char *hashes = "######";
    char original[256], expected[256];
    int from, parent;
    editing_enabled = 1;
    source = edit_text;
    for (from = 2; from <= 6; ++from) {
        for (parent = 2; parent <= 5; ++parent) {
            int groups = undo_groups;
            sprintf(original, "/* # From */\n/* %.*s Move */\nm=1;\n/* # To */\n/* %.*s Parent */\np=2;\n",
                from, hashes, parent, hashes);
            strcpy(edit_text, original);
            event(SCN_MODIFIED, SC_MOD_INSERTTEXT);
            commands[0].function();
            commands[1].function();
            drag_items(child_of(root_at(0)), child_of(root_at(1)), 0, DROP_CENTER);
            if (from > parent) {
                sprintf(expected, "/* # From */\n/* # To */\n/* %.*s Parent */\np=2;\n/* %.*s Move */\nm=1;\n",
                    parent, hashes, from, hashes);
                check(!strcmp(edit_text, expected) && undo_groups == groups + 1 &&
                    label_is(child_of(child_of(root_at(1))), L"Move"),
                    "center drops onto shallower headings preserve the original subsection depth");
            } else {
                check(!strcmp(edit_text, original) && undo_groups == groups &&
                    label_is(child_of(root_at(0)), L"Move"),
                    "center drops onto same-depth or deeper headings cannot nest a subsection");
            }
        }
    }
}

int main(int argc, char **argv)
{
    static const char fixture[] =
        "*=======;\n* Example Analysis\n*=======;\n%LET SUBJID=SUBJECT_ID;\n"
        "********** Table \xEC\x97\xB0\xEA\xB5\xAC \xEC\xB0\xB8\xEC\x97\xAC;\n"
        "*=======;\n* Empty;\n*=======;\n"
        "*=======;\n* Example Analysis;\n*=======;\n**** Last no newline;";
    static const char configurable_fixture[] =
        "*===;\n* Short section;\n*===;\n"
        "*** Three stars;\n**** Four stars;\n"
        "*=====;\n* Long section;\n*=====;\n****** Six stars;\n";
    static const wchar_t korean_table[] = {
        'T','a','b','l','e',' ',0xc5f0,0xad6c,' ',0xcc38,0xc5ec,0
    };
    static const wchar_t korean_han[] = {0xd55c,0};
    static const wchar_t western_bytes[] = {0x00c7,0x00d1,0};
    HINSTANCE executable = GetModuleHandleW(NULL);
    HMODULE plugin;
    WNDCLASSW window_class;
    NppData data;
    SetInfoFn set_info;
    GetFuncsFn get_functions;
    UnicodeFn is_unicode;
    NameFn get_name;
    MessageFn message_proc;
    HTREEITEM first, first_child, empty, repeated, preserved;
    HWND old_panel;
    char *shifted;
    int command_count = 0, default_height, settings_ready, i;
    int minimal = argc > 2 && !strcmp(argv[2], "--minimal-drag");
    INITCOMMONCONTROLSEX controls;
    HMENU outline_menu;

    setvbuf(stdout, NULL, _IONBF, 0);
    settings_ready = create_settings_fixture();
    check(settings_ready, "create isolated C/D-drive settings fixture without deleting files");
    if (!settings_ready) return 2;

    memset(&window_class, 0, sizeof(window_class));
    window_class.lpfnWndProc = mock_proc;
    window_class.hInstance = executable;
    window_class.lpszClassName = L"SASOutlineIsolatedHost";
    if (!RegisterClassW(&window_class)) return 2;
    /* Deliberately never show the top-level host: no user-facing test windows. */
    host = CreateWindowExW(0, window_class.lpszClassName, L"SAS Outline test",
        WS_OVERLAPPED, 0, 0, 800, 600, NULL, NULL, executable, NULL);
    views[0] = CreateWindowExW(0, window_class.lpszClassName, L"Mock main editor",
        WS_CHILD, 0, 0, 600, 500, host, NULL, executable, NULL);
    views[1] = CreateWindowExW(0, window_class.lpszClassName, L"Mock second editor",
        WS_CHILD, 0, 0, 600, 500, host, NULL, executable, NULL);
    check(host && views[0] && views[1], "create isolated hidden host and editor windows");
    main_menu = CreateMenu(); view_menu = CreatePopupMenu(); file_menu = CreatePopupMenu();
    AppendMenuW(view_menu, MF_STRING, 44084, L"Function List");
    AppendMenuW(main_menu, MF_POPUP, (UINT_PTR)view_menu, L"View");
    AppendMenuW(file_menu, MF_STRING, 41001, L"New");
    AppendMenuW(file_menu, MF_STRING, 41002, L"Open...");
    /* File is deliberately not the first top-level menu. */
    AppendMenuW(main_menu, MF_POPUP, (UINT_PTR)file_menu, L"File");
    SetMenu(host, main_menu);
    right_container = CreateWindowExW(0, window_class.lpszClassName, L"Right dock", WS_CHILD,
        0, 0, 500, 500, host, NULL, executable, NULL);
    right_client = CreateWindowExW(0, window_class.lpszClassName, L"Client", WS_CHILD,
        0, 0, 500, 500, right_container, (HMENU)1028, executable, NULL);
    floating_container = CreateWindowExW(0, window_class.lpszClassName, L"Floating dock", WS_POPUP,
        0, 0, 500, 500, host, NULL, executable, NULL);
    floating_client = CreateWindowExW(0, window_class.lpszClassName, L"Client", WS_CHILD,
        0, 0, 500, 500, floating_container, (HMENU)1028, executable, NULL);
    controls.dwSize = sizeof(controls); controls.dwICC = ICC_TAB_CLASSES;
    InitCommonControlsEx(&controls);
    floating_tab = CreateWindowExW(0, WC_TABCONTROLW, L"", WS_CHILD,
        0, 0, 500, 30, floating_container, (HMENU)1027, executable, NULL);
    original_tab_proc = (WNDPROC)SetWindowLongPtrW(floating_tab, GWLP_WNDPROC, (LONG_PTR)dock_tab_proc);
    check(main_menu && view_menu && file_menu && right_client && floating_client && floating_tab && original_tab_proc,
        "create isolated View menu and dock containers");
    plugin = LoadLibraryA(argc > 1 ? argv[1] : "dist\\SASOutline.dll");
    check(plugin != NULL, "load actual native plugin DLL");
    if (!plugin) { printf("LoadLibrary error: %lu\n", GetLastError()); return 2; }
    set_info = (SetInfoFn)GetProcAddress(plugin, "setInfo");
    get_functions = (GetFuncsFn)GetProcAddress(plugin, "getFuncsArray");
    notify_plugin = (NotifyFn)GetProcAddress(plugin, "beNotified");
    is_unicode = (UnicodeFn)GetProcAddress(plugin, "isUnicode");
    get_name = (NameFn)GetProcAddress(plugin, "getName");
    message_proc = (MessageFn)GetProcAddress(plugin, "messageProc");
    check(set_info && get_functions && notify_plugin && is_unicode && get_name && message_proc,
        "resolve all six required undecorated plugin exports");
    if (!set_info || !get_functions || !notify_plugin || !is_unicode || !get_name || !message_proc)
        return 2;
    check(sizeof(NppData) == 24 && sizeof(FuncItem) == 152 && sizeof(DockData) == 72 &&
        sizeof(ShortcutKey) == 4, "x64 public ABI structure sizes");
    check(is_unicode() && lstrcmpW(get_name(), L"SAS Outline") == 0,
        "Unicode and plugin-name export contract");
    check(message_proc(0, 0, 0) == TRUE, "messageProc accepts an unrelated message");
    data.npp = host; data.main_view = views[0]; data.second_view = views[1];
    if (minimal && !SetEnvironmentVariableW(L"SAS_OUTLINE_PORTABLE_MODE", L"minimal")) return 2;
    set_info(data);
    commands = get_functions(&command_count);
    check(commands && command_count == TEST_COMMAND_COUNT && commands[0].function && commands[1].function &&
        commands[2].function && commands[3].function && commands[4].function && commands[5].function,
        "plugin commands include explicit selection comment toggle");
    if (!commands || command_count != TEST_COMMAND_COUNT) return 2;
    check(commands[21].function && !wcscmp(commands[21].name,L"New SAS file..."),
        "New SAS file command is registered without replacing standard New");
    check(commands[17].shortcut && commands[17].shortcut->ctrl && commands[17].shortcut->shift &&
        !commands[17].shortcut->alt && commands[17].shortcut->key==VK_OEM_PLUS &&
        commands[18].shortcut && commands[18].shortcut->ctrl && commands[18].shortcut->shift &&
        !commands[18].shortcut->alt && commands[18].shortcut->key==VK_OEM_MINUS,
        "hierarchy commands register Ctrl+Shift+plus and Ctrl+Shift+minus defaults");
    check(commands[5].shortcut && commands[5].shortcut->ctrl && commands[5].shortcut->shift &&
        !commands[5].shortcut->alt && commands[5].shortcut->key == 'C', "comment command registers Ctrl+Shift+C");
    check(commands[16].shortcut && commands[16].shortcut->ctrl && commands[16].shortcut->alt &&
        commands[16].shortcut->shift && commands[16].shortcut->key == 'S',
        "shortcut settings command registers Ctrl+Alt+Shift+S");
    check(commands[22].function && !wcscmp(commands[22].name, L"Show/hide SAS Outline") &&
        commands[22].shortcut && commands[22].shortcut->ctrl && !commands[22].shortcut->alt &&
        commands[22].shortcut->shift && commands[22].shortcut->key == 'O',
        "appended panel toggle registers Ctrl+Shift+O without changing earlier command indices");
    check(commands[24].function && !wcscmp(commands[24].name, L"Align macro assignments") &&
        commands[24].shortcut && !commands[24].shortcut->ctrl && commands[24].shortcut->alt &&
        commands[24].shortcut->shift && commands[24].shortcut->key == 'A',
        "assignment alignment registers Shift+Alt+A");
    for (i = 0; i < command_count; ++i) commands[i].command_id = 50000 + i;
    for (i = 0; i < command_count; ++i) if (commands[i].shortcut) mapped_shortcuts[i] = *commands[i].shortcut;
    source = fixture;
    event(NPPN_READY, 0);
    check(IsWindow(captured_panel) && IsWindow(captured_tree), "READY creates native panel and tree");
    if (!IsWindow(captured_tree)) return 2;
    if (minimal) {
        test_minimal_drag();
        test_minimal_nesting_disabled();
        test_subsection_depths();
        test_shift_wheel();
        event(NPPN_SHUTDOWN, 0);
        goto unload_plugin;
    }
    outline_menu = GetSubMenu(view_menu, 0);
    check(GetMenuItemCount(view_menu) == 2 && outline_menu && GetMenuItemCount(outline_menu) == 3 &&
        GetMenuItemID(outline_menu, 0) == 50000 && GetMenuItemID(outline_menu, 1) == 50003 &&
        GetMenuItemID(outline_menu, 2) == 50004, "View submenu routes show, dock, hide through registered commands");
    event(NPPN_READY, 0); event(NPPN_NATIVELANGCHANGED, 0);
    check(GetMenuItemCount(view_menu) == 2 && GetSubMenu(view_menu, 0) == outline_menu,
        "repeated READY and language notification do not duplicate View menu");
    {
        wchar_t label[80] = L"";
        HMENU old_file = file_menu;
        check(GetMenuItemCount(file_menu) == 3 && GetMenuItemID(file_menu, 0) == 41001 &&
            GetMenuItemID(file_menu, 1) == (UINT)commands[21].command_id && GetMenuItemID(file_menu, 2) == 41002,
            "File menu adds the existing New SAS command immediately below New without replacing New or Open");
        GetMenuStringW(file_menu, (UINT)commands[21].command_id, label, 80, MF_BYCOMMAND);
        check(!wcscmp(label, L"New SAS file..."), "File menu names the SAS file creation command clearly");
        event(NPPN_READY, 0); event(NPPN_NATIVELANGCHANGED, 0);
        check(GetMenuItemCount(file_menu) == 3, "repeated startup and language events do not duplicate the File entry");
        RemoveMenu(file_menu, (UINT)commands[21].command_id, MF_BYCOMMAND);
        event(NPPN_NATIVELANGCHANGED, 0);
        check(GetMenuItemCount(file_menu) == 3 && GetMenuItemID(file_menu, 1) == (UINT)commands[21].command_id,
            "language refresh restores an entry removed by rebuilding the same File menu");
        RemoveMenu(main_menu, 1, MF_BYPOSITION);
        file_menu = CreatePopupMenu();
        AppendMenuW(file_menu, MF_STRING, 41001, L"새로 만들기");
        AppendMenuW(file_menu, MF_STRING, 41002, L"열기...");
        AppendMenuW(main_menu, MF_POPUP, (UINT_PTR)file_menu, L"파일");
        event(NPPN_NATIVELANGCHANGED, 0);
        check(GetMenuItemCount(file_menu) == 3 && GetMenuItemID(file_menu, 1) == (UINT)commands[21].command_id,
            "File entry follows the built-in New command after menu replacement and localization");
        check(GetMenuItemCount(old_file) == 2 && GetMenuItemID(old_file, 0) == 41001 && GetMenuItemID(old_file, 1) == 41002,
            "replacing the File menu cleans up only the old plugin entry");
        DestroyMenu(old_file);
    }
    check(GetDlgItem(captured_panel, 104) != NULL, "panel exposes a dock recovery button");
    {
        NotificationPrefix remapped = {0}; LVITEMW selected = {0}; HWND before;
        HWND read_only_box = GetDlgItem(captured_panel, 167);
        check(GetDlgItem(captured_panel, 204) != NULL && commands[16].function && !wcscmp(commands[16].name, L"SASOutline Shortcuts"),
            "Shortcuts button and appended menu command preserve existing command indices");
        SendMessageW(captured_panel, WM_COMMAND, MAKEWPARAM(204, BN_CLICKED), (LPARAM)GetDlgItem(captured_panel, 204));
        EnumThreadWindows(GetCurrentThreadId(), capture_shortcuts, 0);
        check(IsWindow(shortcuts_window) && !IsWindowVisible(shortcuts_window), "shortcut overview is created without surfacing the hidden test host");
        check(SendMessageW(GetDlgItem(shortcuts_window, 401), LVM_GETITEMCOUNT, 0, 0) == TEST_COMMAND_COUNT && shortcut_queries >= TEST_COMMAND_COUNT,
            "overview queries the host for all current plugin shortcuts");
        check(shortcut_cell_is(5, L"Ctrl+Shift+C") && shortcut_cell_is(7, L"Ctrl+Alt+Space") && shortcut_cell_is(0, L"Not assigned"),
            "overview shows assigned shortcuts and explicit unassigned commands");
        check(shortcut_cell_is(22, L"Ctrl+Shift+O"), "shortcut overview includes the panel toggle default");
        SetDlgItemTextW(shortcuts_window, 408, L"rEaD OnLy");
        check(SendDlgItemMessageW(shortcuts_window, 401, LVM_GETITEMCOUNT, 0, 0) == 1 &&
            shortcut_cell_is(0, L"Alt+Shift+R"), "search finds the read-only command and its default binding");
        SetDlgItemTextW(shortcuts_window, 408, L"");
        AppendMenuW(main_menu, MF_STRING, IDM_EDIT_TOGGLEREADONLY, L"Read only");
        SendMessageW(host, WM_COMMAND, 50023, 0);
        check(read_only, "read-only command locks the active editor");
        check(read_only_paints_highlight(read_only_box, 1),
            "checked read-only box highlights the control against the sidebar");
        dark_editor = 1;
        event(NPPN_WORDSTYLESUPDATED, 0);
        check(read_only_paints_highlight(read_only_box, 1),
            "the read-only highlight is visible on a dark sidebar");
        EnableMenuItem(main_menu, IDM_EDIT_TOGGLEREADONLY, MF_BYCOMMAND | MF_GRAYED);
        SendMessageW(host, WM_COMMAND, 50023, 0);
        check(read_only, "shortcut respects a disabled native read-only command");
        check(!IsWindowEnabled(read_only_box) && read_only_paints_highlight(read_only_box, 1),
            "a locked document stays highlighted even when its checkbox is disabled");
        EnableMenuItem(main_menu, IDM_EDIT_TOGGLEREADONLY, MF_BYCOMMAND | MF_ENABLED);
        SendMessageW(host, WM_COMMAND, 50023, 0);
        check(!read_only, "read-only command restores editing");
        check(read_only_paints_highlight(read_only_box, 0),
            "unlocking the document clears the read-only highlight");
        dark_editor = 0;
        event(NPPN_WORDSTYLESUPDATED, 0);
        RemoveMenu(main_menu, IDM_EDIT_TOGGLEREADONLY, MF_BYCOMMAND);
        selected.stateMask = LVIS_SELECTED; selected.state = LVIS_SELECTED;
        SendMessageW(GetDlgItem(shortcuts_window, 401), LVM_SETITEMSTATE, 5, (LPARAM)&selected);
        mapped_shortcuts[5].ctrl = 1; mapped_shortcuts[5].alt = 1; mapped_shortcuts[5].shift = 0; mapped_shortcuts[5].key = VK_F9;
        remapped.header.code = NPPN_SHORTCUTREMAPPED; remapped.header.idFrom = 50005; remapped.header.hwndFrom = (HWND)&mapped_shortcuts[5]; notify_plugin(&remapped);
        check(shortcut_cell_is(5, L"Ctrl+Alt+F9") && SendMessageW(GetDlgItem(shortcuts_window, 401), LVM_GETITEMSTATE, 5, LVIS_SELECTED),
            "runtime remap replaces the default display without losing row selection");
        memset(&mapped_shortcuts[5], 0, sizeof(mapped_shortcuts[5])); SendMessageW(shortcuts_window, WM_COMMAND, 403, 0);
        check(shortcut_cell_is(5, L"Not assigned"), "Refresh shows a removed assignment without falling back to its default");
        SendMessageW(shortcuts_window, WM_COMMAND, 402, 0);
        check(mapper_calls == 0 && GetDlgItem(GetDlgItem(shortcuts_window, 401), 406) != NULL && shortcut_cell_is(5, L"Not assigned"),
            "registration button starts inline key capture without opening the native chooser or changing the current assignment");
        before = shortcuts_window; SendMessageW(shortcuts_window, WM_CLOSE, 0, 0); commands[16].function();
        check(IsWindow(before) && shortcut_cell_is(7, L"Ctrl+Alt+Space") && !GetDlgItem(GetDlgItem(shortcuts_window, 401), 406) && !source_write_attempts,
            "closing cancels key capture and reopening retains current shortcuts without editing the SAS document");
    }
    SetParent(captured_panel, floating_client);
    SendMessageW(captured_panel, WM_COMMAND, 104, (LPARAM)GetDlgItem(captured_panel, 104));
    check(GetParent(captured_panel) == right_client && dock_calls == 1,
        "dock button restores floating panel through the native active-tab action");
    commands[3].function();
    check(GetParent(captured_panel) == right_client && dock_calls == 1,
        "dock action leaves an already docked panel in place");
    SetParent(captured_panel, floating_client);
    SendMessageW(host, WM_COMMAND, 50004, 0);
    check(!(GetWindowLongPtrW(captured_panel, GWL_STYLE) & WS_VISIBLE), "View hide command hides panel");
    SendMessageW(host, WM_COMMAND, 50003, 0);
    check(GetParent(captured_panel) == right_client && dock_calls == 2 &&
        (GetWindowLongPtrW(captured_panel, GWL_STYLE) & WS_VISIBLE),
        "View dock command also recovers a hidden floating panel");
    SendMessageW(host, WM_COMMAND, 50004, 0); SendMessageW(host, WM_COMMAND, 50000, 0);
    check((GetWindowLongPtrW(captured_panel, GWL_STYLE) & WS_VISIBLE) != 0,
        "View show command reopens a hidden panel");
    {
        HWND parent = GetParent(captured_panel);
        int edits = replacement_calls, groups = undo_groups;
        LRESULT caret = caret_positions[current_view], anchor = selection_anchor;
        const char *unchanged = source;
        SendMessageW(host, WM_COMMAND, 50022, 0);
        check(!(GetWindowLongPtrW(captured_panel, GWL_STYLE) & WS_VISIBLE), "toggle command hides the visible docked outline");
        SendMessageW(host, WM_COMMAND, 50022, 0);
        check((GetWindowLongPtrW(captured_panel, GWL_STYLE) & WS_VISIBLE) && GetParent(captured_panel) == parent,
            "same toggle command restores the hidden outline in its dock location");
        commands[4].function(); commands[22].function();
        check((GetWindowLongPtrW(captured_panel, GWL_STYLE) & WS_VISIBLE) != 0,
            "toggle also restores a panel hidden through the Hide menu");
        SendMessageW(captured_panel, WM_CLOSE, 0, 0); commands[22].function();
        check((GetWindowLongPtrW(captured_panel, GWL_STYLE) & WS_VISIBLE) != 0,
            "toggle restores a panel hidden through its close button");
        SetParent(captured_panel, floating_client);
        commands[22].function(); commands[22].function();
        check((GetWindowLongPtrW(captured_panel, GWL_STYLE) & WS_VISIBLE) && GetParent(captured_panel) == floating_client,
            "toggle preserves floating placement instead of docking the panel");
        SetParent(captured_panel, parent);
        check(edits == replacement_calls && groups == undo_groups && caret == caret_positions[current_view] &&
            anchor == selection_anchor && source == unchanged && !source_write_attempts,
            "panel toggling preserves document content selection caret and undo history");
    }
    MoveWindow(captured_panel, 0, 0, 500, 700, FALSE);
    check(config_directory_requests > 0, "settings path comes from the mock host config-directory API");
    check(combo_value(FONT_SIZE_ID) == 15 && combo_value(SECTION_MIN_ID) == 4 &&
        combo_value(SUBSECTION_MIN_ID) == 4, "the outline font defaults to 15 points and both recognition minima to 4");
    check(SendDlgItemMessageW(captured_panel, FONT_SIZE_ID, CB_GETCOUNT, 0, 0) == 21 &&
        SendDlgItemMessageW(advanced_window, SECTION_MIN_ID, CB_GETCOUNT, 0, 0) == 28 &&
        SendDlgItemMessageW(advanced_window, SUBSECTION_MIN_ID, CB_GETCOUNT, 0, 0) == 29,
        "font and advanced separator dropdowns expose every supported value");
    check(!GetDlgItem(captured_panel, SECTION_MIN_ID) && !GetDlgItem(captured_panel, SUBSECTION_MIN_ID),
        "recognition dropdowns are removed from the main panel");
    check(IsWindow(settings_window) && IsWindow(advanced_window) && GetWindow(advanced_window, GW_OWNER) == settings_window &&
        GetDlgItem(settings_window, 335) && !IsWindowVisible(settings_window) && !IsWindowVisible(advanced_window),
        "Settings opens advanced recognition controls without surfacing the hidden test host");
    {
        HWND child; RECT bounds, r, font, dock;
        int inside = 1, count = (int)SendMessageW(captured_tree, TVM_GETCOUNT, 0, 0);
        SaOutlineRecognition before = {0}, after = {0}, invalid = {31, 0};
        GetClientRect(advanced_window, &bounds);
        for (child = GetWindow(advanced_window, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
            GetWindowRect(child, &r); MapWindowPoints(NULL, advanced_window, (POINT *)&r, 2);
            if (r.left < 0 || r.top < 0 || r.right > bounds.right || r.bottom > bounds.bottom) inside = 0;
        }
        check(inside, "advanced setting labels selectors buttons and feedback fit inside the window");
        GetWindowRect(GetDlgItem(captured_panel, FONT_SIZE_ID), &font);
        GetWindowRect(GetDlgItem(captured_panel, 104), &dock);
        check((dock.top == font.top && dock.left >= font.right) ||
            (dock.top > font.top && dock.top - font.bottom <= 2 * (font.bottom - font.top)),
            "main layout reclaims the two removed recognition rows");
        SendMessageW(captured_panel, SA_OUTLINE_GET_RECOGNITION, 0, (LPARAM)&before);
        SendDlgItemMessageW(advanced_window, SECTION_MIN_ID, CB_SETCURSEL, 7, 0);
        SendMessageW(captured_panel, SA_OUTLINE_GET_RECOGNITION, 0, (LPARAM)&after);
        check(before.minimum_equals == after.minimum_equals && before.minimum_stars == after.minimum_stars &&
            SendMessageW(captured_tree, TVM_GETCOUNT, 0, 0) == count,
            "editing an advanced dropdown does not apply or reparse before Apply");
        SendMessageW(advanced_window, WM_CLOSE, 0, 0);
        SendMessageW(settings_window, WM_COMMAND, 335, 0);
        check(combo_value(SECTION_MIN_ID) == 4 && combo_value(SUBSECTION_MIN_ID) == 4,
            "closing without Apply preserves the saved criteria and reopening reloads them");
        check(!SendMessageW(captured_panel, SA_OUTLINE_SET_RECOGNITION, 0, (LPARAM)&invalid),
            "invalid recognition values are refused as one settings change");
        SendMessageW(captured_panel, SA_OUTLINE_GET_RECOGNITION, 0, (LPARAM)&after);
        check(after.minimum_equals == 4 && after.minimum_stars == 4 && !source_write_attempts,
            "advanced settings preserve current recognition criteria and never edit SAS source");
    }
    default_height = font_height();
    check(default_height < 0, "outline tree has a real point-sized native font");
    check(registrations == 1 && modeless_registered && captured_dock.dialog_id == 0 &&
        captured_dock.mask == 0x10000008 &&
        lstrcmpW(captured_dock.module_name, L"SASOutline.dll") == 0,
        "register modeless panel with right-dock metadata and DLL filename");
    check(SendMessageW(captured_tree, TVM_GETCOUNT, 0, 0) == 5,
        "three sections plus two children including final EOF heading");
    first = root_at(0); empty = root_at(1); repeated = root_at(2);
    first_child = child_of(first);
    check(label_is(first, L"Example Analysis") && label_is(empty, L"Empty") &&
        label_is(repeated, L"Example Analysis") && root_at(3) == NULL,
        "repeated section titles remain separate and ordered");
    check(child_of(empty) == NULL, "empty section remains a visible root node");
    check(label_is(first_child, korean_table), "UTF-8 Korean subsection has correct native Unicode label");
    check(label_is(child_of(repeated), L"Last no newline"), "final subsection without newline is nested");
    check((item_state(first) & (TVIS_BOLD | TVIS_EXPANDED)) == (TVIS_BOLD | TVIS_EXPANDED) &&
        !(item_state(first_child) & TVIS_BOLD), "section styling and initial expansion");
    {
        int reads = full_buffer_reads;
        NMTVCUSTOMDRAW paint;
        memset(&paint, 0, sizeof(paint));
        paint.nmcd.hdr.hwndFrom = captured_tree;
        paint.nmcd.hdr.code = NM_CUSTOMDRAW;
        paint.nmcd.dwDrawStage = CDDS_PREPAINT;
        check(SendMessageW(captured_panel, WM_NOTIFY, 100, (LPARAM)&paint) == CDRF_NOTIFYITEMDRAW,
            "native custom drawing requests per-item caret highlight");
        reset_jump(); select_item(empty);
        for (i = 0; i <= 3; ++i) {
            caret_at_line(i);
            check(highlighted(first) && !highlighted(first_child),
                "section includes its upper border, title, lower border, and body");
        }
        caret_at_line(4);
        check(highlighted(first_child) && !highlighted(first), "caret on subsection highlights the subsection");
        check((HTREEITEM)SendMessageW(captured_tree, TVM_GETNEXTITEM, TVGN_CARET, 0) == empty && last_jump == -1,
            "caret tracking preserves tree keyboard selection and never jumps the editor");
        for (i = 5; i <= 7; ++i) {
            caret_at_line(i);
            check(highlighted(empty) && !highlighted(first_child), "empty section takes over at its upper border");
        }
        caret_at_line(8);
        check(highlighted(repeated) && !highlighted(empty), "repeated section titles highlight the correct occurrence");
        caret_at_line(11);
        check(highlighted(child_of(repeated)), "final subsection remains active at EOF");
        SendMessageW(captured_tree, TVM_EXPAND, TVE_COLLAPSE, (LPARAM)repeated);
        check(highlighted(repeated) && !highlighted(child_of(repeated)) && !(item_state(repeated) & TVIS_EXPANDED),
            "collapsed current subsection highlights its parent without reopening it");
        SendMessageW(captured_tree, TVM_EXPAND, TVE_EXPAND, (LPARAM)repeated);
        check(highlighted(child_of(repeated)) && !highlighted(repeated), "expanding the parent restores child highlight");
        check(full_buffer_reads == reads && source_write_attempts == 0,
            "caret-only updates do not copy, reparse, or modify the source buffer");
        {
            NotificationPrefix other;
            memset(&other, 0, sizeof(other));
            other.header.hwndFrom = views[1]; other.header.code = SCN_UPDATEUI;
            caret_positions[0] = position_at_line(1);
            notify_plugin(&other);
            check(highlighted(child_of(repeated)), "inactive split-view UI notifications cannot change the highlight");
            event(SCN_FOCUSIN, 0);
            check(highlighted(first), "editor focus notification resynchronizes the current section");
        }
    }
    reset_jump(); select_item(first);
    check(last_jump == -1, "programmatic selection does not navigate the editor");
    click_item(first);
    check(last_jump == 1 && last_ensure == 1 && last_jump_view == views[0],
        "single label click navigates to the section title line");
    check(top_document_line == 1 && top_subline == 0 && last_scroll_view == views[0],
        "single click places the title, rather than its upper border, at the top");
    check(!end_at_last_line[0] && end_at_last_line[1] && incorrect_scroll_order == 0,
        "top alignment follows unfolding and caret navigation and allows short-file scrolling only in the target view");
    click_item(first_child);
    check(last_jump == 4 && last_ensure == 4, "single label click navigates to a subsection");
    check(top_document_line == 4 && top_subline == 0, "subsection title starts at the first display subline even with wrapping");
    top_document_line = 0; /* User has manually scrolled away without moving the caret. */
    click_item(first_child);
    check(last_jump == 4, "single click navigates even when the same item is already selected");
    check(top_document_line == 4, "repeated click realigns the same selected title at the top");
    mouse_click(480, 350);
    check(last_jump == -1, "clicking empty tree space never navigates the editor");
    check(top_document_line == -1, "empty-space click does not align or scroll the code view");
    reset_jump();
    check(click_toggle(first) && last_jump == -1 && !(item_state(first) & TVIS_EXPANDED),
        "section expand-collapse button toggles children without navigation");
    check(top_document_line == -1, "outline expand-collapse buttons do not scroll the code view");
    SendMessageW(captured_tree, TVM_EXPAND, TVE_EXPAND, (LPARAM)first);
    {
        RECT rect;
        int positioned = item_rectangle(first, &rect);
        reset_jump();
        if (positioned) {
            LPARAM point = MAKELPARAM(rect.left + 2, (rect.top + rect.bottom) / 2);
            SendMessageW(captured_tree, WM_LBUTTONDOWN, MK_LBUTTON, point);
            SendMessageW(captured_tree, WM_LBUTTONUP, 0, point);
            buffer_id = 2;
            event(NPPN_BUFFERACTIVATED, 0);
            pump_messages();
        }
        check(positioned && last_jump == -1,
            "queued mouse navigation is discarded when the active buffer changes");
        buffer_id = 1;
        event(NPPN_BUFFERACTIVATED, 0); commands[0].function();
    }
    select_item(first); activate_selection(0);
    check(last_jump == 1 && last_ensure == 1 && last_jump_view == views[0],
        "double-click section navigates to title line");
    select_item(first_child); activate_selection(0);
    check(last_jump == 4 && last_ensure == 4, "double-click subsection navigates to its line");
    select_item(child_of(repeated)); activate_selection(1);
    check(last_jump == 11, "Enter navigates to final subsection");
    check(top_document_line == 11 && top_subline == 0 && !end_at_last_line[0],
        "keyboard navigation also aligns the last line of a short file at the top");
    select_item(first_child);
    SendMessageW(captured_panel, WM_COMMAND, IDOK, 0);
    check(last_jump == 4, "modeless dialog Enter command also navigates");
    commands[2].function();
    check(!(item_state(first) & TVIS_EXPANDED), "collapse-all menu callback");
    commands[1].function();
    check((item_state(first) & TVIS_EXPANDED) != 0 && registrations == 1,
        "expand-all callback reuses dock registration");

    check(change_combo(FONT_SIZE_ID, 18) && font_height() < default_height,
        "font dropdown applies a larger native tree font immediately");
    check(SendMessageW(captured_tree, TVM_GETCOUNT, 0, 0) == 5 && label_is(first_child, korean_table),
        "font-only change preserves outline items and their Unicode text");
    check(GetPrivateProfileIntW(L"Outline", L"FontSize", 0, settings_file) == 18,
        "font choice is written to the isolated settings file");
    source = configurable_fixture;
    event(SCN_MODIFIED, SC_MOD_INSERTTEXT); commands[0].function();
    check(SendMessageW(captured_tree, TVM_GETCOUNT, 0, 0) == 3 &&
        label_is(root_at(0), L"Four stars") && label_is(root_at(1), L"Long section"),
        "default minima accept longer separators and ignore counts below four");
    caret_at_line(0);
    check(!highlighted(root_at(0)) && !highlighted(root_at(1)), "code before the first recognized heading has no current item");
    caret_at_line(4);
    check(highlighted(root_at(0)), "orphan subsection can be the current item");
    reset_jump();
    check(change_combo(SECTION_MIN_ID, 3) &&
        SendMessageW(captured_tree, TVM_GETCOUNT, 0, 0) == 4 &&
        label_is(root_at(0), L"Short section"),
        "lowering section minimum reparses the unchanged source immediately");
    check(change_combo(SUBSECTION_MIN_ID, 3) &&
        SendMessageW(captured_tree, TVM_GETCOUNT, 0, 0) == 5 &&
        label_is(child_of(root_at(0)), L"Three stars"),
        "lowering subsection minimum reparses the unchanged source immediately");
    check(change_combo(SECTION_MIN_ID, 5) && change_combo(SUBSECTION_MIN_ID, 6) &&
        SendMessageW(captured_tree, TVM_GETCOUNT, 0, 0) == 2 &&
        label_is(root_at(0), L"Long section") &&
        label_is(child_of(root_at(0)), L"Six stars"),
        "raising minima immediately removes only headings below the configured counts");
    check(last_jump == -1, "changing font and parsing settings never jumps in the source");
    check(GetPrivateProfileIntW(L"Outline", L"SectionMinEquals", 0, settings_file) == 5 &&
        GetPrivateProfileIntW(L"Outline", L"SubsectionMinStars", 0, settings_file) == 6,
        "both separator minima are saved under their documented INI keys");
    check(change_combo(SECTION_MIN_ID, 4) && change_combo(SUBSECTION_MIN_ID, 4),
        "restore default minima for remaining document tests");
    source = fixture;
    event(SCN_MODIFIED, SC_MOD_INSERTTEXT); commands[0].function();
    first = root_at(0); first_child = child_of(first);

    shifted = (char *)malloc(strlen(fixture) + 3);
    if (!shifted) return 2;
    strcpy(shifted, "\n\n"); strcat(shifted, fixture);
    select_item(first_child);
    preserved = first_child;
    source = shifted;
    { int first_was_highlighted = highlighted(first), child_was_highlighted = highlighted(first_child);
      event(SCN_MODIFIED, SC_MOD_INSERTTEXT);
      check(highlighted(first) == first_was_highlighted && highlighted(first_child) == child_was_highlighted,
          "source edits preserve the previous highlight during the typing pause instead of repainting per character"); }
    activate_selection(0);
    check(last_jump == 6 && last_ensure == 6, "immediate post-edit click refreshes moved line positions");
    check(top_document_line == 6, "post-edit alignment uses the reparsed title line");
    check(child_of(root_at(0)) == preserved, "unchanged headings preserve native selection and tree handles");
    check(highlighted(preserved), "same-heading reparse refreshes highlight using moved lines");
    source = fixture;
    event(SCN_MODIFIED, SC_MOD_DELETETEXT);
    commands[0].function();
    activate_selection(1);
    check(last_jump == 4, "delete notification plus explicit refresh restores correct navigation");
    free(shifted);

    source = "\n*====;\n* Other;\n*====;\n**** Child;\n";
    buffer_id = 2;
    event(NPPN_BUFFERACTIVATED, 0);
    activate_selection(0);
    check(last_jump == -1 && label_is(root_at(0), L"Other"),
        "tab switch invalidates old selection before navigation");
    select_item(child_of(root_at(0))); activate_selection(1);
    check(last_jump == 4, "new document subsection navigation uses current buffer");
    current_view = 1; buffer_id = 3;
    caret_positions[1] = position_at_line(2);
    event(NPPN_BUFFERACTIVATED, 0); commands[0].function();
    check(highlighted(root_at(0)), "new split view uses its own caret position after buffer activation");
    select_item(root_at(0)); activate_selection(0);
    check(last_jump == 2 && last_jump_view == views[1], "split-view navigation targets active Scintilla");
    check(last_scroll_view == views[1] && top_document_line == 2 && top_subline == 0,
        "top alignment targets the active split view");
    {
        int calls = vertical_scroll_calls;
        caret_at_line(4);
        check(vertical_scroll_calls == calls && highlighted(child_of(root_at(0))),
            "ordinary caret movement updates highlighting without forced top alignment");
    }

    language = 0; filename = L"fixture.txt";
    event(NPPN_LANGCHANGED, 0); commands[0].function();
    check(SendMessageW(captured_tree, TVM_GETCOUNT, 0, 0) == 0, "non-SAS document clears outline");
    filename = L"fixture.SAS";
    commands[0].function();
    check(label_is(root_at(0), L"Other"), "case-insensitive .SAS extension enables outline");
    language = SAS_LANGUAGE_ID; filename = L"unsaved document";
    source = "**** \xC7\xD1;\n"; codepage = 949;
    event(SCN_MODIFIED, SC_MOD_INSERTTEXT); commands[0].function();
    check(label_is(root_at(0), korean_han), "CP949 Korean subsection decodes correctly");
    codepage = 1252; commands[0].function();
    check(label_is(root_at(0), western_bytes), "same-byte codepage change rebuilds displayed titles");

    source = "**** Orphan;\n*====;\n* Standalone;\n*====;"; codepage = CP_UTF8;
    event(SCN_MODIFIED, SC_MOD_INSERTTEXT); commands[0].function();
    check(label_is(root_at(0), L"Orphan") && label_is(root_at(1), L"Standalone") &&
        SendMessageW(captured_tree, TVM_GETCOUNT, 0, 0) == 2,
        "orphan subsection and empty final section both survive EOF");
    SendMessageW(captured_panel, WM_CLOSE, 0, 0);
    source = "\n**** After hidden edit;\n";
    event(SCN_MODIFIED, SC_MOD_INSERTTEXT); commands[0].function();
    select_item(root_at(0)); activate_selection(0);
    check(last_jump == 1 && label_is(root_at(0), L"After hidden edit"),
        "hidden-panel edits refresh on next show");
    {
        TVITEMW title;
        RECT bounds, row;
        int offset, tick;
        GetClientRect(captured_tree, &bounds);
        SetWindowPos(captured_tree, NULL, 0, 0, 240, 180, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        memset(&title, 0, sizeof(title));
        title.mask = TVIF_TEXT; title.hItem = root_at(0);
        title.pszText = L"List 16.2.3 Records excluded from the analysis - long section name requiring horizontal scrolling";
        SendMessageW(captured_tree, TVM_SETITEMW, 0, (LPARAM)&title);
        SendMessageW(captured_tree, WM_HSCROLL, SB_LEFT, 0);
        click_item(title.hItem);
        check(GetScrollPos(captured_tree, SB_HORZ) == 0 && last_jump == 1,
            "clicking long title preserves left edge and still jumps to code");
        SendMessageW(captured_tree, WM_HSCROLL, MAKEWPARAM(SB_THUMBPOSITION, 60), 0);
        offset = GetScrollPos(captured_tree, SB_HORZ);
        check(offset == 60, "manual horizontal scrollbar movement remains available");
        SendMessageW(captured_tree, TVM_ENSUREVISIBLE, 0, (LPARAM)title.hItem);
        check(GetScrollPos(captured_tree, SB_HORZ) == offset,
            "revealing current heading preserves a manually chosen horizontal offset");
        select_item(NULL); select_item(title.hItem);
        SendMessageW(captured_tree, WM_KEYDOWN, VK_HOME, 0);
        check(GetScrollPos(captured_tree, SB_HORZ) == offset,
            "programmatic and keyboard selection preserve horizontal offset");
        item_rectangle(title.hItem, &row);
        mouse_click(80, (row.top + row.bottom) / 2);
        check(GetScrollPos(captured_tree, SB_HORZ) == offset && last_jump == 1,
            "repeated long-title click preserves nonzero horizontal offset");
        for (tick = 0; tick < 12; ++tick) { Sleep(50); pump_messages(); }
        check(GetScrollPos(captured_tree, SB_HORZ) == offset,
            "delayed native selection timers preserve horizontal offset");
        caret_at_line(0); caret_at_line(1);
        check(GetScrollPos(captured_tree, SB_HORZ) == offset,
            "editor caret highlight preserves manually chosen horizontal offset");
        SendMessageW(captured_tree, WM_HSCROLL, SB_LEFT, 0);
        check(GetScrollPos(captured_tree, SB_HORZ) == 0, "user can scroll back to left edge");
        SetWindowPos(captured_tree, NULL, 0, 0, bounds.right, bounds.bottom,
            SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    {
        char banner_document[1024];
        HTREEITEM banner, child, second;
        sprintf(banner_document, "%s\r\n**** Parameters;\r\n%%let value=1;\r\n"
            "/*====*/\r\n/* Second block section */\r\n/*=====*/\r\n**** Second child;", block_banner_fixture);
        source = banner_document;
        event(SCN_MODIFIED, SC_MOD_INSERTTEXT); commands[0].function();
        banner = root_at(0); child = child_of(banner); second = root_at(1);
        check(SendMessageW(captured_tree, TVM_GETCOUNT, 0, 0) == 4 && label_is(banner, L"Mock-up macro") &&
            label_is(second, L"Second block section") && label_is(child, L"Parameters") &&
            label_is(child_of(second), L"Second child"),
            "three closed block-comment lines form sections with trimmed titles and the correct child hierarchy");
        check((item_state(banner) & TVIS_BOLD) && !(item_state(child) & TVIS_BOLD),
            "block-comment headings use section styling rather than subsection styling");
        reset_jump(); click_item(banner);
        check(last_jump == 1 && last_ensure == 1 && top_document_line == 1 && top_subline == 0,
            "single click on a block section puts the actual title line at the top of the code view");
        caret_at_line(0); check(highlighted(banner), "block section highlight starts at its upper comment border");
        caret_at_line(2); check(highlighted(banner), "lower comment border remains in the same highlighted section");
        caret_at_line(4); check(highlighted(child), "block section child stays highlighted through its SAS body");
        caret_at_line(5); check(highlighted(second), "the next block section takes over at its upper border");
        check(change_combo(SECTION_MIN_ID, 5) && SendMessageW(captured_tree, TVM_GETCOUNT, 0, 0) == 3 && root_at(1) == NULL,
            "the existing section minimum setting also filters short block-comment borders");
        check(change_combo(SECTION_MIN_ID, 4) && label_is(root_at(1), L"Second block section"),
            "restoring the section minimum immediately restores the block-comment section");
        {
            char renamed[1024]; int reads = full_buffer_reads;
            banner = root_at(0); child = child_of(banner);
            select_item(banner); SendMessageW(captured_tree, TVM_EXPAND, TVE_COLLAPSE, (LPARAM)banner);
            strcpy(renamed, banner_document); memcpy(strstr(renamed, "Mock-up macro"), "Updated macro", 13);
            source = renamed; event(SCN_MODIFIED, SC_MOD_INSERTTEXT); event(SCN_UPDATEUI, 0);
            check(full_buffer_reads == reads && label_is(banner, L"Mock-up macro"),
                "typing notification keeps the existing outline without synchronously reading or rebuilding the document");
            SendMessageW(captured_panel, WM_TIMER, 1, 0);
            check(full_buffer_reads == reads, "a queued outline timer does not bypass the typing quiet period");
            commands[0].function();
            check(root_at(0) == banner && child_of(banner) == child && label_is(banner, L"Updated macro") &&
                !(item_state(banner) & TVIS_EXPANDED) && (HTREEITEM)SendMessageW(captured_tree, TVM_GETNEXTITEM, TVGN_CARET, 0) == banner,
                "renaming a title updates the existing tree item and preserves its selection children and collapsed state");
            source = banner_document; event(SCN_MODIFIED, SC_MOD_DELETETEXT); commands[0].function();
        }
        check(!strcmp(banner_document + strlen(block_banner_fixture), "\r\n**** Parameters;\r\n%let value=1;\r\n"
            "/*====*/\r\n/* Second block section */\r\n/*=====*/\r\n**** Second child;") && source_write_attempts == 0,
            "recognition navigation and threshold updates do not alter the SAS code");
        source = fixture;
        event(SCN_MODIFIED, SC_MOD_INSERTTEXT); commands[0].function();
    }
    {
        char banner_document[1024];
        HTREEITEM banner, child;
        sprintf(banner_document, "%s\r\n/* ## Import child */\r\nx=1;\r\n/* # Next */", statement_banner_fixture);
        source = banner_document;
        event(SCN_MODIFIED, SC_MOD_INSERTTEXT); commands[0].function();
        banner = root_at(0); child = child_of(banner);
        check(SendMessageW(captured_tree, TVM_GETCOUNT, 0, 0) == 3 &&
            label_is(banner, L"2. DATA IMPORTING") && label_is(child, L"Import child") &&
            label_is(root_at(1), L"Next") && (item_state(banner) & TVIS_BOLD),
            "one three-line statement comment forms a level-one section with a hash-heading child");
        reset_jump(); click_item(banner);
        check(last_jump == 1 && top_document_line == 1,
            "statement banner navigation targets its title line");
        caret_at_line(0); check(highlighted(banner), "statement banner highlight includes its upper border");
        caret_at_line(2); check(highlighted(banner), "statement banner highlight includes its terminating border");
        caret_at_line(4); check(highlighted(child), "SAS code following a statement banner belongs to its child");
        source = fixture;
        event(SCN_MODIFIED, SC_MOD_INSERTTEXT); commands[0].function();
    }
    {
        char banner_document[2048];
        HTREEITEM parent, first, second;
        int copies = copy_range_calls;
        sprintf(banner_document, "%s\r\n%s\r\nx=1;\r\n%s\r\ny=2;\r\n/* # Next */",
                statement_banner_fixture, two_line_equals_fixture, two_line_stars_fixture);
        source = banner_document;
        event(SCN_MODIFIED, SC_MOD_INSERTTEXT); commands[0].function();
        parent = root_at(0); first = child_of(parent);
        second = (HTREEITEM)SendMessageW(captured_tree, TVM_GETNEXTITEM, TVGN_NEXT, (LPARAM)first);
        check(SendMessageW(captured_tree, TVM_GETCOUNT, 0, 0) == 4 &&
            label_is(parent, L"2. DATA IMPORTING") &&
            label_is(first, L"기초정보: 분석대상자군 정보, 임상시험 현황 정보, 선정제외기준, 기초정보 등") &&
            label_is(second, L"부모의 키 SDS 계산 위한 IMPORT") && label_is(root_at(1), L"Next"),
            "both two-line comment formats are sibling level-two sections beneath the three-line parent");
        check(!(item_state(first) & TVIS_BOLD) && !(item_state(second) & TVIS_BOLD),
            "two-line banners retain subsection styling");
        reset_jump(); click_item(first);
        check(last_jump == 4 && top_document_line == 4, "equals banner click targets its title");
        caret_at_line(3); check(highlighted(first), "equals banner starts at its border");
        caret_at_line(5); check(highlighted(first), "equals banner includes following SAS code");
        reset_jump(); click_item(second);
        check(last_jump == 7 && top_document_line == 7, "stars banner click targets its title");
        caret_at_line(6); check(highlighted(second), "stars banner starts at its border");
        caret_at_line(8); check(highlighted(second), "stars banner includes following SAS code");
        select_item(first); SendMessageW(captured_panel, WM_COMMAND, 115, 0);
        check(copy_range_calls == copies + 1 && !strncmp(copied_code, two_line_equals_fixture, strlen(two_line_equals_fixture)) &&
            !strcmp(copied_code + strlen(two_line_equals_fixture), "\r\nx=1;\r\n"),
            "copying a two-line section includes its border and code and stops before its sibling");
        source = fixture;
        event(SCN_MODIFIED, SC_MOD_INSERTTEXT); commands[0].function();
    }
    {
        static const char hash_banner[] =
            "/* # Start */\r\n"
            "/* ========================================================================================== */\r\n"
            "/* # @@@@@ Loading My MACRO */\r\n"
            "/* ========================================================================================== */\r\n"
            "/* ==== */\r\n"
            "/* ## Parameters */\r\n"
            "/* ==== */\r\n"
            "/* ==== */\r\n"
            "* A separate SAS comment;\r\n"
            "/* # Next */";
        HTREEITEM banner;
        source = hash_banner;
        event(SCN_MODIFIED, SC_MOD_INSERTTEXT); commands[0].function();
        commands[1].function();
        banner = root_at(1);
        click_item(banner);
        check(last_jump == 2 && previous_ensure == 1 && last_ensure == 2 &&
            top_document_line == 1 && top_subline == 0,
            "clicking a bordered # heading places the top border first and the caret on the title");
        click_item(child_of(banner));
        check(last_jump == 5 && top_document_line == 5,
            "clicking a bordered ## heading still aligns its title");
        click_item(root_at(2));
        check(last_jump == 9 && top_document_line == 9,
            "clicking a standalone # heading aligns its title");
        source = fixture;
        event(SCN_MODIFIED, SC_MOD_INSERTTEXT); commands[0].function();
    }
    check(source_write_attempts == 0, "plugin uses only editor reads and navigation messages");
    check(incorrect_scroll_order == 0, "every top alignment occurs after unfolding and caret positioning");
    {
        static const char original[] = "prefix; x=1;\r\n%put &v;\r\nsuffix;";
        int edits, groups;
        LRESULT start, end;
        editing_enabled = 1;
        strcpy(edit_text, original); source = edit_text;
        start = (LRESULT)(strstr(edit_text, "x=1;") - edit_text);
        end = (LRESULT)(strstr(edit_text, "suffix;") - edit_text);
        selection_anchor = start; caret_positions[current_view] = end;
        groups = undo_groups;
        SendMessageW(host, WM_COMMAND, 50005, 0);
        check(!strcmp(edit_text, "prefix; /*x=1;\r\n%put &v;\r\n*/suffix;"),
            "comment shortcut wraps only selected SAS statements and preserves surrounding code and CRLF");
        check(selection_anchor == start && caret_positions[current_view] == end + 4,
            "entire commented result remains selected for immediate toggling");
        check(undo_groups == groups + 1 && !undo_depth && !strcmp(undo_text, original),
            "comment replacement is enclosed in one undo group with the original document intact");
        commands[5].function();
        check(!strcmp(edit_text, original) && selection_anchor == start && caret_positions[current_view] == end,
            "second invocation restores original bytes and selected range");
        strcpy(edit_text, "x=1; y=2;");
        selection_anchor = (LRESULT)strlen(edit_text); caret_positions[current_view] = 0;
        commands[5].function();
        check(!strcmp(edit_text, "/*x=1; y=2;*/") && selection_anchor == (LRESULT)strlen(edit_text) &&
            caret_positions[current_view] == 0, "reverse selection remains reversed after comment insertion");
        commands[5].function();
        check(!strcmp(edit_text, "x=1; y=2;"), "reverse selection toggles back without byte changes");
        edits = replacement_calls;
        read_only = 1; commands[5].function(); read_only = 0;
        check(replacement_calls == edits, "read-only document cannot be commented");
        selection_count = 2; commands[5].function(); selection_count = 1;
        rectangular = 1; commands[5].function(); rectangular = 0;
        check(replacement_calls == edits, "multiple and rectangular selections remain unchanged");
        {
            static const struct { const char *original, *commented; int caret; } cases[] = {
                {"x=1; y=2;", "/*x=1; y=2;*/", 3},
                {"before;\r\n    x=1;  \r\nafter;", "before;\r\n    /*x=1;*/  \r\nafter;", 15},
                {"before;\n\tx=1;\nafter;", "before;\n\t/*x=1;*/\nafter;", 12},
                {"before;\rx=1;\rafter;", "before;\r/*x=1;*/\rafter;", 10},
                {"  x=1;", "  /*x=1;*/", 0},
                {"  x=1;", "  /*x=1;*/", 6},
                {"  x=1;  ", "  /*x=1;*/  ", 8},
                {"before;\nx=1;", "before;\n/*x=1;*/", 12},
                {"put '\xED\x95\x9C\xEA\xB8\x80';", "/*put '\xED\x95\x9C\xEA\xB8\x80';*/", 11},
                {"\xEF\xBB\xBFx=1;", "\xEF\xBB\xBF/*x=1;*/", 5}
            };
            size_t c;
            for (c = 0; c < sizeof(cases) / sizeof(cases[0]); ++c) {
                strcpy(edit_text, cases[c].original);
                selection_anchor = caret_positions[current_view] = cases[c].caret;
                groups = undo_groups;
                commands[5].function();
                check(!strcmp(edit_text, cases[c].commented) && selection_anchor == caret_positions[current_view],
                    "empty selection comments exactly the caret line and stays unselected");
                check(undo_groups == groups + 1 && !strcmp(undo_text, cases[c].original),
                    "current-line toggle is one undo action with exact original bytes");
                commands[5].function();
                check(!strcmp(edit_text, cases[c].original) && selection_anchor == cases[c].caret && caret_positions[current_view] == cases[c].caret,
                    "second current-line toggle restores original text and caret");
            }
            strcpy(edit_text, "  /* x=1; */  \nnext;"); selection_anchor = caret_positions[current_view] = 7;
            commands[5].function(); check(!strcmp(edit_text, "   x=1;   \nnext;") && selection_anchor == 5 && caret_positions[current_view] == 5,
                "unselected cursor inside an existing complete line comment unwraps it");
            edits = replacement_calls;
            strcpy(edit_text, "before;\r\n\r\nafter;"); selection_anchor = caret_positions[current_view] = 9; commands[5].function();
            strcpy(edit_text, "  \t"); selection_anchor = caret_positions[current_view] = 1; commands[5].function();
            strcpy(edit_text, ""); selection_anchor = caret_positions[current_view] = 0; commands[5].function();
            check(replacement_calls == edits, "empty document and whitespace-only lines remain unchanged");
            strcpy(edit_text, "/* begin\nx=1;\nend */"); selection_anchor = caret_positions[current_view] = 11; commands[5].function();
            strcpy(edit_text, "put 'begin\nx=1;\nend';"); selection_anchor = caret_positions[current_view] = 13; commands[5].function();
            strcpy(edit_text, "datalines;\nx=1;\n;\nrun;"); selection_anchor = caret_positions[current_view] = 13; commands[5].function();
            check(replacement_calls == edits, "line mode avoids multiline comment string and inline data contexts");
            strcpy(edit_text, "x=1;"); selection_anchor = caret_positions[current_view] = 2;
            read_only = 1; commands[5].function(); read_only = 0;
            selection_count = 2; commands[5].function(); selection_count = 1;
            rectangular = 1; commands[5].function(); rectangular = 0;
            check(replacement_calls == edits, "line mode respects read-only multiple and rectangular selections");
        }
        selection_anchor = 0; caret_positions[current_view] = (LRESULT)strlen(edit_text);
        language = 0; filename = L"fixture.txt"; commands[5].function();
        language = SAS_LANGUAGE_ID; filename = L"fixture.sas";
        check(replacement_calls == edits, "shortcut does not edit a non-SAS document");
        {
            char before[2048], expected[2048];
            sprintf(before, "before;\r\n%s\r\nafter;", nested_comment_original);
            sprintf(expected, "before;\r\n/*%s*/\r\nafter;", nested_comment_flat);
            strcpy(edit_text, before);
            start = (LRESULT)strlen("before;\r\n");
            end = start + (LRESULT)strlen(nested_comment_original);
            selection_anchor = start; caret_positions[current_view] = end;
            groups = undo_groups;
            commands[5].function();
            check(!strcmp(edit_text, expected),
                "user's selected DATA block flattens HEIGHT and WEIGHT comments and preserves all body bytes and surrounding lines");
            check(selection_anchor == start && caret_positions[current_view] == end - 4,
                "flattened selection remains selected at its shorter resulting length");
            check(undo_groups == groups + 1 && !undo_depth && !strcmp(undo_text, before),
                "one undo group retains the exact original DATA block including both internal comment delimiters");
            commands[5].function();
            sprintf(expected, "before;\r\n%s\r\nafter;", nested_comment_flat);
            check(!strcmp(edit_text, expected) && selection_anchor == start && caret_positions[current_view] == end - 8,
                "second toggle unwraps the whole DATA block and leaves the inner comments removed");
            strcpy(edit_text, before);
            selection_anchor = end; caret_positions[current_view] = start;
            commands[5].function();
            sprintf(expected, "before;\r\n/*%s*/\r\nafter;", nested_comment_flat);
            check(!strcmp(edit_text, expected) && selection_anchor == end - 4 && caret_positions[current_view] == start,
                "flattening also retains reverse selection direction and untouched surrounding text");
        }
        {
            static const struct { int before, after; } positions[] = {
                {0, 0}, {2, 4}, {7, 9}, {8, 9}, {9, 9}, {10, 10},
                {14, 14}, {15, 14}, {16, 14}, {17, 15}, {21, 19}, {22, 22}
            };
            size_t c;
            for (c = 0; c < sizeof(positions) / sizeof(positions[0]); ++c) {
                strcpy(edit_text, "  x=1; /* old */ y=2;  \nnext;");
                selection_anchor = caret_positions[current_view] = positions[c].before;
                commands[5].function();
                check(!strcmp(edit_text, "  /*x=1;  old  y=2;*/  \nnext;") &&
                    selection_anchor == positions[c].after && caret_positions[current_view] == positions[c].after,
                    "current-line flattening preserves indentation and maps the caret before inside and after removed delimiters");
            }
            commands[5].function();
            check(!strcmp(edit_text, "  x=1;  old  y=2;  \nnext;") && selection_anchor == 18 && caret_positions[current_view] == 18,
                "current-line second toggle unwraps flattened code while retaining the trailing whitespace caret");
        }
        edits = replacement_calls;
        strcpy(edit_text, "put '/* literal */'; /* real */");
        selection_anchor = 0; caret_positions[current_view] = (LRESULT)strlen(edit_text);
        commands[5].function();
        check(replacement_calls == edits && !strcmp(edit_text, "put '/* literal */'; /* real */"),
            "literal delimiter text inside strings is never deleted as an internal comment");
        strcpy(edit_text, "x=1; /* partial comment */");
        selection_anchor = 0; caret_positions[current_view] = 15;
        commands[5].function();
        check(replacement_calls == edits && !strcmp(edit_text, "x=1; /* partial comment */"),
            "partially selected internal comments leave the whole document unchanged");
        strcpy(edit_text, "/* existing body */");
        selection_anchor = 3; caret_positions[current_view] = 16;
        commands[5].function();
        check(replacement_calls == edits, "selection inside an existing comment is not wrapped again");
        check(!undo_depth && !edit_group_errors && !source_write_attempts,
            "only explicit valid comment commands change text, always with balanced undo groups");
        editing_enabled = 0;
    }
    {
        const char *original = "/*====*/\n/* A */\n/* description */\n/*====*/\n**** Child A;\nx=1;\n"
            "/*====*/\n/* B */\n/*====*/\n**** Child B;\nx=2;\n";
        const char *expected = "/*====*/\n/* B */\n/*====*/\n**** Child B;\nx=2;\n"
            "/*====*/\n/* A */\n/* description */\n/*====*/\n**** Child A;\nx=1;\n";
        int mode, edits, groups;
        change_combo(SECTION_MIN_ID, 4); change_combo(SUBSECTION_MIN_ID, 4);
        editing_enabled = 1; source = edit_text;
        for (mode = 0; mode < 5; ++mode) {
            strcpy(edit_text, original); event(SCN_MODIFIED, SC_MOD_INSERTTEXT); commands[0].function();
            edits = replacement_calls; groups = undo_groups;
            read_only = mode == 4;
            drag_items(root_at(0), root_at(1), mode, 0);
            if (!mode) {
                check(!strcmp(edit_text, expected) && replacement_calls == edits + 1,
                    "dragging a section after another moves its banner description code and child together");
                check(undo_groups == groups + 1 && !undo_depth && !strcmp(undo_text, original),
                    "drag move creates exactly one undo group retaining the complete original document");
                check(label_is(root_at(0), L"B") && label_is(root_at(1), L"A") &&
                    label_is(child_of(root_at(1)), L"Child A"),
                    "outline is rebuilt with the moved code order and correct child ownership");
            } else check(!strcmp(edit_text, original) && replacement_calls == edits,
                "Escape outside release concurrent edit and read-only guards prevent a drag mutation");
            read_only = 0;
        }
        check(!source_write_attempts && !edit_group_errors && !undo_depth,
            "dragging uses only the permitted grouped source replacement");
        for (mode = 0; mode < 2; ++mode) {
            const char *cross_expected = "/*====*/\n/* A */\n/* description */\n/*====*/\n"
                "/*====*/\n/* B */\n/*====*/\n**** Child B;\nx=2;\n**** Child A;\nx=1;\n";
            HTREEITEM child;
            strcpy(edit_text, original); event(SCN_MODIFIED, SC_MOD_INSERTTEXT); commands[0].function();
            groups = undo_groups; edits = replacement_calls;
            commands[1].function();
            drag_items(child_of(root_at(0)), mode ? child_of(root_at(1)) : root_at(1), 0, 0);
            check(!strcmp(edit_text, cross_expected) && replacement_calls == edits + 1 &&
                  undo_groups == groups + 1 && !strcmp(undo_text, original),
                "dropping a child on a different section or its child moves code in one undo action");
            child = child_of(root_at(1));
            check(!child_of(root_at(0)) && label_is(child, L"Child B") &&
                label_is((HTREEITEM)SendMessageW(captured_tree, TVM_GETNEXTITEM, TVGN_NEXT, (LPARAM)child), L"Child A"),
                "reparented subsection belongs to the destination section in the rebuilt tree");
        }
        editing_enabled = 0;
    }
    {
        const char *original="preamble;\n/* # A */\na=1;\n/* ## Child */\nb=2;\n/* # B */\nc=3;\n";
        HWND checkbox=GetDlgItem(captured_panel,205), edit;
        int groups;
        check(checkbox && SendMessageW(checkbox,BM_GETCHECK,0,0)==BST_CHECKED,"move descendants checkbox defaults to enabled");
        editing_enabled=1; source=edit_text; strcpy(edit_text,original);
        event(SCN_MODIFIED,SC_MOD_INSERTTEXT); commands[0].function();
        SendMessageW(checkbox,BM_CLICK,0,0);
        groups=undo_groups;
        drag_items(root_at(0),root_at(1),0, 0);
        check(!strcmp(edit_text,"preamble;\n/* ## Child */\nb=2;\n/* # B */\nc=3;\n/* # A */\na=1;\n") && undo_groups==groups+1 && !strcmp(undo_text,original),
              "unchecked drag moves only own body and leaves child source untouched with single undo");
        strcpy(edit_text,original); event(SCN_MODIFIED,SC_MOD_INSERTTEXT); commands[0].function();
        SendMessageW(captured_tree,TVM_SELECTITEM,TVGN_CARET,(LPARAM)root_at(0));
        SendMessageW(captured_panel,WM_COMMAND,106,0);
        edit=(HWND)SendMessageW(captured_tree,TVM_GETEDITCONTROL,0,0);
        check(edit!=NULL,"rename menu command opens native inline title editor");
        if(edit) {
            NMTVDISPINFOW info={0};
            SendMessageW(captured_tree,TVM_ENDEDITLABELNOW,TRUE,0);
            info.hdr.hwndFrom=captured_tree; info.hdr.code=TVN_BEGINLABELEDITW; info.item.lParam=0;
            SendMessageW(captured_panel,WM_NOTIFY,100,(LPARAM)&info);
            info.hdr.code=TVN_ENDLABELEDITW; info.item.pszText=L"Renamed @"; groups=undo_groups;
            SendMessageW(captured_panel,WM_NOTIFY,100,(LPARAM)&info);
            check(strstr(edit_text,"/* # Renamed @ */") && strstr(edit_text,"/* ## Child */") && undo_groups==groups+1 && !strcmp(undo_text,original),"rename notification edits source title only in one undo action");
        }
        commands[0].function();
        SendMessageW(captured_tree,TVM_SELECTITEM,TVGN_CARET,(LPARAM)root_at(0));
        groups=undo_groups; SendMessageW(captured_panel,WM_COMMAND,107,0);
        check(!strcmp(edit_text,"preamble;\n/* # B */\nc=3;\n") && undo_groups==groups+1 && strstr(undo_text,"/* ## Child */"),"delete always removes whole subtree even with move children unchecked");
        strcpy(edit_text,original); event(SCN_MODIFIED,SC_MOD_INSERTTEXT); commands[0].function();
        SendMessageW(captured_tree,TVM_SELECTITEM,TVGN_CARET,(LPARAM)root_at(0));
        read_only=1; groups=undo_groups; SendMessageW(captured_panel,WM_COMMAND,107,0); read_only=0;
        check(!strcmp(edit_text,original) && undo_groups==groups,"read only section deletion is refused");
        SendMessageW(captured_panel,WM_COMMAND,106,0); edit=(HWND)SendMessageW(captured_tree,TVM_GETEDITCONTROL,0,0);
        if(edit) {
            NMTVDISPINFOW info={0}; SendMessageW(captured_tree,TVM_ENDEDITLABELNOW,TRUE,0);
            info.hdr.hwndFrom=captured_tree; info.hdr.code=TVN_BEGINLABELEDITW;
            SendMessageW(captured_panel,WM_NOTIFY,100,(LPARAM)&info);
            info.hdr.code=TVN_ENDLABELEDITW; info.item.pszText=L"Bad */ code;";
            SendMessageW(captured_panel,WM_NOTIFY,100,(LPARAM)&info);
        }
        check(!strcmp(edit_text,original) && undo_groups==groups,"rename refuses comment delimiters without editing source");
        SendMessageW(checkbox,BM_CLICK,0,0);
        editing_enabled=0;
    }
    {
        const char *s="/* # Test1 */\n/* ## Child */\nx=1;\n\n/* # Test2 */\nlast;";
        int edits=replacement_calls, groups=undo_groups;
        editing_enabled=1; source=edit_text; strcpy(edit_text,s);
        selection_anchor=caret_positions[current_view]=8;
        check(commands[19].shortcut && commands[19].shortcut->ctrl && commands[19].shortcut->alt && commands[19].shortcut->shift && commands[19].shortcut->key==VK_DOWN,"section selection registers Ctrl Alt Shift Down");
        SendMessageW(host,WM_COMMAND,50019,0);
        check(selection_anchor==0 && caret_positions[current_view]==(LRESULT)(strstr(s,"/* # Test2 */")-s-1),"section command selects title and descendants ending on preceding line");
        check(!strcmp(edit_text,s) && replacement_calls==edits && undo_groups==groups,"section selection never edits text or creates undo actions");
        read_only=1; selection_anchor=caret_positions[current_view]=(LRESULT)(strstr(s,"/* # Test2 */")-s+6);
        commands[19].function(); read_only=0;
        check(selection_anchor==(LRESULT)(strstr(s,"/* # Test2 */")-s) && caret_positions[current_view]==(LRESULT)strlen(s),"read only final section can be selected to EOF");
        selection_count=2; selection_anchor=caret_positions[current_view]=8; commands[19].function(); selection_count=1;
        check(selection_anchor==8 && caret_positions[current_view]==8,"multiple selections are not replaced by section selection");
        strcpy(edit_text,"/* ## Test1 */\n/* ### Child */\nx=1;\n/* # Parent */\n/* ## Test2 */");
        selection_anchor=caret_positions[current_view]=8;
        commands[19].function();
        check(selection_anchor==0 && caret_positions[current_view]==(LRESULT)(strstr(edit_text,"\n/* # Parent */")-edit_text),"selection stops before higher level heading ahead of next peer");
        check(replacement_calls==edits && undo_groups==groups,"higher level boundary selection preserves source and undo history");
        editing_enabled=0;
    }
    {
        HTREEITEM root, child, grandchild;
        const char *hash_doc = "/* # Main */\n/* ## Child */\n/* ### Grandchild */\nx=1;\n"
            "/* #### Four */\ny=2;\n/* # Other */\n";
        int groups;
        editing_enabled = 1; source = edit_text; strcpy(edit_text, hash_doc);
        event(SCN_MODIFIED, SC_MOD_INSERTTEXT); commands[0].function();
        commands[1].function();
        root=root_at(0); child=child_of(root); grandchild=child_of(child);
        check(label_is(root,L"Main") && label_is(child,L"Child") && label_is(grandchild,L"Grandchild") &&
              label_is(child_of(grandchild),L"Four"), "hash markers are hidden in actual outline labels at every depth");
        click_item(grandchild);
        check(last_jump==2 && top_document_line==2,"deep heading single click positions its title at the top");
        caret_at_line(5); SendMessageW(captured_tree,TVM_EXPAND,TVE_COLLAPSE,(LPARAM)root);
        check(highlighted(root),"caret inside a deep descendant highlights the highest collapsed ancestor");
        SendMessageW(captured_tree,TVM_EXPAND,TVE_EXPAND,(LPARAM)root);
        groups=undo_groups;
        drag_items(grandchild,root_at(1),0, 0);
        check(!strcmp(edit_text,"/* # Main */\n/* ## Child */\n/* # Other */\n/* ### Grandchild */\nx=1;\n/* #### Four */\ny=2;\n") &&
              undo_groups==groups+1 && !strcmp(undo_text,hash_doc),
              "deep drag preserves original descendant hash levels in a single undo action");
        check(label_is(child_of(root_at(1)),L"Grandchild") && label_is(child_of(child_of(root_at(1))),L"Four"),
              "reparented deep heading labels retain title-only display");
        editing_enabled=0;
    }
    {
        const char *original = SAS_HEADING_BORDER "\n/* # @@@@ Mock-up macro */\n" SAS_HEADING_BORDER "\n"
            "/* ## Placeholders @ */\nx=1;\n"
            "/* # Mock-up-related */\n/* ## Existing */\ny=2;\n";
        const char *reordered = "/* # Mock-up-related */\n/* ## Existing */\ny=2;\n"
            SAS_HEADING_BORDER "\n/* # @@@@ Mock-up macro */\n" SAS_HEADING_BORDER "\n"
            "/* ## Placeholders @ */\nx=1;\n";
        const char *demoted = "/* # Mock-up-related */\n/* ## Existing */\ny=2;\n"
            "/* ## Mock-up macro */\n/* ### Placeholders @ */\nx=1;\n";
        const char *same_level = "/* # Mock-up-related */\n/* ## Existing */\ny=2;\n"
            "/* ## Mock-up macro */\n/* ## Placeholders @ */\nx=1;\n";
        HTREEITEM target, moved;
        HWND checkbox = GetDlgItem(captured_panel, 205);
        int edits = replacement_calls, groups = undo_groups;
        editing_enabled = 1; source = edit_text; strcpy(edit_text, original);
        event(SCN_MODIFIED, SC_MOD_INSERTTEXT); commands[0].function(); commands[1].function();
        target = root_at(1);
        SendMessageW(captured_tree, TVM_EXPAND, TVE_COLLAPSE, (LPARAM)target);
        drag_items(root_at(0), target, 0, 1);
        target = root_at(0);
        moved = root_at(1);
        check(!strcmp(edit_text, reordered) && replacement_calls == edits + 1 &&
              undo_groups == groups + 1 && !strcmp(undo_text, original),
              "dropping on a title reorders the full source block without changing its heading level");
        check(label_is(target, L"Mock-up-related") &&
              label_is(moved, L"Mock-up macro") && label_is(child_of(moved), L"Placeholders"),
              "the moved heading keeps its original hierarchy and displayed child");

        SendMessageW(captured_tree, TVM_SELECTITEM, TVGN_CARET, (LPARAM)moved);
        SendMessageW(captured_panel, WM_COMMAND, INCREASE_SECTION_LEVEL_ID, 0);
        check(!strcmp(edit_text, demoted) &&
              undo_groups == groups + 2 && !strcmp(undo_text, reordered),
              "adding a hash removes the level-one banner and shifts descendants in one undo group");
        SendMessageW(captured_panel, WM_COMMAND, DECREASE_SECTION_LEVEL_ID, 0);
        check(!strcmp(edit_text, reordered) && undo_groups == groups + 3,
              "removing a hash restores the level-one banner and shifts descendants back");

        SendMessageW(checkbox, BM_CLICK, 0, 0);
        SendMessageW(captured_panel, WM_COMMAND, INCREASE_SECTION_LEVEL_ID, 0);
        check(!strcmp(edit_text, same_level) &&
              undo_groups == groups + 4,
              "unchecking move descendants limits the menu change to the selected title");
        SendMessageW(checkbox, BM_CLICK, 0, 0);
        editing_enabled = 0;
    }
    {
        const char *s="/* # Same */\na=1;\n/* ## ChildA */\na=2;\n/* # Same */\nb=1;\n/* ## ChildB */\nb=2;\n/* # Third */\n/* ## Needle 한글 */\nz=3;\n";
        HWND search=GetDlgItem(captured_panel,108); LRESULT caret;
        editing_enabled=1;source=edit_text;strcpy(edit_text,s);
        event(SCN_MODIFIED,SC_MOD_INSERTTEXT);commands[0].function();
        SendMessageW(captured_tree,TVM_EXPAND,TVE_COLLAPSE,(LPARAM)root_at(0));
        drag_items(root_at(0),root_at(1),0, 0);
        check((item_state(root_at(0))&TVIS_EXPANDED) && !(item_state(root_at(1))&TVIS_EXPANDED) && label_is(child_of(root_at(1)),L"ChildA"),"drag preserves individual folds even for duplicate parent titles and same tree shape");
        SendMessageW(captured_tree,TVM_SELECTITEM,TVGN_CARET,(LPARAM)root_at(0));
        SendMessageW(captured_panel,WM_COMMAND,107,0);
        check(!(item_state(root_at(0))&TVIS_EXPANDED) && (item_state(root_at(1))&TVIS_EXPANDED),"deletion preserves remaining collapsed and expanded parents after rebuild");
        SendMessageW(captured_panel,WM_COMMAND,109,0);
        check(!(item_state(root_at(0))&TVIS_EXPANDED) && !(item_state(root_at(1))&TVIS_EXPANDED),"collapse button leaves only root headings visible");
        SendMessageW(captured_panel,WM_COMMAND,110,0);
        check((item_state(root_at(0))&TVIS_EXPANDED) && (item_state(root_at(1))&TVIS_EXPANDED),"expand button opens all headings");
        SendMessageW(captured_tree, TVM_EXPAND, TVE_COLLAPSE, (LPARAM)root_at(0));
        caret=caret_positions[current_view];
        SetWindowTextW(search,L"needle 한글");SendMessageW(captured_panel,WM_TIMER,43,0);
        check(TreeView_GetCount(captured_tree) == 1 && label_is(root_at(0), L"Needle 한글") &&
            TreeView_GetSelection(captured_tree) == root_at(0) && caret_positions[current_view] == caret,
            "case insensitive Korean search shows only the matching child title without moving the code caret");
        memcpy(strstr(edit_text, "Needle"), "Target", 6);
        event(SCN_MODIFIED, SC_MOD_INSERTTEXT | SC_MOD_DELETETEXT); commands[0].function();
        check(!TreeView_GetCount(captured_tree) && !TreeView_GetSelection(captured_tree),
            "editing a matched heading reapplies the filter and leaves an empty tree when it no longer matches");
        memcpy(strstr(edit_text, "Target"), "Needle", 6);
        event(SCN_MODIFIED, SC_MOD_INSERTTEXT | SC_MOD_DELETETEXT); commands[0].function();
        SetWindowTextW(search,L"Child");SendMessageW(captured_panel,WM_TIMER,43,0);
        check(TreeView_GetCount(captured_tree) == 1 && label_is(TreeView_GetSelection(captured_tree), L"ChildA"),
            "changing the query finds a child inside a collapsed branch");
        reset_jump(); click_item(root_at(0));
        check(last_jump == 2, "clicking a filtered row jumps to the original heading");
        caret = caret_positions[current_view];
        SetWindowTextW(search,L"i");SendMessageW(captured_panel,WM_TIMER,43,0);
        check(TreeView_GetCount(captured_tree) == 2 && label_is(root_at(0), L"ChildA") && label_is(root_at(1), L"Third"),
            "partial matches show only matching titles in document order");
        SendMessageW(search,WM_KEYDOWN,VK_RETURN,0);
        check(label_is((HTREEITEM)SendMessageW(captured_tree,TVM_GETNEXTITEM,TVGN_CARET,0),L"Third"),"Enter advances to the next matching heading");
        SendMessageW(search,WM_KEYDOWN,VK_RETURN,0);
        check(TreeView_GetSelection(captured_tree) == root_at(0), "Enter wraps to the first matching heading");
        SetWindowTextW(search, L"no such section"); SendMessageW(captured_panel, WM_TIMER, 43, 0);
        check(!TreeView_GetCount(captured_tree) && !root_at(0) && !TreeView_GetSelection(captured_tree),
            "a query without matches clears every row and the native selection");
        SendMessageW(search,WM_KEYDOWN,VK_ESCAPE,0);
        check(GetWindowTextLengthW(search) == 0 && caret_positions[current_view] == caret &&
            TreeView_GetCount(captured_tree) == 4 && label_is(child_of(root_at(0)), L"ChildA") &&
            !(item_state(root_at(0)) & TVIS_EXPANDED) && (item_state(root_at(1)) & TVIS_EXPANDED),
            "Escape restores every heading and its original fold state without moving the code caret");
        SendMessageW(captured_panel,WM_COMMAND,109,0);
        caret_positions[current_view]=(LRESULT)(strstr(edit_text,"z=3;")-edit_text); caret=caret_positions[current_view];
        commands[20].function();
        check(label_is((HTREEITEM)SendMessageW(captured_tree,TVM_GETNEXTITEM,TVGN_CARET,0),L"Needle 한글") && caret_positions[current_view]==caret && !(item_state(root_at(0))&TVIS_EXPANDED),"reveal current section expands only needed ancestors and preserves editor caret");
        check(commands[20].shortcut && commands[20].shortcut->ctrl && commands[20].shortcut->shift && !commands[20].shortcut->alt && commands[20].shortcut->key=='S',"reveal shortcut is Ctrl Shift S");
        {
            BYTE previous[256],keys[256]={0}; GetKeyboardState(previous);
            keys[VK_CONTROL]=keys[VK_SHIFT]=0x80;SetKeyboardState(keys);
            SendMessageW(captured_tree,TVM_SELECTITEM,TVGN_CARET,(LPARAM)root_at(0));
            PostMessageW(views[current_view],WM_KEYDOWN,'S',0);pump_messages();
            SetKeyboardState(previous);
            check(label_is((HTREEITEM)SendMessageW(captured_tree,TVM_GETNEXTITEM,TVGN_CARET,0),L"Needle 한글"),"thread key hook routes requested chord before built in Save All accelerator");
            keys[VK_CONTROL]=keys[VK_SHIFT]=0x80;SetKeyboardState(keys);
            mapped_shortcuts[20].key=0;
            SendMessageW(captured_tree,TVM_SELECTITEM,TVGN_CARET,(LPARAM)root_at(0));
            PostMessageW(views[current_view],WM_KEYDOWN,'S',0);pump_messages();
            SetKeyboardState(previous); mapped_shortcuts[20]=*commands[20].shortcut;
            check((HTREEITEM)SendMessageW(captured_tree,TVM_GETNEXTITEM,TVGN_CARET,0)==root_at(0),"removing shortcut disables built in conflict interception");
            mapped_shortcuts[20].ctrl=0; mapped_shortcuts[20].alt=1; mapped_shortcuts[20].shift=1;
            memset(keys,0,sizeof(keys));keys[VK_MENU]=keys[VK_SHIFT]=0x80;SetKeyboardState(keys);
            PostMessageW(views[current_view],WM_SYSKEYDOWN,'S',1L<<29);pump_messages();SetKeyboardState(previous);
            check(label_is((HTREEITEM)SendMessageW(captured_tree,TVM_GETNEXTITEM,TVGN_CARET,0),L"Needle 한글") && caret_positions[current_view]==caret,"remapped Shift Alt S from source editor reveals outline without moving source caret");
            SendMessageW(captured_tree,TVM_SELECTITEM,TVGN_CARET,(LPARAM)root_at(0));
            memset(keys,0,sizeof(keys));keys[VK_CONTROL]=keys[VK_SHIFT]=0x80;SetKeyboardState(keys);
            PostMessageW(views[current_view],WM_KEYDOWN,'S',0);pump_messages();SetKeyboardState(previous);
            check((HTREEITEM)SendMessageW(captured_tree,TVM_GETNEXTITEM,TVGN_CARET,0)==root_at(0),"old Ctrl Shift S no longer intercepted after remapping");
            memset(keys,0,sizeof(keys));SetKeyboardState(keys);
            PostMessageW(views[current_view],WM_KEYDOWN,'S',0);pump_messages();SetKeyboardState(previous);
            check((HTREEITEM)SendMessageW(captured_tree,TVM_GETNEXTITEM,TVGN_CARET,0)==root_at(0),"plain S typing does not invoke reveal");
            language=0;filename=L"fixture.txt";keys[VK_MENU]=keys[VK_SHIFT]=0x80;SetKeyboardState(keys);
            PostMessageW(views[current_view],WM_SYSKEYDOWN,'S',1L<<29);pump_messages();SetKeyboardState(previous);
            check((HTREEITEM)SendMessageW(captured_tree,TVM_GETNEXTITEM,TVGN_CARET,0)==root_at(0),"Alt shortcut interception is limited to SAS source documents");
            language=SAS_LANGUAGE_ID;filename=L"fixture.sas";
            SetKeyboardState(keys);PostMessageW(search,WM_SYSKEYDOWN,'S',1L<<29);pump_messages();SetKeyboardState(previous);
            check((HTREEITEM)SendMessageW(captured_tree,TVM_GETNEXTITEM,TVGN_CARET,0)==root_at(0),"search field is not intercepted as a source editor");
            mapped_shortcuts[20]=*commands[20].shortcut;
        }
        SetWindowTextW(search,L""); editing_enabled=0;
    }
    {
        const char *original="/* # A */\n/* ## A child */\na=1;\n/* # B */\n/* ## B child */\nb=2;\n/* # C */\n/* ## C child */\nc=3;\n";
        const char *deleted="/* # A */\n/* ## A child */\na=1;\n/* # C */\n/* ## C child */\nc=3;\n";
        int edits=replacement_calls,groups=undo_groups;
        source=original; event(SCN_MODIFIED,SC_MOD_INSERTTEXT);commands[0].function();
        commands[2].function();
        source=deleted; event(SCN_MODIFIED,SC_MOD_DELETETEXT);commands[0].function();
        check(!(item_state(root_at(0))&TVIS_EXPANDED) && !(item_state(root_at(1))&TVIS_EXPANDED),"direct code deletion preserves collapse all on surviving sections");
        source=original;event(SCN_MODIFIED,SC_MOD_INSERTTEXT);commands[0].function();
        check(!(item_state(root_at(0))&TVIS_EXPANDED) && !(item_state(root_at(1))&TVIS_EXPANDED) && !(item_state(root_at(2))&TVIS_EXPANDED),"restoring deleted code keeps restored headings collapsed after collapse all");
        commands[1].function();
        SendMessageW(captured_tree,TVM_EXPAND,TVE_COLLAPSE,(LPARAM)root_at(2));
        source=deleted;event(SCN_MODIFIED,SC_MOD_DELETETEXT);commands[0].function();
        check((item_state(root_at(0))&TVIS_EXPANDED) && !(item_state(root_at(1))&TVIS_EXPANDED),"direct deletion preserves mixed expanded prefix and collapsed suffix states");
        source="/* # A renamed */\n/* ## A child */\na=1;\n/* # C */\n/* ## C child */\nc=3;\n";
        event(SCN_MODIFIED,SC_MOD_INSERTTEXT);commands[0].function();
        check((item_state(root_at(0))&TVIS_EXPANDED) && !(item_state(root_at(1))&TVIS_EXPANDED),"title editing preserves mixed folds through fast refresh");
        commands[2].function();source="";event(SCN_MODIFIED,SC_MOD_DELETETEXT);commands[0].function();
        source=original;event(SCN_MODIFIED,SC_MOD_INSERTTEXT);commands[0].function();
        check(!(item_state(root_at(0))&TVIS_EXPANDED) && !(item_state(root_at(2))&TVIS_EXPANDED),"delete all and restore retains collapse all preference");
        check(replacement_calls==edits && undo_groups==groups,"fold restoration never rewrites source or adds undo actions");
        commands[1].function();
    }
    {
        const char *doc="preamble;\n/* # A */\n/* ## A child */\n/* ### A grandchild */\n/* # B */\n/* ## B child */\n/* ### B grandchild */\n";
        LRESULT caret,anchor;int edits=replacement_calls,groups=undo_groups;
        source=doc;event(SCN_MODIFIED,SC_MOD_INSERTTEXT);commands[0].function();
        SendMessageW(captured_panel,WM_COMMAND,109,0);caret_at_line(1);
        caret=caret_positions[current_view];anchor=selection_anchor;
        check(GetDlgItem(captured_panel,112)!=NULL,"current section expand button exists");
        SendMessageW(captured_panel,WM_COMMAND,112,0);
        check((item_state(root_at(0))&TVIS_EXPANDED) && (item_state(child_of(root_at(0)))&TVIS_EXPANDED) && !(item_state(root_at(1))&TVIS_EXPANDED),"current parent button opens its whole subtree while another root stays collapsed");
        check(caret_positions[current_view]==caret && selection_anchor==anchor && replacement_calls==edits && undo_groups==groups,"current section expansion leaves source cursor selection text and undo untouched");
        SendMessageW(captured_panel,WM_COMMAND,109,0);caret_at_line(5);
        SendMessageW(captured_panel,WM_COMMAND,112,0);
        check(!(item_state(root_at(0))&TVIS_EXPANDED) && (item_state(root_at(1))&TVIS_EXPANDED) && (item_state(child_of(root_at(1)))&TVIS_EXPANDED),"nested current section opens necessary ancestor and its descendants only");
        SendMessageW(captured_panel,WM_COMMAND,109,0);caret_at_line(0);
        SendMessageW(captured_panel,WM_COMMAND,112,0);
        check(!(item_state(root_at(0))&TVIS_EXPANDED) && !(item_state(root_at(1))&TVIS_EXPANDED),"before first section current expansion does nothing");
        commands[1].function();caret_at_line(1);SendMessageW(captured_panel,WM_COMMAND,112,0);
        check((item_state(root_at(1))&TVIS_EXPANDED)!=0,"current expansion preserves previously expanded unrelated section");
    }
    {
        COLORREF light[] = {RGB(33,48,71),RGB(48,78,115),RGB(39,97,86),RGB(97,68,135),RGB(133,76,38),RGB(91,107,128)};
        COLORREF dark[] = {RGB(224,232,245),RGB(165,195,238),RGB(142,206,185),RGB(204,177,239),RGB(233,185,145),RGB(161,176,202)};
        HTREEITEM levels[6]; int depth; COLORREF saved;
        COLORREF light_mark = TreeView_GetInsertMarkColor(captured_tree);
        source="x=1;\n/* # One */\n/* ## Two */\n/* ### Three */\n/* #### Four */\n/* ##### Five */\n/* ###### Six */\n";
        event(SCN_MODIFIED,SC_MOD_INSERTTEXT); commands[0].function(); caret_at_line(0);
        levels[0]=root_at(0);
        commands[1].function();
        for(depth=1;depth<6;++depth) levels[depth]=child_of(levels[depth-1]);
        saved=(COLORREF)SendMessageW(captured_tree,TVM_SETBKCOLOR,0,RGB(255,255,255));
        for(depth=0;depth<6;++depth)
            check(item_colors(levels[depth],light[depth],RGB(255,255,255)),
                "each hierarchy depth has its light-palette text color on the shared surface");
        check(item_state(levels[0]) & TVIS_BOLD,"level one uses a bold title");
        caret_at_line(1);
        check(highlighted(levels[0]) && !legacy_blue_highlight(levels[0]) && item_colors(levels[0],light[0],RGB(255,255,255)),"current level-one heading uses the red marker and normal fill");
        {
            HWND column=GetDlgItem(captured_panel,111); RECT cr,tr;
            GetWindowRect(column,&cr);GetWindowRect(captured_tree,&tr);
            check(column && cr.right<=tr.left && cr.top==tr.top && abs(cr.bottom-tr.bottom)<(cr.right-cr.left),"marker column occupies a dedicated left column beside the full tree viewport");
            check(!SendMessageW(captured_tree,TVM_GETIMAGELIST,TVSIL_NORMAL,0),"titles no longer reserve hierarchy-dependent icon spaces");
            caret_at_line(3);
            check(highlighted(levels[2]) && !highlighted(levels[0]),"deep heading marker renders at the same column center as root headings");
            SendMessageW(captured_tree,WM_HSCROLL,MAKEWPARAM(SB_THUMBPOSITION,35),0);
            check(highlighted(levels[2]),"horizontal tree scrolling leaves marker in fixed left column");
            SendMessageW(captured_tree,WM_HSCROLL,MAKEWPARAM(SB_THUMBPOSITION,0),0);
        }
        caret_at_line(3);
        check(highlighted(levels[2]) && item_colors(levels[0],light[0],RGB(255,255,255)),
            "moving the caret highlights the current deeper item");
        caret_at_line(0);
        dark_editor = 1;
        event(NPPN_WORDSTYLESUPDATED, 0);
        check(TreeView_GetInsertMarkColor(captured_tree) != light_mark,
            "changing to a dark theme updates the outline drag insertion mark");
        for(depth=0;depth<6;++depth)
            check(item_colors(levels[depth],dark[depth],RGB(23,30,43)),
                "hierarchy colors follow the dark tree surface");
        SendMessageW(captured_tree,TVM_SELECTITEM,TVGN_DROPHILITE,(LPARAM)levels[1]);
        check(item_colors(levels[1],GetSysColor(COLOR_HIGHLIGHTTEXT),GetSysColor(COLOR_HIGHLIGHT)),
            "drag target keeps native selection colors instead of its hierarchy palette");
        SendMessageW(captured_tree,TVM_SELECTITEM,TVGN_DROPHILITE,0);
        dark_editor = 0;
        event(NPPN_WORDSTYLESUPDATED, 0);
        check(TreeView_GetInsertMarkColor(captured_tree) == light_mark,
            "switching back restores the light outline drag insertion mark");
        SendMessageW(captured_tree,TVM_SETBKCOLOR,0,saved);
    }
    {
        COLORREF saved; HTREEITEM special;
        source="x=1;\n/* # Final @ Table */\n/* ## Child @ */\n/* # Ordinary */\n";
        event(SCN_MODIFIED,SC_MOD_INSERTTEXT); commands[0].function(); caret_at_line(0);
        saved=(COLORREF)SendMessageW(captured_tree,TVM_SETBKCOLOR,0,RGB(255,255,255));
        special=root_at(0);
        check(label_is(special,L"Final Table") && label_is(child_of(special),L"Child"),"color markers are hidden from root and child labels without changing source titles");
        check(item_colors(special,RGB(255,255,255),RGB(200,40,40)),"at sign anywhere in a first-level title uses red background and white text");
        check(item_colors(root_at(1),RGB(33,48,71),RGB(255,255,255)),"ordinary first-level title uses the shared surface");
        check(item_colors(child_of(special),RGB(255,255,255),RGB(200,40,40)),"at sign in a deeper heading also uses red highlighting");
        caret_at_line(1); check(highlighted(special) && !legacy_blue_highlight(special) && item_colors(special,RGB(255,255,255),RGB(200,40,40)),"current at-sign heading retains red title background beside its current marker");
        caret_at_line(0);
        SendMessageW(captured_tree,TVM_SETBKCOLOR,0,RGB(30,30,30));
        check(item_colors(special,RGB(255,255,255),RGB(200,40,40)),"red at-sign title remains readable on a dark outline");
        source="x=1;\n/* # Final Table */\n/* ## Child @ */\n/* # Ordinary */\n";
        event(SCN_MODIFIED,SC_MOD_DELETETEXT); commands[0].function(); caret_at_line(0);
        check(root_at(0)==special && item_colors(special,RGB(224,232,245),RGB(30,30,30)),
            "removing at sign restores the panel theme without recreating the item");
        SendMessageW(captured_tree,TVM_SETBKCOLOR,0,saved);
    }
    {
        const struct { const char *source; const wchar_t *label; COLORREF color; } cases[] = {
            {"/* # One @ */", L"One", RGB(200,40,40)},
            {"/* ## Two @ @ */", L"Two", RGB(53,224,208)},
            {"/* ### Three @@@ */", L"Three", RGB(186,255,70)},
            {"/* #### Four @@@@ */", L"Four", RGB(255,112,189)},
            {"/* ##### @@@@@ Section */", L"Section", RGB(255,174,56)},
            {"/* ##### @@@@@@ Section */", L"Section", RGB(194,154,255)},
            {"/* ###### Many @@@@@@@ */", L"Many", RGB(194,154,255)}
        };
        size_t i;
        for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
            COLORREF ink = i == 0 ? RGB(255,255,255) : RGB(24,24,40);
            source = cases[i].source;
            event(SCN_MODIFIED, SC_MOD_INSERTTEXT);
            commands[0].function();
            caret_at_line(0);
            check(item_colors(root_at(0), ink, cases[i].color) && highlighted(root_at(0)),
                "marker count sets the title background and preserves the current-section dot");
            check(label_is(root_at(0), cases[i].label),
                "outline labels hide all markers, including separated and trailing ones");
        }
    }
    {
        const char *fixture="preamble;\r\n/* # Root 한글 */\r\na=1;\r\n/* ## Child */\r\nb=2;\r\n/* ### Grandchild */\r\nc=3;\r\n/* # Next */\r\nx=4;";
        int calls=copy_range_calls,edits=replacement_calls,groups=undo_groups;
        LRESULT caret,anchor,top;
        source=fixture;event(SCN_MODIFIED,SC_MOD_INSERTTEXT);commands[0].function();commands[2].function();
        caret=caret_positions[current_view];anchor=selection_anchor;top=top_document_line;
        SendMessageW(captured_tree,TVM_SELECTITEM,TVGN_CARET,(LPARAM)root_at(0));
        read_only=1;selection_count=2;rectangular=1;
        SendMessageW(captured_panel,WM_COMMAND,115,0);
        read_only=0;selection_count=1;rectangular=0;
        check(copy_range_calls==calls+1 && !strcmp(copied_code,"/* # Root 한글 */\r\na=1;\r\n/* ## Child */\r\nb=2;\r\n/* ### Grandchild */\r\nc=3;\r\n"),"copy root includes collapsed descendants and exact UTF8 CRLF bytes but excludes next root and preamble");
        SendMessageW(captured_tree,TVM_SELECTITEM,TVGN_CARET,(LPARAM)child_of(root_at(0)));
        SendMessageW(captured_panel,WM_COMMAND,115,0);
        check(!strcmp(copied_code,"/* ## Child */\r\nb=2;\r\n/* ### Grandchild */\r\nc=3;\r\n"),"copy subsection stops before the next higher level heading");
        SendMessageW(captured_tree,TVM_SELECTITEM,TVGN_CARET,(LPARAM)root_at(1));
        SendMessageW(captured_panel,WM_COMMAND,115,0);
        check(!strcmp(copied_code,"/* # Next */\r\nx=4;"),"copy last section includes all code to EOF without requiring final newline");
        check(caret==caret_positions[current_view] && anchor==selection_anchor && top==top_document_line && edits==replacement_calls && groups==undo_groups && !strcmp(source,fixture),"section copy preserves caret selection scroll source and undo history");
        calls=copy_range_calls;source="changed";
        SendMessageW(captured_panel,WM_COMMAND,115,0);
        check(copy_range_calls==calls,"copy refuses stale document snapshot without overwriting clipboard");
        source=fixture;event(SCN_MODIFIED,SC_MOD_INSERTTEXT);
        SendMessageW(captured_panel,WM_COMMAND,115,0);
        check(copy_range_calls==calls,"copy refuses pending outline refresh");
        commands[0].function();
    }
    {
        HWND limit=GetDlgItem(captured_panel,114);int level,edits=replacement_calls,groups=undo_groups;
        source="/* # Root */\n/* ## Two */\n/* ### Three */\n/* #### Four */\n/* ##### Five */\n/* ###### Six */\n/* # Sibling */\n/* ## Child */\n";
        event(SCN_MODIFIED,SC_MOD_INSERTTEXT);commands[0].function();
        check(limit && SendMessageW(limit,CB_GETCOUNT,0,0)==7,"level limit provides no limit and six heading levels");
        for(level=1;level<=6;++level) {
            HTREEITEM item;int depth,valid=1;
            SendMessageW(limit,CB_SETCURSEL,level,0);
            SendMessageW(captured_panel,WM_COMMAND,MAKEWPARAM(114,CBN_SELCHANGE),(LPARAM)limit);
            commands[1].function();item=root_at(0);
            for(depth=1;depth<=5;++depth) {if(!!(item_state(item)&TVIS_EXPANDED)!=(depth<level))valid=0;item=child_of(item);}
            check(valid,"expand all respects selected level and collapses all deeper branches");
        }
        SendMessageW(limit,CB_SETCURSEL,2,0);SendMessageW(captured_panel,WM_COMMAND,MAKEWPARAM(114,CBN_SELCHANGE),(LPARAM)limit);
        check(GetPrivateProfileIntW(L"Outline",L"ExpandLimitLevel",0,settings_file)==2,"level limit is persisted in plugin preferences");
        commands[1].function();caret_at_line(1);SendMessageW(captured_panel,WM_COMMAND,112,0);
        check((item_state(child_of(root_at(0)))&TVIS_EXPANDED)!=0,"explicit current section expansion bypasses level limit");
        SendMessageW(limit,CB_SETCURSEL,0,0);SendMessageW(captured_panel,WM_COMMAND,MAKEWPARAM(114,CBN_SELCHANGE),(LPARAM)limit);commands[1].function();
        check((item_state(child_of(root_at(0)))&TVIS_EXPANDED)!=0,"no limit restores full expansion");
        check(edits==replacement_calls && groups==undo_groups,"level settings and expansion never modify source or undo history");
    }
    {
        const char *fixture="/* # Excluded */\n/* ## Child */\n/* ### Grandchild */\n/* # Normal */\n/* ## Other */\n";
        int edits=replacement_calls,groups=undo_groups;LRESULT original_buffer=buffer_id;
        source=fixture;event(SCN_MODIFIED,SC_MOD_INSERTTEXT);commands[0].function();
        SendMessageW(captured_tree,TVM_SELECTITEM,TVGN_CARET,(LPARAM)root_at(0));
        read_only=1;SendMessageW(captured_panel,WM_COMMAND,113,0);read_only=0;
        commands[1].function();
        check(!(item_state(root_at(0))&TVIS_EXPANDED) && (item_state(root_at(1))&TVIS_EXPANDED),"expand all leaves excluded root collapsed and expands other roots even for read only documents");
        caret_at_line(0);SendMessageW(captured_panel,WM_COMMAND,112,0);
        check((item_state(root_at(0))&TVIS_EXPANDED) && (item_state(child_of(root_at(0)))&TVIS_EXPANDED),"explicit current section expansion overrides expand all exclusion");
        commands[1].function();
        check(!(item_state(root_at(0))&TVIS_EXPANDED),"subsequent expand all collapses manually opened excluded root again");
        buffer_id=98765;event(NPPN_BUFFERACTIVATED,0);commands[1].function();
        check((item_state(root_at(0))&TVIS_EXPANDED),"exclusions are isolated by document buffer");
        buffer_id=original_buffer;event(NPPN_BUFFERACTIVATED,0);commands[1].function();
        check(!(item_state(root_at(0))&TVIS_EXPANDED),"exclusion survives switching away and back");
        SendMessageW(captured_tree,TVM_SELECTITEM,TVGN_CARET,(LPARAM)root_at(0));
        SendMessageW(captured_panel,WM_COMMAND,113,0);commands[1].function();
        check((item_state(root_at(0))&TVIS_EXPANDED),"unchecking exclusion restores expand all behavior");
        SendMessageW(captured_tree,TVM_SELECTITEM,TVGN_CARET,(LPARAM)child_of(root_at(0)));
        SendMessageW(captured_panel,WM_COMMAND,113,0);commands[1].function();
        check((item_state(root_at(0))&TVIS_EXPANDED) && !(item_state(child_of(root_at(0)))&TVIS_EXPANDED),"nested section can be excluded without collapsing its parent");
        SendMessageW(captured_tree,TVM_SELECTITEM,TVGN_CARET,(LPARAM)child_of(root_at(0)));
        SendMessageW(captured_panel,WM_COMMAND,113,0);
        check(edits==replacement_calls && groups==undo_groups,"exclusion preferences never edit source or create undo actions");
    }
    {
        NMTVDISPINFOW info={0};
        editing_enabled=1;source=edit_text;strcpy(edit_text,"/* # Original @ @ */\nx=1;\n");
        event(SCN_MODIFIED,SC_MOD_INSERTTEXT);commands[0].function();
        info.hdr.hwndFrom=captured_tree;info.hdr.code=TVN_BEGINLABELEDITW;info.item.lParam=0;
        SendMessageW(captured_panel,WM_NOTIFY,100,(LPARAM)&info);
        info.hdr.code=TVN_ENDLABELEDITW;info.item.pszText=L"Renamed";
        SendMessageW(captured_panel,WM_NOTIFY,100,(LPARAM)&info);commands[0].function();
        check(strstr(edit_text,"/* # Renamed @@ */") && label_is(root_at(0),L"Renamed"),"renaming a clean display label preserves the original color marker count in source");
        editing_enabled=0;
    }
    {
        RECT from,to; int n,reads; HTREEITEM a,b;
        source="/* # A */\n/* ## Child */\nx=1;\n/* # B */\ny=2;\n";
        event(SCN_MODIFIED,SC_MOD_INSERTTEXT); commands[0].function();
        a=root_at(0); b=root_at(1);
        check(item_rectangle(a,&from) && item_rectangle(b,&to),"drag performance fixture has visible endpoints");
        drag_probe_previous=(WNDPROC)SetWindowLongPtrW(captured_tree,GWLP_WNDPROC,(LONG_PTR)drag_probe);
        SendMessageW(captured_tree,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(from.left+2,from.top+2));
        drag_insert_marks=drag_highlights=0; reads=full_buffer_reads;
        for(n=0;n<300;++n) SendMessageW(captured_tree,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(to.left+2,to.bottom-2));
        printf("PERF drag_hover_300: insert_marks=%d drop_highlights=%d document_reads=%d\n",
            drag_insert_marks,drag_highlights,full_buffer_reads-reads);
        check(drag_insert_marks<=1 && drag_highlights<=1 && full_buffer_reads==reads,
            "repeated drag movement over one target avoids redundant marks and document reads");
        for(n=0;n<10;++n) SendMessageW(captured_panel,WM_TIMER,42,0);
        check(full_buffer_reads==reads,"periodic assist work does not read the document while dragging");
        SendMessageW(captured_tree,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(-10,-10));
        check(drag_insert_marks==2 && drag_highlights==0,"leaving the target clears its insertion mark exactly once");
        for(n=0;n<50;++n) SendMessageW(captured_tree,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(-10,-10));
        check(drag_insert_marks==2 && drag_highlights==0,"repeated outside movement does not redraw empty drop feedback");
        SendMessageW(captured_tree,WM_KEYDOWN,VK_ESCAPE,0);
        SetWindowLongPtrW(captured_tree,GWLP_WNDPROC,(LONG_PTR)drag_probe_previous);
    }
    {
        BYTE keys[256]={0}; int n,reads;
        source="/* # Final tab */\nx=1;\n";
        keys[VK_CONTROL]=0x80; SetKeyboardState(keys); reads=full_buffer_reads;
        for(n=0;n<30;++n) {
            ++buffer_id; event(NPPN_BUFFERACTIVATED,0);
            SendMessageW(captured_panel,WM_TIMER,1,0);
        }
        Sleep(220); SendMessageW(captured_panel,WM_TIMER,1,0);
        printf("PERF ctrl_tab_30: document_reads_while_held=%d\n",full_buffer_reads-reads);
        check(full_buffer_reads==reads,"Ctrl held across rapid tab activations defers all outline document reads");
        keys[VK_CONTROL]=0; SetKeyboardState(keys);
        /* The test host is intentionally invisible, so automatic outline
           timers skip painting. Exercise final refresh explicitly here. */
        commands[0].function();
        check(full_buffer_reads==reads+1 && label_is(root_at(0),L"Final tab"),
            "final tab refresh displays the correct document after Ctrl release");
        ++buffer_id; event(NPPN_BUFFERACTIVATED,0); reads=full_buffer_reads;
        SendMessageW(captured_panel,WM_TIMER,1,0);
        check(full_buffer_reads==reads,"queued timer cannot bypass a recent tab activation");
        commands[0].function();
        check(full_buffer_reads==reads+1,"explicit outline refresh remains immediately available after switching tabs");
    }
    {
        const char *original="/* ### SF 36 */\n/* #### PP Set */\n/* #### FA Set */";
        const char *minimum="/* # SF 36 */\n/* ## PP Set */\n/* ## FA Set */";
        int groups,edits;
        editing_enabled=1; source=edit_text; strcpy(edit_text,original);
        selection_anchor=0; caret_positions[current_view]=(LRESULT)strlen(edit_text); groups=undo_groups;
        SendMessageW(host,WM_COMMAND,50017,0);
        check(!strcmp(edit_text,"/* #### SF 36 */\n/* ##### PP Set */\n/* ##### FA Set */") &&
            selection_anchor==0 && caret_positions[current_view]==(LRESULT)strlen(edit_text),
            "increase command shifts all selected headings and keeps the full selection");
        check(undo_groups==groups+1 && !strcmp(undo_text,original),"hierarchy shift is one undo group with exact original bytes");
        SendMessageW(host,WM_COMMAND,50018,0); SendMessageW(host,WM_COMMAND,50018,0); SendMessageW(host,WM_COMMAND,50018,0);
        check(!strcmp(edit_text,minimum),"repeated decrease reaches levels one two two without changing relative hierarchy");
        edits=replacement_calls; groups=undo_groups; SendMessageW(host,WM_COMMAND,50018,0);
        check(!strcmp(edit_text,minimum) && replacement_calls==edits && undo_groups==groups,
            "minimum depth refuses the entire next decrease without adding undo history");
        selection_anchor=(LRESULT)strlen(edit_text); caret_positions[current_view]=0; commands[17].function();
        check(selection_anchor==(LRESULT)strlen(edit_text) && caret_positions[current_view]==0,
            "reverse selection remains reversed after a hierarchy shift");
        strcpy(edit_text,"/* ### First */\n/* # Untouched */"); selection_anchor=7; caret_positions[current_view]=16;
        commands[18].function();
        check(!strcmp(edit_text,"/* ## First */\n/* # Untouched */"),
            "partial first-line selection expands to that line while an endpoint at the next start excludes the next heading");
        edits=replacement_calls; read_only=1; commands[17].function(); read_only=0;
        selection_count=2; commands[17].function(); selection_count=1;
        rectangular=1; commands[17].function(); rectangular=0;
        selection_anchor=caret_positions[current_view]; commands[17].function();
        check(replacement_calls==edits,"read-only multiple rectangular and empty selections do not change heading levels");
        editing_enabled=0;
    }
    check(change_combo(SECTION_MIN_ID, 5) && change_combo(SUBSECTION_MIN_ID, 6),
        "prepare custom thresholds for a genuine DLL reload");
    old_panel = captured_panel;
    SendDlgItemMessageW(captured_panel,114,CB_SETCURSEL,3,0);
    SendMessageW(captured_panel,WM_COMMAND,MAKEWPARAM(114,CBN_SELCHANGE),(LPARAM)GetDlgItem(captured_panel,114));
    event(NPPN_SHUTDOWN, 0);
    check(GetMenuItemCount(view_menu) == 1 && GetMenuItemID(view_menu, 0) == 44084,
        "shutdown removes only the plugin View menu");
    check(GetMenuItemCount(file_menu) == 2 && GetMenuItemID(file_menu, 0) == 41001 && GetMenuItemID(file_menu, 1) == 41002,
        "shutdown removes only the plugin File entry and preserves native commands");
    check(!IsWindow(old_panel) && !modeless_registered, "shutdown unregisters and destroys panel");
    check(!IsWindow(shortcuts_window), "shutdown destroys the shortcuts window before DLL unloading");
    check(!IsWindow(settings_window) && !IsWindow(advanced_window),
        "shutdown destroys settings and advanced windows before DLL unloading");
    commands[0].function();
    check(registrations == 1 && !IsWindow(old_panel), "post-shutdown callback cannot recreate panel");
    pump_messages(); /* Let Windows release the removed thread hook before DLL reload. */
    FreeLibrary(plugin);
    captured_panel = NULL; captured_tree = NULL; commands = NULL; notify_plugin = NULL;
    settings_window = advanced_window = NULL;
    plugin = LoadLibraryA(argc > 1 ? argv[1] : "dist\\SASOutline.dll");
    check(plugin != NULL, "reload the plugin DLL after clean shutdown");
    if (!plugin) return 2;
    set_info = (SetInfoFn)GetProcAddress(plugin, "setInfo");
    get_functions = (GetFuncsFn)GetProcAddress(plugin, "getFuncsArray");
    notify_plugin = (NotifyFn)GetProcAddress(plugin, "beNotified");
    if (!set_info || !get_functions || !notify_plugin) return 2;
    set_info(data); commands = get_functions(&command_count);
    for (i = 0; i < command_count; ++i) commands[i].command_id = 50000 + i;
    source = configurable_fixture;
    event(NPPN_READY, 0);
    check(GetMenuItemCount(file_menu) == 3 && GetMenuItemID(file_menu, 1) == (UINT)commands[21].command_id,
        "File entry returns exactly once after a genuine DLL reload");
    check(SendDlgItemMessageW(captured_panel,114,CB_GETCURSEL,0,0)==3,"level limit survives a genuine DLL unload and reload");
    check(combo_value(FONT_SIZE_ID) == 18 && combo_value(SECTION_MIN_ID) == 5 &&
        combo_value(SUBSECTION_MIN_ID) == 6 && font_height() < default_height,
        "font and both threshold preferences survive unloading and reloading the DLL");
    check(SendMessageW(captured_tree, TVM_GETCOUNT, 0, 0) == 2 &&
        label_is(root_at(0), L"Long section") && label_is(child_of(root_at(0)), L"Six stars"),
        "first outline after reload uses persisted threshold settings");
    event(NPPN_SHUTDOWN, 0);
    check(!IsWindow(captured_panel) && !modeless_registered && source_write_attempts == 0,
        "reloaded plugin shuts down cleanly without source modifications");
unload_plugin:
    pump_messages(); /* Let Windows release the removed thread hook before DLL reload. */
    FreeLibrary(plugin);
    DestroyWindow(host);
    UnregisterClassW(window_class.lpszClassName, executable);
    printf("\nNative host checks: %d passed, %d failed (%d total).\n",
        checks - failures, failures, checks);
    return failures ? 1 : 0;
}
