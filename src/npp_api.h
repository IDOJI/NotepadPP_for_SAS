/* C representation of the public Notepad++ plugin ABI. See references in README. */
#ifndef SAS_NPP_API_H
#define SAS_NPP_API_H
#include <windows.h>
#include <stdint.h>

typedef struct { HWND npp, main_view, second_view; } NppData;
typedef struct { unsigned char ctrl, alt, shift, key; } ShortcutKey;
typedef struct {
    wchar_t name[64];
    void (__cdecl *function)(void);
    int command_id;
    unsigned char checked;
    ShortcutKey *shortcut;
} FuncItem;
typedef struct {
    HWND client;
    const wchar_t *name;
    int dialog_id;
    UINT mask;
    HICON icon;
    const wchar_t *extra;
    RECT float_rect;
    int previous_container;
    const wchar_t *module_name;
} DockData;

#define NPPMSG (WM_USER + 1000)
#define NPPM_GETCURRENTSCINTILLA (NPPMSG + 4)
#define NPPM_GETCURRENTLANGTYPE (NPPMSG + 5)
#define NPPM_GETNBOPENFILES (NPPMSG + 7)
#define NPPM_GETCURRENTDOCINDEX (NPPMSG + 23)
#define NPPM_ACTIVATEDOC (NPPMSG + 28)
#define NPPM_GETFULLPATHFROMBUFFERID (NPPMSG + 58)
#define NPPM_GETBUFFERIDFROMPOS (NPPMSG + 59)
#define NPPM_GETCURRENTVIEW (NPPMSG + 88)
#define NPPM_MODELESSDIALOG (NPPMSG + 12)
#define NPPM_GETMENUHANDLE (NPPMSG + 25)
#define NPPM_DMMSHOW (NPPMSG + 30)
#define NPPM_DMMHIDE (NPPMSG + 31)
#define NPPM_DMMREGASDCKDLG (NPPMSG + 33)
#define NPPM_GETPLUGINSCONFIGDIR (NPPMSG + 46)
#define NPPM_MENUCOMMAND (NPPMSG + 48)
#define NPPM_GETCURRENTBUFFERID (NPPMSG + 60)
#define NPPM_SETBUFFERLANGTYPE (NPPMSG + 65)
#define NPPM_DOOPEN (NPPMSG + 77)
#define NPPM_GETSHORTCUTBYCMDID (NPPMSG + 76)
#define IDM_EDIT_TOGGLEREADONLY 42028
#define IDM_LANGSTYLE_CONFIG_DLG 46001
#define IDM_SETTING_SHORTCUT_MAPPER 48009
#define NPPM_GETFILENAME (WM_USER + 3003)
#define NPPN_READY 1001
#define NPPN_FILEOPENED 1004
#define NPPN_FILECLOSED 1005
#define NPPN_DOCORDERCHANGED 1017
#define NPPN_FILERENAMED 1023
#define NPPN_FILESAVED 1008
#define NPPN_SHUTDOWN 1009
#define NPPN_BUFFERACTIVATED 1010
#define NPPN_LANGCHANGED 1011
#define NPPN_WORDSTYLESUPDATED 1012
#define NPPN_SHORTCUTREMAPPED 1013
#define NPPN_READONLYCHANGED 1016
#define NPPN_DARKMODECHANGED 1027
#define NPPN_NATIVELANGCHANGED 1031
#define SAS_LANGUAGE_ID 93

#define SCI_GETLENGTH 2006
#define SCI_GETCURRENTPOS 2008
#define SCI_GETANCHOR 2009
#define SCI_BEGINUNDOACTION 2078
#define SCI_ENDUNDOACTION 2079
#define SCI_GETREADONLY 2140
#define SCI_SETSEL 2160
#define SCI_SCROLLCARET 2169
#define SCI_REPLACESEL 2170
#define SCI_SELECTIONISRECTANGLE 2372
#define SCI_GETSELECTIONS 2570
#define SCI_GOTOLINE 2024
#define SCI_GETCODEPAGE 2137
#define SCI_LINEFROMPOSITION 2166
#define SCI_GETTEXT 2182
#define SCI_COPYRANGE 2419
#define SCI_ENSUREVISIBLE 2232
#define SCI_SETENDATLASTLINE 2277
/* Available in the Scintilla version bundled with Notepad++ 8.9.8. */
#define SCI_SCROLLVERTICAL 2817
#define SCN_MODIFIED 2008
#define SCN_UPDATEUI 2007
#define SCN_FOCUSIN 2028
#define SC_MOD_INSERTTEXT 1
#define SC_MOD_DELETETEXT 2
typedef struct {
    NMHDR header;
    intptr_t position;
    int ch;
    int modifiers;
    int modification_type;
    const char *text;
    intptr_t length;
    intptr_t lines_added;
} NotificationPrefix;

/* Notepad++ 64-bit public ABI: fail compilation if compiler packing differs. */
typedef char check_npp_data_size[(sizeof(NppData) == 24) ? 1 : -1];
typedef char check_func_item_size[(sizeof(FuncItem) == 152) ? 1 : -1];
typedef char check_dock_data_size[(sizeof(DockData) == 72) ? 1 : -1];
#endif
