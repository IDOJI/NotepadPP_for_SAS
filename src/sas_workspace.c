#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <wchar.h>
#include "sas_workspace.h"

/* Pinned Notepad++ 8.9.8 Win32 command and plugin IDs. */
#define NPPM_HIDETOOLBAR (NPPMSG + 70)
#define NPPM_ISTOOLBARHIDDEN (NPPMSG + 71)
#define WORKSPACE_OPEN 0x53415301
#define WORKSPACE_PROPERTY L"SASOutline.PortableWorkspace"
#define WORKSPACE_SUBCLASS 1

typedef struct {
    UINT id;
    const wchar_t *caption;
} MenuItem;

static NppData npp;
static HMENU native_menu, workspace_menu;
static void (*run_action)(UINT);
static int owns_subclass;

int sas_workspace_mode(void) {
    wchar_t value[16];
    DWORD count = GetEnvironmentVariableW(L"SAS_OUTLINE_PORTABLE_MODE", value, 16);
    if (!count || count >= 16) return SAS_WORKSPACE_HOST;
    if (!wcscmp(value, L"minimal")) return SAS_WORKSPACE_MINIMAL;
    if (!wcscmp(value, L"full")) return SAS_WORKSPACE_FULL;
    return SAS_WORKSPACE_HOST;
}

static HMENU find_command_menu(HMENU menu, UINT id) {
    int i, count = GetMenuItemCount(menu);
    for (i = 0; i < count; ++i) {
        HMENU child, found;
        if (GetMenuItemID(menu, i) == id) return menu;
        child = GetSubMenu(menu, i);
        found = child ? find_command_menu(child, id) : NULL;
        if (found) return found;
    }
    return NULL;
}

static BOOL append_items(HMENU menu, const MenuItem *items, size_t count) {
    size_t i;
    for (i = 0; i < count; ++i) {
        const MenuItem *item = &items[i];
        wchar_t label[160];
        const wchar_t *name = item->caption;
        HMENU source;
        if (!item->id) {
            if (!AppendMenuW(menu, MF_SEPARATOR, 0, NULL)) return FALSE;
            continue;
        }
        source = find_command_menu(native_menu, item->id);
        if (source && GetMenuStringW(source, item->id, label, 160, MF_BYCOMMAND))
            name = label;
        if (!AppendMenuW(menu, MF_STRING, item->id, name)) return FALSE;
    }
    return TRUE;
}

static HMENU add_popup(HMENU parent, const wchar_t *caption) {
    HMENU popup = CreatePopupMenu();
    if (!popup) return NULL;
    if (AppendMenuW(parent, MF_POPUP, (UINT_PTR)popup, caption)) return popup;
    DestroyMenu(popup);
    return NULL;
}

#define ITEMS(menu, array) (menu && append_items(menu, array, sizeof(array) / sizeof((array)[0])))

static HMENU make_workspace_menu(FuncItem *commands) {
    const MenuItem files[] = {
        {41001, L"New SAS tab"}, {41002, L"Open…"}, {0, NULL},
        {41006, L"Save"}, {41008, L"Save As…"}, {41007, L"Save All"}, {0, NULL},
        {41003, L"Close Tab"}
    };
    const MenuItem encoding_items[] = {
        {45008, L"UTF-8"}, {45005, L"UTF-8 with BOM"}, {45007, L"UTF-16 LE"}, {45006, L"UTF-16 BE"},
        {45004, L"ANSI"}, {45063, L"Korean (Windows 949)"}, {45064, L"EUC-KR"}, {0, NULL},
        {45010, L"Convert to UTF-8"}, {45011, L"Convert to UTF-8 with BOM"},
        {45013, L"Convert to UTF-16 LE"}, {45012, L"Convert to UTF-16 BE"}, {45009, L"Convert to ANSI"}
    };
    const MenuItem line_endings[] = {{45001, L"Windows (CRLF)"}, {45002, L"Unix (LF)"}, {45003, L"Mac (CR)"}};
    const MenuItem editing[] = {
        {42003, L"Undo"}, {42004, L"Redo"}, {0, NULL}, {42001, L"Cut"}, {42002, L"Copy"},
        {42005, L"Paste"}, {42007, L"Select All"}, {0, NULL}, {commands[5].command_id, L"Toggle SAS Comment"}
    };
    const MenuItem searching[] = {
        {43001, L"Find…"}, {43003, L"Replace…"}, {43002, L"Find Next"},
        {43010, L"Find Previous"}, {43004, L"Go to Line…"}
    };
    const MenuItem viewing[] = {{commands[22].command_id, L"SAS Outline"}, {44023, L"Zoom In"},
        {44024, L"Zoom Out"}, {44033, L"Reset Zoom"}};
    const MenuItem appearance[] = {{IDM_LANGSTYLE_CONFIG_DLG, L"Choose SAS Theme…"}, {48011, L"Window Appearance…"}};
    const MenuItem sas[] = {
        {commands[21].command_id, L"New Named SAS File…"}, {SAS_MENU_EXAMPLE, L"Open Example"},
        {commands[7].command_id, L"Complete SAS Code"}, {0, NULL},
        {commands[6].command_id, L"SAS Settings…"}, {commands[16].command_id, L"Shortcuts…"}
    };
    const MenuItem navigation[] = {
        {SAS_MENU_SECTIONS, L"Sections"}, {commands[10].command_id, L"Code Structure"},
        {commands[11].command_id, L"Diagnostics"}, {commands[8].command_id, L"Go to Definition"},
        {commands[9].command_id, L"Find References"}, {commands[20].command_id, L"Reveal Current Section"}
    };
    const MenuItem formatting[] = {
        {commands[12].command_id, L"Indent Selection"}, {commands[13].command_id, L"Indent Block"},
        {commands[14].command_id, L"Indent Document"}, {commands[17].command_id, L"Increase Heading Level"},
        {commands[18].command_id, L"Decrease Heading Level"}, {commands[19].command_id, L"Select Section Code"},
        {commands[24].command_id, L"Align Macro Assignments"}
    };
    const MenuItem library[] = {{SAS_MENU_LIBRARY, L"Open Macro Library"}, {commands[15].command_id, L"Rescan Macro Library"}};
    HMENU bar = CreateMenu(), file, edit, search, view, tools, popup;
    if (!bar) return NULL;
    file = add_popup(bar, L"&File");
    edit = add_popup(bar, L"&Edit");
    search = add_popup(bar, L"&Search");
    view = add_popup(bar, L"&View");
    tools = add_popup(bar, L"S&AS");
    if (!ITEMS(file, files) || !ITEMS(edit, editing) || !ITEMS(search, searching) ||
        !ITEMS(view, viewing) || !ITEMS(tools, sas)) goto fail;
    popup = add_popup(file, L"Encoding");
    if (!ITEMS(popup, encoding_items)) goto fail;
    popup = add_popup(file, L"Line Endings");
    if (!ITEMS(popup, line_endings) || !AppendMenuW(file, MF_SEPARATOR, 0, NULL) ||
        !AppendMenuW(file, MF_STRING, 41011, L"Exit")) goto fail;
    popup = add_popup(view, L"Theme");
    if (!ITEMS(popup, appearance)) goto fail;
    popup = add_popup(tools, L"Navigate");
    if (!ITEMS(popup, navigation)) goto fail;
    popup = add_popup(tools, L"Format and Sections");
    if (!ITEMS(popup, formatting)) goto fail;
    popup = add_popup(tools, L"Macro Library");
    if (!ITEMS(popup, library)) goto fail;
    return bar;
fail:
    DestroyMenu(bar);
    return NULL;
}

static void update_popup(HMENU popup) {
    int i, count = GetMenuItemCount(popup);
    for (i = 0; i < count; ++i) {
        UINT id = GetMenuItemID(popup, i), state;
        HMENU source;
        if (!id || id == (UINT)-1) continue;
        source = find_command_menu(native_menu, id);
        if (!source) continue;
        state = GetMenuState(source, id, MF_BYCOMMAND);
        if (state != (UINT)-1) {
            EnableMenuItem(popup, id, MF_BYCOMMAND | (state & (MF_DISABLED | MF_GRAYED)));
            CheckMenuItem(popup, id, MF_BYCOMMAND | (state & MF_CHECKED));
        }
    }
}

void sas_workspace_refresh(void) {
    HMENU previous;
    if (!workspace_menu) return;
    previous = GetMenu(npp.npp);
    if (previous && previous != workspace_menu && SetMenu(npp.npp, workspace_menu))
        DrawMenuBar(npp.npp);
    if (!SendMessageW(npp.npp, NPPM_ISTOOLBARHIDDEN, 0, 0))
        SendMessageW(npp.npp, NPPM_HIDETOOLBAR, 0, TRUE);
}

static LRESULT CALLBACK workspace_proc(HWND hwnd, UINT message, WPARAM wp, LPARAM lp,
                                      UINT_PTR id, DWORD_PTR data) {
    (void)id;
    (void)data;
    if (message == WM_COPYDATA && lp) {
        const COPYDATASTRUCT *payload = (const COPYDATASTRUCT *)lp;
        if (payload->dwData == WORKSPACE_OPEN) {
            const wchar_t *path = (const wchar_t *)payload->lpData;
            size_t count = payload->cbData / sizeof(*path), length;
            if (!path || count < 2 || count > 32768 || payload->cbData % sizeof(*path)) return FALSE;
            for (length = 0; length < count && path[length]; ++length) {}
            if (length != count - 1) return FALSE;
            return SendMessageW(hwnd, NPPM_DOOPEN, 0, (LPARAM)path);
        }
    }
    if (workspace_menu && message == WM_INITMENUPOPUP && !HIWORD(lp)) update_popup((HMENU)wp);
    if (message == WM_COMMAND && !lp && !HIWORD(wp) &&
        LOWORD(wp) >= SAS_MENU_EXAMPLE && LOWORD(wp) <= SAS_MENU_SECTIONS) {
        run_action(LOWORD(wp));
        return 0;
    }
    if (message == WM_NCDESTROY) sas_workspace_detach();
    return DefSubclassProc(hwnd, message, wp, lp);
}

void sas_workspace_attach(NppData host, FuncItem *commands, void (*action)(UINT)) {
    int mode = sas_workspace_mode();
    if (!mode || owns_subclass) return;
    npp = host;
    run_action = action;
    if (!SetWindowSubclass(npp.npp, workspace_proc, WORKSPACE_SUBCLASS, 0)) return;
    owns_subclass = 1;
    if (mode == SAS_WORKSPACE_MINIMAL) {
        native_menu = (HMENU)SendMessageW(npp.npp, NPPM_GETMENUHANDLE, 1, 0);
        if (IsMenu(native_menu)) workspace_menu = make_workspace_menu(commands);
        if (workspace_menu) {
            SetMenu(npp.npp, workspace_menu);
            DrawMenuBar(npp.npp);
            sas_workspace_refresh();
        }
    }
    SetPropW(npp.npp, WORKSPACE_PROPERTY, (HANDLE)(INT_PTR)mode);
}

void sas_workspace_detach(void) {
    if (!owns_subclass) return;
    RemovePropW(npp.npp, WORKSPACE_PROPERTY);
    if (workspace_menu) {
        if (GetMenu(npp.npp) == workspace_menu) SetMenu(npp.npp, native_menu);
        DestroyMenu(workspace_menu);
        workspace_menu = NULL;
    }
    RemoveWindowSubclass(npp.npp, workspace_proc, WORKSPACE_SUBCLASS);
    owns_subclass = 0;
}
