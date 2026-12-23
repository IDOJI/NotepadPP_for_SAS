/* SAS Outline for Notepad++. */
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "npp_api.h"
#include "sas_outline_parser.h"
#include "sas_assist.h"
#include "sas_scintilla.h"
#include "sas_shortcuts.h"
#include "sas_workspace.h"
#include "sas_files.h"
#include "sas_scroll.h"
#include "sas_templates.h"

#define REFRESH_TIMER 1
#define OUTLINE_IDLE_MS 750
#define TAB_IDLE_MS 180
#define TREE_ID 100
#define FONT_SIZE_ID 101
#define DEFAULT_OUTLINE_FONT_SIZE 15
#define DOCK_BUTTON_ID 104
#define RENAME_SECTION_ID 106
#define DELETE_SECTION_ID 107
#define SEARCH_ID 108
#define COLLAPSE_ID 109
#define EXPAND_ID 110
#define EXPAND_CURRENT_ID 112
#define EXCLUDE_EXPAND_ID 113
#define EXPAND_LIMIT_ID 114
#define COPY_SECTION_ID 115
#define COMPACT_MENU_ID 118
#define COMPACT_DEPTH_ID 119
#define COMPACT_MODE_FIRST 120
#define COMPACT_DEPTH_FIRST 130
#define COMPACT_FONT_FIRST 140
#define COMPACT_CHILDREN_ID 162
#define COMPACT_SETTINGS_ID 163
#define COMPACT_SHORTCUTS_ID 164
#define COMPACT_THEME_ID 165
#define COMPACT_TEMPLATE_ID 166
#define READ_ONLY_ID 167
#define OUTLINE_TAB_ID 168
#define MACRO_TAB_ID 169
#define TOGGLE_LOCK_ID 170
#define SYNC_READ_ONLY (WM_APP + 41)
#define INCREASE_SECTION_LEVEL_ID 116
#define DECREASE_SECTION_LEVEL_ID 117
#define SEARCH_TIMER 43
#define REVEAL_MESSAGE (WM_APP + 35)
static HHOOK reveal_hook;
static HWND search_box, collapse_button, expand_button, expand_current_button;
static HWND outline_tab, macro_tab;
static HWND expand_limit_combo, compact_button, depth_button, theme_button, template_button;
static HWND read_only_check;
static int read_only_checked;
static int compact, current_mode, has_notice;
static int panel_tab;
static int syncing_panel_search;
static wchar_t macro_filter[256];
static int expand_limit_level;
static WNDPROC original_search_proc;
static wchar_t section_filter[256];
static int *search_folds;
static int *pending_folds;
static size_t pending_fold_count;
static LRESULT pending_fold_buffer;
static int collapse_new_items;
/* Per-open-document preferences; never written into the SAS source. */
typedef struct ExpandExclusion {
    LRESULT buffer; char *title; int level; size_t occurrence;
    struct ExpandExclusion *next;
} ExpandExclusion;
static ExpandExclusion *expand_exclusions;
typedef struct OutlineLock {
    LRESULT buffer; char *title; int level; size_t occurrence; int expanded;
    struct OutlineLock *next;
} OutlineLock;
static OutlineLock *outline_locks;
static void clear_expand_exclusions(LRESULT buffer) {
    ExpandExclusion **link=&expand_exclusions;
    while(*link) {
        ExpandExclusion *p=*link;
        if(!buffer || p->buffer==buffer) { *link=p->next;free(p->title);free(p); }
        else link=&p->next;
    }
}
static void clear_outline_locks(LRESULT buffer) {
    OutlineLock **link=&outline_locks;
    while(*link) {
        OutlineLock *p=*link;
        if(!buffer || p->buffer==buffer) { *link=p->next;free(p->title);free(p); }
        else link=&p->next;
    }
}
static int renaming;
static size_t rename_index;
#define CLICK_JUMP_MESSAGE (WM_APP + 31)
#define DRAG_SCROLL_TIMER (WM_APP + 32)
#define MAX_TEXT_BYTES (64 * 1024 * 1024)
static HINSTANCE instance;
static NppData npp;
static HWND panel, tree, status_label;
static HWND font_label;
static HWND font_size_control;
static HWND dock_button;
static HFONT ui_font, outline_font;
static HWND marker_column;
static int marker_width=18;
static int tree_wheel_remainder;
static WNDPROC original_tree_proc;
static int font_size = DEFAULT_OUTLINE_FONT_SIZE;
static SASOutlineOptions parse_options = {4, 4};
static wchar_t settings_path[32768];
static int settings_loaded;
static SASOutline outline;
static HTREEITEM *items;
static HTREEITEM current_item;
static HWND parsed_view;
static LRESULT parsed_buffer;
static char *last_text;
static size_t last_length;
static UINT last_codepage;
static int rebuilding, dirty = 1, shutting_down;
static DWORD outline_last_edit;
static int outline_edit_pending;
static int tab_pending;
static DWORD tab_activated;
static int high_contrast;
static HBRUSH sidebar_brush, surface_brush, search_brush;
static HIMAGELIST lock_images;
static COLORREF sidebar_color, surface_color, text_color, edge_color, accent_color;
static COLORREF search_fill, search_text, search_cue_color;
static HWND active_view(void);

static void apply_outline_locks(void);
static int heading_expanded(size_t index);
static void toggle_outline_lock(size_t index);

static int dark_background(COLORREF color) {
    return GetRValue(color) * 299 + GetGValue(color) * 587 + GetBValue(color) * 114 < 128000;
}

static COLORREF mix_color(COLORREF base, COLORREF tone, int percent) {
    int rest = 100 - percent;
    return RGB((GetRValue(base) * rest + GetRValue(tone) * percent) / 100,
               (GetGValue(base) * rest + GetGValue(tone) * percent) / 100,
               (GetBValue(base) * rest + GetBValue(tone) * percent) / 100);
}

static double linear_channel(BYTE channel) {
    double value = channel / 255.0;
    double base;
    if (value <= 0.04045) return value / 12.92;
    /* Win64 TinyCC 0.9.27 needs the computed first argument in a local. */
    base = (value + 0.055) / 1.055;
    return pow(base, 2.4);
}

static double relative_luminance(COLORREF color) {
    return 0.2126 * linear_channel(GetRValue(color)) +
           0.7152 * linear_channel(GetGValue(color)) +
           0.0722 * linear_channel(GetBValue(color));
}

static COLORREF contrasting_color(COLORREF background, COLORREF preferred) {
    double bg = relative_luminance(background) + 0.05;
    double ink = relative_luminance(preferred) + 0.05;
    if (ink >= 4.5 * bg || bg >= 4.5 * ink) return preferred;
    return 1.05 / bg >= bg / 0.05 ? RGB(255,255,255) : RGB(0,0,0);
}

static HBITMAP make_lock_bitmap(int size, COLORREF ink, int locked, HDC dc) {
    HBITMAP bitmap=CreateCompatibleBitmap(dc,size,size);
    HGDIOBJ old_bitmap,old_pen,old_brush;
    HBRUSH mask_brush,body_brush;
    HPEN pen;
    RECT bounds={0,0,size,size};
    int unit=1,offset=(size-16)/2;
    if(offset<0) offset=0;
    if(!bitmap) return NULL;
    old_bitmap=SelectObject(dc,bitmap);
    mask_brush=CreateSolidBrush(RGB(255,0,255));
    body_brush=CreateSolidBrush(ink);
    pen=CreatePen(PS_SOLID,unit,ink);
    FillRect(dc,&bounds,mask_brush);
    SetBkMode(dc,TRANSPARENT);
    old_pen=SelectObject(dc,pen);
    old_brush=SelectObject(dc,GetStockObject(NULL_BRUSH));
    if(locked) RoundRect(dc,offset+3*unit,offset+1*unit,offset+13*unit,offset+11*unit,5*unit,5*unit);
    else {
        POINT shackle[]={{offset+4*unit,offset+9*unit},{offset+4*unit,offset+5*unit},{offset+5*unit,offset+3*unit},
            {offset+7*unit,offset+2*unit},{offset+9*unit,offset+2*unit},{offset+11*unit,offset+3*unit},
            {offset+12*unit,offset+5*unit},{offset+12*unit,offset+7*unit}};
        Polyline(dc,shackle,sizeof(shackle)/sizeof(shackle[0]));
    }
    SelectObject(dc,body_brush);
    Rectangle(dc,offset+3*unit,offset+7*unit,offset+13*unit,offset+15*unit);
    SelectObject(dc,old_brush);
    SelectObject(dc,old_pen);
    SelectObject(dc,old_bitmap);
    DeleteObject(mask_brush);DeleteObject(body_brush);DeleteObject(pen);
    return bitmap;
}

static void update_lock_images(void) {
    HIMAGELIST next,previous;
    HDC dc;
    HBITMAP unlocked,locked;
    int size=marker_width>20 ? 20 : marker_width-2;
    if(!tree) return;
    if(size<16) size=16;
    next=ImageList_Create(size,size,ILC_COLOR32|ILC_MASK,2,0);
    if(!next) return;
    dc=GetDC(tree);
    if(!dc) {ImageList_Destroy(next);return;}
    unlocked=make_lock_bitmap(size,high_contrast?GetSysColor(COLOR_BTNTEXT):text_color,0,dc);
    locked=make_lock_bitmap(size,high_contrast?GetSysColor(COLOR_HIGHLIGHT):accent_color,1,dc);
    ReleaseDC(tree,dc);
    if(!unlocked || !locked || ImageList_AddMasked(next,unlocked,RGB(255,0,255))<0 ||
        ImageList_AddMasked(next,locked,RGB(255,0,255))<0) {
        if(unlocked) DeleteObject(unlocked);if(locked) DeleteObject(locked);
        ImageList_Destroy(next);return;
    }
    DeleteObject(unlocked);DeleteObject(locked);
    previous=lock_images;lock_images=next;
    SendMessageW(tree,TVM_SETIMAGELIST,TVSIL_STATE,(LPARAM)lock_images);
    if(previous) ImageList_Destroy(previous);
}

static void apply_panel_colors(HWND hwnd) {
    HWND view = active_view();
    COLORREF surface = (COLORREF)SendMessageW(view, SCI_STYLEGETBACK, STYLE_DEFAULT, 0);
    COLORREF foreground = (COLORREF)SendMessageW(view, SCI_STYLEGETFORE, STYLE_DEFAULT, 0);
    COLORREF background = (COLORREF)SendMessageW(view, SCI_STYLEGETBACK, 33, 0);
    HIGHCONTRASTW contrast = {0};
    int previous_contrast = high_contrast;
    COLORREF accent, next_search_fill;
    HBRUSH next_sidebar, next_surface, next_search;
    contrast.cbSize = sizeof(contrast);
    high_contrast = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
        (contrast.dwFlags & HCF_HIGHCONTRASTON);
    if (high_contrast) {
        surface = GetSysColor(COLOR_WINDOW);
        foreground = GetSysColor(COLOR_WINDOWTEXT);
        background = GetSysColor(COLOR_BTNFACE);
    } else if (dark_background(foreground) == dark_background(surface)) {
        surface = RGB(251,252,254);
        foreground = RGB(33,48,71);
        background = RGB(240,244,249);
    } else if (dark_background(background) != dark_background(surface)) {
        background = mix_color(surface, foreground, 5);
    }
    if (sidebar_brush && surface == surface_color && background == sidebar_color &&
        foreground == text_color && high_contrast == previous_contrast) return;
    accent = dark_background(surface) ? RGB(151,188,255) : RGB(37,90,199);
    if (surface == RGB(33,27,49)) accent = RGB(255,194,170);
    next_search_fill = high_contrast ? surface : mix_color(surface, accent, dark_background(surface) ? 32 : 16);
    next_sidebar = CreateSolidBrush(background);
    next_surface = CreateSolidBrush(surface);
    next_search = CreateSolidBrush(next_search_fill);
    if (!next_sidebar || !next_surface || !next_search) {
        if (next_sidebar) DeleteObject(next_sidebar);
        if (next_surface) DeleteObject(next_surface);
        if (next_search) DeleteObject(next_search);
        high_contrast = previous_contrast;
        return;
    }
    if (sidebar_brush) DeleteObject(sidebar_brush);
    if (surface_brush) DeleteObject(surface_brush);
    if (search_brush) DeleteObject(search_brush);
    sidebar_brush = next_sidebar;
    surface_brush = next_surface;
    search_brush = next_search;
    sidebar_color = background;
    surface_color = surface;
    text_color = foreground;
    accent_color = accent;
    search_fill = next_search_fill;
    search_text = high_contrast ? foreground : contrasting_color(search_fill, foreground);
    search_cue_color = high_contrast ? foreground : contrasting_color(search_fill, accent);
    edge_color = mix_color(background, foreground, 19);
    SendMessageW(tree, TVM_SETBKCOLOR, 0, background);
    SendMessageW(tree, TVM_SETTEXTCOLOR, 0, foreground);
    SendMessageW(tree, TVM_SETLINECOLOR, 0,
        high_contrast ? GetSysColor(COLOR_BTNTEXT) : mix_color(background, foreground, 45));
    SendMessageW(tree, TVM_SETINSERTMARKCOLOR, 0,
        high_contrast ? GetSysColor(COLOR_BTNTEXT) : contrasting_color(background, accent_color));
    update_lock_images();
    RedrawWindow(hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

static void paint_panel_button(const DRAWITEMSTRUCT *item) {
    RECT bounds = item->rcItem;
    HDC dc = item->hDC;
    wchar_t caption[128];
    int accepting_drop = item->CtlID == SA_PIN_HEADER && sas_files_drop_highlight();
    int tab_selected = (item->CtlID == OUTLINE_TAB_ID && panel_tab == 0) ||
        (item->CtlID == MACRO_TAB_ID && panel_tab == 1);
    int pressed = (item->itemState & ODS_SELECTED) != 0 || accepting_drop || tab_selected;
    int focused = (item->itemState & ODS_FOCUS) != 0 || accepting_drop || tab_selected;
    int disabled = (item->itemState & ODS_DISABLED) != 0;
    COLORREF foreground = disabled ? mix_color(surface_color, text_color, 55) : text_color;
    HBRUSH brush;
    HPEN pen;
    HGDIOBJ old_brush, old_pen, old_font;
    if (sidebar_brush) FillRect(dc, &bounds, sidebar_brush);
    GetWindowTextW(item->hwndItem, caption, sizeof(caption) / sizeof(caption[0]));
    if (item->CtlID == COMPACT_MENU_ID) lstrcpyW(caption, L"⋯");
    else if (item->CtlID == COMPACT_DEPTH_ID && lstrlenW(caption) < 126) lstrcatW(caption, L" ▾");
    if (high_contrast) {
        DrawFrameControl(dc, &bounds, DFC_BUTTON, DFCS_BUTTONPUSH | (pressed ? DFCS_PUSHED : 0) | (disabled ? DFCS_INACTIVE : 0));
        foreground = GetSysColor(disabled ? COLOR_GRAYTEXT : COLOR_BTNTEXT);
    } else {
        COLORREF fill = pressed ? mix_color(surface_color, accent_color, 18) : surface_color;
        brush = CreateSolidBrush(fill);
        pen = CreatePen(PS_SOLID, 1, focused ? accent_color : edge_color);
        old_brush = SelectObject(dc, brush);
        old_pen = SelectObject(dc, pen);
        RoundRect(dc, bounds.left, bounds.top, bounds.right, bounds.bottom, 9, 9);
        SelectObject(dc, old_pen);
        SelectObject(dc, old_brush);
        DeleteObject(pen);
        DeleteObject(brush);
    }
    if (focused && high_contrast) {
        InflateRect(&bounds, -3, -3);
        DrawFocusRect(dc, &bounds);
    }
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, foreground);
    old_font = SelectObject(dc, ui_font ? ui_font : GetStockObject(DEFAULT_GUI_FONT));
    DrawTextW(dc, caption, -1, &bounds, DT_CENTER | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
    SelectObject(dc, old_font);
}

static const COLORREF title_highlight_colors[] = {
    RGB(200,40,40), RGB(53,224,208), RGB(186,255,70),
    RGB(255,112,189), RGB(255,174,56), RGB(194,154,255)
};

static size_t title_at_count(const char *title) {
    size_t count = 0;
    const size_t limit = sizeof(title_highlight_colors) / sizeof(title_highlight_colors[0]);
    for (; *title && count < limit; ++title)
        if (*title == '@') ++count;
    return count;
}

static COLORREF hierarchy_text_color(int level, COLORREF background) {
    static const COLORREF light[] = {RGB(33,48,71), RGB(48,78,115), RGB(39,97,86),
        RGB(97,68,135), RGB(133,76,38), RGB(91,107,128)};
    static const COLORREF dark[] = {RGB(224,232,245), RGB(165,195,238), RGB(142,206,185),
        RGB(204,177,239), RGB(233,185,145), RGB(161,176,202)};
    if (level <= 1 || level > 6) {
        if (dark_background(background) == dark_background(sidebar_color)) return text_color;
        return dark_background(background) ? dark[0] : light[0];
    }
    if (sidebar_color == RGB(41,33,55) && level == 2) return RGB(255,194,170);
    return dark_background(background) ? dark[level - 1] : light[level - 1];
}
#define COMMAND_COUNT 25
static FuncItem commands[COMMAND_COUNT];
static ShortcutKey deeper_shortcut = {1, 0, 1, VK_OEM_PLUS};
static ShortcutKey shallower_shortcut = {1, 0, 1, VK_OEM_MINUS};
static ShortcutKey select_section_shortcut = {1, 1, 1, VK_DOWN};
static ShortcutKey reveal_shortcut = {1, 0, 1, 'S'};
static ShortcutKey shortcuts_shortcut = {1, 1, 1, 'S'};
static ShortcutKey toggle_outline_shortcut = {1, 0, 1, 'O'};
static ShortcutKey read_only_shortcut = {0, 1, 1, 'R'};
static ShortcutKey comment_shortcut = {1, 0, 1, 'C'};
static ShortcutKey complete_shortcut = {1, 1, 0, VK_SPACE};
static ShortcutKey definition_shortcut = {1, 1, 0, 'D'};
static ShortcutKey references_shortcut = {1, 1, 0, 'R'};
static ShortcutKey align_assignments_shortcut = {0, 1, 1, 'A'};
static DockData dock_data;
static HMENU added_view_parent, added_view_popup;
static HMENU added_file_parent;
static void __cdecl restore_dock(void);
static void __cdecl hide_outline(void);
static void update_current_item(void);
static void refresh_outline(int force);
static void layout_panel(HWND hwnd);

static void outline_notice(const wchar_t *message) {
    int was_visible = has_notice;
    SetWindowTextW(status_label, message);
    has_notice = message && *message;
    if (compact && was_visible != has_notice && panel && tree) layout_panel(panel);
}

static void __cdecl expand_all(void);
static void expand_current_section(void);
static void __cdecl collapse_all(void);
static int ensure_sas_extension(wchar_t *path, size_t capacity) {
    wchar_t *base=path, *slash=wcsrchr(path,L'\\'), *forward=wcsrchr(path,L'/'), *dot;
    size_t length;
    if(forward && (!slash || forward>slash)) slash=forward;
    if(slash) base=slash+1;
    dot=wcsrchr(base,L'.');
    if(!dot || dot==base) {
        length=wcslen(path);
        if(length+4>=capacity) return 0;
        wcscat(path,L".sas");
    } else if(_wcsicmp(dot,L".sas")) {
        wcscpy(dot,L".sas");
    }
    return 1;
}
static void __cdecl new_sas_file(void) {
    wchar_t path[MAX_PATH+16]=L"Untitled.sas";
    static const wchar_t filters[]=L"SAS files (*.sas)\0*.sas\0All files (*.*)\0*.*\0\0";
    OPENFILENAMEW dialog;
    HANDLE file;
    if(!npp.npp) return;
    memset(&dialog,0,sizeof(dialog));
    dialog.lStructSize=sizeof(dialog);
    dialog.hwndOwner=npp.npp;
    dialog.lpstrFilter=filters;
    dialog.lpstrFile=path;
    dialog.nMaxFile=(DWORD)(sizeof(path)/sizeof(path[0]));
    dialog.lpstrDefExt=L"sas";
    dialog.lpstrTitle=L"Create new SAS file";
    dialog.Flags=OFN_EXPLORER|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_HIDEREADONLY;
    if(!GetSaveFileNameW(&dialog)) return;
    if(!ensure_sas_extension(path,sizeof(path)/sizeof(path[0]))) {
        MessageBoxW(npp.npp,L"The selected file name is too long.",L"SAS Outline",MB_OK|MB_ICONWARNING);
        return;
    }
    file=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
    if(file==INVALID_HANDLE_VALUE) {
        DWORD error=GetLastError();
        MessageBoxW(npp.npp,
            error==ERROR_FILE_EXISTS || error==ERROR_ALREADY_EXISTS ?
                L"That file already exists. Choose a new name; existing files are never overwritten." :
                L"Could not create the file. Check the folder and choose another name.",
            L"SAS Outline",MB_OK|MB_ICONWARNING);
        return;
    }
    CloseHandle(file);
    if(!SendMessageW(npp.npp,NPPM_DOOPEN,0,(LPARAM)path)) {
        MessageBoxW(npp.npp,L"The SAS file was created, but Notepad++ could not open it.",L"SAS Outline",MB_OK|MB_ICONWARNING);
        return;
    }
    SendMessageW(npp.npp,NPPM_SETBUFFERLANGTYPE,
        (WPARAM)SendMessageW(npp.npp,NPPM_GETCURRENTBUFFERID,0,0),SAS_LANGUAGE_ID);
}
static void search_sections(int next);
static void __cdecl reveal_current_section(void);
static HTREEITEM pressed_item, drop_item;
static POINT pressed_point;
static LPARAM drag_mouse_position;
static DWORD drag_scroll_tick;
static int dragging, drop_placement, drag_children;
static HTREEITEM shown_insert, shown_drop;
static int shown_after;
static void show_drag_target(HTREEITEM insert, int after, HTREEITEM drop) {
    if (insert != shown_insert || (insert && after != shown_after)) {
        SendMessageW(tree, TVM_SETINSERTMARK, after, (LPARAM)insert);
        shown_insert = insert; shown_after = after;
    }
    if (drop != shown_drop) {
        SendMessageW(tree, TVM_SELECTITEM, TVGN_DROPHILITE, (LPARAM)drop);
        shown_drop = drop;
    }
}
static HWND drag_view;
static LRESULT drag_buffer;
static void finish_tree_drag(int commit);

static int move_children_checked(void) {
    return SendDlgItemMessageW(panel, 205, BM_GETCHECK, 0, 0) == BST_CHECKED;
}

static void cancel_tree_drag(void) {
    pressed_item = NULL; drop_item = NULL; dragging = 0;
    if (tree) {
        KillTimer(tree, DRAG_SCROLL_TIMER); show_drag_target(NULL, 0, NULL);
    }
    if (GetCapture() == tree) ReleaseCapture();
}

/* Locate View by a stable built-in command, independent of UI language/order. */
static HMENU find_view_menu(HMENU main_menu) {
    int i;
    for (i = 0; main_menu && i < GetMenuItemCount(main_menu); ++i) {
        HMENU submenu = GetSubMenu(main_menu, i);
        if (submenu && GetMenuState(submenu, 44084, MF_BYCOMMAND) != (UINT)-1) return submenu;
    }
    return NULL;
}

static void remove_view_menu(void) {
    int i;
    if (IsMenu(added_view_parent) && added_view_popup) {
        for (i = GetMenuItemCount(added_view_parent) - 1; i >= 0; --i) {
            if (GetSubMenu(added_view_parent, i) == added_view_popup) {
                RemoveMenu(added_view_parent, (UINT)i, MF_BYPOSITION);
                break;
            }
        }
    }
    if (IsMenu(added_view_popup)) DestroyMenu(added_view_popup);
    added_view_parent = NULL; added_view_popup = NULL;
}

static void add_view_menu(void) {
    HMENU main_menu, view, popup;
    int position;
    if (shutting_down || commands[0].command_id <= 0 || commands[3].command_id <= 0) return;
    main_menu = (HMENU)SendMessageW(npp.npp, NPPM_GETMENUHANDLE, 1, 0);
    view = find_view_menu(main_menu);
    if (!view) return;
    if (view == added_view_parent && IsMenu(added_view_popup)) return;
    remove_view_menu();
    popup = CreatePopupMenu();
    if (!popup) return;
    AppendMenuW(popup, MF_STRING, commands[0].command_id, L"Show SAS Outline");
    AppendMenuW(popup, MF_STRING, commands[3].command_id, L"Dock to editor");
    AppendMenuW(popup, MF_STRING, commands[4].command_id, L"Hide SAS Outline");
    for (position = 0; position < GetMenuItemCount(view); ++position)
        if (GetMenuItemID(view, position) == 44084) break;
    /* Keep it beside Function List, where users look for outline panels. */
    if (!InsertMenuW(view, (UINT)position, MF_BYPOSITION | MF_POPUP, (UINT_PTR)popup, L"SAS Outline")) {
        DestroyMenu(popup); return;
    }
    added_view_parent = view; added_view_popup = popup;
    DrawMenuBar(npp.npp);
}

static void remove_file_menu(void) {
    if (IsMenu(added_file_parent) && commands[21].command_id > 0)
        RemoveMenu(added_file_parent, (UINT)commands[21].command_id, MF_BYCOMMAND);
    added_file_parent = NULL;
}

static void add_file_menu(void) {
    HMENU main_menu, file = NULL;
    int i, position;
    if (shutting_down || commands[21].command_id <= 0) return;
    main_menu = (HMENU)SendMessageW(npp.npp, NPPM_GETMENUHANDLE, 1, 0);
    /* IDM_FILE_NEW is stable across menu languages and top-level ordering. */
    for (i = 0; main_menu && i < GetMenuItemCount(main_menu); ++i) {
        HMENU candidate = GetSubMenu(main_menu, i);
        if (candidate && GetMenuState(candidate, 41001, MF_BYCOMMAND) != (UINT)-1) { file = candidate; break; }
    }
    if (!file) return;
    if (file != added_file_parent) remove_file_menu();
    if (GetMenuState(file, (UINT)commands[21].command_id, MF_BYCOMMAND) != (UINT)-1) {
        added_file_parent = file; return;
    }
    for (position = 0; position < GetMenuItemCount(file); ++position)
        if (GetMenuItemID(file, position) == 41001) break;
    if (position >= GetMenuItemCount(file)) return;
    if (!InsertMenuW(file, (UINT)position + 1, MF_BYPOSITION | MF_STRING,
                     (UINT_PTR)commands[21].command_id, L"New SAS file...")) return;
    added_file_parent = file;
    DrawMenuBar(npp.npp);
}

static int clamp_int(int value, int minimum, int maximum) {
    return value < minimum ? minimum : (value > maximum ? maximum : value);
}

static void load_settings(void) {
    LRESULT length;
    wchar_t directory[32768];
    if (settings_loaded) return;
    settings_loaded = 1;
    length = SendMessageW(npp.npp, NPPM_GETPLUGINSCONFIGDIR, 0, 0);
    if (length <= 0 || length > 32740) return;
    directory[0] = 0;
    if (!SendMessageW(npp.npp, NPPM_GETPLUGINSCONFIGDIR, length + 1, (LPARAM)directory)) return;
    directory[length] = 0;
    lstrcpyW(settings_path, directory);
    if (settings_path[length - 1] != L'\\') lstrcatW(settings_path, L"\\");
    lstrcatW(settings_path, L"SASOutline.ini");
    font_size = clamp_int((int)GetPrivateProfileIntW(L"Outline", L"FontSize", DEFAULT_OUTLINE_FONT_SIZE, settings_path), 8, 28);
    parse_options.section_min_equals = clamp_int((int)GetPrivateProfileIntW(L"Outline", L"SectionMinEquals", 4, settings_path), 3, 30);
    parse_options.subsection_min_stars = clamp_int((int)GetPrivateProfileIntW(L"Outline", L"SubsectionMinStars", 4, settings_path), 2, 30);
    expand_limit_level = clamp_int((int)GetPrivateProfileIntW(L"Outline", L"ExpandLimitLevel", 0, settings_path), 0, 6);
}

static int save_settings(void) {
    wchar_t value[24], directory[32768], *slash;
    int success = 1;
    if (!settings_path[0]) {
        outline_notice(L"Settings apply now; no settings folder is available.");
        return 0;
    }
    lstrcpyW(directory, settings_path);
    slash = wcsrchr(directory, L'\\');
    if (slash) { *slash = 0; CreateDirectoryW(directory, NULL); }
    wsprintfW(value, L"%d", font_size);
    success &= WritePrivateProfileStringW(L"Outline", L"FontSize", value, settings_path);
    wsprintfW(value, L"%d", parse_options.section_min_equals);
    success &= WritePrivateProfileStringW(L"Outline", L"SectionMinEquals", value, settings_path);
    wsprintfW(value, L"%d", parse_options.subsection_min_stars);
    success &= WritePrivateProfileStringW(L"Outline", L"SubsectionMinStars", value, settings_path);
    wsprintfW(value,L"%d",expand_limit_level);
    success &= WritePrivateProfileStringW(L"Outline",L"ExpandLimitLevel",value,settings_path);
    if (!success) outline_notice(L"Settings apply now, but could not be saved.");
    return success;
}

static void update_depth_caption(void) {
    wchar_t caption[32];
    if (!depth_button) return;
    if (expand_limit_level) wsprintfW(caption, L"Depth: %d", expand_limit_level);
    else lstrcpyW(caption, L"Depth: All");
    SetWindowTextW(depth_button, caption);
}

static void set_expand_depth(int level) {
    if (level < 0 || level > 6 || level == expand_limit_level) return;
    expand_limit_level = level;
    SendMessageW(expand_limit_combo, CB_SETCURSEL, level, 0);
    update_depth_caption();
    save_settings();
}

static HFONT make_font(HWND hwnd, int points) {
    HDC dc = GetDC(hwnd);
    int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSY) : 96;
    if (dc) ReleaseDC(hwnd, dc);
    return CreateFontW(-MulDiv(points, dpi, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
}

static void paint_marker_column(HDC dc) {
    RECT bounds,row,visible; COLORREF background; HBRUSH brush; HGDIOBJ old_brush,old_pen;
    GetClientRect(marker_column,&bounds);
    background=(COLORREF)SendMessageW(tree,TVM_GETBKCOLOR,0,0);
    if(background==CLR_NONE || background==CLR_DEFAULT) background=GetSysColor(COLOR_WINDOW);
    brush=CreateSolidBrush(background);FillRect(dc,&bounds,brush);DeleteObject(brush);
    if(!current_item || !tree) return;
    *(HTREEITEM *)&row=current_item;
    if(!SendMessageW(tree,TVM_GETITEMRECT,FALSE,(LPARAM)&row)) return;
    GetClientRect(tree,&visible);MapWindowPoints(tree,marker_column,(POINT *)&row,2);
    MapWindowPoints(tree,marker_column,(POINT *)&visible,2);
    if(row.bottom<=visible.top || row.top>=visible.bottom) return;
    {
        int saved=SaveDC(dc),size=marker_width/2,x=(bounds.right-size)/2,y=(row.top+row.bottom-size)/2;
        IntersectClipRect(dc,0,visible.top,bounds.right,visible.bottom);
        brush=CreateSolidBrush(high_contrast ? GetSysColor(COLOR_WINDOWTEXT) : RGB(220,35,45));old_brush=SelectObject(dc,brush);old_pen=SelectObject(dc,GetStockObject(NULL_PEN));
        Ellipse(dc,x,y,x+size,y+size);
        SelectObject(dc,old_pen);SelectObject(dc,old_brush);DeleteObject(brush);RestoreDC(dc,saved);
    }
}
static LRESULT CALLBACK marker_column_proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
    if(msg==WM_PAINT) {PAINTSTRUCT paint;HDC dc=BeginPaint(hwnd,&paint);paint_marker_column(dc);EndPaint(hwnd,&paint);return 0;}
    if(msg==WM_PRINTCLIENT) {paint_marker_column((HDC)wp);return 0;}
    if(msg==WM_ERASEBKGND) return 1;
    if(msg==WM_MOUSEWHEEL && tree && sas_shift_wheel(tree,wp,&tree_wheel_remainder,1)) return 0;
    return DefWindowProcW(hwnd,msg,wp,lp);
}

static void apply_outline_font(void) {
    HFONT next = make_font(panel ? panel : tree, font_size);
    HFONT previous;
    if (!next) return;
    previous = outline_font;
    outline_font = next;
    SendMessageW(tree, WM_SETFONT, (WPARAM)outline_font, TRUE);
    { HDC dc=GetDC(tree);TEXTMETRICW metrics={0};HGDIOBJ old=SelectObject(dc,outline_font);
      GetTextMetricsW(dc,&metrics);SelectObject(dc,old);ReleaseDC(tree,dc);
      marker_width=metrics.tmHeight>12 ? metrics.tmHeight : 12;
      SendMessageW(tree, TVM_SETITEMHEIGHT, (WPARAM)(metrics.tmHeight + 7), 0); }
    update_lock_images();
    if(panel) layout_panel(panel);
    sa_assist_font(outline_font);
    if (previous) DeleteObject(previous);
    InvalidateRect(tree, NULL, TRUE);
}

static HWND number_combo(HWND owner, int id, int minimum, int maximum, int selected) {
    HWND control;
    int value;
    wchar_t label[16];
    control = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP |
        CBS_DROPDOWNLIST | WS_VSCROLL, 180, 0, 64, 250, owner, (HMENU)(INT_PTR)id, instance, NULL);
    SendMessageW(control, WM_SETFONT, (WPARAM)ui_font, TRUE);
    for (value = minimum; value <= maximum; ++value) {
        wsprintfW(label, L"%d", value);
        SendMessageW(control, CB_ADDSTRING, 0, (LPARAM)label);
    }
    SendMessageW(control, CB_SETCURSEL, selected - minimum, 0);
    return control;
}

static void layout_panel(HWND hwnd) {
    RECT rect;
    HDC dc;
    int dpi, width, height, margin, gap, row, content, top, tree_top, label_width, combo_width, half, tabs_width;
    GetClientRect(hwnd, &rect);
    dc = GetDC(hwnd); dpi = dc ? GetDeviceCaps(dc, LOGPIXELSY) : 96;
    if (dc) ReleaseDC(hwnd, dc);
    width = rect.right; height = rect.bottom;
    margin = MulDiv(12, dpi, 96); gap = MulDiv(6, dpi, 96); row = MulDiv(27, dpi, 96);
    content = width > margin * 2 ? width - margin * 2 : 1;
    if (compact) {
        int options_width = MulDiv(34, dpi, 96);
        int theme_width = MulDiv(57, dpi, 96);
        int template_width = MulDiv(74, dpi, 96);
        int file_top = sas_files_layout(width, height, margin, gap, row);
        int header_top = file_top;
        int footer = panel_tab == 1 ? margin : has_notice ? row + gap + margin : margin;
        int button_width = theme_width + template_width + options_width + 2 * gap;
        int search_width = content - button_width - gap;
        if (search_width < MulDiv(72, dpi, 96)) {
            search_width = content;
            header_top += row + gap;
        }
        MoveWindow(search_box, margin, file_top, search_width, row, TRUE);
        if (content >= button_width) {
            int x = margin + content - button_width;
            MoveWindow(theme_button, x, header_top, theme_width, row, TRUE);
            MoveWindow(template_button, x + theme_width + gap, header_top, template_width, row, TRUE);
            MoveWindow(compact_button, margin + content - options_width, header_top, options_width, row, TRUE);
        } else {
            int half_width = content > gap ? (content - gap) / 2 : 1;
            MoveWindow(theme_button, margin, header_top, half_width, row, TRUE);
            MoveWindow(template_button, margin + half_width + gap, header_top, half_width, row, TRUE);
            header_top += row + gap;
            MoveWindow(compact_button, margin, header_top, content, row, TRUE);
        }
        top = header_top + row + margin;
        tabs_width = content > gap ? (content - gap) / 2 : 1;
        MoveWindow(outline_tab, margin, top, tabs_width, row, TRUE);
        MoveWindow(macro_tab, margin + tabs_width + gap, top,
                   content - tabs_width - gap > 0 ? content - tabs_width - gap : 1, row, TRUE);
        top += row + gap;
        ShowWindow(status_label, panel_tab == 1 ? SW_HIDE : has_notice ? SW_SHOW : SW_HIDE);
        if (!current_mode) {
            int fold_row = MulDiv(25, dpi, 96);
            int fold_top = top;
            int depth_width, expand_width, actions_x, actions_width;
            if (content < MulDiv(230, dpi, 96)) {
                MoveWindow(depth_button, margin, fold_top, content, fold_row, TRUE);
                fold_top += fold_row + gap;
                actions_x = margin;
                actions_width = content;
            } else {
                depth_width = MulDiv(78, dpi, 96);
                MoveWindow(depth_button, margin, fold_top, depth_width, fold_row, TRUE);
                actions_x = margin + depth_width + gap;
                actions_width = content - depth_width - gap;
            }
            expand_width = actions_width > gap ? (actions_width - gap) / 2 : 1;
            MoveWindow(expand_button, actions_x, fold_top, expand_width, fold_row, TRUE);
            MoveWindow(collapse_button, actions_x + expand_width + gap, fold_top,
                       actions_width - expand_width > gap ? actions_width - expand_width - gap : 1, fold_row, TRUE);
            top = fold_top + fold_row + margin;
        }
        ShowWindow(read_only_check, panel_tab == 1 ? SW_HIDE : SW_SHOW);
        if (panel_tab != 1) {
            MoveWindow(read_only_check, margin, top, content, row, TRUE);
            top += row + gap;
        }
        MoveWindow(status_label, margin, height > footer ? height - footer : 0, content, row + gap, TRUE);
        ShowWindow(status_label, panel_tab == 1 || !has_notice ? SW_HIDE : SW_SHOW);
        sa_assist_compact_layout(width, height, top, footer, margin);
        MoveWindow(tree, margin + marker_width, top, content > marker_width ? content - marker_width : 1,
                   height > top + footer ? height - top - footer : 1, TRUE);
        MoveWindow(marker_column, margin, top, marker_width, height > top + footer ? height - top - footer : 1, TRUE);
        return;
    }
    label_width = MulDiv(52, dpi, 96); combo_width = MulDiv(52, dpi, 96);
    if (panel_tab == 1) {
        int tab_top;
        top = sas_files_layout(width, height, margin, gap, row);
        ShowWindow(status_label, SW_HIDE);
        ShowWindow(read_only_check, SW_HIDE);
        ShowWindow(font_label, SW_HIDE);
        ShowWindow(font_size_control, SW_HIDE);
        ShowWindow(dock_button, SW_HIDE);
        ShowWindow(expand_current_button, SW_HIDE);
        ShowWindow(expand_limit_combo, SW_HIDE);
        ShowWindow(expand_button, SW_HIDE);
        ShowWindow(collapse_button, SW_HIDE);
        MoveWindow(search_box, margin, top, content, row, TRUE);
        tab_top = top + row + gap;
        tabs_width = content > gap ? (content - gap) / 2 : 1;
        MoveWindow(outline_tab, margin, tab_top, tabs_width, row, TRUE);
        MoveWindow(macro_tab, margin + tabs_width + gap, tab_top,
                   content - tabs_width - gap > 0 ? content - tabs_width - gap : 1, row, TRUE);
        tab_top += row + gap;
        sa_assist_layout(width, height, tab_top, margin);
        return;
    }
    ShowWindow(status_label, has_notice ? SW_SHOW : SW_HIDE);
    ShowWindow(read_only_check, SW_SHOW);
    ShowWindow(font_label, SW_SHOW);
    ShowWindow(font_size_control, SW_SHOW);
    ShowWindow(dock_button, SW_SHOW);
    top = sas_files_layout(width, height, margin, gap, row);
    MoveWindow(status_label, margin, top, content, row + gap, TRUE);
    top += row + gap;
    MoveWindow(read_only_check, margin, top, content, row, TRUE);
    top += row + gap;
    MoveWindow(font_label, margin, top + gap / 2, label_width, row, TRUE);
    MoveWindow(font_size_control, margin + label_width, top, combo_width, row * 9, TRUE);
    if (content >= MulDiv(225, dpi, 96)) {
        int dock_x = margin + label_width + combo_width + gap;
        MoveWindow(dock_button, dock_x, top, margin + content - dock_x, row, TRUE);
    } else {
        top += row + gap;
        MoveWindow(dock_button, margin, top, content, row, TRUE);
    }
    top += row + gap * 2;
    tree_top = top + sa_assist_layout(width, height, top, margin);
    MoveWindow(search_box, margin, tree_top, content, row, TRUE);
    tree_top += row + gap;
    tabs_width = content > gap ? (content - gap) / 2 : 1;
    MoveWindow(outline_tab, margin, tree_top, tabs_width, row, TRUE);
    MoveWindow(macro_tab, margin + tabs_width + gap, tree_top,
               content - tabs_width - gap > 0 ? content - tabs_width - gap : 1, row, TRUE);
    tree_top += row + gap;
    half = content > gap ? (content - gap) / 2 : 1;
    if (current_mode) {
        ShowWindow(collapse_button, SW_HIDE);
        ShowWindow(expand_button, SW_HIDE);
        ShowWindow(expand_current_button, SW_HIDE);
        ShowWindow(expand_limit_combo, SW_HIDE);
    } else if (content >= MulDiv(355, dpi, 96)) {
        ShowWindow(collapse_button, SW_SHOW);
        ShowWindow(expand_button, SW_SHOW);
        ShowWindow(expand_current_button, SW_SHOW);
        ShowWindow(expand_limit_combo, SW_SHOW);
        int button_width = (content - 2 * gap) / 3;
        MoveWindow(collapse_button, margin, tree_top, button_width, row, TRUE);
        MoveWindow(expand_button, margin + button_width + gap, tree_top, button_width, row, TRUE);
        MoveWindow(expand_current_button, margin + 2 * (button_width + gap), tree_top,
            content - 2 * (button_width + gap), row, TRUE);
    } else {
        ShowWindow(collapse_button, SW_SHOW);
        ShowWindow(expand_button, SW_SHOW);
        ShowWindow(expand_current_button, SW_SHOW);
        ShowWindow(expand_limit_combo, SW_SHOW);
        MoveWindow(collapse_button, margin, tree_top, half, row, TRUE);
        MoveWindow(expand_button, margin + half + gap, tree_top, half, row, TRUE);
        tree_top += row + gap;
        MoveWindow(expand_current_button, margin, tree_top, content, row, TRUE);
    }
    tree_top += row + gap;
    MoveWindow(expand_limit_combo, margin, tree_top, content, row * 9, TRUE);
    tree_top += row + gap;
    MoveWindow(tree, margin+marker_width, tree_top, width > margin * 2+marker_width ? width - margin * 2-marker_width : 1,
        height > tree_top + margin ? height - tree_top - margin : 1, TRUE);
    { RECT actual;GetWindowRect(tree,&actual);
      MoveWindow(marker_column,margin,tree_top,marker_width,actual.bottom-actual.top,TRUE); }
}

static LRESULT tree_action(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    WNDPROC previous = original_tree_proc;
    if (msg == TVM_EXPAND) {
        LRESULT result = CallWindowProcW(previous, hwnd, msg, wp, lp);
        /* Repeated programmatic expand/collapse can omit TVN_ITEMEXPANDED. */
        update_current_item();
        return result;
    }
    if (msg == WM_LBUTTONDOWN && !rebuilding) {
        TVHITTESTINFO hit;
        if (dirty) refresh_outline(1);
        memset(&hit, 0, sizeof(hit));
        hit.pt.x = (short)LOWORD(lp); hit.pt.y = (short)HIWORD(lp);
        SendMessageW(hwnd, TVM_HITTEST, 0, (LPARAM)&hit);
        if(hit.hItem && (hit.flags&TVHT_ONITEMSTATEICON)) {
            TVITEMW item={0};item.mask=TVIF_PARAM;item.hItem=hit.hItem;
            if(SendMessageW(hwnd,TVM_GETITEMW,0,(LPARAM)&item) && (size_t)item.lParam<outline.count) {
                SendMessageW(hwnd,TVM_SELECTITEM,TVGN_CARET,(LPARAM)hit.hItem);
                SetFocus(hwnd);toggle_outline_lock((size_t)item.lParam);return 0;
            }
        }
        if (hit.hItem && (hit.flags & (TVHT_ONITEMLABEL | TVHT_ONITEMICON))) {
            pressed_item = hit.hItem; pressed_point = hit.pt;
            drag_view = active_view();
            drag_buffer = SendMessageW(npp.npp, NPPM_GETCURRENTBUFFERID, 0, 0);
            dragging = 0; drop_item = NULL;
            drag_scroll_tick = GetTickCount();
            SetFocus(hwnd); SetCapture(hwnd);
            SendMessageW(hwnd, TVM_SELECTITEM, TVGN_CARET, (LPARAM)pressed_item);
            return 0;
        }
    }
    if (msg == WM_MOUSEMOVE && pressed_item) {
        TVHITTESTINFO hit = {0}; RECT row, client;
        if (section_filter[0]) return 0;
        drag_mouse_position = lp;
        hit.pt.x = (short)LOWORD(lp); hit.pt.y = (short)HIWORD(lp);
        if (!dragging && (abs(hit.pt.x - pressed_point.x) >= GetSystemMetrics(SM_CXDRAG) ||
            abs(hit.pt.y - pressed_point.y) >= GetSystemMetrics(SM_CYDRAG))) {
            drag_children = compact || move_children_checked();
            dragging = 1; SetTimer(hwnd, DRAG_SCROLL_TIMER, 50, NULL);
        }
        if (dragging) {
            GetClientRect(hwnd, &client);
            drop_item = NULL;
            if (PtInRect(&client, hit.pt)) {
                if (GetTickCount() - drag_scroll_tick >= 50 &&
                    (hit.pt.y < 20 || hit.pt.y > client.bottom - 20)) {
                    SendMessageW(hwnd, WM_VSCROLL, hit.pt.y < 20 ? SB_LINEUP : SB_LINEDOWN, 0);
                    drag_scroll_tick = GetTickCount();
                }
                SendMessageW(hwnd, TVM_HITTEST, 0, (LPARAM)&hit);
                if (hit.hItem) {
                    TVITEMW src = {0}, dst = {0};
                    src.mask = dst.mask = TVIF_PARAM; src.hItem = pressed_item; dst.hItem = hit.hItem;
                    *(HTREEITEM *)&row = hit.hItem;
                    if (SendMessageW(hwnd, TVM_GETITEMW, 0, (LPARAM)&src) &&
                        SendMessageW(hwnd, TVM_GETITEMW, 0, (LPARAM)&dst) &&
                        (size_t)src.lParam < outline.count && (size_t)dst.lParam < outline.count &&
                        src.lParam != dst.lParam &&
                        (outline.entries[src.lParam].hash_heading || outline.entries[src.lParam].kind == SAS_OUTLINE_SUBSECTION ||
                         outline.entries[dst.lParam].kind == SAS_OUTLINE_SECTION) &&
                        SendMessageW(hwnd, TVM_GETITEMRECT, TRUE, (LPARAM)&row)) {
                        const SASOutlineEntry *source = &outline.entries[src.lParam];
                        const SASOutlineEntry *target = &outline.entries[dst.lParam];
                        int edge = (row.bottom - row.top) / 4;
                        int middle = hit.pt.y >= row.top + edge && hit.pt.y < row.bottom - edge;
                        drop_placement = hit.pt.y >= (row.top + row.bottom) / 2 ?
                            SAS_OUTLINE_AFTER : SAS_OUTLINE_BEFORE;
                        if (source->level > target->level) {
                            drop_placement = SAS_OUTLINE_UNDER;
                            drop_item = hit.hItem;
                        } else if (compact) {
                            if (!middle && source->level == target->level &&
                                (source->hash_heading || source->parent_index == target->parent_index))
                                drop_item = hit.hItem;
                        } else {
                            drop_item = hit.hItem;
                        }
                    }
                }
            }
            if (drop_placement == SAS_OUTLINE_UNDER)
                show_drag_target(NULL, 0, drop_item);
            else
                show_drag_target(drop_item, drop_placement == SAS_OUTLINE_AFTER, NULL);
        }
        return 0;
    }
    if (msg == WM_TIMER && wp == DRAG_SCROLL_TIMER) {
        if (pressed_item && dragging) tree_action(hwnd, WM_MOUSEMOVE, MK_LBUTTON, drag_mouse_position);
        return 0;
    }
    if (msg == WM_LBUTTONUP && pressed_item) {
        HTREEITEM clicked = pressed_item; LRESULT buffer = drag_buffer;
        if (dragging) { tree_action(hwnd, WM_MOUSEMOVE, 0, lp); finish_tree_drag(1); }
        else { cancel_tree_drag(); PostMessageW(panel, CLICK_JUMP_MESSAGE, (WPARAM)clicked, (LPARAM)buffer); }
        return 0;
    }
    if (pressed_item && ((msg == WM_KEYDOWN && wp == VK_ESCAPE) ||
        msg == WM_CANCELMODE || msg == WM_CAPTURECHANGED || msg == WM_KILLFOCUS)) {
        cancel_tree_drag();
        if (msg == WM_KEYDOWN) return 0;
    }
    return CallWindowProcW(previous, hwnd, msg, wp, lp);
}

static LRESULT CALLBACK tree_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_MOUSEWHEEL && sas_shift_wheel(hwnd, wp, &tree_wheel_remainder, 1)) return 0;
    /* Native selection/EnsureVisible can reveal a long label horizontally,
       including a delayed mouse-selection timer. Keep the user's offset;
       direct scrollbar and horizontal-wheel messages remain native. */
    int preserve = msg == TVM_ENSUREVISIBLE || msg == TVM_SELECTITEM ||
        msg == TVM_EXPAND || msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP ||
        msg == WM_LBUTTONDBLCLK || msg == WM_KEYDOWN || msg == WM_CHAR ||
        msg == WM_TIMER || msg == WM_SETFOCUS || msg == WM_KILLFOCUS || msg == WM_MOUSEMOVE || msg == WM_RBUTTONDOWN || msg == WM_CONTEXTMENU;
    int offset = preserve ? GetScrollPos(hwnd, SB_HORZ) : 0;
    LRESULT result = tree_action(hwnd, msg, wp, lp);
    if(marker_column && (msg==WM_PAINT || msg==WM_VSCROLL || msg==WM_HSCROLL || msg==WM_MOUSEWHEEL ||
        msg==WM_SIZE || msg==TVM_ENSUREVISIBLE || msg==TVM_EXPAND || msg==TVM_DELETEITEM || msg==TVM_SETBKCOLOR))
        InvalidateRect(marker_column,NULL,FALSE);
    if (preserve && !renaming && IsWindow(hwnd) && GetScrollPos(hwnd, SB_HORZ) != offset)
        CallWindowProcW(original_tree_proc, hwnd, WM_HSCROLL,
            MAKEWPARAM(SB_THUMBPOSITION, offset), 0);
    return result;
}

static HWND active_view(void) {
    int view = 0;
    SendMessageW(npp.npp, NPPM_GETCURRENTSCINTILLA, 0, (LPARAM)&view);
    return view == 1 ? npp.second_view : npp.main_view;
}

static int can_toggle_read_only(void) {
    HMENU menu = (HMENU)SendMessageW(npp.npp, NPPM_GETMENUHANDLE, 1, 0);
    UINT state = GetMenuState(menu, IDM_EDIT_TOGGLEREADONLY, MF_BYCOMMAND);
    return state != (UINT)-1 && !(state & (MF_GRAYED | MF_DISABLED));
}

static void paint_read_only_check(const DRAWITEMSTRUCT *item) {
    static const wchar_t caption[] = L"Read only";
    HWND hwnd = item->hwndItem;
    HDC dc = item->hDC;
    RECT bounds = item->rcItem, highlight, box, label;
    SIZE caption_size = {0};
    int pressed = (item->itemState & ODS_SELECTED) != 0;
    int enabled = (item->itemState & ODS_DISABLED) == 0;
    int dpi = GetDeviceCaps(dc, LOGPIXELSY);
    int padding = MulDiv(4, dpi, 96);
    int box_size = MulDiv(18, dpi, 96);
    int saved = SaveDC(dc);
    COLORREF foreground = enabled ? text_color : GetSysColor(COLOR_GRAYTEXT);

    FillRect(dc, &bounds, sidebar_brush ? sidebar_brush : GetSysColorBrush(COLOR_BTNFACE));
    SelectObject(dc, ui_font ? ui_font : GetStockObject(DEFAULT_GUI_FONT));
    GetTextExtentPoint32W(dc, caption, lstrlenW(caption), &caption_size);
    box.left = bounds.left + padding;
    box.top = bounds.top + (bounds.bottom - bounds.top - box_size) / 2;
    box.right = box.left + box_size;
    box.bottom = box.top + box_size;
    label = bounds;
    label.left = box.right + padding;
    highlight = bounds;
    highlight.top += padding / 2;
    highlight.bottom -= padding / 2;
    if (highlight.right > label.left + caption_size.cx + padding * 2)
        highlight.right = label.left + caption_size.cx + padding * 2;
    label.right = highlight.right - padding;

    if (read_only_checked) {
        if (high_contrast) {
            FillRect(dc, &highlight, GetSysColorBrush(COLOR_HIGHLIGHT));
            foreground = GetSysColor(COLOR_HIGHLIGHTTEXT);
        } else {
            HBRUSH fill = CreateSolidBrush(pressed ? RGB(244, 149, 35) : RGB(255, 174, 56));
            FillRect(dc, &highlight, fill);
            DeleteObject(fill);
            foreground = RGB(38, 27, 18);
        }
    }
    if (read_only_checked && !high_contrast) {
        POINT tick[] = {
            {box.left + box_size / 5, box.top + box_size / 2},
            {box.left + box_size * 2 / 5, box.top + box_size * 7 / 10},
            {box.left + box_size * 4 / 5, box.top + box_size / 4}
        };
        HPEN pen = CreatePen(PS_SOLID, MulDiv(2, dpi, 96), foreground);
        HGDIOBJ old_pen = SelectObject(dc, pen);
        FillRect(dc, &box, (HBRUSH)GetStockObject(WHITE_BRUSH));
        FrameRect(dc, &box, GetSysColorBrush(COLOR_WINDOWFRAME));
        Polyline(dc, tick, sizeof(tick) / sizeof(tick[0]));
        SelectObject(dc, old_pen);
        DeleteObject(pen);
    } else {
        DrawFrameControl(dc, &box, DFC_BUTTON, DFCS_BUTTONCHECK |
            (read_only_checked ? DFCS_CHECKED : 0) | (pressed ? DFCS_PUSHED : 0) |
            (enabled ? 0 : DFCS_INACTIVE));
    }
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, foreground);
    DrawTextW(dc, caption, -1, &label, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
    if ((item->itemState & ODS_FOCUS) && !(SendMessageW(hwnd, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS)) {
        InflateRect(&highlight, -1, -1);
        DrawFocusRect(dc, &highlight);
    }
    RestoreDC(dc, saved);
}

static void sync_read_only(void) {
    HWND view = active_view();
    int checked = SendMessageW(view, SCI_GETREADONLY, 0, 0) != 0;
    if (read_only_checked != checked) {
        read_only_checked = checked;
        /* Include the state in the accessible name of the owner-drawn button. */
        SetWindowTextW(read_only_check, checked ? L"Read only (on)" : L"Read only (off)");
        InvalidateRect(read_only_check, NULL, FALSE);
    }
    EnableWindow(read_only_check, view && can_toggle_read_only());
}

static void __cdecl toggle_read_only(void) {
    if (can_toggle_read_only())
        SendMessageW(npp.npp, NPPM_MENUCOMMAND, 0, IDM_EDIT_TOGGLEREADONLY);
    if (read_only_check) sync_read_only();
}

static void highlight_item(HTREEITEM item) {

    if (current_item == item) return;

    current_item = item;
    if(marker_column) InvalidateRect(marker_column,NULL,FALSE);
    if (tree) {
        if (item) SendMessageW(tree, TVM_ENSUREVISIBLE, 0, (LPARAM)item);
        InvalidateRect(tree, NULL, FALSE);
    }
}

/* Track the editor caret independently of the tree's keyboard selection.
   This never selects text, moves the editor caret, or takes keyboard focus. */
static void update_current_item(void) {
    HWND view;
    LRESULT position, line, buffer;
    size_t low = 0, high, index;
    HTREEITEM item = NULL;
    if (!panel || !tree || shutting_down || rebuilding || pressed_item) return;
    if (!items || !outline.count) { highlight_item(NULL); sa_assist_section(NULL); return; }
    view = active_view();
    buffer = SendMessageW(npp.npp, NPPM_GETCURRENTBUFFERID, 0, 0);
    if (view != parsed_view || buffer != parsed_buffer) {
        if (!dirty) SetTimer(panel, REFRESH_TIMER, 30, NULL);
        dirty = 1;
        highlight_item(NULL); sa_assist_section(NULL); return;
    }
    /* Keep the last known highlight during a burst; no document read is
       needed until the quiet-period refresh updates the heading positions. */
    if (dirty) return;
    position = SendMessageW(view, SCI_GETCURRENTPOS, 0, 0);
    line = position < 0 ? -1 : SendMessageW(view, SCI_LINEFROMPOSITION, (WPARAM)position, 0);
    /* Heading start includes a separate banner border when one exists. */
    high = outline.count;
    while (low < high) {
        size_t middle = low + (high - low) / 2;
        SASOutlineEntry *entry = &outline.entries[middle];
        int start = entry->start_line;
        if (start <= line) low = middle + 1; else high = middle;
    }
    if (low) {
        TVITEMW parent;
        index = low - 1;
        sa_assist_section(outline.entries[index].title);
        item = items[index];
        { int ancestor = section_filter[0] ? -1 : outline.entries[index].parent_index;
        while (ancestor >= 0) {
            memset(&parent, 0, sizeof(parent));
            parent.mask = TVIF_STATE; parent.stateMask = TVIS_EXPANDED;
            parent.hItem = items[ancestor];
            if (SendMessageW(tree, TVM_GETITEMW, 0, (LPARAM)&parent) && !(parent.state & TVIS_EXPANDED))
                item = parent.hItem;
            ancestor = outline.entries[ancestor].parent_index;
        }
        }
    }
    if (!low) sa_assist_section(NULL);
    highlight_item(item);
}

static int is_sas(void) {
    int language = 0;
    wchar_t filename[32768];
    const wchar_t *ext;
    SendMessageW(npp.npp, NPPM_GETCURRENTLANGTYPE, 0, (LPARAM)&language);
    if (language == SAS_LANGUAGE_ID) return 1;
    filename[0] = 0;
    SendMessageW(npp.npp, NPPM_GETFILENAME, 32768, (LPARAM)filename);
    filename[32767] = 0;
    ext = wcsrchr(filename, L'.');
    return ext && lstrcmpiW(ext, L".sas") == 0;
}

static void clear_outline(void) {
    rebuilding = 1;
    current_item = NULL;
    if (tree) SendMessageW(tree, TVM_DELETEITEM, 0, (LPARAM)TVI_ROOT);
    sas_outline_free(&outline);
    free(items); items = NULL;
    free(search_folds); search_folds = NULL;
    free(last_text); last_text = NULL; last_length = 0;
    parsed_view = NULL; parsed_buffer = 0;
    rebuilding = 0;
}

static wchar_t *wide_title(const char *title, UINT codepage) {
    int length;
    wchar_t *result;
    if (!codepage) codepage = CP_ACP;
    length = MultiByteToWideChar(codepage, 0, title, -1, NULL, 0);
    if (!length) return NULL;
    result = (wchar_t *)malloc((size_t)length * sizeof(wchar_t));
    if (result) {
        int read,write=0,space=0;
        MultiByteToWideChar(codepage, 0, title, -1, result, length);
        for(read=0;result[read];++read) {
            wchar_t c=result[read];
            if(c==L'@') continue;
            if(c==L' ' || c==L'\t') {if(write) space=1;continue;}
            if(space) result[write++]=L' ';
            result[write++]=c;space=0;
        }
        result[write]=0;
    }
    return result;
}

static size_t entry_span(size_t index) {
    size_t end=index+1;
    while(end<outline.count && outline.entries[end].level>outline.entries[index].level) ++end;
    return end;
}

static size_t heading_occurrence(size_t index) {
    size_t i,n=0;
    for(i=0;i<index;++i) if(outline.entries[i].level==outline.entries[index].level &&
        !strcmp(outline.entries[i].title,outline.entries[index].title)) ++n;
    return n;
}
static OutlineLock *outline_lock(size_t index) {
    OutlineLock *p;
    if(index>=outline.count) return NULL;
    for(p=outline_locks;p;p=p->next) if(p->buffer==parsed_buffer &&
        p->level==outline.entries[index].level && !strcmp(p->title,outline.entries[index].title) &&
        p->occurrence==heading_occurrence(index)) return p;
    return NULL;
}
static void set_outline_lock_icon(size_t index) {
    TVITEMW item={0};
    if(index>=outline.count || !items || !items[index]) return;
    item.mask=TVIF_STATE;item.hItem=items[index];item.stateMask=TVIS_STATEIMAGEMASK;
    item.state=INDEXTOSTATEIMAGEMASK(outline_lock(index)?2:1);
    SendMessageW(tree,TVM_SETITEMW,0,(LPARAM)&item);
}
static void toggle_outline_lock(size_t index) {
    OutlineLock *p=outline_lock(index),**link=&outline_locks;
    if(index>=outline.count) return;
    if(p) {
        while(*link && *link!=p) link=&(*link)->next;
        if(*link) *link=p->next;
        free(p->title);free(p);
        outline_notice(L"섹션 잠금을 해제했습니다.");
    } else {
        p=(OutlineLock *)calloc(1,sizeof(*p));if(!p) return;
        p->title=(char *)malloc(strlen(outline.entries[index].title)+1);
        if(!p->title) {free(p);return;}
        strcpy(p->title,outline.entries[index].title);
        p->buffer=parsed_buffer;p->level=outline.entries[index].level;
        p->occurrence=heading_occurrence(index);p->expanded=heading_expanded(index);
        p->next=outline_locks;outline_locks=p;
        outline_notice(L"섹션의 현재 펼침 상태를 잠갔습니다.");
    }
    set_outline_lock_icon(index);
    InvalidateRect(tree,NULL,FALSE);
}
static void apply_outline_locks(void) {
    size_t i;
    int was_rebuilding=rebuilding;
    if(!tree || !items) return;
    rebuilding=1;
    for(i=0;i<outline.count;++i) {
        OutlineLock *p=outline_lock(i);
        set_outline_lock_icon(i);
        if(p && !section_filter[0])
            SendMessageW(tree,TVM_EXPAND,p->expanded?TVE_EXPAND:TVE_COLLAPSE,(LPARAM)items[i]);
    }
    rebuilding=was_rebuilding;
}
static void update_locked_heading_title(size_t index,const char *title) {
    OutlineLock *p=outline_lock(index);
    char *copy;
    if(!p || !strcmp(p->title,title)) return;
    copy=(char *)malloc(strlen(title)+1);
    if(copy) {strcpy(copy,title);free(p->title);p->title=copy;}
}
static void prune_outline_locks(LRESULT buffer,const SASOutline *fresh) {
    OutlineLock **link=&outline_locks;
    while(*link) {
        OutlineLock *p=*link;size_t i,n=0;int found=0;
        if(p->buffer!=buffer) {link=&p->next;continue;}
        for(i=0;i<fresh->count;++i) if(fresh->entries[i].level==p->level && !strcmp(fresh->entries[i].title,p->title)) {
            if(n++==p->occurrence) {found=1;break;}
        }
        if(!found) {*link=p->next;free(p->title);free(p);}
        else link=&p->next;
    }
}
static ExpandExclusion *expand_exclusion(size_t index) {
    ExpandExclusion *p;
    if(index>=outline.count) return NULL;
    for(p=expand_exclusions;p;p=p->next) if(p->buffer==parsed_buffer &&
        p->level==outline.entries[index].level && !strcmp(p->title,outline.entries[index].title) &&
        p->occurrence==heading_occurrence(index)) return p;
    return NULL;
}
static void toggle_expand_exclusion(size_t index) {
    ExpandExclusion *p=expand_exclusion(index),**link=&expand_exclusions;
    if(index>=outline.count) return;
    if(p) {
        while(*link && *link!=p) link=&(*link)->next;
        if(*link) *link=p->next;
        free(p->title);free(p);
    } else {
        p=(ExpandExclusion *)calloc(1,sizeof(*p));if(!p) return;
        p->title=(char *)malloc(strlen(outline.entries[index].title)+1);
        if(!p->title) {free(p);return;}
        strcpy(p->title,outline.entries[index].title);p->buffer=parsed_buffer;
        p->level=outline.entries[index].level;p->occurrence=heading_occurrence(index);
        p->next=expand_exclusions;expand_exclusions=p;
        SendMessageW(tree,TVM_EXPAND,TVE_COLLAPSE,(LPARAM)items[index]);
    }
    InvalidateRect(marker_column,NULL,FALSE);
}

static int heading_expanded(size_t index) {
    TVITEMW item = {0};
    if (section_filter[0]) return search_folds ? search_folds[index] : !collapse_new_items;
    item.mask = TVIF_STATE;
    item.stateMask = TVIS_EXPANDED;
    item.hItem = items[index];
    SendMessageW(tree, TVM_GETITEMW, 0, (LPARAM)&item);
    return (item.state & TVIS_EXPANDED) != 0;
}

/* Carry state by the exact entry permutation, including duplicate titles. */
static void remember_folds(size_t from, size_t to, int placement, int children, int deleting) {
    size_t i,end=deleting || children ? entry_span(from) : from+1, dest=0, used=0;
    int *old=(int *)malloc(outline.count*sizeof(int));
    free(pending_folds); pending_folds=NULL; pending_fold_count=0;
    if(!old) return;
    pending_folds=(int *)malloc(outline.count*sizeof(int));
    if(!pending_folds) {free(old);return;}
    for(i=0;i<outline.count;++i) old[i] = heading_expanded(i);
    if(!deleting) {
        dest=sas_outline_move_destination(&outline, from, to, placement);
        if(placement == SAS_OUTLINE_INTO || placement == SAS_OUTLINE_UNDER) old[to]=1;
    }
    for(i=0;i<=outline.count;++i) {
        size_t j;
        if(!deleting && i==dest) for(j=from;j<end;++j) pending_folds[used++]=old[j];
        if(i<outline.count && (i<from || i>=end)) pending_folds[used++]=old[i];
    }
    pending_fold_count=used; pending_fold_buffer=parsed_buffer; free(old);
}

static void restore_folds(void) {
    size_t i; int was_rebuilding=rebuilding;
    if(!pending_folds) { apply_outline_locks(); return; }
    rebuilding=1;
    if(pending_fold_buffer==parsed_buffer && pending_fold_count==outline.count) {
        if (section_filter[0]) {
            free(search_folds);
            search_folds = pending_folds;
            pending_folds = NULL;
        } else {
            for(i=0;i<outline.count;++i) SendMessageW(tree,TVM_EXPAND,pending_folds[i] ? TVE_EXPAND : TVE_COLLAPSE,(LPARAM)items[i]);
        }
    }
    free(pending_folds);pending_folds=NULL;pending_fold_count=0;
    rebuilding=was_rebuilding;
    apply_outline_locks();
}

static size_t *heading_offsets(const char *text,size_t length,const SASOutline *model) {
    size_t *positions=(size_t *)malloc((model->count+1)*sizeof(size_t)), offset=0,i=0; int line=0;
    if(!positions) return NULL;
    if(length>=3 && (unsigned char)text[0]==0xef && (unsigned char)text[1]==0xbb && (unsigned char)text[2]==0xbf) offset=3;
    while(i<model->count) {
        while(i<model->count && model->entries[i].start_line==line) positions[i++]=offset;
        if(offset>=length) break;
        while(offset<length && text[offset]!='\r' && text[offset]!='\n') ++offset;
        if(offset<length && text[offset]=='\r') ++offset;
        if(offset<length && text[offset]=='\n') ++offset;
        ++line;
    }
    if(i!=model->count) {free(positions);return NULL;}
    return positions;
}

/* Preserve unchanged headings on either side of a direct editor change.
   Byte anchors distinguish repeated titles and avoid quadratic title matching. */
static void remember_editor_folds(const SASOutline *fresh,const char *text,size_t length) {
    size_t prefix=0,suffix=0,i; size_t *oldpos,*newpos;
    int any_parent=0,any_expanded=0;
    if(pending_folds || !last_text || !items) return;
    oldpos=heading_offsets(last_text,last_length,&outline);
    newpos=heading_offsets(text,length,fresh);
    if(!oldpos || !newpos) {free(oldpos);free(newpos);return;}
    while(prefix<length && prefix<last_length && text[prefix]==last_text[prefix]) ++prefix;
    while(suffix<length-prefix && suffix<last_length-prefix && text[length-suffix-1]==last_text[last_length-suffix-1]) ++suffix;
    for(i=0;i<outline.count;++i) if(i+1<outline.count && outline.entries[i+1].parent_index==(int)i) {
        any_parent=1;
        if(heading_expanded(i)) any_expanded=1;
    }
    pending_folds=(int *)malloc((fresh->count+1)*sizeof(int));
    if(pending_folds) {
        pending_fold_count=fresh->count;pending_fold_buffer=parsed_buffer;
        for(i=0;i<fresh->count;++i) {
            size_t position=newpos[i],mapped=(size_t)-1,low=0,high=outline.count,row_end=position;
            pending_folds[i]=!(collapse_new_items || (any_parent && !any_expanded));
            while(row_end<length && text[row_end]!='\r' && text[row_end]!='\n') ++row_end;
            /* A deletion often shares the next heading's opening '/* # '.
               Prefer its surviving suffix identity over that shared prefix. */
            if(suffix && row_end>length-suffix && last_length>=length-position) {
                size_t candidate=last_length-(length-position);
                if(row_end-position<=last_length-candidate && !memcmp(text+position,last_text+candidate,row_end-position)) mapped=candidate;
            }
            if(mapped==(size_t)-1 && position<prefix) mapped=position;
            while(low<high) {size_t middle=low+(high-low)/2;if(oldpos[middle]<mapped)low=middle+1;else high=middle;}
            if(low<outline.count && oldpos[low]==mapped) pending_folds[i]=heading_expanded(low);
        }
    }
    free(oldpos);free(newpos);
}

static int same_heading_structure(const SASOutline *fresh) {
    size_t i;
    if (fresh->count != outline.count) return 0;
    for (i = 0; i < fresh->count; ++i)
        if (fresh->entries[i].level != outline.entries[i].level ||
            fresh->entries[i].parent_index != outline.entries[i].parent_index) return 0;
    return 1;
}

static int matches_section_filter(const wchar_t *title, int query_length) {
    const wchar_t *end;
    size_t length = title ? wcslen(title) : 0;
    if (length < (size_t)query_length) return 0;
    end = title + length - query_length;
    for (; title <= end; ++title)
        if (CompareStringW(LOCALE_USER_DEFAULT, NORM_IGNORECASE, title, query_length,
            section_filter, query_length) == CSTR_EQUAL) return 1;
    return 0;
}

static void select_search_result(int next) {
    HTREEITEM item = next ? TreeView_GetSelection(tree) : NULL;
    if (item) item = TreeView_GetNextSibling(tree, item);
    if (!item) item = TreeView_GetRoot(tree);
    if (!item) return;
    TreeView_SelectItem(tree, item);
    TreeView_EnsureVisible(tree, item);
}

static void display_outline(void) {
    size_t i, sections = 0, subsections = 0;
    int query_length = (int)wcslen(section_filter);
    wchar_t status[160];
    rebuilding = 1;
    current_item = NULL;
    SendMessageW(tree, WM_SETREDRAW, FALSE, 0);
    SendMessageW(tree, TVM_DELETEITEM, 0, (LPARAM)TVI_ROOT);
    for (i = 0; i < outline.count; ++i) {
        const SASOutlineEntry *entry = &outline.entries[i];
        TVINSERTSTRUCTW insert = {0};
        wchar_t *title = wide_title(entry->title, last_codepage);
        items[i] = NULL;
        if (query_length && !matches_section_filter(title, query_length)) { free(title); continue; }
        /* Search results use document order and keep their source entry IDs. */
        insert.hParent = !query_length && entry->parent_index >= 0 ? items[entry->parent_index] : TVI_ROOT;
        insert.hInsertAfter = TVI_LAST;
        insert.item.mask = TVIF_TEXT | TVIF_PARAM | TVIF_STATE;
        insert.item.pszText = title ? title : L"(title unavailable)";
        insert.item.lParam = (LPARAM)i;
        insert.item.stateMask = TVIS_BOLD | TVIS_STATEIMAGEMASK;
        insert.item.state = (entry->kind == SAS_OUTLINE_SECTION ? TVIS_BOLD : 0) |
            INDEXTOSTATEIMAGEMASK(outline_lock(i)?2:1);
        items[i] = (HTREEITEM)SendMessageW(tree, TVM_INSERTITEMW, 0, (LPARAM)&insert);
        free(title);
        if (entry->kind == SAS_OUTLINE_SECTION) ++sections; else ++subsections;
    }
    if (!query_length)
        for (i = 0; i + 1 < outline.count; ++i)
            if (outline.entries[i + 1].parent_index == (int)i)
                SendMessageW(tree, TVM_EXPAND, TVE_EXPAND, (LPARAM)items[i]);
    restore_folds();
    SendMessageW(tree, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(tree, NULL, TRUE);
    rebuilding = 0;
    if (query_length) {
        outline_notice(sections || subsections ? L"Enter: 다음 결과 · Esc: 검색 지우기" : L"일치하는 섹션이 없습니다.");
    } else if (outline.count) {
        wsprintfW(status, L"%u sections  |  %u subsections", (unsigned)sections, (unsigned)subsections);
        outline_notice(compact ? L"" : status);
    } else {
        outline_notice(compact ? L"No SAS sections. Add a heading with /* # Title */." :
            L"No section comments found.\nCheck the minimum counts below.");
    }
    update_current_item();
    if (query_length) select_search_result(0);
}

static void refresh_outline(int force) {
    HWND view;
    LRESULT buffer, length;
    char *text;
    SASOutline fresh;
    size_t i;
    UINT codepage;
    if (!panel || shutting_down || rebuilding || renaming) return;
    if (pressed_item) { SetTimer(panel, REFRESH_TIMER, OUTLINE_IDLE_MS, NULL); return; }
    if (!force && tab_pending) {
        DWORD elapsed = GetTickCount() - tab_activated;
        if ((GetKeyState(VK_CONTROL) & 0x8000) || elapsed < TAB_IDLE_MS) {
            SetTimer(panel, REFRESH_TIMER, 60, NULL); return;
        }
    }
    if (!force && outline_edit_pending) {
        DWORD elapsed = GetTickCount() - outline_last_edit;
        if (elapsed < OUTLINE_IDLE_MS) { SetTimer(panel, REFRESH_TIMER, OUTLINE_IDLE_MS - elapsed, NULL); return; }
    }
    KillTimer(panel, REFRESH_TIMER);
    if (!force && !IsWindowVisible(panel)) return;
    outline_edit_pending = 0;
    tab_pending = 0;
    dirty = 0;
    view = active_view();
    buffer = SendMessageW(npp.npp, NPPM_GETCURRENTBUFFERID, 0, 0);
    if (!is_sas()) {
        clear_outline();
        outline_notice(L"The SAS outline is available for SAS documents.");
        return;
    }
    length = SendMessageW(view, SCI_GETLENGTH, 0, 0);
    if (length < 0 || length > MAX_TEXT_BYTES) {
        clear_outline();
        outline_notice(L"Outline supports files up to 64 MB.");
        return;
    }
    text = (char *)malloc((size_t)length + 1);
    if (!text) {
        clear_outline();
        outline_notice(L"Not enough memory to refresh."); return;
    }
    SendMessageW(view, SCI_GETTEXT, (WPARAM)length + 1, (LPARAM)text);
    text[length] = 0;
    codepage = (UINT)SendMessageW(view, SCI_GETCODEPAGE, 0, 0);
    if (last_text && parsed_buffer == buffer && parsed_view == view && last_codepage == codepage &&
        last_length == (size_t)length && !memcmp(last_text, text, (size_t)length)) {
        free(text); restore_folds(); update_current_item(); return;
    }
    if (!sas_outline_parse_with_options(text, (size_t)length, &parse_options, &fresh)) {
        free(text);
        clear_outline();
        outline_notice(L"Could not parse the outline.");
        return;
    }
    /* A renamed title does not require destroying and rebuilding the tree. */
    if (parsed_buffer == buffer && parsed_view == view && last_codepage == codepage && same_heading_structure(&fresh)) {
        int horizontal = GetScrollPos(tree, SB_HORZ);
        int refilter = 0;
        ExpandExclusion *p;
        if(!pending_folds) for(p=expand_exclusions;p;p=p->next) if(p->buffer==parsed_buffer) {
            size_t j,n=0;
            for(j=0;j<outline.count;++j) if(outline.entries[j].level==p->level && !strcmp(outline.entries[j].title,p->title)) {
                if(n++==p->occurrence) {
                    if(strcmp(p->title,fresh.entries[j].title)) {
                        char *title=(char *)malloc(strlen(fresh.entries[j].title)+1);
                        if(title) {strcpy(title,fresh.entries[j].title);free(p->title);p->title=title;}
                    }
                    break;
                }
            }
        }
        if(!pending_folds) for(i=0;i<outline.count;++i)
            if(strcmp(outline.entries[i].title,fresh.entries[i].title))
                update_locked_heading_title(i,fresh.entries[i].title);
        rebuilding = 1;
        SendMessageW(tree, WM_SETREDRAW, FALSE, 0);
        for (i = 0; i < fresh.count; ++i) if (strcmp(fresh.entries[i].title, outline.entries[i].title)) {
            if (section_filter[0]) { refilter = 1; break; }
            TVITEMW item = {0}; wchar_t *title = wide_title(fresh.entries[i].title, codepage);
            if (title) { item.mask = TVIF_TEXT; item.hItem = items[i]; item.pszText = title;
                SendMessageW(tree, TVM_SETITEMW, 0, (LPARAM)&item); free(title); }
        }
        sas_outline_free(&outline);
        outline = fresh;
        free(last_text); last_text = text; last_length = (size_t)length;
        if (refilter) { display_outline(); return; }
        SendMessageW(tree, WM_SETREDRAW, TRUE, 0);
        SendMessageW(tree, WM_HSCROLL, MAKEWPARAM(SB_THUMBPOSITION, horizontal), 0);
        InvalidateRect(tree, NULL, FALSE); rebuilding = 0;
        restore_folds(); update_current_item();
        return;
    }
    if(parsed_buffer==buffer && parsed_view==view && last_codepage==codepage) {
        prune_outline_locks(buffer,&fresh);
        remember_editor_folds(&fresh,text,(size_t)length);
    } else collapse_new_items=0;
    SendMessageW(tree, WM_SETREDRAW, FALSE, 0);
    clear_outline();
    outline = fresh;
    last_text = text; last_length = (size_t)length;
    parsed_view = view; parsed_buffer = buffer;
    items = (HTREEITEM *)calloc(outline.count ? outline.count : 1, sizeof(HTREEITEM));
    if (!items) {
        clear_outline();
        SendMessageW(tree, WM_SETREDRAW, TRUE, 0);
        outline_notice(L"Not enough memory to display the outline.");
        return;
    }
    last_codepage = codepage;
    display_outline();
}

static void replace_outline_range(HWND view, size_t start, size_t end, const char *replacement, size_t caret) {
    SendMessageW(view, WM_SETREDRAW, FALSE, 0);
    SendMessageW(view, SCI_BEGINUNDOACTION, 0, 0);
    SendMessageW(view, SCI_SETSEL, start, end);
    SendMessageW(view, SCI_REPLACESEL, 0, (LPARAM)replacement);
    SendMessageW(view, SCI_ENDUNDOACTION, 0, 0);
    SendMessageW(view, SCI_SETSEL, caret, caret);
    SendMessageW(view, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(view, NULL, FALSE);
    dirty = 1;
    refresh_outline(1);
}

static void finish_tree_drag(int commit) {
    TVITEMW source_item = {0}, target_item = {0};
    HWND view = drag_view;
    LRESULT buffer = drag_buffer, length;
    char *snapshot = NULL, *replacement = NULL;
    size_t start, end, caret;
    int placement = drop_placement, children = drag_children, valid;
    source_item.mask = target_item.mask = TVIF_PARAM;
    source_item.hItem = pressed_item; target_item.hItem = drop_item;
    valid = commit && source_item.hItem && target_item.hItem &&
        SendMessageW(tree, TVM_GETITEMW, 0, (LPARAM)&source_item) &&
        SendMessageW(tree, TVM_GETITEMW, 0, (LPARAM)&target_item);
    cancel_tree_drag();
    if (!valid || dirty || !last_text || view != active_view() || view != parsed_view ||
        buffer != parsed_buffer || buffer != SendMessageW(npp.npp, NPPM_GETCURRENTBUFFERID, 0, 0) ||
        SendMessageW(view, SCI_GETREADONLY, 0, 0) ||
        SendMessageW(view, SCI_GETSELECTIONS, 0, 0) != 1 ||
        SendMessageW(view, SCI_SELECTIONISRECTANGLE, 0, 0)) return;
    length = SendMessageW(view, SCI_GETLENGTH, 0, 0);
    if (length < 0 || (size_t)length != last_length) return;
    snapshot = (char *)malloc(last_length + 1);
    if (!snapshot) return;
    SendMessageW(view, SCI_GETTEXT, last_length + 1, (LPARAM)snapshot);
    snapshot[last_length] = 0;
    if (memcmp(snapshot, last_text, last_length) ||
        !sas_outline_move_parsed_ex(snapshot, last_length, &outline,
                          (size_t)source_item.lParam, (size_t)target_item.lParam, placement, children,
                          &replacement, &start, &end, &caret)) {
        free(snapshot); return;
    }
    remember_folds((size_t)source_item.lParam, (size_t)target_item.lParam, placement, children, 0);
    replace_outline_range(view, start, end, replacement, caret);
    free(replacement); free(snapshot);
    SendMessageW(view, SCI_ENSUREVISIBLE,
        SendMessageW(view, SCI_LINEFROMPOSITION, caret, 0), 0);
    update_current_item();
}

static void jump_selected(void) {
    TVITEMW selected;
    size_t index;
    HWND target_view;
    int title_line, top_line;
    if (rebuilding || !tree) return;
    /* Never use stale positions after a document edit or tab switch. */
    if (dirty) { refresh_outline(1); }
    if (parsed_view != active_view() || parsed_buffer != SendMessageW(npp.npp, NPPM_GETCURRENTBUFFERID, 0, 0)) {
        refresh_outline(1); return;
    }
    memset(&selected, 0, sizeof(selected));
    selected.mask = TVIF_PARAM;
    selected.hItem = (HTREEITEM)SendMessageW(tree, TVM_GETNEXTITEM, TVGN_CARET, 0);
    if (!selected.hItem || !SendMessageW(tree, TVM_GETITEMW, 0, (LPARAM)&selected)) return;
    index = (size_t)selected.lParam;
    if (index >= outline.count) return;
    target_view = parsed_view;
    const SASOutlineEntry *entry = &outline.entries[index];
    title_line = entry->line;
    top_line = entry->hash_heading && entry->level == 1 ? entry->start_line : title_line;
    if (top_line != title_line)
        SendMessageW(target_view, SCI_ENSUREVISIBLE, (WPARAM)top_line, 0);
    SendMessageW(target_view, SCI_ENSUREVISIBLE, (WPARAM)title_line, 0);
    SendMessageW(target_view, SCI_GOTOLINE, (WPARAM)title_line, 0);
    SetFocus(target_view);
    /* Permit the heading to reach the top even in a short file. This
       changes the view's scroll range, not the document or saved settings. */
    SendMessageW(target_view, SCI_SETENDATLASTLINE, FALSE, 0);
    /* Run after caret/focus scrolling. Use the document line and subline 0
       so folding, annotations and pending word wrapping are handled by
       Scintilla, including reapplying the top position after wrapping. */
    SendMessageW(target_view, SCI_SCROLLVERTICAL, (WPARAM)top_line, 0);
    update_current_item();
}

static int section_editable(void) {
    return !dirty && last_text && parsed_view==active_view() &&
        parsed_buffer==SendMessageW(npp.npp,NPPM_GETCURRENTBUFFERID,0,0) &&
        !SendMessageW(parsed_view,SCI_GETREADONLY,0,0) &&
        SendMessageW(parsed_view,SCI_GETSELECTIONS,0,0)==1 &&
        !SendMessageW(parsed_view,SCI_SELECTIONISRECTANGLE,0,0);
}

static int shift_outline_section(size_t index, int delta) {
    size_t start, end;
    char *snapshot, *replacement = NULL;
    int children = move_children_checked(), changed = 0;
    HWND view = parsed_view;
    if (!section_editable() || (size_t)SendMessageW(view, SCI_GETLENGTH, 0, 0) != last_length) return 0;
    snapshot = (char *)malloc(last_length + 1);
    if (!snapshot) return 0;
    SendMessageW(view, SCI_GETTEXT, last_length + 1, (LPARAM)snapshot);
    if (!memcmp(snapshot, last_text, last_length)) {
        if (sas_outline_shift_section(snapshot, last_length, &outline, index, delta, children,
                                      &replacement, &start, &end)) {
            /* The source order is unchanged, so keep folds at their current indices. */
            remember_folds(index, index, SAS_OUTLINE_BEFORE, children, 0);
            replace_outline_range(view, start, end, replacement, start);
            changed = 1;
        } else {
            outline_notice(L"선택 범위에 # 형식이 아닌 제목이 있거나 1–6단계를 벗어납니다.");
        }
    }
    free(snapshot); free(replacement);
    return changed;
}

/* Both context actions validate the exact document snapshot before writing. */
static int edit_section(size_t index, const wchar_t *name) {
    size_t start,end,n=0; char *snapshot=NULL,*replacement=NULL; int result=0;
    if(!section_editable() || !sas_outline_range(last_text,last_length,&outline,index,name!=NULL,&start,&end)) return 0;
    if((size_t)SendMessageW(parsed_view,SCI_GETLENGTH,0,0)!=last_length) return 0;
    snapshot=(char *)malloc(last_length+1); if(!snapshot) return 0;
    SendMessageW(parsed_view,SCI_GETTEXT,last_length+1,(LPARAM)snapshot);
    if(memcmp(snapshot,last_text,last_length)) goto done;
    if(name) {
        BOOL used_default=FALSE; int bytes;
        UINT cp=last_codepage ? last_codepage : CP_ACP;
        const wchar_t *p=name; size_t len,tags=0,k;
        if(!wcschr(name,L'@')) for(k=0;outline.entries[index].title[k];++k)
            if(outline.entries[index].title[k]=='@') ++tags;
        while(*p==L' ' || *p==L'\t') ++p;
        len=wcslen(p);
        while(len && (p[len-1]==L' ' || p[len-1]==L'\t')) --len;
        if(!len || len>32767 || wcschr(p,L'\n') || wcschr(p,L'\r') || wcsstr(p,L"/*") || wcsstr(p,L"*/") || wcschr(p,L';')) goto done;
        bytes=WideCharToMultiByte(cp,cp==CP_UTF8 ? 0 : WC_NO_BEST_FIT_CHARS,p,(int)len,NULL,0,NULL,cp==CP_UTF8 ? NULL : &used_default);
        if(bytes<=0 || used_default) goto done;
        replacement=(char *)malloc((size_t)bytes+tags+2); if(!replacement) goto done;
        if(!WideCharToMultiByte(cp,cp==CP_UTF8 ? 0 : WC_NO_BEST_FIT_CHARS,p,(int)len,replacement,bytes,NULL,cp==CP_UTF8 ? NULL : &used_default) || used_default) goto done;
        n=(size_t)bytes;
        if(tags) {replacement[n++]=' ';memset(replacement+n,'@',tags);n+=tags;}
        replacement[n]=0;
        {
            SASOutline check={0}; char *candidate=(char *)malloc(last_length-(end-start)+n+1); int valid;
            if(!candidate) goto done;
            memcpy(candidate,snapshot,start); memcpy(candidate+start,replacement,n);
            memcpy(candidate+start+n,snapshot+end,last_length-end); candidate[last_length-(end-start)+n]=0;
            valid=sas_outline_parse_with_options(candidate,last_length-(end-start)+n,&parse_options,&check) &&
                check.count==outline.count && index<check.count && check.entries[index].level==outline.entries[index].level &&
                !strcmp(check.entries[index].title,replacement);
            sas_outline_free(&check); free(candidate); if(!valid) goto done;
        }
        if(n==end-start && !memcmp(snapshot+start,replacement,n)) { result=1; goto done; }
    }
    if(!name) remember_folds(index,0,0,1,1);
    SendMessageW(parsed_view,SCI_BEGINUNDOACTION,0,0);
    SendMessageW(parsed_view,SCI_SETSEL,start,end);
    SendMessageW(parsed_view,SCI_REPLACESEL,0,(LPARAM)(replacement ? replacement : ""));
    SendMessageW(parsed_view,SCI_ENDUNDOACTION,0,0);
    SendMessageW(parsed_view,SCI_SETSEL,start+n,start+n);
    dirty=1; SetTimer(panel,REFRESH_TIMER,30,NULL); result=1;
done:
    free(snapshot); free(replacement); return result;
}

static int copy_section(size_t index) {
    size_t start,end;char *snapshot;int matches;
    if(dirty || !last_text || parsed_view!=active_view() ||
        parsed_buffer!=SendMessageW(npp.npp,NPPM_GETCURRENTBUFFERID,0,0) ||
        !sas_outline_range(last_text,last_length,&outline,index,0,&start,&end) ||
        (size_t)SendMessageW(parsed_view,SCI_GETLENGTH,0,0)!=last_length) return 0;
    snapshot=(char *)malloc(last_length+1);if(!snapshot) return 0;
    SendMessageW(parsed_view,SCI_GETTEXT,last_length+1,(LPARAM)snapshot);
    matches=!memcmp(snapshot,last_text,last_length);free(snapshot);
    if(!matches) return 0;
    /* Scintilla owns encoding conversion and clipboard formats. Selection,
       caret, scroll position and source text are not changed by COPYRANGE. */
    SendMessageW(parsed_view,SCI_COPYRANGE,start,(LPARAM)end);
    return 1;
}

static void section_context_menu(LPARAM lp) {
    POINT pt; TVHITTESTINFO hit={0}; TVITEMW item={0}; HMENU menu; UINT command, edit_flags;
    cancel_tree_drag();
    if(dirty) refresh_outline(1);
    if(!items || !outline.count) return;
    pt.x=(short)LOWORD(lp); pt.y=(short)HIWORD(lp);
    if(pt.x==-1 && pt.y==-1) {
        RECT r; hit.hItem=(HTREEITEM)SendMessageW(tree,TVM_GETNEXTITEM,TVGN_CARET,0);
        if(!hit.hItem) return;
        *(HTREEITEM *)&r=hit.hItem;
        if(!SendMessageW(tree,TVM_GETITEMRECT,TRUE,(LPARAM)&r)) return;
        pt.x=r.left; pt.y=r.bottom; ClientToScreen(tree,&pt);
    } else {
        hit.pt=pt; ScreenToClient(tree,&hit.pt); SendMessageW(tree,TVM_HITTEST,0,(LPARAM)&hit);
        if(!(hit.flags & TVHT_ONITEM)) return;
    }
    item.mask=TVIF_PARAM; item.hItem=hit.hItem;
    if(!item.hItem || !SendMessageW(tree,TVM_GETITEMW,0,(LPARAM)&item) || (size_t)item.lParam>=outline.count) return;
    SendMessageW(tree,TVM_SELECTITEM,TVGN_CARET,(LPARAM)item.hItem);
    menu=CreatePopupMenu(); if(!menu) return;
    AppendMenuW(menu,MF_STRING,COPY_SECTION_ID,L"코드 복사 (하위 섹션 포함)");
    AppendMenuW(menu,MF_SEPARATOR,0,NULL);
    edit_flags=MF_STRING | (section_editable()?0:MF_GRAYED);
    AppendMenuW(menu,edit_flags,RENAME_SECTION_ID,L"이름 변경");
    if(outline.entries[item.lParam].hash_heading) {
        AppendMenuW(menu,edit_flags,INCREASE_SECTION_LEVEL_ID,L"# 추가 (한 단계 아래)");
        AppendMenuW(menu,edit_flags,DECREASE_SECTION_LEVEL_ID,L"# 제거 (한 단계 위)");
    }
    AppendMenuW(menu,edit_flags,DELETE_SECTION_ID,L"섹션 삭제 (하위 섹션 포함)");
    AppendMenuW(menu,MF_SEPARATOR,0,NULL);
    AppendMenuW(menu,MF_STRING | (expand_exclusion((size_t)item.lParam)?MF_CHECKED:0),EXCLUDE_EXPAND_ID,L"전체 펼치기에서 제외");
    AppendMenuW(menu,MF_STRING | (outline_lock((size_t)item.lParam)?MF_CHECKED:0),TOGGLE_LOCK_ID,
        outline_lock((size_t)item.lParam)?L"섹션 잠금 해제":L"현재 펼침 상태 잠금");
    /* Freeze the model while the popup's nested message loop is running. */
    renaming=1;
    command=TrackPopupMenu(menu,TPM_RETURNCMD | TPM_RIGHTBUTTON,pt.x,pt.y,0,panel,NULL);
    renaming=0; DestroyMenu(menu);
    if(command!=EXCLUDE_EXPAND_ID && command!=COPY_SECTION_ID && command!=TOGGLE_LOCK_ID && !section_editable()) return;
    if(command) SendMessageW(panel,WM_COMMAND,command,0);
}

static void reveal_index(size_t index) {
    HTREEITEM ancestor;
    if(index>=outline.count || !items || !items[index]) return;
    for (ancestor = TreeView_GetParent(tree, items[index]); ancestor; ancestor = TreeView_GetParent(tree, ancestor))
        SendMessageW(tree, TVM_EXPAND, TVE_EXPAND, (LPARAM)ancestor);
    SendMessageW(tree,TVM_SELECTITEM,TVGN_CARET,(LPARAM)items[index]);
    SendMessageW(tree,TVM_ENSUREVISIBLE,0,(LPARAM)items[index]);
}

static void search_sections(int next) {
    wchar_t query[sizeof(section_filter) / sizeof(section_filter[0])] = {0};
    size_t i;
    if (pressed_item || renaming) { SetTimer(panel, SEARCH_TIMER, 200, NULL); return; }
    KillTimer(panel, SEARCH_TIMER);
    GetWindowTextW(search_box, query, sizeof(query) / sizeof(query[0]));
    if (panel_tab == 1) {
        wcsncpy(macro_filter, query, sizeof(macro_filter) / sizeof(macro_filter[0]) - 1);
        macro_filter[sizeof(macro_filter) / sizeof(macro_filter[0]) - 1] = 0;
        sa_assist_filter_macros(macro_filter);
        return;
    }
    if (dirty) refresh_outline(1);
    if (!wcscmp(query, section_filter)) {
        if (next && query[0]) select_search_result(1);
        return;
    }
    if (!section_filter[0] && outline.count) {
        search_folds = (int *)malloc(outline.count * sizeof(*search_folds));
        if (!search_folds) { outline_notice(L"Not enough memory to filter the outline."); return; }
        for (i = 0; i < outline.count; ++i) search_folds[i] = heading_expanded(i);
    } else if (!query[0] && search_folds) {
        free(pending_folds);
        pending_folds = search_folds;
        pending_fold_count = outline.count;
        pending_fold_buffer = parsed_buffer;
        search_folds = NULL;
    }
    wcscpy(section_filter, query);
    EnableWindow(expand_button, !query[0]);
    EnableWindow(collapse_button, !query[0]);
    EnableWindow(expand_current_button, !query[0]);
    if (items) display_outline();
}

static const wchar_t *search_hint(void) {
    if (panel_tab == 1) return compact ? L"Find a macro" : L"매크로 이름 검색 · 클릭: 정의 위치로 이동";
    return compact ? L"Find a section" : L"섹션 제목 검색 · Enter: 다음 결과";
}

static void update_panel_search_hint(void) {
    if (!search_box) return;
    SendMessageW(search_box, 0x1501 /* EM_SETCUEBANNER */, TRUE, (LPARAM)search_hint());
    InvalidateRect(search_box, NULL, TRUE);
    if (outline_tab) InvalidateRect(outline_tab, NULL, TRUE);
    if (macro_tab) InvalidateRect(macro_tab, NULL, TRUE);
}

static void switch_panel_tab(int next) {
    if (!panel || (next != 0 && next != 1)) return;
    KillTimer(panel, SEARCH_TIMER);
    panel_tab = next;
    syncing_panel_search = 1;
    SetWindowTextW(search_box, next ? macro_filter : section_filter);
    syncing_panel_search = 0;
    update_panel_search_hint();
    if (next) {
        sa_assist_show_mode(5);
        sa_assist_filter_macros(macro_filter);
    } else {
        sa_assist_show_mode(0);
        if (dirty) refresh_outline(1);
        else if (items) display_outline();
    }
    layout_panel(panel);
}

static LRESULT CALLBACK search_proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
    LRESULT result;
    if(msg==WM_GETDLGCODE && (wp==VK_RETURN || wp==VK_ESCAPE)) return DLGC_WANTALLKEYS;
    if(msg==WM_KEYDOWN && wp==VK_RETURN) { search_sections(1); return 0; }
    if(msg==WM_KEYDOWN && wp==VK_ESCAPE) { SetWindowTextW(hwnd,L""); return 0; }
    if(msg==WM_CHAR && (wp==VK_RETURN || wp==VK_ESCAPE)) return 0;
    result = CallWindowProcW(original_search_proc, hwnd, msg, wp, lp);
    if (msg == WM_PAINT || msg == WM_PRINTCLIENT) {
        HDC dc = msg == WM_PAINT ? GetDC(hwnd) : (HDC)wp;
        RECT bounds;
        if (dc && GetClientRect(hwnd, &bounds)) {
            int focused = GetFocus() == hwnd;
            int enabled = IsWindowEnabled(hwnd);
            if (!focused && !GetWindowTextLengthW(hwnd)) {
                int saved = SaveDC(dc);
                HBRUSH fill = enabled ? search_brush : surface_brush;
                LRESULT margins = SendMessageW(hwnd, EM_GETMARGINS, 0, 0);
                RECT text_bounds = bounds;
                SelectObject(dc, ui_font ? ui_font : GetStockObject(DEFAULT_GUI_FONT));
                if (fill) FillRect(dc, &bounds, fill);
                text_bounds.left += LOWORD(margins); text_bounds.right -= HIWORD(margins);
                SetBkMode(dc, TRANSPARENT);
                SetTextColor(dc, enabled ? search_cue_color : high_contrast ? GetSysColor(COLOR_GRAYTEXT) :
                    mix_color(surface_color, text_color, 55));
                DrawTextW(dc, search_hint(), -1, &text_bounds, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
                RestoreDC(dc, saved);
            }
            if (search_brush && enabled && !high_contrast) {
                HBRUSH border = CreateSolidBrush(focused ? accent_color : mix_color(search_fill, accent_color, 64));
                if (border) { FrameRect(dc, &bounds, border); DeleteObject(border); }
            }
        }
        if (msg == WM_PAINT && dc) ReleaseDC(hwnd, dc);
    } else if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS || msg == WM_ENABLE) {
        InvalidateRect(hwnd, NULL, TRUE);
    }
    return result;
}

static HMENU compact_submenu(HMENU owner, const wchar_t *name) {
    HMENU popup = CreatePopupMenu();
    if (!popup) return NULL;
    if (AppendMenuW(owner, MF_POPUP, (UINT_PTR)popup, name)) return popup;
    DestroyMenu(popup);
    return NULL;
}

static void show_depth_menu(HWND hwnd) {
    HMENU menu = CreatePopupMenu();
    RECT button;
    int i, choice;
    wchar_t label[32];
    if (!menu) return;
    for (i = 0; i <= 6; ++i) {
        if (i) wsprintfW(label, L"Show through level %d", i);
        else lstrcpyW(label, L"All levels");
        AppendMenuW(menu, MF_STRING | (i == expand_limit_level ? MF_CHECKED : 0), COMPACT_DEPTH_FIRST + i, label);
    }
    GetWindowRect(depth_button, &button);
    choice = TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_LEFTALIGN,
                              button.left, button.bottom, hwnd, NULL);
    DestroyMenu(menu);
    if (choice) set_expand_depth(choice - COMPACT_DEPTH_FIRST);
}

static void show_compact_menu(HWND hwnd) {
    static const wchar_t *views[] = {L"Sections", L"Code Structure", L"Diagnostics", L"References", L"Macro Library", L"Current document macros"};
    HMENU menu = CreatePopupMenu(), modes, fonts;
    RECT button;
    int i, choice;
    wchar_t label[24];
    if (!menu) return;
    modes = compact_submenu(menu, L"Show");
    for (i = 0; modes && i < 6; ++i)
        AppendMenuW(modes, MF_STRING | (i == current_mode ? MF_CHECKED : 0), COMPACT_MODE_FIRST + i, views[i]);
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, EXPAND_CURRENT_ID, L"Expand Current Section");
    AppendMenuW(menu, MF_STRING | (move_children_checked() ? MF_CHECKED : 0), COMPACT_CHILDREN_ID, L"Adjust Child Heading Levels");
    fonts = compact_submenu(menu, L"Outline Font Size");
    for (i = 8; fonts && i <= 28; ++i) {
        wsprintfW(label, L"%d pt", i);
        AppendMenuW(fonts, MF_STRING | (i == font_size ? MF_CHECKED : 0), COMPACT_FONT_FIRST + i - 8, label);
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, DOCK_BUTTON_ID, L"Dock to Editor");
    AppendMenuW(menu, MF_STRING, COMPACT_SHORTCUTS_ID, L"Shortcuts…");
    AppendMenuW(menu, MF_STRING, COMPACT_SETTINGS_ID, L"SAS Settings…");
    GetWindowRect(compact_button, &button);
    choice = TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTALIGN, button.right, button.bottom, hwnd, NULL);
    DestroyMenu(menu);

    if (choice >= COMPACT_MODE_FIRST && choice < COMPACT_MODE_FIRST + 6) {
        sa_assist_show_mode(choice - COMPACT_MODE_FIRST);
    } else if (choice >= COMPACT_FONT_FIRST && choice <= COMPACT_FONT_FIRST + 20) {
        SendMessageW(font_size_control, CB_SETCURSEL, choice - COMPACT_FONT_FIRST, 0);
        SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(FONT_SIZE_ID, CBN_SELCHANGE), (LPARAM)font_size_control);
    } else if (choice == COMPACT_CHILDREN_ID) {
        SendDlgItemMessageW(hwnd, 205, BM_SETCHECK, move_children_checked() ? BST_UNCHECKED : BST_CHECKED, 0);
        sa_assist_command(MAKEWPARAM(205, BN_CLICKED), 0);
    } else if (choice == COMPACT_SETTINGS_ID) {
        sa_assist_settings();
    } else if (choice == COMPACT_SHORTCUTS_ID) {
        sa_shortcuts_show();
    } else if (choice) {
        SendMessageW(hwnd, WM_COMMAND, choice, 0);
    }
}

static INT_PTR CALLBACK panel_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case SA_OUTLINE_MODE_CHANGED:
        if ((int)wp == 5 && panel_tab != 1) {
            panel_tab = 1;
            syncing_panel_search = 1;
            SetWindowTextW(search_box, macro_filter);
            syncing_panel_search = 0;
        } else if ((int)wp != 5 && panel_tab == 1) {
            panel_tab = 0;
            syncing_panel_search = 1;
            SetWindowTextW(search_box, section_filter);
            syncing_panel_search = 0;
        }
        current_mode = (int)wp;
        ShowWindow(marker_column, current_mode || panel_tab ? SW_HIDE : SW_SHOW);
        update_panel_search_hint();
        if (compact) {
            int visible = current_mode ? SW_HIDE : SW_SHOW;
            EnableWindow(search_box, panel_tab == 1 || !current_mode);
            ShowWindow(depth_button, visible);
            ShowWindow(expand_button, visible);
            ShowWindow(collapse_button, visible);
        }
        layout_panel(hwnd);
        return TRUE;
    case SA_OUTLINE_FEEDBACK:
        if (compact) outline_notice((const wchar_t *)lp);
        return TRUE;
    case SA_OUTLINE_GET_RECOGNITION: {
        SaOutlineRecognition *options = (SaOutlineRecognition *)lp;
        if (!options) return FALSE;
        options->minimum_equals = parse_options.section_min_equals;
        options->minimum_stars = parse_options.subsection_min_stars;
        SetWindowLongPtrW(hwnd, DWLP_MSGRESULT, 1);
        return TRUE;
    }
    case SA_OUTLINE_SET_RECOGNITION: {
        const SaOutlineRecognition *options = (const SaOutlineRecognition *)lp;
        int saved;
        if (!options || options->minimum_equals < 3 || options->minimum_equals > 30 ||
            options->minimum_stars < 2 || options->minimum_stars > 30) return FALSE;
        if (parse_options.section_min_equals != options->minimum_equals ||
            parse_options.subsection_min_stars != options->minimum_stars) {
            parse_options.section_min_equals = options->minimum_equals;
            parse_options.subsection_min_stars = options->minimum_stars;
            free(last_text); last_text = NULL;
            dirty = 1;
            refresh_outline(1);
        }
        saved = save_settings();
        SetWindowLongPtrW(hwnd, DWLP_MSGRESULT, saved ? 1 : 2);
        return TRUE;
    }
    case WM_INITDIALOG: {
        WNDCLASSW marker_class={0};
        marker_class.lpfnWndProc=marker_column_proc;marker_class.hInstance=instance;marker_class.lpszClassName=L"SASOutlineCurrentColumn";
        marker_class.hCursor=LoadCursor(NULL,IDC_ARROW);RegisterClassW(&marker_class);
        marker_column=CreateWindowExW(0,marker_class.lpszClassName,L"",WS_CHILD|WS_VISIBLE,0,0,18,100,hwnd,(HMENU)111,instance,NULL);
        ui_font = make_font(hwnd, 10);
        if (sas_workspace_mode() != SAS_WORKSPACE_HOST) sas_files_create(npp, instance, hwnd, ui_font, settings_path);
        status_label = CreateWindowExW(0, L"STATIC", L"SAS Outline", WS_CHILD | WS_VISIBLE,
            8, 6, 230, 38, hwnd, NULL, instance, NULL);
        /* Owner-draw routes focus, press and repaint through the same renderer. */
        read_only_checked = 0;
        read_only_check = CreateWindowExW(0, L"BUTTON", L"Read only (off)",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 0, 0,
            hwnd, (HMENU)READ_ONLY_ID, instance, NULL);
        SendMessageW(read_only_check, WM_SETFONT, (WPARAM)ui_font, TRUE);
        sync_read_only();
        font_label = CreateWindowExW(0, L"STATIC", L"Font", WS_CHILD | WS_VISIBLE,
            8, 44, 180, 28, hwnd, NULL, instance, NULL);
        font_size_control = number_combo(hwnd, FONT_SIZE_ID, 8, 28, font_size);
        dock_button = CreateWindowExW(0, L"BUTTON", L"Dock to editor", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
            8, 128, 220, 28, hwnd, (HMENU)DOCK_BUTTON_ID, instance, NULL);
        SendMessageW(dock_button, WM_SETFONT, (WPARAM)ui_font, TRUE);
        expand_current_button=CreateWindowExW(0,L"BUTTON",L"현재 섹션 펼치기",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,0,0,140,28,hwnd,(HMENU)EXPAND_CURRENT_ID,instance,NULL);
        expand_limit_combo=CreateWindowExW(0,L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_VSCROLL|CBS_DROPDOWNLIST,0,0,250,252,hwnd,(HMENU)EXPAND_LIMIT_ID,instance,NULL);
        {
            int level;
            const wchar_t *choices[]={L"전체 펼치기 제한: 없음",L"# (1단계)부터 접기",L"## (2단계)부터 접기",L"### (3단계)부터 접기",L"#### (4단계)부터 접기",L"##### (5단계)부터 접기",L"###### (6단계)부터 접기"};
            for(level=0;level<=6;++level) SendMessageW(expand_limit_combo,CB_ADDSTRING,0,(LPARAM)choices[level]);
            SendMessageW(expand_limit_combo,CB_SETCURSEL,expand_limit_level,0);
            SendMessageW(expand_limit_combo,WM_SETFONT,(WPARAM)ui_font,TRUE);
        }
        search_box=CreateWindowExW(0,L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_BORDER|ES_AUTOHSCROLL,0,0,200,28,hwnd,(HMENU)SEARCH_ID,instance,NULL);
        SendMessageW(search_box,EM_SETLIMITTEXT,255,0);
        SendMessageW(search_box,EM_SETMARGINS,EC_LEFTMARGIN | EC_RIGHTMARGIN,MAKELPARAM(7,7));
        SendMessageW(search_box, 0x1501 /* EM_SETCUEBANNER */, TRUE, (LPARAM)search_hint());
        SendMessageW(search_box,WM_SETFONT,(WPARAM)ui_font,TRUE);
        outline_tab = CreateWindowExW(0, L"BUTTON", L"Outline",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 100, 28,
            hwnd, (HMENU)OUTLINE_TAB_ID, instance, NULL);
        macro_tab = CreateWindowExW(0, L"BUTTON", L"Macro",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 100, 28,
            hwnd, (HMENU)MACRO_TAB_ID, instance, NULL);
        SendMessageW(outline_tab, WM_SETFONT, (WPARAM)ui_font, TRUE);
        SendMessageW(macro_tab, WM_SETFONT, (WPARAM)ui_font, TRUE);
        if (compact) {
            theme_button = CreateWindowExW(0, L"BUTTON", L"Theme…",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 57, 28,
                hwnd, (HMENU)COMPACT_THEME_ID, instance, NULL);
            template_button = CreateWindowExW(0, L"BUTTON", L"Template…",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 74, 28,
                hwnd, (HMENU)COMPACT_TEMPLATE_ID, instance, NULL);
            compact_button = CreateWindowExW(0, L"BUTTON", L"Outline options",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 34, 28,
                hwnd, (HMENU)COMPACT_MENU_ID, instance, NULL);
            depth_button = CreateWindowExW(0, L"BUTTON", L"",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 78, 25,
                hwnd, (HMENU)COMPACT_DEPTH_ID, instance, NULL);
            update_depth_caption();
        }
        expand_button = CreateWindowExW(0, L"BUTTON", compact ? L"Expand all" : L"전체 펼치기",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 100, 28, hwnd, (HMENU)EXPAND_ID, instance, NULL);
        collapse_button = CreateWindowExW(0, L"BUTTON", compact ? L"Collapse all" : L"전체 접기",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 100, 28, hwnd, (HMENU)COLLAPSE_ID, instance, NULL);
        SendMessageW(collapse_button,WM_SETFONT,(WPARAM)ui_font,TRUE);
        SendMessageW(expand_button,WM_SETFONT,(WPARAM)ui_font,TRUE);
        SendMessageW(expand_current_button,WM_SETFONT,(WPARAM)ui_font,TRUE);
        original_search_proc=(WNDPROC)SetWindowLongPtrW(search_box,GWLP_WNDPROC,(LONG_PTR)search_proc);
        tree = CreateWindowExW(0, WC_TREEVIEWW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP |
            TVS_HASLINES | TVS_LINESATROOT | TVS_HASBUTTONS | TVS_SHOWSELALWAYS | TVS_DISABLEDRAGDROP | TVS_EDITLABELS,
            4, 48, 240, 400, hwnd, (HMENU)TREE_ID, instance, NULL);
        SendMessageW(status_label, WM_SETFONT, (WPARAM)(ui_font ? ui_font : GetStockObject(DEFAULT_GUI_FONT)), TRUE);
        SendMessageW(font_label, WM_SETFONT, (WPARAM)ui_font, TRUE);
        tree_wheel_remainder = 0;
        original_tree_proc = (WNDPROC)SetWindowLongPtrW(tree, GWLP_WNDPROC, (LONG_PTR)tree_proc);
        SendMessageW(tree,TVM_SETUNICODEFORMAT,TRUE,0);
        sa_assist_init(npp, instance, hwnd, tree, settings_path);
        if (compact) {
            ShowWindow(status_label, SW_HIDE);
            ShowWindow(font_label, SW_HIDE);
            ShowWindow(font_size_control, SW_HIDE);
            ShowWindow(dock_button, SW_HIDE);
            ShowWindow(expand_current_button, SW_HIDE);
            ShowWindow(expand_limit_combo, SW_HIDE);
        }
        apply_outline_font();
        apply_panel_colors(hwnd);
        layout_panel(hwnd);
        return TRUE;
    }
    case WM_CTLCOLORDLG:
        return (INT_PTR)sidebar_brush;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX: {
        int field = msg == WM_CTLCOLOREDIT || msg == WM_CTLCOLORLISTBOX;
        if (!sidebar_brush || !surface_brush) return FALSE;
        if ((HWND)lp == search_box && search_brush) {
            int enabled = IsWindowEnabled(search_box);
            SetTextColor((HDC)wp, enabled ? search_text : text_color);
            SetBkColor((HDC)wp, enabled ? search_fill : surface_color);
            return (INT_PTR)(enabled ? search_brush : surface_brush);
        }
        SetTextColor((HDC)wp, text_color);
        SetBkColor((HDC)wp, field ? surface_color : sidebar_color);
        return (INT_PTR)(field ? surface_brush : sidebar_brush);
    }
    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT *item = (const DRAWITEMSTRUCT *)lp;
        if (sas_files_draw_pin(item, text_color, surface_color, dark_background(surface_color))) return TRUE;
        if (item->CtlType != ODT_BUTTON) return FALSE;
        if (item->CtlID == READ_ONLY_ID) paint_read_only_check(item);
        else paint_panel_button(item);
        return TRUE;
    }
    case WM_SYSCOLORCHANGE:
    case WM_SETTINGCHANGE:
        apply_panel_colors(hwnd);
        return FALSE;
    case WM_SIZE:
        layout_panel(hwnd);
        return TRUE;
    case SA_REFRESH_REFERENCE_COLORS:
        sa_assist_visible_references();
        return TRUE;
    case REVEAL_MESSAGE:
        if((LRESULT)lp==SendMessageW(npp.npp,NPPM_GETCURRENTBUFFERID,0,0)) reveal_current_section();
        return TRUE;
    case SA_FILES_REFRESH:
        sas_files_refresh();
        layout_panel(hwnd);
        return TRUE;
    case WM_CONTEXTMENU:
        if (sas_files_context((HWND)wp, lp)) return TRUE;
        if (sa_assist_context((HWND)wp, lp)) return TRUE;
        if((HWND)wp==tree) { section_context_menu(lp); return TRUE; }
        break;
    case CLICK_JUMP_MESSAGE:
        if ((HTREEITEM)wp == (HTREEITEM)SendMessageW(tree, TVM_GETNEXTITEM, TVGN_CARET, 0) &&
            (LRESULT)lp == SendMessageW(npp.npp, NPPM_GETCURRENTBUFFERID, 0, 0)) jump_selected();
        return TRUE;
    case SYNC_READ_ONLY:
        sync_read_only();
        return TRUE;
    case WM_SHOWWINDOW:
        if (wp && !shutting_down) {
            sync_read_only();
            SetTimer(hwnd, REFRESH_TIMER, 30, NULL);
        }
        return FALSE;
    case WM_TIMER:
        if(wp==SEARCH_TIMER) search_sections(0);
        if (wp == REFRESH_TIMER) refresh_outline(0);
        if (wp == 42 && !pressed_item && !renaming) sa_assist_tick();
        return TRUE;
    case WM_NOTIFY: {
        NMHDR *header = (NMHDR *)lp;
        if (header->hwndFrom == tree) {
            if(header->code==TVN_BEGINLABELEDITW) {
                NMTVDISPINFOW *info=(NMTVDISPINFOW *)lp;
                int allowed=section_editable() && (size_t)info->item.lParam<outline.count;
                renaming=allowed; rename_index=(size_t)info->item.lParam;
                SetWindowLongPtrW(hwnd,DWLP_MSGRESULT,!allowed); return TRUE;
            }
            if(header->code==TVN_ENDLABELEDITW) {
                NMTVDISPINFOW *info=(NMTVDISPINFOW *)lp;
                if(renaming && info->item.pszText && !edit_section(rename_index,info->item.pszText))
                    outline_notice(L"이름 변경 실패: 문서 변경 여부와 주석에 사용할 수 있는 제목인지 확인하세요.");
                renaming=0; SetTimer(hwnd,REFRESH_TIMER,30,NULL);
                SetWindowLongPtrW(hwnd,DWLP_MSGRESULT,FALSE); return TRUE;
            }
            if (header->code == NM_CUSTOMDRAW) {
                NMTVCUSTOMDRAW *draw = (NMTVCUSTOMDRAW *)lp;
                LRESULT result = CDRF_DODEFAULT;
                if (draw->nmcd.dwDrawStage == CDDS_PREPAINT) {
                    result = CDRF_NOTIFYITEMDRAW;
                }
                else if (draw->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
                    TVITEMW painted = {0}; int native_selection;
                    painted.mask = TVIF_PARAM | TVIF_STATE;
                    painted.stateMask = TVIS_DROPHILITED;
                    painted.hItem = (HTREEITEM)draw->nmcd.dwItemSpec;
                    SendMessageW(tree, TVM_GETITEMW, 0, (LPARAM)&painted);
                    native_selection = (painted.state & TVIS_DROPHILITED) ||
                        ((draw->nmcd.uItemState & CDIS_SELECTED) && (GetFocus() == tree || GetFocus() == search_box));
                    if (native_selection && ((painted.state & TVIS_DROPHILITED) ||
                        (HTREEITEM)draw->nmcd.dwItemSpec != current_item)) {
                        draw->clrText = GetSysColor(COLOR_HIGHLIGHTTEXT);
                        draw->clrTextBk = GetSysColor(COLOR_HIGHLIGHT);
                        result = CDRF_NEWFONT;
                    } else {
                        /* A previous click must not look like the current
                           section while the editor caret has moved elsewhere. */
                        draw->nmcd.uItemState &= ~(CDIS_SELECTED | CDIS_FOCUS | CDIS_HOT);
                        if (!high_contrast && (size_t)painted.lParam < outline.count) {
                            COLORREF background = (COLORREF)SendMessageW(tree, TVM_GETBKCOLOR, 0, 0);
                            int level = outline.entries[painted.lParam].level;
                            if (background == CLR_NONE || background == CLR_DEFAULT) background = GetSysColor(COLOR_WINDOW);
                            draw->clrText = hierarchy_text_color(level, background);
                            draw->clrTextBk = background;
                            size_t at_count = title_at_count(outline.entries[painted.lParam].title);
                            if (at_count) {
                                draw->clrText = at_count==1 ? RGB(255,255,255) : RGB(24,24,40);
                                draw->clrTextBk = title_highlight_colors[at_count - 1];
                            }
                            draw->nmcd.uItemState &= ~CDIS_HOT;
                            result = CDRF_NEWFONT;
                        }
                    }
                }
                SetWindowLongPtrW(hwnd, DWLP_MSGRESULT, result);
                return TRUE;
            }
            if (header->code == TVN_ITEMEXPANDEDW || header->code == TVN_ITEMEXPANDEDA) {
                if(!rebuilding) {
                    NMTREEVIEWW *change=(NMTREEVIEWW *)lp;TVITEMW item={0};
                    item.mask=TVIF_PARAM|TVIF_STATE;item.stateMask=TVIS_EXPANDED;item.hItem=change->itemNew.hItem;
                    if(SendMessageW(tree,TVM_GETITEMW,0,(LPARAM)&item) && (size_t)item.lParam<outline.count) {
                        OutlineLock *lock=outline_lock((size_t)item.lParam);
                        if(lock) lock->expanded=(item.state&TVIS_EXPANDED)!=0;
                    }
                }
                update_current_item(); return TRUE;
            }
            if (header->code == NM_DBLCLK) { jump_selected(); return TRUE; }
            if (header->code == TVN_KEYDOWN && ((NMTVKEYDOWN *)lp)->wVKey == VK_RETURN) {
                jump_selected(); return TRUE;
            }
        }
        return FALSE;
    }
    case WM_COMMAND:
        if (sas_files_command(wp)) return TRUE;
        if (LOWORD(wp) == OUTLINE_TAB_ID && HIWORD(wp) == BN_CLICKED) {
            switch_panel_tab(0); return TRUE;
        }
        if (LOWORD(wp) == MACRO_TAB_ID && HIWORD(wp) == BN_CLICKED) {
            switch_panel_tab(1); return TRUE;
        }
        if (LOWORD(wp) == READ_ONLY_ID && HIWORD(wp) == BN_CLICKED) {
            toggle_read_only();
            return TRUE;
        }
        if (LOWORD(wp) == COMPACT_MENU_ID) { show_compact_menu(hwnd); return TRUE; }
        if (LOWORD(wp) == COMPACT_DEPTH_ID) { show_depth_menu(hwnd); return TRUE; }
        if (LOWORD(wp) == COMPACT_TEMPLATE_ID) {
            sas_choose_template(npp, hwnd);
            return TRUE;
        }
        if (LOWORD(wp) == COMPACT_THEME_ID) {
            SendMessageW(npp.npp, NPPM_MENUCOMMAND, 0, IDM_LANGSTYLE_CONFIG_DLG);
            return TRUE;
        }
        if (!compact && LOWORD(wp)==200 && HIWORD(wp)==CBN_SELCHANGE) {
            int mode_choice=(int)SendDlgItemMessageW(hwnd,200,CB_GETCURSEL,0,0);
            int visible=(mode_choice==0 || mode_choice==5) ? SW_SHOW : SW_HIDE;
            ShowWindow(search_box,visible); ShowWindow(collapse_button,visible); ShowWindow(expand_button,visible);
            ShowWindow(expand_current_button,visible);
            ShowWindow(expand_limit_combo,visible);
            ShowWindow(marker_column,mode_choice==0 ? SW_SHOW : SW_HIDE);
        }
        if (LOWORD(wp) == SEARCH_ID && HIWORD(wp) == EN_CHANGE) {
            if (syncing_panel_search) return TRUE;
            if (GetWindowTextLengthW(search_box)) SetTimer(hwnd, SEARCH_TIMER, 200, NULL);
            else search_sections(0);
            return TRUE;
        }
        if(LOWORD(wp)==COLLAPSE_ID) { collapse_all(); return TRUE; }
        if(LOWORD(wp)==EXPAND_ID) { expand_all(); return TRUE; }
        if(LOWORD(wp)==EXPAND_CURRENT_ID) { expand_current_section(); return TRUE; }
        if(LOWORD(wp)==COPY_SECTION_ID) {
            TVITEMW item={0};item.mask=TVIF_PARAM;
            item.hItem=(HTREEITEM)SendMessageW(tree,TVM_GETNEXTITEM,TVGN_CARET,0);
            if(item.hItem && SendMessageW(tree,TVM_GETITEMW,0,(LPARAM)&item) && !copy_section((size_t)item.lParam))
                outline_notice(L"코드가 변경되었습니다. 아웃라인 갱신 후 다시 복사하세요.");
            return TRUE;
        }
        if(LOWORD(wp)==EXPAND_LIMIT_ID && HIWORD(wp)==CBN_SELCHANGE) {
            set_expand_depth((int)SendMessageW(expand_limit_combo, CB_GETCURSEL, 0, 0));
            return TRUE;
        }
        if(LOWORD(wp)==EXCLUDE_EXPAND_ID) {
            TVITEMW item={0};item.mask=TVIF_PARAM;
            item.hItem=(HTREEITEM)SendMessageW(tree,TVM_GETNEXTITEM,TVGN_CARET,0);
            if(!dirty && item.hItem && SendMessageW(tree,TVM_GETITEMW,0,(LPARAM)&item))
                toggle_expand_exclusion((size_t)item.lParam);
            return TRUE;
        }
        if(LOWORD(wp)==TOGGLE_LOCK_ID) {
            TVITEMW item={0};item.mask=TVIF_PARAM;
            item.hItem=(HTREEITEM)SendMessageW(tree,TVM_GETNEXTITEM,TVGN_CARET,0);
            if(!dirty && item.hItem && SendMessageW(tree,TVM_GETITEMW,0,(LPARAM)&item))
                toggle_outline_lock((size_t)item.lParam);
            return TRUE;
        }
        if(LOWORD(wp)==RENAME_SECTION_ID || LOWORD(wp)==DELETE_SECTION_ID ||
           LOWORD(wp)==INCREASE_SECTION_LEVEL_ID || LOWORD(wp)==DECREASE_SECTION_LEVEL_ID) {
            TVITEMW item={0}; item.mask=TVIF_PARAM;
            item.hItem=(HTREEITEM)SendMessageW(tree,TVM_GETNEXTITEM,TVGN_CARET,0);
            if(section_editable() && item.hItem && SendMessageW(tree,TVM_GETITEMW,0,(LPARAM)&item)) {
                if(LOWORD(wp)==RENAME_SECTION_ID) SendMessageW(tree,TVM_EDITLABELW,0,(LPARAM)item.hItem);
                else if(LOWORD(wp)==DELETE_SECTION_ID) { edit_section((size_t)item.lParam,NULL); refresh_outline(1); }
                else if(shift_outline_section((size_t)item.lParam, LOWORD(wp)==INCREASE_SECTION_LEVEL_ID ? 1 : -1))
                    reveal_index((size_t)item.lParam);
            }
            return TRUE;
        }
        if (sa_assist_command(wp, lp)) return TRUE;
        if (LOWORD(wp) == DOCK_BUTTON_ID && HIWORD(wp) == BN_CLICKED) {
            restore_dock(); return TRUE;
        }
        if (HIWORD(wp) == CBN_SELCHANGE) {
            int choice = (int)SendMessageW((HWND)lp, CB_GETCURSEL, 0, 0);
            if (choice < 0) return TRUE;
            if (LOWORD(wp) == FONT_SIZE_ID) {
                font_size = clamp_int(choice + 8, 8, 28);
                apply_outline_font();
            } else return FALSE;
            save_settings();
            return TRUE;
        }
        if (LOWORD(wp) == IDOK) {
            jump_selected(); return TRUE;
        }
        if (LOWORD(wp) == IDCANCEL) {
            SendMessageW(npp.npp, NPPM_DMMHIDE, 0, (LPARAM)hwnd); return TRUE;
        }
        break;
    case WM_CLOSE:
        SendMessageW(npp.npp, NPPM_DMMHIDE, 0, (LPARAM)hwnd); return TRUE;
    case WM_DESTROY:
        sas_files_destroy();
        if(lock_images) { if(tree) SendMessageW(tree,TVM_SETIMAGELIST,TVSIL_STATE,0);ImageList_Destroy(lock_images);lock_images=NULL; }
        if(marker_column) {DestroyWindow(marker_column);marker_column=NULL;}
        UnregisterClassW(L"SASOutlineCurrentColumn",instance);
        KillTimer(hwnd,SEARCH_TIMER); free(pending_folds);pending_folds=NULL;
        free(search_folds); search_folds = NULL; section_filter[0] = 0;
        cancel_tree_drag();
        KillTimer(hwnd, REFRESH_TIMER);
        if (sidebar_brush) { DeleteObject(sidebar_brush); sidebar_brush = NULL; }
        if (surface_brush) { DeleteObject(surface_brush); surface_brush = NULL; }
        if (search_brush) { DeleteObject(search_brush); search_brush = NULL; }
        if (ui_font) { DeleteObject(ui_font); ui_font = NULL; }
        if (outline_font) { DeleteObject(outline_font); outline_font = NULL; }
        panel = NULL; tree = NULL; status_label = NULL;
        read_only_check = NULL;
        compact_button = NULL; depth_button = NULL; theme_button = NULL; template_button = NULL;
        outline_tab = NULL; macro_tab = NULL;
        return TRUE;
    }
    return FALSE;
}

static void create_panel(void) {
    union { DLGTEMPLATE align; unsigned char bytes[128]; } template_storage;
    DLGTEMPLATE *dialog = (DLGTEMPLATE *)template_storage.bytes;
    INITCOMMONCONTROLSEX controls;
    if (panel || shutting_down) return;
    load_settings();
    controls.dwSize = sizeof(controls); controls.dwICC = ICC_TREEVIEW_CLASSES;
    InitCommonControlsEx(&controls);
    memset(&template_storage, 0, sizeof(template_storage));
    dialog->style = WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS | DS_CONTROL;
    dialog->dwExtendedStyle = WS_EX_CONTROLPARENT;
    dialog->cx = 180; dialog->cy = 400;
    panel = CreateDialogIndirectParamW(instance, dialog, npp.npp, panel_proc, 0);
    if (!panel || !tree) return;
    memset(&dock_data, 0, sizeof(dock_data));
    dock_data.client = panel;
    dock_data.name = L"SAS Outline";
    dock_data.dialog_id = 0;
    dock_data.mask = 0x10000000 | 0x08; /* Right dock, plugin draws its own colors. */
    dock_data.module_name = L"SASOutline.dll";
    SendMessageW(npp.npp, NPPM_MODELESSDIALOG, 0, (LPARAM)panel);
    SendMessageW(npp.npp, NPPM_DMMREGASDCKDLG, 0, (LPARAM)&dock_data);
}

static void __cdecl show_outline(void) {
    create_panel();
    if (!panel) return;
    SendMessageW(npp.npp, NPPM_DMMSHOW, 0, (LPARAM)panel);
    refresh_outline(1);
}
static void __cdecl hide_outline(void) {
    if (panel && !shutting_down) SendMessageW(npp.npp, NPPM_DMMHIDE, 0, (LPARAM)panel);
}
static void __cdecl toggle_outline(void) {
    if (shutting_down) return;
    /* Notepad++ hides the client itself when closing or changing dock tabs.
       The client style also works while the host is minimized or hidden. */
    if (panel && (GetWindowLongPtrW(panel, GWL_STYLE) & WS_VISIBLE)) hide_outline();
    else show_outline();
}
static void __cdecl restore_dock(void) {
    HWND client, container, tab;
    wchar_t class_name[64];
    show_outline();
    if (!panel || shutting_down) return;
    client = GetParent(panel);
    container = client ? GetParent(client) : NULL;
    /* 8.9.8 attaches a dock panel beneath IDC_CLIENT_TAB (1028). */
    if (!container || GetDlgCtrlID(client) != 1028) return;
    if (!(GetWindowLongPtrW(container, GWL_STYLE) & WS_POPUP)) return;
    tab = GetDlgItem(container, 1027);
    if (!tab || !GetClassNameW(tab, class_name, 64) || lstrcmpiW(class_name, WC_TABCONTROLW)) {
        outline_notice(L"Double-click the floating window title to dock.");
        return;
    }
    /* Use the native active-tab dock action; it moves only this panel, and
       preserves the previous dock location (right by default). No private
       C++ object layouts or docking-data fields are read or modified. */
    SendMessageW(tab, WM_LBUTTONDBLCLK, MK_LBUTTON, 0);
    if (GetParent(panel) == client)
        outline_notice(L"Double-click the floating window title to dock.");
}
static void __cdecl expand_all(void) {
    size_t i; show_outline();
    if (section_filter[0]) return;
    collapse_new_items=0;
    rebuilding=1; SendMessageW(tree,WM_SETREDRAW,FALSE,0);
    for (i = 0; i < outline.count; ++i) {
        if(outline_lock(i)) {
            continue;
        } else if(expand_limit_level && outline.entries[i].level>=expand_limit_level) {
            SendMessageW(tree,TVM_EXPAND,TVE_COLLAPSE,(LPARAM)items[i]);
        } else if(expand_exclusion(i)) {
            SendMessageW(tree,TVM_EXPAND,TVE_COLLAPSE,(LPARAM)items[i]);
            i=entry_span(i)-1;
        } else SendMessageW(tree, TVM_EXPAND, TVE_EXPAND, (LPARAM)items[i]);
    }
    rebuilding=0; SendMessageW(tree,WM_SETREDRAW,TRUE,0); InvalidateRect(tree,NULL,FALSE); update_current_item();
}
static void __cdecl collapse_all(void) {
    size_t i; show_outline();
    if (section_filter[0]) return;
    collapse_new_items=1;
    rebuilding=1; SendMessageW(tree,WM_SETREDRAW,FALSE,0);
    for (i = 0; i < outline.count; ++i)
        if(!outline_lock(i)) SendMessageW(tree, TVM_EXPAND, TVE_COLLAPSE, (LPARAM)items[i]);
    rebuilding=0; SendMessageW(tree,WM_SETREDRAW,TRUE,0); InvalidateRect(tree,NULL,FALSE); update_current_item();
}
static void expand_current_section(void) {
    HWND view=active_view();LRESULT line;size_t i,index=0,end;int found=0;
    if (section_filter[0]) return;
    refresh_outline(1);
    if(!is_sas() || !items || !outline.count || parsed_view!=view) return;
    line=SendMessageW(view,SCI_LINEFROMPOSITION,SendMessageW(view,SCI_GETCURRENTPOS,0,0),0);
    for(i=0;i<outline.count && outline.entries[i].start_line<=line;++i) {index=i;found=1;}
    if(!found) return;
    end=entry_span(index);
    rebuilding=1;SendMessageW(tree,WM_SETREDRAW,FALSE,0);
    for(i=index;i<end;++i) SendMessageW(tree,TVM_EXPAND,TVE_EXPAND,(LPARAM)items[i]);
    reveal_index(index);
    rebuilding=0;SendMessageW(tree,WM_SETREDRAW,TRUE,0);InvalidateRect(tree,NULL,FALSE);
    update_current_item();
}

static void __cdecl reveal_current_section(void) {
    LRESULT line; size_t i,index=0; int found=0;
    show_outline();
    SendDlgItemMessageW(panel,200,CB_SETCURSEL,0,0);
    SendMessageW(panel,WM_COMMAND,MAKEWPARAM(200,CBN_SELCHANGE),(LPARAM)GetDlgItem(panel,200));
    refresh_outline(1);
    if(!is_sas() || !items || !outline.count) return;
    line=SendMessageW(active_view(),SCI_LINEFROMPOSITION,SendMessageW(active_view(),SCI_GETCURRENTPOS,0,0),0);
    for(i=0;i<outline.count && outline.entries[i].start_line<=line;++i) {index=i;found=1;}
    if(found) { SetWindowTextW(search_box,L""); reveal_index(index); SetFocus(tree); update_current_item(); }
}

/* Honor the live shortcut in the SAS editor before competing accelerators.
   Alt combinations arrive as WM_SYSKEYDOWN. Other app threads, other
   documents and menu commands remain untouched. */
static LRESULT CALLBACK reveal_key_hook(int code,WPARAM wp,LPARAM lp) {
    if(code==HC_ACTION && wp==PM_REMOVE && !shutting_down && panel) {
        MSG *msg=(MSG *)lp;
        if((msg->message==WM_KEYDOWN || msg->message==WM_SYSKEYDOWN) &&
            (msg->hwnd==npp.main_view || msg->hwnd==npp.second_view) &&
            msg->wParam>0 && msg->wParam<=255) {
            ShortcutKey key={0};
            if(SendMessageW(npp.npp,NPPM_GETSHORTCUTBYCMDID,commands[20].command_id,(LPARAM)&key) &&
                key.key && key.key==msg->wParam &&
                !!key.ctrl==!!(GetKeyState(VK_CONTROL)&0x8000) &&
                !!key.shift==!!(GetKeyState(VK_SHIFT)&0x8000) &&
                !!key.alt==!!(GetKeyState(VK_MENU)&0x8000) && is_sas()) {
                if(!(msg->lParam & (1L<<30))) PostMessageW(panel,REVEAL_MESSAGE,0,SendMessageW(npp.npp,NPPM_GETCURRENTBUFFERID,0,0));
                msg->message=WM_NULL; msg->wParam=0; msg->lParam=0;
            }
        }
    }
    return CallNextHookEx(reveal_hook,code,wp,lp);
}

static void __cdecl toggle_sas_comment(void) {
    HWND view;
    LRESULT anchor, caret, length;
    size_t start, end, restored_caret = 0, replacement_length = 0;
    char *text, *replacement = NULL;
    int result, current_line;
    if (shutting_down) return;
    view = active_view();
    if (!is_sas()) { outline_notice(L"Comment shortcut is available for SAS files."); return; }
    if (SendMessageW(view, SCI_GETREADONLY, 0, 0)) {
        outline_notice(L"This document is read-only."); return;
    }
    if (SendMessageW(view, SCI_GETSELECTIONS, 0, 0) != 1 ||
        SendMessageW(view, SCI_SELECTIONISRECTANGLE, 0, 0)) {
        outline_notice(L"Select one continuous range of SAS code."); return;
    }
    anchor = SendMessageW(view, SCI_GETANCHOR, 0, 0);
    caret = SendMessageW(view, SCI_GETCURRENTPOS, 0, 0);
    current_line = anchor == caret;
    length = SendMessageW(view, SCI_GETLENGTH, 0, 0);
    if (length < 0 || length > MAX_TEXT_BYTES || anchor < 0 || caret < 0 || anchor > length || caret > length) return;
    start = (size_t)(anchor < caret ? anchor : caret);
    end = (size_t)(anchor > caret ? anchor : caret);
    text = (char *)malloc((size_t)length + 1);
    if (!text) return;
    SendMessageW(view, SCI_GETTEXT, (WPARAM)length + 1, (LPARAM)text);
    text[length] = 0;
    if (current_line) {
        /* Use the logical line, excluding its line ending and outer indentation.
           Byte offsets preserve the document's original encoding. */
        while (start && text[start - 1] != '\r' && text[start - 1] != '\n') --start;
        while (end < (size_t)length && text[end] != '\r' && text[end] != '\n') ++end;
        if (start == 0 && end >= 3 && (unsigned char)text[0] == 0xef &&
            (unsigned char)text[1] == 0xbb && (unsigned char)text[2] == 0xbf) start = 3;
        while (start < end && (text[start] == ' ' || text[start] == '\t')) ++start;
        while (end > start && (text[end - 1] == ' ' || text[end - 1] == '\t')) --end;
        if (start == end) { free(text); outline_notice(L"The current line is empty."); return; }
    }
    result = sas_comment_toggle(text, (size_t)length, start, end, &replacement, &replacement_length);
    if (result <= 0) {
        free(text);
        outline_notice(result == SAS_COMMENT_CONTEXT ?
            L"Select complete code and comments, outside strings or inline data." :
            result == SAS_COMMENT_NESTED ? L"Cannot wrap literal or invalid /* or */ pairs. Check the selected code." :
            L"Could not prepare the comment.");
        return;
    }
    if (current_line) {
        /* Keep a collapsed caret at the same original character. Positions in
           delimiters being removed are clamped to the surviving code. */
        restored_caret = (size_t)caret;
        if (restored_caret >= start) {
            if (result == SAS_COMMENT_FLATTENED) {
                size_t i;
                if (restored_caret > end) restored_caret = start + replacement_length + (restored_caret - end);
                else {
                    restored_caret += 2;
                    /* Validation guarantees every original delimiter pair in
                       this range was removed, so map byte positions directly. */
                    for (i = start; i + 1 < end && i < (size_t)caret; ++i) {
                        if ((text[i] == '/' && text[i + 1] == '*') || (text[i] == '*' && text[i + 1] == '/')) {
                            restored_caret -= (size_t)caret - i < 2 ? 1 : 2;
                            ++i;
                        }
                    }
                }
            } else if (result == SAS_COMMENT_ADDED) restored_caret += restored_caret > end ? 4 : 2;
            else if (restored_caret > end) restored_caret -= 4;
            else if (restored_caret < start + 2) restored_caret = start;
            else if (restored_caret > end - 2) restored_caret = end - 4;
            else restored_caret -= 2;
        }
    }
    free(text);
    SendMessageW(view, SCI_BEGINUNDOACTION, 0, 0);
    if (current_line) SendMessageW(view, SCI_SETSEL, (WPARAM)start, (LPARAM)end);
    SendMessageW(view, SCI_REPLACESEL, 0, (LPARAM)replacement);
    if (current_line) SendMessageW(view, SCI_SETSEL, (WPARAM)restored_caret, (LPARAM)restored_caret);
    else {
        /* Existing selections retain their full result and original direction. */
        SendMessageW(view, SCI_SETSEL, (WPARAM)(anchor > caret ? start + replacement_length : start),
            (LPARAM)(anchor > caret ? start : start + replacement_length));
    }
    SendMessageW(view, SCI_ENDUNDOACTION, 0, 0);
    free(replacement);
    dirty = 1;
    refresh_outline(1);
    outline_notice(result == SAS_COMMENT_FLATTENED ?
        L"Commented; inner comment markers removed. Undo restores the original inner comments." : current_line ? (result == SAS_COMMENT_ADDED ?
        L"Current line commented. Run this command again to uncomment." : L"Current line uncommented. Use Undo to restore.") :
        (result == SAS_COMMENT_ADDED ? L"Selection commented. Run this command again to uncomment." : L"Selection uncommented. Use Undo to restore."));
    SetFocus(view);
}

static void shift_heading_levels(int delta) {
    HWND view; LRESULT anchor, caret, length; size_t start, end, replacement_length;
    char *text, *replacement = NULL; int result;
    if (shutting_down) return;
    view = active_view();
    if (!is_sas() || SendMessageW(view, SCI_GETREADONLY, 0, 0) ||
        SendMessageW(view, SCI_GETSELECTIONS, 0, 0) != 1 || SendMessageW(view, SCI_SELECTIONISRECTANGLE, 0, 0)) return;
    anchor = SendMessageW(view, SCI_GETANCHOR, 0, 0); caret = SendMessageW(view, SCI_GETCURRENTPOS, 0, 0);
    length = SendMessageW(view, SCI_GETLENGTH, 0, 0);
    if (anchor == caret) { outline_notice(L"Select heading lines to change their levels together."); return; }
    if (length < 0 || length > MAX_TEXT_BYTES || anchor < 0 || caret < 0 || anchor > length || caret > length) return;
    start = (size_t)(anchor < caret ? anchor : caret); end = (size_t)(anchor > caret ? anchor : caret);
    text = (char *)malloc((size_t)length + 1); if (!text) return;
    SendMessageW(view, SCI_GETTEXT, (WPARAM)length + 1, (LPARAM)text); text[length] = 0;
    /* Act on every touched line; an endpoint at the next line's start
       excludes that line. Keep the resulting lines selected for repetition. */
    while (start && text[start - 1] != '\r' && text[start - 1] != '\n') --start;
    if (end && text[end - 1] != '\r' && text[end - 1] != '\n')
        while (end < (size_t)length && text[end] != '\r' && text[end] != '\n') ++end;
    result = sas_outline_shift_levels(text, (size_t)length, start, end, delta, &replacement, &replacement_length);
    free(text);
    if (result != 1) {
        outline_notice(result == -2 ? L"Level limit reached (1-6). The selected hierarchy is unchanged." :
            L"Select SAS hash heading comments, such as /* ## Title */."); return;
    }
    SendMessageW(view, WM_SETREDRAW, FALSE, 0);
    SendMessageW(view, SCI_BEGINUNDOACTION, 0, 0);
    SendMessageW(view, SCI_SETSEL, start, end);
    SendMessageW(view, SCI_REPLACESEL, 0, (LPARAM)replacement);
    SendMessageW(view, SCI_SETSEL, anchor > caret ? start + replacement_length : start,
        anchor > caret ? start : start + replacement_length);
    SendMessageW(view, SCI_ENDUNDOACTION, 0, 0);
    SendMessageW(view, WM_SETREDRAW, TRUE, 0); InvalidateRect(view,NULL,FALSE);
    free(replacement); dirty = 1; refresh_outline(1); SetFocus(view);
}
static void __cdecl increase_heading_levels(void) { shift_heading_levels(1); }
static void __cdecl decrease_heading_levels(void) { shift_heading_levels(-1); }
static void __cdecl select_section_code(void) {
    HWND view; LRESULT caret,length; char *text; size_t start,end;
    if(shutting_down) return;
    view=active_view();
    if(!is_sas() || SendMessageW(view,SCI_GETSELECTIONS,0,0)!=1 ||
        SendMessageW(view,SCI_SELECTIONISRECTANGLE,0,0)) return;
    caret=SendMessageW(view,SCI_GETCURRENTPOS,0,0); length=SendMessageW(view,SCI_GETLENGTH,0,0);
    if(caret<0 || length<0 || length>MAX_TEXT_BYTES || caret>length) return;
    text=(char *)malloc((size_t)length+1); if(!text) return;
    SendMessageW(view,SCI_GETTEXT,(WPARAM)length+1,(LPARAM)text); text[length]=0;
    if(sas_outline_select_section(text,(size_t)length,&parse_options,(size_t)caret,&start,&end)) {
        SendMessageW(view,SCI_ENSUREVISIBLE,SendMessageW(view,SCI_LINEFROMPOSITION,end,0),0);
        SendMessageW(view,SCI_SETSEL,start,end); SetFocus(view);
        SendMessageW(view,SCI_SCROLLCARET,0,0);
    }
    free(text);
}

BOOL WINAPI DllMain(HINSTANCE dll, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) { instance = dll; DisableThreadLibraryCalls(dll); }
    return TRUE;
}
__declspec(dllexport) BOOL __cdecl isUnicode(void) { return TRUE; }
__declspec(dllexport) const wchar_t *__cdecl getName(void) { return L"SAS Outline"; }
static void __cdecl workspace_structure(void) {
    if (compact) show_outline();
    sa_assist_structure();
}
static void __cdecl workspace_diagnostics(void) {
    if (compact) show_outline();
    sa_assist_diagnostics();
}
static void __cdecl workspace_references(void) {
    if (compact) show_outline();
    sa_assist_references();
}
static void __cdecl workspace_definition(void) {
    if (compact) show_outline();
    sa_assist_definition();
}

static void workspace_action(UINT action) {
    if (action == SAS_MENU_EXAMPLE) {
        wchar_t path[32768];
        DWORD length = GetEnvironmentVariableW(L"SAS_OUTLINE_PORTABLE_EXAMPLE", path, 32768);
        if (!length || length >= 32768 || !SendMessageW(npp.npp, NPPM_DOOPEN, 0, (LPARAM)path))
            outline_notice(L"Could not open the portable SAS example.");
        return;
    }
    show_outline();
    sa_assist_show_mode(action == SAS_MENU_LIBRARY ? 4 : 0);
}

__declspec(dllexport) void __cdecl setInfo(NppData data) { npp = data; compact = sas_workspace_mode() == SAS_WORKSPACE_MINIMAL; }
__declspec(dllexport) FuncItem *__cdecl getFuncsArray(int *count) {
    if (!commands[0].function) {
        lstrcpyW(commands[0].name, L"Show SAS Outline"); commands[0].function = show_outline;
        lstrcpyW(commands[1].name, L"Expand all sections"); commands[1].function = expand_all;
        lstrcpyW(commands[2].name, L"Collapse all sections"); commands[2].function = collapse_all;
        lstrcpyW(commands[3].name, L"Dock to editor"); commands[3].function = restore_dock;
        lstrcpyW(commands[4].name, L"Hide SAS Outline"); commands[4].function = hide_outline;
        lstrcpyW(commands[5].name, L"Toggle SAS comment (selection / line)");
        commands[5].function = toggle_sas_comment; commands[5].shortcut = &comment_shortcut;
        lstrcpyW(commands[6].name, L"SASOutline Settings"); commands[6].function = sa_assist_settings;
        lstrcpyW(commands[7].name, L"Complete SAS code / macro"); commands[7].function = sa_assist_complete; commands[7].shortcut = &complete_shortcut;
        lstrcpyW(commands[8].name, L"Go to SAS definition"); commands[8].function = workspace_definition; commands[8].shortcut = &definition_shortcut;
        lstrcpyW(commands[9].name, L"Find SAS references"); commands[9].function = workspace_references; commands[9].shortcut = &references_shortcut;
        lstrcpyW(commands[10].name, L"Show SAS structures"); commands[10].function = workspace_structure;
        lstrcpyW(commands[11].name, L"Show SAS diagnostics"); commands[11].function = workspace_diagnostics;
        lstrcpyW(commands[12].name, L"Format SAS selection (indentation)"); commands[12].function = sa_assist_format_selection;
        lstrcpyW(commands[13].name, L"Format SAS block (indentation)"); commands[13].function = sa_assist_format_block;
        lstrcpyW(commands[14].name, L"Format SAS document (indentation)"); commands[14].function = sa_assist_format_document;
        lstrcpyW(commands[15].name, L"Rescan SAS macro library"); commands[15].function = sa_assist_rescan;
        lstrcpyW(commands[16].name, L"SASOutline Shortcuts"); commands[16].function = sa_shortcuts_show; commands[16].shortcut = &shortcuts_shortcut;
        lstrcpyW(commands[17].name, L"Increase selected heading levels (#)"); commands[17].function = increase_heading_levels; commands[17].shortcut = &deeper_shortcut;
        lstrcpyW(commands[18].name, L"Decrease selected heading levels (#)"); commands[18].function = decrease_heading_levels; commands[18].shortcut = &shallower_shortcut;
        lstrcpyW(commands[19].name,L"Select section to next same/higher heading"); commands[19].function=select_section_code; commands[19].shortcut=&select_section_shortcut;
        lstrcpyW(commands[20].name,L"Reveal current section in outline"); commands[20].function=reveal_current_section; commands[20].shortcut=&reveal_shortcut;
        lstrcpyW(commands[21].name,L"New SAS file..."); commands[21].function=new_sas_file;
        lstrcpyW(commands[22].name,L"Show/hide SAS Outline"); commands[22].function=toggle_outline; commands[22].shortcut=&toggle_outline_shortcut;
        lstrcpyW(commands[23].name, L"Toggle read only"); commands[23].function = toggle_read_only; commands[23].shortcut = &read_only_shortcut;
        lstrcpyW(commands[24].name, L"Align macro assignments"); commands[24].function = sa_assist_align_assignments; commands[24].shortcut = &align_assignments_shortcut;
    }
    *count = COMMAND_COUNT; return commands;
}
__declspec(dllexport) LRESULT __cdecl messageProc(UINT msg, WPARAM wp, LPARAM lp) {
    (void)msg; (void)wp; (void)lp; return TRUE;
}
__declspec(dllexport) void __cdecl beNotified(NotificationPrefix *event) {
    if (!event || shutting_down) return;
    if(event->header.code==NPPN_FILECLOSED) {
        clear_expand_exclusions((LRESULT)event->header.idFrom);
        clear_outline_locks((LRESULT)event->header.idFrom);
    }
    sa_assist_notify(event);
    sa_shortcuts_notify(event);
    if (panel && sas_workspace_mode() != SAS_WORKSPACE_HOST &&
        (event->header.code == NPPN_BUFFERACTIVATED || event->header.code == NPPN_FILEOPENED ||
         event->header.code == NPPN_FILECLOSED || event->header.code == NPPN_FILESAVED ||
         event->header.code == NPPN_DOCORDERCHANGED || event->header.code == NPPN_FILERENAMED))
        PostMessageW(panel, SA_FILES_REFRESH, 0, 0);
    if (panel && (event->header.code == NPPN_BUFFERACTIVATED || event->header.code == NPPN_READONLYCHANGED ||
        event->header.code == SCN_FOCUSIN)) {
        /* Re-query the active buffer after Notepad++ finishes updating its views and menus. */
        PostMessageW(panel, SYNC_READ_ONLY, 0, 0);
    }
    if (event->header.code == NPPN_READY) { sa_shortcuts_init(npp, instance, commands, COMMAND_COUNT); add_view_menu(); add_file_menu(); show_outline(); sas_workspace_attach(npp, commands, workspace_action);
        if(!reveal_hook) reveal_hook=SetWindowsHookExW(WH_GETMESSAGE,reveal_key_hook,NULL,GetWindowThreadProcessId(npp.npp,NULL)); return; }
    if (panel && (event->header.code == NPPN_DARKMODECHANGED || event->header.code == NPPN_WORDSTYLESUPDATED ||
        event->header.code == NPPN_BUFFERACTIVATED)) {
        apply_panel_colors(panel);
        sas_workspace_refresh();
    }
    if (event->header.code == NPPN_NATIVELANGCHANGED) { add_view_menu(); add_file_menu(); sas_workspace_refresh(); return; }
    if (event->header.code == SCN_UPDATEUI || event->header.code == SCN_FOCUSIN) {
        if (panel && event->header.hwndFrom == active_view()) update_current_item();
        return;
    }
    if (event->header.code == NPPN_SHUTDOWN) {
        shutting_down = 1;
        clear_expand_exclusions(0);
        clear_outline_locks(0);
        if(reveal_hook) { UnhookWindowsHookEx(reveal_hook); reveal_hook=NULL; }
        sas_workspace_detach();
        sa_assist_shutdown();
        sa_shortcuts_shutdown();
        remove_view_menu();
        remove_file_menu();
        if (panel) {
            SendMessageW(npp.npp, NPPM_MODELESSDIALOG, 1, (LPARAM)panel);
            KillTimer(panel, REFRESH_TIMER);
            clear_outline();
            DestroyWindow(panel);
        }
        return;
    }
    if (event->header.code == NPPN_BUFFERACTIVATED || event->header.code == NPPN_LANGCHANGED || event->header.code == NPPN_FILESAVED ||
        (event->header.code == SCN_MODIFIED &&
         (event->modification_type & (SC_MOD_INSERTTEXT | SC_MOD_DELETETEXT)))) {
        dirty = 1;
        if (event->header.code == NPPN_BUFFERACTIVATED || event->header.code == NPPN_LANGCHANGED) {
            tab_pending = 1; tab_activated = GetTickCount();
        }
        outline_edit_pending = event->header.code == SCN_MODIFIED;
        if (outline_edit_pending) outline_last_edit = GetTickCount();
        if (event->header.code == NPPN_BUFFERACTIVATED || event->header.code == NPPN_LANGCHANGED) highlight_item(NULL);
        if (panel && IsWindowVisible(panel)) SetTimer(panel, REFRESH_TIMER,
            event->header.code == SCN_MODIFIED ? OUTLINE_IDLE_MS : tab_pending ? TAB_IDLE_MS : 30, NULL);
    }
}
