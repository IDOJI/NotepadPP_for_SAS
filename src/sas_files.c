/* Local file navigation for the SAS outline. No SAS source is copied or executed. */
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>
#include "sas_files.h"
#include "sas_scroll.h"

#define PIN_LIMIT 10
#define PIN_PATH_CAP 4096
#define PIN_HEX_CAP (PIN_PATH_CAP * 4)
#define LIST_SUBCLASS 9
#define PIN_STATUS_TIMER (WM_APP + 49)
#define PIN_STATUS_READY (WM_APP + 50)
#define PIN_STATUS_INTERVAL_MS 3000
#define PIN_EDIT 1
#define PIN_REMOVE 2
#define FILE_PATH 3
#define PIN_ERROR 181
#ifndef SORT_DIGITSASNUMBERS
#define SORT_DIGITSASNUMBERS 0x00000008
#endif

typedef struct { LRESULT buffer; int view; } DocRef;
typedef int (WINAPI *CompareLocaleStrings)(LPCWSTR, DWORD, LPCWSTR, int, LPCWSTR, int, LPNLSVERSIONINFO, LPVOID, LPARAM);
typedef struct {
    LONG references, ready;
    HWND list;
    HMODULE plugin;
    wchar_t paths[PIN_LIMIT][PIN_PATH_CAP];
    int unavailable[PIN_LIMIT];
} PinCheck;
static NppData npp;
static HINSTANCE module;
static HWND owner, header, add, pins, open_header, documents;
static HFONT ui_font;
static const wchar_t *settings_path;
static wchar_t pin_paths[PIN_LIMIT][PIN_PATH_CAP];
static int pin_unavailable[PIN_LIMIT];
static PinCheck *pin_check;
static DocRef *open_docs;
static int open_count, pin_count, open_expanded = 1, pins_expanded = 1;
static UINT pin_scroll_units = 1;
static CompareLocaleStrings compare_locale_strings;
static int edit_slot;
static struct {
    DocRef doc;
    POINT origin;
    int dragging, eligible, over_target;
} pin_drag;

static const wchar_t *base_name(const wchar_t *path) {
    const wchar_t *p = wcsrchr(path, L'\\');
    return p ? p + 1 : path;
}

static void pin_key(int slot, wchar_t *key) { wsprintfW(key, L"File%d", slot + 1); }

static int hex_value(wchar_t c) {
    if (c >= L'0' && c <= L'9') return c - L'0';
    if (c >= L'A' && c <= L'F') return c - L'A' + 10;
    return -1;
}

/* Profile APIs may use the system ANSI code page for an existing INI.
   A UTF-16 hex value preserves every path even on a different Windows locale. */
static void load_pin(int slot) {
    wchar_t key[16], encoded[PIN_HEX_CAP];
    DWORD n, i;
    pin_key(slot, key);
    n = GetPrivateProfileStringW(L"PinnedFiles", key, L"", encoded, PIN_HEX_CAP, settings_path);
    if (!n || n % 4 || n == PIN_HEX_CAP - 1) return;
    for (i = 0; i < n; i += 4) {
        int value = 0, j;
        for (j = 0; j < 4; ++j) {
            int digit = hex_value(encoded[i + j]);
            if (digit < 0) { pin_paths[slot][0] = 0; return; }
            value = value * 16 + digit;
        }
        if (!value) { pin_paths[slot][0] = 0; return; }
        pin_paths[slot][i / 4] = (wchar_t)value;
    }
    pin_paths[slot][n / 4] = 0;
}

static int save_pin(int slot, const wchar_t *path) {
    static const wchar_t digits[] = L"0123456789ABCDEF";
    wchar_t key[16], encoded[PIN_HEX_CAP];
    size_t i, n = wcslen(path);
    if (!settings_path || !settings_path[0] || n >= PIN_PATH_CAP) return 0;
    for (i = 0; i < n; ++i) {
        unsigned v = (unsigned)path[i];
        encoded[i*4] = digits[(v >> 12) & 15];
        encoded[i*4+1] = digits[(v >> 8) & 15];
        encoded[i*4+2] = digits[(v >> 4) & 15];
        encoded[i*4+3] = digits[v & 15];
    }
    encoded[n*4] = 0;
    pin_key(slot, key);
    if (!WritePrivateProfileStringW(L"PinnedFiles", key, encoded, settings_path)) return 0;
    lstrcpyW(pin_paths[slot], path);
    pin_unavailable[slot] = 0;
    return 1;
}

static int file_available(const wchar_t *path) {
    DWORD attr = GetFileAttributesW(path);
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

static int update_pin_status(int slot) {
    int unavailable = pin_paths[slot][0] && !file_available(pin_paths[slot]);
    if (unavailable == pin_unavailable[slot]) return 0;
    pin_unavailable[slot] = unavailable;
    return 1;
}

static void release_pin_check(PinCheck *check) {
    if (InterlockedDecrement(&check->references) == 0) free(check);
}

static DWORD WINAPI check_pinned_paths(void *arg) {
    PinCheck *check = arg;
    HMODULE plugin = check->plugin;
    int slot;
    for (slot = 0; slot < PIN_LIMIT; ++slot)
        check->unavailable[slot] = check->paths[slot][0] && !file_available(check->paths[slot]);
    InterlockedExchange(&check->ready, 1);
    PostMessageW(check->list, PIN_STATUS_READY, 0, 0);
    release_pin_check(check);
    FreeLibraryAndExitThread(plugin, 0);
    return 0;
}

static void refresh_pin_status(void) {
    HANDLE thread;
    PinCheck *check;
    if (pin_check || !pin_count) return;
    check = calloc(1, sizeof(*check));
    if (!check) return;
    /* A disconnected drive can block the probe past panel shutdown. */
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCWSTR)module, &check->plugin)) {
        free(check);
        return;
    }
    check->references = 2;
    check->list = pins;
    memcpy(check->paths, pin_paths, sizeof(check->paths));
    thread = CreateThread(NULL, 0, check_pinned_paths, check, 0, NULL);
    if (!thread) {
        FreeLibrary(check->plugin);
        free(check);
        return;
    }
    pin_check = check;
    CloseHandle(thread);
}

static void apply_pin_status(void) {
    PinCheck *check = pin_check;
    int slot, changed = 0;
    if (!check || !InterlockedCompareExchange(&check->ready, 0, 0)) return;
    for (slot = 0; slot < PIN_LIMIT; ++slot) {
        if (pin_unavailable[slot] != check->unavailable[slot] &&
            !wcscmp(check->paths[slot], pin_paths[slot])) {
            pin_unavailable[slot] = check->unavailable[slot];
            changed = 1;
        }
    }
    pin_check = NULL;
    release_pin_check(check);
    if (changed) InvalidateRect(pins, NULL, FALSE);
}

static const wchar_t *validate_path(wchar_t *input, wchar_t *path, int slot) {
    size_t n;
    DWORD length;
    int i;
    while (iswspace(*input)) ++input;
    n = wcslen(input);
    while (n && iswspace(input[n-1])) input[--n] = 0;
    if (n >= 2 && input[0] == L'"' && input[n-1] == L'"') {
        input[n-1] = 0; ++input; n -= 2;
    }
    if (n < 4 || !((input[0] >= L'A' && input[0] <= L'Z') || (input[0] >= L'a' && input[0] <= L'z')) ||
        input[1] != L':' || (input[2] != L'\\' && input[2] != L'/'))
        return L"Enter a full Windows drive path, such as C:\\Programs\\setup.sas.";
    length = GetFullPathNameW(input, PIN_PATH_CAP, path, NULL);
    if (!length || length >= PIN_PATH_CAP) return L"The file path is too long or invalid.";
    if (length < 5 || lstrcmpiW(path + length - 4, L".sas"))
        return L"Choose an existing .sas file.";
    if (!file_available(path))
        return L"The SAS file could not be found. Check the path.";
    for (i = 0; i < PIN_LIMIT; ++i)
        if (i != slot && pin_paths[i][0] && !lstrcmpiW(pin_paths[i], path))
            return L"This SAS file is already pinned.";
    return NULL;
}

static int free_pin_slot(void) {
    int i;
    for (i = 0; i < PIN_LIMIT; ++i) if (!pin_paths[i][0]) return i;
    return -1;
}

static void set_extent(HWND list) {
    HDC dc = GetDC(list);
    int i, count = (int)SendMessageW(list, LB_GETCOUNT, 0, 0), widest = 0;
    HGDIOBJ old;
    if (!dc) return;
    old = SelectObject(dc, ui_font ? ui_font : GetStockObject(DEFAULT_GUI_FONT));
    if (list == pins) {
        TEXTMETRICW metrics;
        if (GetTextMetricsW(dc, &metrics)) {
            SendMessageW(list, LB_SETITEMHEIGHT, 0, metrics.tmHeight);
            /* A single-column list box scrolls one pixel per line command. */
            if (metrics.tmAveCharWidth > 0) pin_scroll_units = (UINT)metrics.tmAveCharWidth;
        }
    }
    for (i = 0; i < count; ++i) {
        int n = (int)SendMessageW(list, LB_GETTEXTLEN, i, 0);
        wchar_t *text;
        SIZE size;
        if (n < 0 || !(text = malloc(((size_t)n + 1) * sizeof(*text)))) continue;
        SendMessageW(list, LB_GETTEXT, i, (LPARAM)text);
        if (GetTextExtentPoint32W(dc, text, n, &size) && size.cx > widest) widest = size.cx;
        free(text);
    }
    SelectObject(dc, old);
    ReleaseDC(list, dc);
    SendMessageW(list, LB_SETHORIZONTALEXTENT, widest + 12, 0);
}

static int add_path_row(HWND list, const wchar_t *path, const wchar_t *prefix, LPARAM data) {
    const wchar_t *base = base_name(path);
    size_t n = wcslen(path) + wcslen(base) + wcslen(prefix) + 8;
    wchar_t *label = malloc(n * sizeof(*label));
    int index;
    if (!label) return -1;
    lstrcpyW(label, prefix);
    lstrcatW(label, base);
    if (base != path) { lstrcatW(label, L"  —  "); lstrcatW(label, path); }
    index = (int)SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)label);
    if (index >= 0) SendMessageW(list, LB_SETITEMDATA, index, data);
    free(label);
    return index;
}

static int list_data(HWND list, int row) {
    if (row < 0 || row >= SendMessageW(list, LB_GETCOUNT, 0, 0)) return -1;
    return (int)SendMessageW(list, LB_GETITEMDATA, row, 0);
}

static int compare_pin_names(const void *left, const void *right) {
    const wchar_t *a = pin_paths[*(const int *)left], *b = pin_paths[*(const int *)right];
    int order = compare_locale_strings ? compare_locale_strings(NULL, NORM_IGNORECASE | SORT_DIGITSASNUMBERS,
        base_name(a), -1, base_name(b), -1, NULL, NULL, 0) : 0;
    if (order && order != CSTR_EQUAL) return order - CSTR_EQUAL;
    if (!order) {
        order = lstrcmpiW(base_name(a), base_name(b));
        if (order) return order;
    }
    order = lstrcmpiW(a, b);
    return order ? order : wcscmp(a, b);
}

static void refresh_pins(void) {
    int slots[PIN_LIMIT], selected_row = -1;
    int selected_slot = list_data(pins, (int)SendMessageW(pins, LB_GETCURSEL, 0, 0));
    wchar_t label[64];
    pin_count = 0;
    /* Sort visible rows without changing the saved slots used by actions and status checks. */
    for (int slot = 0; slot < PIN_LIMIT; ++slot)
        if (pin_paths[slot][0]) slots[pin_count++] = slot;
    qsort(slots, pin_count, sizeof(slots[0]), compare_pin_names);
    SendMessageW(pins, WM_SETREDRAW, FALSE, 0);
    SendMessageW(pins, LB_RESETCONTENT, 0, 0);
    for (int i = 0; i < pin_count; ++i) {
        int slot = slots[i];
        int row = add_path_row(pins, pin_paths[slot], L"", slot);
        if (slot == selected_slot) selected_row = row;
    }
    refresh_pin_status();
    set_extent(pins);
    if (selected_row >= 0) SendMessageW(pins, LB_SETCURSEL, selected_row, 0);
    SendMessageW(pins, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(pins, NULL, TRUE);
    wsprintfW(label, L"Pinned SAS files (%d/%d) %s", pin_count, PIN_LIMIT, pins_expanded ? L"▾" : L"▸");
    SetWindowTextW(header, label);
    EnableWindow(add, pin_count < PIN_LIMIT);
}

static wchar_t *buffer_path(LRESULT buffer) {
    LRESULT n;
    wchar_t *path;
    if (!buffer) return NULL;
    n = SendMessageW(npp.npp, NPPM_GETFULLPATHFROMBUFFERID, (WPARAM)buffer, 0);
    if (n < 1 || n > 32767) return NULL;
    path = calloc((size_t)n + 1, sizeof(*path));
    if (!path) return NULL;
    if (SendMessageW(npp.npp, NPPM_GETFULLPATHFROMBUFFERID, (WPARAM)buffer, (LPARAM)path) != n) {
        free(path); return NULL;
    }
    return path;
}

void sas_files_refresh(void) {
    int count[2], v, i, total, selected = -1, active_view;
    LRESULT active;
    wchar_t title[64];
    if (!owner) return;
    active = SendMessageW(npp.npp, NPPM_GETCURRENTBUFFERID, 0, 0);
    active_view = (int)SendMessageW(npp.npp, NPPM_GETCURRENTVIEW, 0, 0);
    for (v = 0; v < 2; ++v) {
        LRESULT n = SendMessageW(npp.npp, NPPM_GETNBOPENFILES, 0, v + 1);
        count[v] = n > 0 && n <= 10000 && SendMessageW(npp.npp, NPPM_GETCURRENTDOCINDEX, 0, v) >= 0 ? (int)n : 0;
    }
    total = count[0] + count[1];
    free(open_docs); open_docs = NULL; open_count = 0;
    SendMessageW(documents, WM_SETREDRAW, FALSE, 0);
    SendMessageW(documents, LB_RESETCONTENT, 0, 0);
    if (total) open_docs = calloc((size_t)total, sizeof(*open_docs));
    for (v = 0; open_docs && v < 2; ++v) for (i = 0; i < count[v]; ++i) {
        LRESULT id = SendMessageW(npp.npp, NPPM_GETBUFFERIDFROMPOS, i, v);
        wchar_t *path = buffer_path(id);
        int current = id == active && v == active_view;
        const wchar_t *prefix = count[0] && count[1] ? (v ? (current ? L"▶ R  " : L"   R  ") : (current ? L"▶ L  " : L"   L  ")) :
            (current ? L"▶ " : L"   ");
        if (!path) continue;
        open_docs[open_count].buffer = id;
        open_docs[open_count].view = v;
        {
            int row = add_path_row(documents, path, prefix, open_count);
            if (row >= 0) { if (current) selected = row; ++open_count; }
        }
        free(path);
    }
    set_extent(documents);
    if (selected >= 0) SendMessageW(documents, LB_SETCURSEL, selected, 0);
    SendMessageW(documents, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(documents, NULL, TRUE);
    wsprintfW(title, L"Open files (%d) %s", open_count, open_expanded ? L"▾" : L"▸");
    SetWindowTextW(open_header, title);
}

static void activate_doc(DocRef doc) {
    LRESULT i, count = SendMessageW(npp.npp, NPPM_GETNBOPENFILES, 0, doc.view + 1);
    /* Re-resolve by identity: a tab may have moved since the list was drawn. */
    for (i = 0; i < count; ++i) if (SendMessageW(npp.npp, NPPM_GETBUFFERIDFROMPOS, i, doc.view) == doc.buffer) {
        SendMessageW(npp.npp, NPPM_ACTIVATEDOC, doc.view, i);
        return;
    }
    PostMessageW(owner, SA_FILES_REFRESH, 0, 0);
}

static void open_item(HWND list, int row) {
    int value = list_data(list, row);
    if (list == pins && value >= 0 && value < PIN_LIMIT && pin_paths[value][0]) {
        if (update_pin_status(value)) InvalidateRect(pins, NULL, FALSE);
        if (pin_unavailable[value])
            MessageBoxW(owner, L"This pinned file is unavailable. Right-click it to change its path or unpin it.", L"Pinned SAS file", MB_OK | MB_ICONWARNING);
        else if (!SendMessageW(npp.npp, NPPM_DOOPEN, 0, (LPARAM)pin_paths[value]))
            MessageBoxW(owner, L"Notepad++ could not open the pinned file.", L"Pinned SAS file", MB_OK | MB_ICONWARNING);
        return;
    }
    if (list == documents && value >= 0 && value < open_count) activate_doc(open_docs[value]);
}

static int row_at(HWND list, LPARAM point) {
    LRESULT hit = SendMessageW(list, LB_ITEMFROMPOINT, 0, point);
    RECT rect;
    POINT p = {(short)LOWORD(point), (short)HIWORD(point)};
    if (HIWORD(hit) || SendMessageW(list, LB_GETITEMRECT, LOWORD(hit), (LPARAM)&rect) == LB_ERR ||
        !PtInRect(&rect, p)) return -1;
    return LOWORD(hit);
}

static int pin_open_doc(DocRef doc, int commit) {
    int slot = free_pin_slot(), valid;
    wchar_t path[PIN_PATH_CAP], *input;
    if (slot < 0 || !(input = buffer_path(doc.buffer))) return 0;
    valid = validate_path(input, path, slot) == NULL;
    free(input);
    if (!valid || !commit) return valid;
    if (!save_pin(slot, path)) {
        MessageBoxW(owner, L"Could not save this shortcut in your local settings.",
            L"Pinned SAS file", MB_OK | MB_ICONWARNING);
        return 0;
    }
    pins_expanded = 1;
    refresh_pins();
    return 1;
}

int sas_files_drop_highlight(void) { return pin_drag.over_target; }

static void show_pin_drop_target(int over_target) {
    if (over_target == pin_drag.over_target) return;
    pin_drag.over_target = over_target;
    InvalidateRect(header, NULL, FALSE);
}

static void update_pin_drag(HWND hwnd, LPARAM lp) {
    POINT p = {(short)LOWORD(lp), (short)HIWORD(lp)};
    HWND target;
    if (!pin_drag.dragging) {
        if (abs(p.x - pin_drag.origin.x) < GetSystemMetrics(SM_CXDRAG) &&
            abs(p.y - pin_drag.origin.y) < GetSystemMetrics(SM_CYDRAG)) return;
        pin_drag.dragging = 1;
        pin_drag.eligible = pin_open_doc(pin_drag.doc, 0);
    }
    ClientToScreen(hwnd, &p);
    target = WindowFromPoint(p);
    show_pin_drop_target(pin_drag.eligible && (target == header || target == add || target == pins));
    SetCursor(LoadCursorW(NULL, pin_drag.over_target ? IDC_HAND : IDC_NO));
}

static void clear_pin_drag(int refresh) {
    if (!pin_drag.doc.buffer) return;
    if (pin_drag.dragging) SetCursor(LoadCursorW(NULL, IDC_ARROW));
    pin_drag.doc.buffer = 0;
    pin_drag.dragging = pin_drag.eligible = 0;
    show_pin_drop_target(0);
    if (GetCapture() == documents) ReleaseCapture();
    if (refresh) PostMessageW(owner, SA_FILES_REFRESH, 0, 0);
}

static LRESULT CALLBACK list_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR data) {
    (void)id;
    if (msg == WM_MOUSEWHEEL && data && sas_shift_wheel(hwnd, wp, (int *)data, pin_scroll_units)) return 0;
    if (hwnd == pins && msg == PIN_STATUS_READY) {
        apply_pin_status();
        return 0;
    }
    if (hwnd == pins && msg == WM_TIMER && wp == PIN_STATUS_TIMER) {
        if (IsWindowVisible(hwnd)) {
            apply_pin_status();
            refresh_pin_status();
        }
        return 0;
    }
    if (hwnd == documents) {
        if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONDBLCLK) {
            int row = row_at(hwnd, lp), value = list_data(hwnd, row);
            if (value >= 0 && value < open_count) {
                DocRef doc = open_docs[value];
                SetFocus(hwnd);
                SetCapture(hwnd);
                if (GetCapture() == hwnd) {
                    pin_drag.doc = doc;
                    pin_drag.origin.x = (short)LOWORD(lp);
                    pin_drag.origin.y = (short)HIWORD(lp);
                    SendMessageW(hwnd, LB_SETCURSEL, row, 0);
                    return 0;
                }
            }
        }
        if (pin_drag.doc.buffer) {
            if (msg == WM_MOUSEMOVE) { update_pin_drag(hwnd, lp); return 0; }
            if (msg == WM_LBUTTONUP) {
                DocRef doc = pin_drag.doc;
                int click, drop;
                update_pin_drag(hwnd, lp);
                click = !pin_drag.dragging && row_at(hwnd, lp) >= 0;
                drop = pin_drag.over_target;
                clear_pin_drag(!click);
                if (drop) pin_open_doc(doc, 1);
                else if (click) activate_doc(doc);
                return 0;
            }
            if (wp == VK_ESCAPE && msg == WM_GETDLGCODE) return DLGC_WANTALLKEYS;
            if (wp == VK_ESCAPE && msg == WM_KEYDOWN) { clear_pin_drag(1); return 0; }
            if (msg == WM_CANCELMODE || msg == WM_CAPTURECHANGED || msg == WM_KILLFOCUS)
                clear_pin_drag(1);
        }
    }
    if (msg == WM_KEYDOWN && wp == VK_RETURN) { open_item(hwnd, (int)SendMessageW(hwnd, LB_GETCURSEL, 0, 0)); return 0; }
    if (msg == WM_GETDLGCODE && wp == VK_RETURN) return DLGC_WANTALLKEYS;
    if (msg == WM_CHAR && wp == VK_RETURN) return 0;
    if (msg == WM_LBUTTONUP && hwnd == pins) {
        int row = row_at(hwnd, lp);
        LRESULT result = DefSubclassProc(hwnd, msg, wp, lp);
        if (row >= 0) open_item(hwnd, row);
        return result;
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

static HWND item(HWND dialog, const wchar_t *class_name, const wchar_t *caption, DWORD style,
                 int id, int x, int y, int w, int h) {
    RECT r = {x, y, x + w, y + h};
    HWND child;
    MapDialogRect(dialog, &r);
    child = CreateWindowExW(0, class_name, caption, WS_CHILD | WS_VISIBLE | style,
        r.left, r.top, r.right-r.left, r.bottom-r.top, dialog, (HMENU)(INT_PTR)id, module, NULL);
    SendMessageW(child, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
    return child;
}

static INT_PTR CALLBACK pin_dialog(HWND dialog, UINT msg, WPARAM wp, LPARAM lp) {
    (void)lp;
    if (msg == WM_INITDIALOG) {
        HWND edit;
        SetWindowTextW(dialog, L"Pin a SAS file");
        item(dialog, L"STATIC", L"Full path to an existing SAS file:", 0, 0, 8, 7, 304, 10);
        edit = item(dialog, L"EDIT", pin_paths[edit_slot], WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, SA_PIN_PATH, 8, 20, 304, 15);
        SendMessageW(edit, EM_SETLIMITTEXT, PIN_PATH_CAP-1, 0);
        item(dialog, L"STATIC", L"", 0, PIN_ERROR, 8, 39, 304, 23);
        item(dialog, L"BUTTON", L"Register", WS_TABSTOP | BS_DEFPUSHBUTTON, IDOK, 204, 68, 52, 16);
        item(dialog, L"BUTTON", L"Cancel", WS_TABSTOP, IDCANCEL, 260, 68, 52, 16);
        SendMessageW(edit, EM_SETSEL, 0, -1);
        SetFocus(edit);
        return FALSE;
    }
    if (msg == WM_COMMAND && LOWORD(wp) == IDOK) {
        wchar_t input[PIN_PATH_CAP], path[PIN_PATH_CAP];
        const wchar_t *error;
        GetDlgItemTextW(dialog, SA_PIN_PATH, input, PIN_PATH_CAP);
        error = validate_path(input, path, edit_slot);
        if (!error && !save_pin(edit_slot, path)) error = L"Could not save this shortcut in your local settings.";
        if (error) { SetDlgItemTextW(dialog, PIN_ERROR, error); SetFocus(GetDlgItem(dialog, SA_PIN_PATH)); return TRUE; }
        EndDialog(dialog, IDOK);
        return TRUE;
    }
    if (msg == WM_CLOSE || (msg == WM_COMMAND && LOWORD(wp) == IDCANCEL)) {
        EndDialog(dialog, IDCANCEL); return TRUE;
    }
    return FALSE;
}

static void edit_pin(int slot) {
    union { DLGTEMPLATE align; unsigned char bytes[64]; } storage = {0};
    DLGTEMPLATE *d = (DLGTEMPLATE *)storage.bytes;
    edit_slot = slot;
    d->style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | DS_CENTER;
    d->cx = 320; d->cy = 92;
    if (DialogBoxIndirectParamW(module, d, npp.npp, pin_dialog, 0) == IDOK) {
        pins_expanded = 1;
        refresh_pins();
        PostMessageW(owner, SA_FILES_REFRESH, 0, 0);
    }
}

static HWND control(const wchar_t *cls, const wchar_t *text, DWORD flags, int id) {
    HWND hwnd = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | flags,
        0, 0, 1, 1, owner, (HMENU)(INT_PTR)id, module, NULL);
    SendMessageW(hwnd, WM_SETFONT, (WPARAM)ui_font, TRUE);
    return hwnd;
}

void sas_files_create(NppData host, HINSTANCE instance, HWND parent, HFONT font, const wchar_t *settings) {
    static int pin_wheel_remainder;
    int i;
    npp = host; module = instance; owner = parent; ui_font = font; settings_path = settings;
    compare_locale_strings = (CompareLocaleStrings)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "CompareStringEx");
    header = control(L"BUTTON", L"Pinned SAS files", BS_OWNERDRAW, SA_PIN_HEADER);
    add = control(L"BUTTON", L"+", BS_OWNERDRAW, SA_PIN_ADD);
    pins = control(L"LISTBOX", L"", LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOINTEGRALHEIGHT |
        LBS_NOTIFY | WS_VSCROLL | WS_HSCROLL | WS_BORDER, SA_PIN_LIST);
    open_header = control(L"BUTTON", L"Open files", BS_OWNERDRAW, SA_OPEN_HEADER);
    documents = control(L"LISTBOX", L"", LBS_NOINTEGRALHEIGHT | LBS_NOTIFY | WS_VSCROLL | WS_HSCROLL | WS_BORDER, SA_OPEN_LIST);
    pin_wheel_remainder = 0;
    SetWindowSubclass(pins, list_proc, LIST_SUBCLASS, (DWORD_PTR)&pin_wheel_remainder);
    SetWindowSubclass(documents, list_proc, LIST_SUBCLASS, 0);
    SetTimer(pins, PIN_STATUS_TIMER, PIN_STATUS_INTERVAL_MS, NULL);
    for (i = 0; i < PIN_LIMIT; ++i) {
        pin_paths[i][0] = 0;
        pin_unavailable[i] = 0;
        if (settings && settings[0]) load_pin(i);
    }
    refresh_pins();
    sas_files_refresh();
}

int sas_files_draw_pin(const DRAWITEMSTRUCT *item, COLORREF foreground, COLORREF background, int dark) {
    RECT bounds;
    wchar_t label[2 * PIN_PATH_CAP + 8];
    int selected, missing, saved_dc;
    LRESULT length;
    if (item->CtlType != ODT_LISTBOX || item->CtlID != SA_PIN_LIST) return 0;
    bounds = item->rcItem;
    selected = item->itemID != (UINT)-1 && (item->itemState & ODS_SELECTED);
    missing = item->itemID != (UINT)-1 && item->itemData < PIN_LIMIT && pin_unavailable[item->itemData];
    if (missing) {
        if (dark) {
            background = selected ? RGB(156,43,52) : RGB(116,34,40);
            foreground = RGB(255,237,236);
        } else {
            background = selected ? RGB(247,158,161) : RGB(255,198,198);
            foreground = RGB(111,23,30);
        }
    } else if (selected) {
        background = GetSysColor(COLOR_HIGHLIGHT);
        foreground = GetSysColor(COLOR_HIGHLIGHTTEXT);
    }
    saved_dc = SaveDC(item->hDC);
    if (!saved_dc) return 1;
    SetBkColor(item->hDC, background);
    ExtTextOutW(item->hDC, 0, 0, ETO_OPAQUE, &bounds, NULL, 0, NULL);
    length = item->itemID == (UINT)-1 ? LB_ERR : SendMessageW(item->hwndItem, LB_GETTEXTLEN, item->itemID, 0);
    if (length >= 0 && (size_t)length < sizeof(label) / sizeof(label[0]) &&
        SendMessageW(item->hwndItem, LB_GETTEXT, item->itemID, (LPARAM)label) != LB_ERR) {
        SelectObject(item->hDC, ui_font ? ui_font : GetStockObject(DEFAULT_GUI_FONT));
        SetTextColor(item->hDC, foreground);
        SetBkMode(item->hDC, TRANSPARENT);
        bounds.left += 3;
        DrawTextW(item->hDC, label, -1, &bounds, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    }
    if ((item->itemState & ODS_FOCUS) && !(item->itemState & ODS_NOFOCUSRECT))
        DrawFocusRect(item->hDC, &item->rcItem);
    RestoreDC(item->hDC, saved_dc);
    return 1;
}

static int layout_list(HWND list, int n, int shown, int margin, int top, int width, int gap, int row, int budget) {
    int item_height = (int)SendMessageW(list, LB_GETITEMHEIGHT, 0, 0);
    int h;
    if (item_height <= 0 || item_height > row) item_height = row;
    h = n * item_height + row; /* allow the horizontal scrollbar without clipping the final row */
    if (h > budget) h = budget;
    if (shown && n && h >= item_height + 4) {
        MoveWindow(list, margin, top, width, h, TRUE);
        ShowWindow(list, SW_SHOW);
        return top + h + gap;
    }
    ShowWindow(list, SW_HIDE);
    return top;
}

int sas_files_layout(int width, int height, int margin, int gap, int row) {
    int content, add_width, top = margin, budget, pins_budget, docs_budget;
    if (!owner) return top;
    content = width > margin * 2 ? width - margin * 2 : 1;
    add_width = row < content/3 ? row : content/3;
    if (add_width < 1) add_width = 1;
    MoveWindow(header, margin, top, content > add_width + gap ? content-add_width-gap : 1, row, TRUE);
    MoveWindow(add, margin+content-add_width, top, add_width, row, TRUE);
    top += row + gap;
    /* Keep a substantial area for section navigation. Both file lists scroll
       when a narrow/short dock or many open documents would consume that space. */
    budget = height / 3;
    if (budget > row*9) budget = row*9;
    pins_budget = (pins_expanded && pin_count) ? budget*3/5 : 0;
    if (pins_budget > (pin_count+1)*row) pins_budget = (pin_count+1)*row;
    if (pins_expanded && pin_count && (!open_expanded || !open_count)) pins_budget = budget;
    docs_budget = budget - pins_budget;
    top = layout_list(pins, pin_count, pins_expanded, margin, top, content, gap, row, pins_budget);
    MoveWindow(open_header, margin, top, content, row, TRUE);
    top += row + gap;
    top = layout_list(documents, open_count, open_expanded, margin, top, content, gap, row, docs_budget);
    return top + gap;
}

int sas_files_command(WPARAM wp) {
    int id = LOWORD(wp);
    if (!owner || HIWORD(wp) != BN_CLICKED) return 0;
    if (id == SA_PIN_ADD) {
        int slot = free_pin_slot();
        if (slot >= 0) edit_pin(slot);
        return 1;
    }
    if (id == SA_PIN_HEADER) {
        pins_expanded = !pins_expanded; refresh_pins();
    } else if (id == SA_OPEN_HEADER) open_expanded = !open_expanded;
    else return 0;
    PostMessageW(owner, SA_FILES_REFRESH, 0, 0);
    return 1;
}

int sas_files_context(HWND control_hwnd, LPARAM lp) {
    POINT p;
    int row, value, choice;
    HMENU menu;
    if (!owner || !control_hwnd || (control_hwnd != pins && control_hwnd != documents)) return 0;
    if (lp == -1) {
        RECT r; row = (int)SendMessageW(control_hwnd, LB_GETCURSEL, 0, 0);
        GetWindowRect(control_hwnd, &r); p.x = r.left+8; p.y = r.top+8;
    } else {
        POINT client;
        p.x = (short)LOWORD(lp); p.y = (short)HIWORD(lp); client = p;
        ScreenToClient(control_hwnd, &client);
        row = row_at(control_hwnd, MAKELPARAM(client.x, client.y));
    }
    value = list_data(control_hwnd, row);
    if (value < 0) return 1;
    if (!(menu = CreatePopupMenu())) return 1;
    AppendMenuW(menu, MF_STRING, FILE_PATH, L"Show full path");
    if (control_hwnd == pins) {
        AppendMenuW(menu, MF_STRING, PIN_EDIT, L"Change path…");
        AppendMenuW(menu, MF_STRING, PIN_REMOVE, L"Unpin (keep file)");
    }
    choice = TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_NONOTIFY, p.x, p.y, owner, NULL);
    DestroyMenu(menu);
    if (control_hwnd == pins && value < PIN_LIMIT) {
        if (choice == PIN_EDIT) edit_pin(value);
        else if (choice == PIN_REMOVE) {
            if (save_pin(value, L"")) { refresh_pins(); PostMessageW(owner, SA_FILES_REFRESH, 0, 0); }
            else MessageBoxW(owner, L"Could not save this change.", L"Pinned SAS file", MB_OK | MB_ICONWARNING);
        } else if (choice == FILE_PATH) MessageBoxW(owner, pin_paths[value], L"Pinned SAS file", MB_OK);
    } else if (choice == FILE_PATH && value < open_count) {
        wchar_t *path = buffer_path(open_docs[value].buffer);
        if (path) { MessageBoxW(owner, path, L"Open file", MB_OK); free(path); }
    }
    return 1;
}

void sas_files_destroy(void) {
    clear_pin_drag(0);
    if (pins) KillTimer(pins, PIN_STATUS_TIMER);
    if (pin_check) {
        release_pin_check(pin_check);
        pin_check = NULL;
    }
    free(open_docs); open_docs = NULL; open_count = 0;
    owner = header = add = pins = open_header = documents = NULL;
}
