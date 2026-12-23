/* All windows and buffers belong to this hidden test process. */
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <commctrl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "../src/sas_assist.h"
#include "../src/sas_scintilla.h"
#include "../src/sas_library.h"
static HWND host, view, second, panel, tree;
static char text[524288], undo_text[524288], candidates[32768], chosen[256];
static size_t anchor, caret, ta, tb;
static int notifying, ready, readonly, selections = 1, rectangular, language = SAS_LANGUAGE_ID, popup, groups, depth, failures, checks, folds;
static int native_completion, omit_modified, editor_focus = 1;
static int popup_shows;
static int test_eol_mode = SC_EOL_LF;
static int text_reads, indicator_clears, indicator_fills;
static size_t indicator_cleared_bytes;
static LRESULT id = 1; static int jump_line = -1;
static void check(int ok, const char *name) { ++checks; if (!ok) { ++failures; printf("FAIL assist: %s\n", name); printf("::error title=Assist host assertion failed::%s\n", name); } }
static void event(int code, int ch, size_t pos, intptr_t length, int type) {
    struct SCNotification e; memset(&e, 0, sizeof(e)); e.nmhdr.hwndFrom = view; e.nmhdr.code = code; e.ch = ch; e.position = pos; e.length = length; e.modificationType = type;
    if (ready && !(omit_modified && code == SCN_MODIFIED)) sa_assist_notify((NotificationPrefix *)&e);
}
static void edit(size_t a, size_t b, const char *s, size_t length) {
    size_t old = strlen(text), removed = b - a;
    if (a > b || b > old || old - removed + length >= sizeof(text)) { check(0, "valid native edit range"); return; }
    if (removed) { memmove(text + a, text + b, old - b + 1); event(SCN_MODIFIED, 0, a, (intptr_t)removed, SC_MOD_DELETETEXT); old -= removed; }
    if (length) { memmove(text + a + length, text + a, old - a + 1); memcpy(text + a, s, length); event(SCN_MODIFIED, 0, a, (intptr_t)length, SC_MOD_INSERTTEXT); }
    caret = anchor = a + length;
}
static LRESULT CALLBACK proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    if (w == host) switch (msg) {
    case NPPM_GETCURRENTSCINTILLA: *(int *)lp = 0; return 1;
    case NPPM_GETCURRENTLANGTYPE: *(int *)lp = language; return 1;
    case NPPM_GETCURRENTBUFFERID: return id;
    case NPPM_GETFILENAME: wcscpy((wchar_t *)lp, language ? L"test.sas" : L"test.txt"); return 1;
    case (NPPMSG + 113): *(int *)lp = 20; return 1;
    }
    if (w == view || w == second) switch (msg) {
    case SCI_GETLENGTH: return strlen(text);
    case SCI_GETRANGEPOINTER: return (LRESULT)(text + wp);
    case 2007: return wp < strlen(text) ? (unsigned char)text[wp] : 0;
    case SCI_GETTEXT: ++text_reads; if (wp && lp) { size_t n = strlen(text); if (n >= wp) n = wp - 1; memcpy((void *)lp, text, n); ((char *)lp)[n] = 0; } return strlen(text);
    case SCI_GETCURRENTPOS: return caret;
    case SCI_GETANCHOR: return anchor;
    case SCI_LINEFROMPOSITION: {
        size_t i, line = 0;
        for (i = 0; i < wp && text[i]; ++i) {
            if (text[i] == '\n' || (text[i] == '\r' && text[i + 1] != '\n')) ++line;
        }
        return line;
    }
    case SCI_GETLINEINDENTPOSITION: {
        size_t i = 0, line = 0;
        while (line < wp && text[i]) {
            if (text[i] == '\n' || (text[i] == '\r' && text[i + 1] != '\n')) ++line;
            ++i;
        }
        while (text[i] == ' ' || text[i] == '\t') ++i;
        return i;
    }
    case SCI_GETCODEPAGE: return CP_UTF8;
    case SCI_GETFOCUS: return editor_focus;
    case SCI_GETREADONLY: return readonly;
    case SCI_GETSELECTIONS: return selections;
    case SCI_SELECTIONISRECTANGLE: return rectangular;
    case SCI_GETEOLMODE: return test_eol_mode;
    case SCI_GETTABWIDTH: return 4;
    case SCI_GETINDENT: return 0;
    case SCI_SETSEL: anchor = wp; caret = lp; return 0;
    case SCI_SETTARGETRANGE: ta = wp; tb = lp; return 0;
    case SCI_REPLACETARGET: edit(ta, tb, (const char *)lp, wp); return wp;
    case SCI_BEGINUNDOACTION: if (!depth++) { strcpy(undo_text, text); ++groups; } return 0;
    case SCI_ENDUNDOACTION: --depth; return 0;
    case SCI_AUTOCACTIVE: return popup;
    case SCI_AUTOCCANCEL: popup = 0; return 0;
    case SCI_AUTOCSHOW: ++popup_shows; strcpy(candidates, (char *)lp); { char *newline = strchr(candidates, '\n'); size_t n = newline ? (size_t)(newline - candidates) : strlen(candidates); memcpy(chosen, candidates, n); chosen[n] = 0; } popup = 1; return 0;
    case SCI_AUTOCSELECT: { const char *p = candidates, *wanted = (const char *)lp; while (*p) {
        const char *end = strchr(p, '\n'); size_t n = end ? (size_t)(end - p) : strlen(p);
        if (n >= strlen(wanted) && !_strnicmp(p, wanted, strlen(wanted))) { memcpy(chosen, p, n); chosen[n] = 0; break; }
        if (!end) break; p = end + 1;
    } return 0; }
    case SCI_AUTOCGETCURRENTTEXT: if (lp) strcpy((char *)lp, chosen); return strlen(chosen);
    case SCI_GOTOLINE: jump_line = (int)wp; return 0;
    case SCI_SETFOLDLEVEL: ++folds; return 0;
    case SCI_INDICATORCLEARRANGE: ++indicator_clears; indicator_cleared_bytes += (size_t)lp; return 0;
    case SCI_INDICATORFILLRANGE: ++indicator_fills; return 0;
    case WM_CHAR: {
        char c = wp == '\r' ? '\n' : (char)wp; size_t a = anchor < caret ? anchor : caret, b = anchor > caret ? anchor : caret;
        if (!readonly) { edit(a, b, &c, 1); if (!notifying) { notifying = 1; event(SCN_CHARADDED, (int)wp, caret, 0, 0); notifying = 0; } }
        /* Notepad++ processes CHARADDED after notifying plugins. Its brief
           completion mode can replace a list shown inside that notification. */
        if (native_completion) SendMessageW(w, SCI_AUTOCSHOW, 1, (LPARAM)"CAT_DOCUMENT");
        return 0;
    }
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static void buffer_text(const char *s) { strcpy(text, s); anchor = caret = strlen(s); ++id; popup = 0; event(NPPN_BUFFERACTIVATED, 0, 0, 0, 0); sa_assist_refresh(); }
static void settle_completion(void) {
    sa_assist_test_advance_time(200);
    SendMessageW(view, WM_TIMER, RegisterWindowMessageW(L"SASOutline.CompleteAfterInput.v1"), 0);
}
static void type(const char *s) {
    /* Synthetic plain typing must not inherit modifiers held by the laptop
       user. SetKeyboardState changes only this test thread's key table. */
    BYTE keys[256] = {0}; SetKeyboardState(keys);
    while (*s) { if (*s == '\t' || *s == '\r') SendMessageW(view, WM_KEYDOWN, *s == '\t' ? VK_TAB : VK_RETURN, 0); SendMessageW(view, WM_CHAR, (unsigned char)*s++, 0); }
    settle_completion();
}
static void pump_completions(void) {
    MSG msg; UINT completion = RegisterWindowMessageW(L"SASOutline.CompleteAfterInput.v1");
    while (PeekMessageW(&msg, NULL, completion, completion, PM_REMOVE)) DispatchMessageW(&msg);
    settle_completion();
}
static void write_fixture(const wchar_t *path, const char *s) { HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL); DWORD wrote = 0; check(h != INVALID_HANDLE_VALUE, "create unique fixture without replacing files"); if (h != INVALID_HANDLE_VALUE) { WriteFile(h, s, (DWORD)strlen(s), &wrote, NULL); CloseHandle(h); } }
static int has_macro(SaLibrary *l, const char *name) {
    SaLibraryIndex *index = sa_library_acquire(l); int f, m, found = 0;
    if (index) for (f = 0; f < index->nf; ++f) for (m = 0; m < index->files[f].doc.nm; ++m)
        if (sa_equal(index->files[f].doc.macros[m].name, name)) found = 1;
    sa_library_release(index); return found;
}
static int wait_macro(SaLibrary *l, const char *name, int present) {
    int i; for (i = 0; i < 100; ++i) { if (has_macro(l, name) == present) return 1; Sleep(25); } return 0;
}
static void set_gate(SaLibrary *l, HANDLE started, HANDLE proceed) {
    EnterCriticalSection(&l->lock); l->test_scan_started = started; l->test_scan_continue = proceed; LeaveCriticalSection(&l->lock);
}
int main(void) {
    WNDCLASSW c; NppData data; HINSTANCE module = GetModuleHandleW(NULL); wchar_t dir[SA_PATH], ini[SA_PATH], file[SA_PATH]; SaLibrary lib; wchar_t paths[SA_LIBRARY_PATHS][SA_PATH] = {{0}}; int i, baseline;
    GetCurrentDirectoryW(SA_PATH - 80, dir); { wchar_t suffix[80]; _snwprintf(suffix, 80, L"\\tests\\assist-fixture-%lu-%lu", GetCurrentProcessId(), GetTickCount()); wcscat(dir, suffix); }
    check(CreateDirectoryW(dir, NULL), "isolated C/D-drive fixture directory"); _snwprintf(ini, SA_PATH, L"%s\\settings.ini", dir);
    WritePrivateProfileStringW(L"MacroLibrary", L"Path0", dir, ini);
    WritePrivateProfileStringW(L"Assist", L"Option10", L"1", ini);
    memset(&c, 0, sizeof(c)); c.lpfnWndProc = proc; c.hInstance = module; c.lpszClassName = L"AssistHiddenHost"; RegisterClassW(&c);
    host = CreateWindowW(c.lpszClassName, L"", WS_OVERLAPPED, 0, 0, 800, 600, NULL, NULL, module, NULL);
    c.lpszClassName = L"Scintilla"; RegisterClassW(&c);
    view = CreateWindowW(c.lpszClassName, L"", WS_CHILD, 0, 0, 300, 300, host, NULL, module, NULL);
    second = CreateWindowW(c.lpszClassName, L"", WS_CHILD, 0, 0, 300, 300, host, NULL, module, NULL);
    panel = CreateWindowW(L"STATIC", L"", WS_CHILD, 0, 0, 300, 500, host, NULL, module, NULL);
    tree = CreateWindowW(L"STATIC", L"", WS_CHILD, 0, 0, 300, 300, panel, NULL, module, NULL);
    data.npp = host; data.main_view = view; data.second_view = second;
    sa_assist_init(data, module, panel, tree, ini); ready = 1;
    {
        BYTE keys[256]={0}; int n,reads=text_reads;
        keys[VK_CONTROL]=0x80; SetKeyboardState(keys);
        for(n=0;n<30;++n) {
            strcpy(text,"data sample; x=1; run;"); caret=anchor=strlen(text); ++id;
            event(NPPN_BUFFERACTIVATED,0,0,0,0); sa_assist_test_advance_time(1000); sa_assist_tick();
        }
        check(text_reads==reads,"Ctrl tab cycling does not repeatedly analyze intermediate SAS documents");
        keys[VK_CONTROL]=0; SetKeyboardState(keys); sa_assist_tick();
        check(text_reads==reads+1,"assistant analyzes the final tab once after Ctrl release");
    }
    {
        char expected[512], input[256]; int count;
        const char *marker;
        for (marker = "-=#"; *marker; ++marker) {
            for (count = 3; count <= 4; ++count) {
                memset(input, *marker, count); input[count] = 0;
                buffer_text(input); baseline = groups; type("\r");
                if (count == 3) sprintf(expected, "%s\n", input);
                else {
                    expected[0] = '*'; memset(expected + 1, *marker, 196); strcpy(expected + 197, ";\n");
                    check(groups == baseline + 1 && !strcmp(undo_text, input), "separator and newline undo together");
                }
                check(!strcmp(text, expected) && caret == strlen(expected), "Enter expands a uniform separator of four or more marks");
            }
            memset(input, *marker, 201); input[201] = 0;
            buffer_text(input); type("\r"); sprintf(expected, "*%s;\n", input);
            check(!strcmp(text, expected), "longer separators keep every typed mark");
        }
        buffer_text("====");
        SendMessageW(view, WM_CHAR, '\r', 0);
        expected[0] = '*'; memset(expected + 1, '=', 196); strcpy(expected + 197, ";\n");
        check(!strcmp(text, expected), "a character-only Return converts an equals divider");
        buffer_text("===="); SendMessageW(view, SCI_NEWLINE, 0, 0);
        check(!strcmp(text, expected), "the native newline command converts the same divider");
        buffer_text("====#"); type("\r"); check(!strcmp(text,"====#\n"),"mixed marks stay literal");
        buffer_text("x =\n####"); type("\r"); check(!strstr(text,"*####"),"hash marks in an unfinished expression stay literal");
        buffer_text("datalines;\n===="); type("\r"); check(!strstr(text,"*===="),"equals signs in inline data stay literal");
        buffer_text("  \t----  "); type("\r");
        strcpy(expected,"  \t*"); memset(expected+4,'-',196); strcpy(expected+200,";\n  \t");
        check(!strcmp(text,expected) && caret==strlen(expected),"separator retains indentation and starts the next indented line");
        buffer_text("----\nx=1;"); caret=anchor=4; type("\r");
        expected[0]='*'; memset(expected+1,'-',196); strcpy(expected+197,";\n\nx=1;");
        check(!strcmp(text,expected),"separator above existing code does not consume the following line");
        buffer_text("/*\n----"); type("\r"); check(!strstr(text,"*----"),"existing comment prevents separator conversion");
        buffer_text("title 'x\n----"); type("\r"); check(!strstr(text,"*----"),"multiline string prevents separator conversion");
        buffer_text("datalines;\n----"); type("\r"); check(!strstr(text,"*----"),"inline data prevents separator conversion");
        buffer_text("x=1\n----"); type("\r"); check(!strstr(text,"*----"),"unfinished expression prevents separator conversion");
        buffer_text("---- title"); type("\r"); check(!strstr(text,"*----"),"text on the dash line is not converted");
        buffer_text("----"); readonly=1; type("\r"); readonly=0; check(!strcmp(text,"----"),"read-only separator remains untouched");
        buffer_text("----"); language=0; type("\r"); language=SAS_LANGUAGE_ID; check(!strcmp(text,"----\n"),"non-SAS Enter remains unchanged");
        buffer_text("----"); test_eol_mode=SC_EOL_CRLF; type("\r"); test_eol_mode=SC_EOL_LF;
        expected[0]='*'; memset(expected+1,'-',196); strcpy(expected+197,";\r\n");
        check(!strcmp(text,expected),"separator follows document CRLF mode");
    }
    {
        int level; char hashes[8], expected[512], border[97];
        strcpy(border, "/* "); memset(border + 3, '=', 90); strcpy(border + 93, " */");
        buffer_text("#"); baseline = groups; type(" ");
        sprintf(expected, "%s\n/* #  */\n%s", border, border);
        check(!strcmp(text, expected) && anchor == caret && caret == strlen(border) + 6, "Space frames a top-level title with the caret in the middle comment");
        check(groups == baseline + 1 && !strcmp(undo_text, "#"), "the entire title banner undoes in one step");
        buffer_text("#"); SendMessageW(view, WM_UNICHAR, ' ', 0);
        check(!strcmp(text, expected) && caret == strlen(border) + 6, "Unicode Space frames the same first-line title");
        type("Title"); sprintf(expected, "%s\n/* # Title */\n%s", border, border);
        check(!strcmp(text, expected), "typing fills the framed title");
        buffer_text("\t #\r\nrun;"); caret = anchor = 3; test_eol_mode = SC_EOL_CRLF;
        type(" "); test_eol_mode = SC_EOL_LF;
        sprintf(expected, "\t %s\r\n\t /* #  */\r\n\t %s\r\nrun;", border, border);
        check(!strcmp(text, expected), "all three lines retain mixed indentation, CRLF and following code");
        for (level = 2; level <= 6; ++level) {
            memset(hashes, '#', level); hashes[level] = 0;
            buffer_text(hashes); baseline = groups; type(" ");
            sprintf(expected, "/* %s  */", hashes);
            check(!strcmp(text, expected) && caret == (size_t)level + 4 && anchor == caret,
                "hash plus space becomes a SAS block comment with caret at the title");
            check(groups == baseline + 1 && !strcmp(undo_text, hashes), "heading wrapper is one reversible edit");
            type("Title"); sprintf(expected, "/* %s Title */", hashes);
            check(!strcmp(text, expected), "typed title remains inside the comment terminator");
        }
        buffer_text("  \t##"); type(" "); check(!strcmp(text,"  \t/* ##  */"),"heading wrapping retains indentation");
        buffer_text("x=1; ##"); type(" "); check(!strcmp(text,"x=1; ## "),"inline hash code is not converted");
        buffer_text("#######"); type(" "); check(!strcmp(text,"####### "),"seven hashes stay unchanged");
        buffer_text("/*\n##"); type(" "); check(!strcmp(text,"/*\n## "),"existing block comments are not nested");
        buffer_text("title 'x\n##"); type(" "); check(!strcmp(text,"title 'x\n## "),"strings are not converted");
        buffer_text("datalines;\n##"); type(" "); check(!strcmp(text,"datalines;\n## "),"inline data is not converted");
        buffer_text("##tail"); anchor=caret=2; type(" "); check(!strcmp(text,"## tail"),"nonempty line suffix prevents wrapping");
        buffer_text("##"); readonly=1; type(" "); readonly=0; check(!strcmp(text,"##"),"read-only hash heading is unchanged");
        buffer_text("##"); language=0; type(" "); language=SAS_LANGUAGE_ID; check(!strcmp(text,"## "),"non-SAS documents are unchanged");
    }
    check(GetDlgItem(panel, 200) && GetDlgItem(panel, 202) && GetDlgItem(panel, 203), "unified modes settings and results controls");
    {
        LOGFONTW base, combo_font, button_font, shortcuts_font; RECT combo_rect, button_rect, list_rect, shortcuts_rect; int occupied;
        GetObjectW(GetStockObject(DEFAULT_GUI_FONT), sizeof(base), &base);
        GetObjectW((HFONT)SendDlgItemMessageW(panel, 200, WM_GETFONT, 0, 0), sizeof(combo_font), &combo_font);
        GetObjectW((HFONT)SendDlgItemMessageW(panel, 202, WM_GETFONT, 0, 0), sizeof(button_font), &button_font);
        GetObjectW((HFONT)SendDlgItemMessageW(panel, 204, WM_GETFONT, 0, 0), sizeof(shortcuts_font), &shortcuts_font);
        check(combo_font.lfHeight == base.lfHeight && button_font.lfHeight == base.lfHeight,
            "mode dropdown and Settings use the system font size");
        check(shortcuts_font.lfHeight == base.lfHeight, "Shortcuts button uses the same system-size navigation font");
        occupied = sa_assist_layout(700, 600, 100, 6);
        GetWindowRect(GetDlgItem(panel, 200), &combo_rect); GetWindowRect(GetDlgItem(panel, 202), &button_rect); GetWindowRect(GetDlgItem(panel, 203), &list_rect);
        check(combo_rect.right <= button_rect.left && combo_rect.top == button_rect.top && list_rect.top > button_rect.bottom,
            "compact navigation controls fit side by side without overlap on wide panels");
        GetWindowRect(GetDlgItem(panel, 204), &shortcuts_rect);
        check(shortcuts_rect.left >= button_rect.right && shortcuts_rect.top == button_rect.top && list_rect.top > shortcuts_rect.bottom,
            "Shortcuts fits beside Settings on wide panels");
        check(SendDlgItemMessageW(panel, 200, CB_GETITEMHEIGHT, (WPARAM)-1, 0) >= abs(combo_font.lfHeight),
            "closed dropdown row has enough height for the navigation font");
        check(sa_assist_layout(260, 600, 100, 6) == occupied,
            "compact navigation fits in one row at 260 pixels");
        check(sa_assist_layout(185, 600, 100, 6) > occupied,
            "narrow panels allocate a second row for Settings");
        GetWindowRect(GetDlgItem(panel, 200), &combo_rect); GetWindowRect(GetDlgItem(panel, 202), &button_rect); GetWindowRect(GetDlgItem(panel, 203), &list_rect);
        check(button_rect.top >= combo_rect.bottom && list_rect.top > button_rect.bottom,
            "stacked navigation and results do not overlap");
        GetWindowRect(GetDlgItem(panel, 204), &shortcuts_rect);
        check(shortcuts_rect.top >= combo_rect.bottom && list_rect.top > shortcuts_rect.bottom &&
            (shortcuts_rect.top >= button_rect.bottom || shortcuts_rect.left >= button_rect.right),
            "Shortcuts does not overlap Settings or the outline on narrow panels");
        sa_assist_layout(70, 600, 100, 6);
        GetWindowRect(GetDlgItem(panel, 202), &button_rect); GetWindowRect(GetDlgItem(panel, 204), &shortcuts_rect);
        GetWindowRect(GetDlgItem(panel, 203), &list_rect);
        check(shortcuts_rect.top >= button_rect.bottom && list_rect.top > shortcuts_rect.bottom,
            "Shortcuts gets its own row when both buttons cannot fit side by side");
    }
    buffer_text(""); baseline = groups; type("("); check(!strcmp(text, "()") && caret == 1 && groups == baseline + 1 && !depth, "pair insertion and cursor are one undo group");
    type("x)"); check(!strcmp(text, "(x)") && caret == 3, "existing closing parenthesis skipped");
    buffer_text("AGE"); anchor = 0; type("("); check(!strcmp(text, "(AGE)") && anchor == 1 && caret == 4, "selection wrapped without loss");
    buffer_text(""); type("\"abc\""); check(!strcmp(text, "\"abc\"") && caret == 5, "generated quote closes without duplication");
    buffer_text("x='it''s';"); caret = anchor = 5; type("'"); check(!strcmp(text, "x='it'''s';"), "manual quote in existing string is not swallowed");
    buffer_text("/* comment "); type("("); check(!strcmp(text, "/* comment ("), "no pair inserted inside block comment");
    buffer_text("run"); type("\r"); check(!strcmp(text, "run;\n"), "Enter inserts safe semicolon");
    buffer_text(""); type("DATA TEMPDAT.DATASET_ADSL_DM"); baseline = groups;
    type("\r");
    check(!strcmp(text, "DATA TEMPDAT.DATASET_ADSL_DM;\n    \nRUN;") &&
          caret == strlen("DATA TEMPDAT.DATASET_ADSL_DM;\n    "),
          "Enter terminates a typed DATA header and places the caret inside the step");
    check(groups == baseline + 1 && !depth && !strcmp(undo_text, "DATA TEMPDAT.DATASET_ADSL_DM"),
          "DATA terminator and newline are one undo action");
    buffer_text(""); type("DATA TEMPDAT.&TEMP_NAME."); baseline = groups;
    type("\r");
    check(!strcmp(text, "DATA TEMPDAT.&TEMP_NAME.;\n    \nRUN;") &&
          caret == strlen("DATA TEMPDAT.&TEMP_NAME.;\n    "),
          "Enter keeps the macro variable delimiter and completes the DATA step");
    check(groups == baseline + 1 && !depth && !strcmp(undo_text, "DATA TEMPDAT.&TEMP_NAME."),
          "the macro-based DATA header is restored by one undo");
    buffer_text("DATA TEMPDAT.DATASET_ADSL_ENZ"); baseline = groups;
    SendMessageW(view, SCI_NEWLINE, 0, 0);
    check(!strcmp(text, "DATA TEMPDAT.DATASET_ADSL_ENZ;\n    \nRUN;") &&
          caret == strlen("DATA TEMPDAT.DATASET_ADSL_ENZ;\n    "),
          "the native newline command completes a DATA header and places the caret in its body");
    check(groups == baseline + 1 && !depth, "native DATA completion is one undo action");
    {
        const char *prefix = "DATA TEMPDAT.DATASET_DM;\n    SET RAWDAT.DM;\n"
            "    %RENAME_SUFFIX(DATA=RAWDAT.DM, EXCLUDE=VISIT, SUFFIX=_V1);\n    ";
        char source[220], expected[220], before[220];
        snprintf(source, sizeof(source), "%s\nRUN;", prefix);
        snprintf(expected, sizeof(expected), "%sDROP VISIT;\n    \nRUN;", prefix);
        snprintf(before, sizeof(before), "%sDROP(VISIT)\nRUN;", prefix);
        buffer_text(source); caret = anchor = strlen(prefix); type("DROP(VISIT)"); baseline = groups;
        type("\r");
        check(!strcmp(text, expected) && caret == strlen(prefix) + strlen("DROP VISIT;\n    "),
            "Enter completes the typed DROP statement before an existing RUN");
        check(groups == baseline + 1 && !depth && !strcmp(undo_text, before),
            "normalizing DROP, adding the semicolon and adding the newline are one undo action");
        buffer_text(source); caret = anchor = strlen(prefix); type("DROP(VISIT");
        check(!strcmp(text, before) && text[caret] == ')', "DROP's generated closing parenthesis is still at the caret");
        type("\r"); check(!strcmp(text, expected), "Enter also completes DROP before its generated closing parenthesis");
        buffer_text(before); caret = anchor = strlen(prefix) + strlen("DROP(VISIT)");
        SendMessageW(view, SCI_NEWLINE, 0, 0);
        check(!strcmp(text, expected), "the native newline command also completes DROP");
        buffer_text("data x;\n    set raw.dm(drop=visit)"); type("\r");
        check(!strcmp(text, "data x;\n    set raw.dm(drop=visit)\n    "), "data set options keep their original parentheses");
    }
    buffer_text(""); type("%TFL_SECTION(TYPE=TABLE, LEVEL=1, START=1)"); baseline = groups;
    type("\r"); check(!strcmp(text, "%TFL_SECTION(TYPE=TABLE, LEVEL=1, START=1);\n") && caret == strlen(text),
        "Enter terminates a manually typed standalone macro invocation");
    check(groups == baseline + 1 && !depth && !strcmp(undo_text, "%TFL_SECTION(TYPE=TABLE, LEVEL=1, START=1)"),
        "macro terminator and newline are one undo action");
    type("\r"); check(!strcmp(text, "%TFL_SECTION(TYPE=TABLE, LEVEL=1, START=1);\n\n"), "second Enter never duplicates the terminator");
    buffer_text("%CAT(\n    x=1\n)"); type("\r"); check(!strcmp(text, "%CAT(\n    x=1\n);\n"), "multiline macro receives a terminator only after the closing parenthesis");
    buffer_text("%CAT(x);"); type("\r"); check(!strcmp(text, "%CAT(x);\n"), "existing macro semicolon is preserved");
    buffer_text("x=%CAT(x)"); type("\r"); check(!strcmp(text, "x=%CAT(x)\n"), "a macro in a SAS expression is not terminated");
    buffer_text("%SYSFUNC(today())"); type("\r"); check(!strcmp(text, "%SYSFUNC(today())\n"), "a macro function is not terminated");
    buffer_text("%CAT(x)"); caret = anchor = strlen(text) - 1; type("\r"); check(!strchr(text, ';'), "Enter inside a macro's parentheses does not insert a terminator");
    buffer_text(""); type("%INCLUDE FMTREF / ENCODING=\"&FORMAT_ENCODING.\""); baseline = groups;
    type("\r"); check(!strcmp(text, "%INCLUDE FMTREF / ENCODING=\"&FORMAT_ENCODING.\";\n") && caret == strlen(text),
        "Enter completes an INCLUDE fileref with quoted macro-variable encoding");
    check(groups == baseline + 1 && !depth && !strcmp(undo_text, "%INCLUDE FMTREF / ENCODING=\"&FORMAT_ENCODING.\""),
        "INCLUDE terminator and newline are one undo action");
    buffer_text("%inc 'formats.sas';"); type("\r"); check(!strcmp(text, "%inc 'formats.sas';\n"), "INCLUDE alias does not duplicate an existing terminator");
    buffer_text("%include fmtref / encoding="); type("\r"); check(!strchr(text, ';'), "unfinished INCLUDE option is not terminated");
    buffer_text("%include fmtref /\n    encoding='utf-8'"); type("\r"); check(!strcmp(text, "%include fmtref /\n    encoding='utf-8';\n    "), "continued INCLUDE statement is terminated after its option value");
    buffer_text("");
    type("%PUT NOTE: [RTF RAW] &FILE_RTF_RAW.\r"
         "%LET FILE_RTF_RAW = &PATH_PROJECT.&FILE_STEM.&RTF_OUTPUT_SUFFIX.\\_RAW\\.rtf\r"
         "LIBNAME STATDAT  \"&PATH_PROJECT.\\STATDAT\"\r");
    check(!strcmp(text, "%PUT NOTE: [RTF RAW] &FILE_RTF_RAW.;\n"
          "%LET FILE_RTF_RAW = &PATH_PROJECT.&FILE_STEM.&RTF_OUTPUT_SUFFIX.\\_RAW\\.rtf;\n"
          "LIBNAME STATDAT  \"&PATH_PROJECT.\\STATDAT\";\n") && caret == strlen(text),
          "typing and pressing Enter completes %PUT, %LET and quoted LIBNAME in Safe mode");
    buffer_text("");
    type("FILENAME RTFOUT \"&FILE_RTF_RAW.\"\rODS RTF CLOSE\r");
    check(!strcmp(text, "FILENAME RTFOUT \"&FILE_RTF_RAW.\";\nODS RTF CLOSE;\n") && caret == strlen(text),
          "typing and pressing Enter completes quoted FILENAME and ODS RTF CLOSE in Safe mode");
    buffer_text(""); baseline = groups; type("**********************  Demographics\r");
    check(!strcmp(text, "**********************  Demographics;\n") && caret == strlen(text), "typing star heading then Enter appends the missing semicolon and moves to the next line");
    check(groups == baseline + 1 && !depth && !strcmp(undo_text, "**********************  Demographics"), "automatic comment terminator and newline are one undo action");
    type("\r"); check(!strcmp(text, "**********************  Demographics;\n\n"), "a second Enter does not add another semicolon");
    buffer_text("  *================"); type("\r"); check(!strcmp(text, "  *================;\n  "), "section border also receives a semicolon with indentation retained");
    buffer_text("*===="); SendMessageW(view, SCI_NEWLINE, 0, 0);
    check(!strcmp(text, "*====;\n"), "the native newline command terminates a decorated section comment");
    buffer_text("  *----"); SendMessageW(view, WM_CHAR, '\r', 0);
    check(!strcmp(text, "  *----;\n  "), "a character-only Return terminates a decorated section comment");
    buffer_text("******** Demographics\nproc print; run;"); caret = anchor = 21; type("\r");
    check(!strcmp(text, "******** Demographics;\n\nproc print; run;"), "title completion works above existing SAS statements without altering them");
    buffer_text("******** Demographics;"); type("\r"); check(!strcmp(text, "******** Demographics;\n"), "title semicolon is never duplicated");
    buffer_text("/* ******** Demographics"); type("\r"); check(!strchr(text, ';'), "block-comment content is not terminated as a star comment");
    buffer_text("x='******** Demographics"); type("\r"); check(!strchr(text, ';'), "quoted star heading is not auto-corrected");
    buffer_text("%* macro comment"); type("\r"); check(!strcmp(text, "%* macro comment;\n"), "single-line macro comment can receive its missing terminator");
    buffer_text("******** Demographics"); readonly = 1; type("\r"); readonly = 0; check(!strchr(text, ';'), "comment correction respects read-only buffers");
    buffer_text("******** Demographics"); selections = 2; type("\r"); selections = 1; check(!strchr(text, ';'), "comment correction respects multiple selections");
    buffer_text("******** Demographics"); rectangular = 1; type("\r"); rectangular = 0; check(!strchr(text, ';'), "comment correction respects rectangular selections");
    language = 0; buffer_text("******** Demographics"); type("\r"); language = SAS_LANGUAGE_ID; check(!strchr(text, ';'), "comment correction is limited to SAS files");
    buffer_text(""); type("run\r"); check(!strcmp(text, "run;\n"), "complete word dismisses exact keyword candidate before Enter");
    buffer_text("proc means data=x"); type("\r"); check(!strcmp(text, "proc means data=x\n"), "multiline PROC stays open");
    buffer_text(""); type("PROC IMPORT\r");
    check(!strcmp(text, "PROC IMPORT\n    DATAFILE=\n    OUT=\n    DBMS=\n    REPLACE;\n    SHEET=;\n    GETNAMES=;\nRUN;") &&
          caret == strlen("PROC IMPORT\n    DATAFILE=") && anchor == caret && !strcmp(undo_text, "PROC IMPORT"),
          "Enter after PROC IMPORT inserts the full template in one undo");
    type("source\t");
    check(caret == strlen("PROC IMPORT\n    DATAFILE=source\n    OUT="), "Tab moves from DATAFILE to OUT");
    buffer_text(""); type("proc sort\r");
    check(!strcmp(text, "proc sort\n    DATA=\n    OUT=;\n    BY ;\nRUN;") &&
          caret == strlen("proc sort\n    DATA=") && !strcmp(undo_text, "proc sort"),
          "SORT keeps the typed case and expands in one undo");
    type("input1\toutput1\t");
    check(caret == strlen("proc sort\n    DATA=input1\n    OUT=output1;\n    BY "),
          "SORT steps through DATA, OUT and BY");
    buffer_text(""); type("PROC SQL\r");
    check(!strcmp(text, "PROC SQL;\n    SELECT \n    FROM \n    WHERE ;\nQUIT;") &&
          caret == strlen("PROC SQL;\n    SELECT "), "bare SQL starts at the SELECT field");
    buffer_text(""); type("PROC SQL;\r");
    check(!strcmp(text, "PROC SQL;\n    \nQUIT;") && caret == 14 && anchor == caret &&
          !strcmp(undo_text, "PROC SQL;"), "typing a complete SQL header and Enter creates a body and QUIT in one undo");
    type("select"); check(strstr(text, "\n    select\nQUIT;") != NULL, "subsequent typing goes inside the SQL step");
    buffer_text("x=%scan;"); caret = anchor = strlen(text) - 1; type("\r");
    check(!strcmp(text, "x=%SCAN(, );") && caret == 8, "Enter inserts builtin function fields inside an expression and preserves its semicolon");
    type("value"); popup = 0; type("\t");
    check(caret == (size_t)(strstr(text, ", ") - text + 2), "Tab advances to the second builtin function argument");
    buffer_text("x=%upc /* keep */ (value);"); caret = anchor = 6; sa_assist_complete(); type("\t");
    check(!strcmp(text, "x=%UPCASE /* keep */ (value);"), "completing a builtin keeps existing arguments after a comment");
    buffer_text("%macro test;"); type("\r"); check(!strcmp(text, "%macro test;\n    \n%MEND test;") && caret == 17, "macro structural completion uppercases only the added keyword");
    buffer_text("do;\nend;"); caret = anchor = 3; type("\r"); check(!strcmp(text, "do;\n    \nend;"), "existing END not duplicated");
    buffer_text("data x;\n    do;\n        end"); type(";"); check(strstr(text, "\n    end;") != NULL, "closing END dedents to matching opener");
    buffer_text("pfreq"); type("\t"); check(!strcmp(text, "PROC FREQ DATA=;\n    TABLES ;\nRUN;") && caret == 15, "snippet expands in uppercase with first tab stop");
    type("ADSL"); SendMessageW(view, WM_KEYDOWN, VK_ESCAPE, 0); /* Cancel any suggestion, then recreate snippet for tab tests. */
    buffer_text("pfreq"); type("\t"); type("ZZDATA"); popup = 0; type("\t"); check(caret == (size_t)(strstr(text, "TABLES ") - text + 7), "tab stop tracks inserted parameter length");
    type("AGE"); popup = 0; type("\t"); check(caret == strlen(text), "last tab stop exits snippet at end");
    buffer_text("%macro CAT(a, b=2); %mend CAT;\n%CA"); sa_assist_complete(); check(popup && strstr(candidates, "%CAT"), "current-document macro autocomplete"); type("\t"); check(strstr(text, "%CAT(/* a */ ,\n     b=2);") != NULL, "accept completion inserts correct mixed macro skeleton");
    buffer_text("proc lo"); sa_assist_complete(); check(strstr(candidates, "LOGISTIC") && strstr(candidates, "LOESS"), "PROC context completion");
    buffer_text("%macro AMBER(a=); %mend;\n%macro AZURE(z=); %mend;\n%A"); sa_assist_complete();
    { struct SCNotification selection = {0}; selection.nmhdr.hwndFrom = view; selection.nmhdr.code = SCN_AUTOCSELECTION;
      selection.text = "%AZURE"; sa_assist_notify((NotificationPrefix *)&selection); }
    check(strstr(text, "\n%AZURE(z=);") && !popup, "mouse selection uses the reported macro signature rather than the popup's prior selection");
    {
        const char *p = "%mAcRo"; int reads, shown;
        BYTE keys[256] = {0}; SetKeyboardState(keys);
        buffer_text(""); reads = text_reads; native_completion = 1;
        while (*p) { SendMessageW(view, WM_CHAR, (WPARAM)*p++, 0);
            check(popup && strstr(candidates, "%MACRO") && !strstr(candidates, "CAT_DOCUMENT"),
                "macro keyword list remains available after every character despite native competition"); }
        native_completion = 0;
        check(text_reads == reads, "immediate macro suggestions avoid full-document parsing on every keystroke");
        shown = popup_shows; settle_completion();
        check(popup && popup_shows == shown, "idle refresh preserves an already correct completion popup");
        type("\t");
        check(!strcmp(text, "%MACRO ();\n    \n%MEND;") && caret == 7 && !strcmp(undo_text, "%mAcRo"),
            "selecting MACRO inserts a complete definition and selects the name in one undo action");
        type("trial"); popup = 0; type("\t");
        check(caret == (size_t)(strchr(text, '(') - text + 1), "macro definition Tab advances from name to parameters");
        type("a,b=2"); popup = 0; type("\t");
        check(caret == (size_t)(strstr(text, "\n    ") - text + 5), "macro definition Tab advances from parameters to body");
        buffer_text("  %ma"); sa_assist_complete();
        { struct SCNotification selection = {0}; selection.nmhdr.hwndFrom = view; selection.nmhdr.code = SCN_AUTOCSELECTION;
          selection.text = "%MACRO"; sa_assist_notify((NotificationPrefix *)&selection); }
        check(!strcmp(text, "  %MACRO ();\n    \n  %MEND;") && !popup,
            "mouse selection expands MACRO and cancels Scintilla's duplicate text insertion");
        buffer_text("%ma"); SendMessageW(view, SCI_AUTOCSHOW, 2, (LPARAM)"macro");
        { struct SCNotification selection = {0}; selection.nmhdr.hwndFrom = view; selection.nmhdr.code = SCN_AUTOCSELECTION;
          selection.text = "macro"; sa_assist_notify((NotificationPrefix *)&selection); }
        check(!strcmp(text, "%MACRO ();\n    \n%MEND;") && !popup, "native keyword popup selection also expands an uppercase macro definition");
        buffer_text("%do"); sa_assist_complete(); type("\t");
        check(!strcmp(text, "%DO;\n    \n%END;"), "selecting macro DO inserts its matching END");
        buffer_text("%if"); sa_assist_complete(); type("\t");
        check(!strcmp(text, "%IF  %THEN %DO;\n    \n%END;"), "selecting macro IF inserts condition and paired DO END");
        buffer_text("x=%ma"); sa_assist_complete(); type("\t");
        check(!strcmp(text, "x=%MACRO"), "keyword acceptance does not inject a block inside an expression");
        buffer_text("%ma existing(a=);"); caret = anchor = 3; sa_assist_complete(); type("\t");
        check(!strcmp(text, "%MACRO existing(a=);"), "completion preserves existing macro arguments after the caret");
        buffer_text("%m"); sa_assist_complete(); SendMessageW(view, SCI_AUTOCSELECT, 0, (LPARAM)"%MEND");
        shown = popup_shows; sa_assist_complete();
        check(!strcmp(chosen, "%MEND") && shown == popup_shows, "refresh preserves the user's selected macro keyword without recreating its popup");
        type("\t"); check(!strcmp(text, "%MEND"), "acceptance uses the selected candidate instead of the first keyword");
        test_eol_mode = SC_EOL_CRLF; buffer_text("\t%ma;"); caret = anchor = 4; sa_assist_complete(); type("\t");
        check(!strcmp(text, "\t%MACRO ();\r\n\t    \r\n\t%MEND;"), "definition skeleton preserves CRLF and tab indentation and consumes an existing terminator");
        test_eol_mode = SC_EOL_LF;
        buffer_text("%let"); sa_assist_complete(); type("\t");
        check(!strcmp(text, "%LET =;") && caret == 5, "LET selection inserts name and value tab stops");
        buffer_text("/* "); type("%ma"); check(!popup, "keyword suggestions stay off inside an existing block comment");
        buffer_text("x=\""); type("%ma"); check(!popup, "keyword suggestions stay off inside an existing string");
        buffer_text("data a;\ndatalines;\n"); type("%ma"); check(!popup, "keyword suggestions stay off inside inline data");
        buffer_text(""); type("/* %ma"); check(!popup, "newly typed comments cannot reuse an older code context");
        buffer_text(""); type("x=\"%ma"); check(!popup, "newly typed strings cannot reuse an older code context");
        buffer_text("%ma"); selections = 2; sa_assist_complete(); check(!popup, "keyword completion rejects multiple carets"); selections = 1;
        buffer_text("%ma"); readonly = 1; sa_assist_complete(); check(!popup, "keyword completion rejects read-only buffers"); readonly = 0;
        sa_assist_settings();
        { HWND settings = FindWindowW(L"SASOutlineAssistSettings", NULL);
          SendDlgItemMessageW(settings, 302, BM_SETCHECK, BST_UNCHECKED, 0); SendMessageW(settings, WM_COMMAND, 332, 0);
          buffer_text("%ma"); sa_assist_complete(); type("\t");
          check(!strcmp(text, "%MACRO"), "disabling structural completion keeps keyword acceptance as a name only");
          buffer_text("x=%MACRO"); type("\t");
          check(!strstr(text, "%MEND"), "direct Tab cannot bypass the structure option or expression guard");
          buffer_text("%ma"); SendMessageW(view, SCI_AUTOCSHOW, 2, (LPARAM)"macro");
          { struct SCNotification selection = {0}; selection.nmhdr.hwndFrom = view; selection.nmhdr.code = SCN_AUTOCSELECTION;
            selection.text = "macro"; sa_assist_notify((NotificationPrefix *)&selection); }
          check(!strcmp(text, "%MACRO"), "native lowercase choice becomes uppercase when structural templates are disabled");
          SendDlgItemMessageW(settings, 302, BM_SETCHECK, BST_CHECKED, 0); SendMessageW(settings, WM_COMMAND, 332, 0);
          SendDlgItemMessageW(settings, 304, BM_SETCHECK, BST_UNCHECKED, 0); SendMessageW(settings, WM_COMMAND, 332, 0);
          buffer_text(""); type("%ma"); check(!popup, "disabling keyword completion also suppresses immediate builtin macro suggestions");
          SendDlgItemMessageW(settings, 304, BM_SETCHECK, BST_CHECKED, 0); SendMessageW(settings, WM_COMMAND, 332, 0);
          SendDlgItemMessageW(settings, 330, CB_SETCURSEL, 0, 0); SendMessageW(settings, WM_COMMAND, 332, 0);
          buffer_text("%CAT(x)"); type("\r"); check(!strcmp(text, "%CAT(x)\n"), "Smart semicolon Off disables macro terminators");
          buffer_text("%include fmtref / encoding='utf-8'"); type("\r"); check(!strcmp(text, "%include fmtref / encoding='utf-8'\n"), "Smart semicolon Off also disables INCLUDE terminators");
          buffer_text("DATA TEMPDAT.DATASET_ADSL_DM"); type("\r");
          check(!strcmp(text, "DATA TEMPDAT.DATASET_ADSL_DM\n"), "Smart semicolon Off leaves the DATA header as typed");
          buffer_text("data x;\n    drop(visit)"); type("\r");
          check(!strcmp(text, "data x;\n    drop(visit)\n    "), "Smart semicolon Off leaves DROP as typed");
          SendDlgItemMessageW(settings, 330, CB_SETCURSEL, 1, 0); SendMessageW(settings, WM_COMMAND, 332, 0); }
    }
    buffer_text("%let output=abc;\n%put &output;"); caret = anchor = strlen(text) - 2; sa_assist_definition(); check(jump_line == 0, "macro variable definition navigation"); sa_assist_references(); check(SendDlgItemMessageW(panel, 203, LB_GETCOUNT, 0, 0) == 2, "definition and reference results");
    buffer_text("%macro X; data a; run; proc print; run; %mend;"); sa_assist_structure(); check(SendDlgItemMessageW(panel, 203, LB_GETCOUNT, 0, 0) == 3, "DATA PROC macro structure index");
    buffer_text("%macro X; %mend Y;"); sa_assist_diagnostics(); check(SendDlgItemMessageW(panel, 203, LB_GETCOUNT, 0, 0) >= 1, "diagnostics shown as navigable results");
    buffer_text("data a;\nx=1;\nrun;\n"); sa_assist_format_document(); check(!strcmp(text, "data a;\n    x=1;\nrun;\n") && !strcmp(undo_text, "data a;\nx=1;\nrun;\n"), "formatter changes indentation in one undo group");
    {
        const char *input = "%LET A=1;\r\n\t%let B = x=y;\r\n";
        buffer_text(input); caret = 0; baseline = groups;
        sa_assist_align_assignments();
        check(!strcmp(text, "%LET A     = 1;\r\n\t%let B = x=y;\r\n") &&
            !strcmp(undo_text, input) && groups == baseline + 1 && !depth &&
            caret == 0 && anchor == strlen(text), "LET alignment preserves reverse selection and creates one undo step");
        sa_assist_align_assignments();
        check(groups == baseline + 1, "already aligned selection creates no undo step");
        buffer_text(input); anchor = 0; baseline = groups;
        readonly = 1; sa_assist_align_assignments(); readonly = 0;
        selections = 2; sa_assist_align_assignments(); selections = 1;
        check(!strcmp(text, input) && groups == baseline, "LET alignment skips read-only and multi-selection editing");
    }
    {
        const char *input = "%PAGE_HEADER(\n    TITLE=%SUPERQ(TITLE), DATE=&REPORT_DATE.\n);\n";
        const char *expected = "%PAGE_HEADER(\n    TITLE = %SUPERQ(TITLE),\n    DATE  = &REPORT_DATE.\n);\n";
        const size_t first = (size_t)(strstr(input, "TITLE") - input);
        buffer_text(input);
        caret = first; anchor = (size_t)(strstr(input, "\n);") - input); baseline = groups;
        sa_assist_align_assignments();
        check(!strcmp(text, expected) && !strcmp(undo_text, input) && groups == baseline + 1 && !depth &&
            caret == first && anchor == (size_t)(strstr(expected, "\n);") - expected),
            "wrapping and aligning inline macro arguments edits just the selection in one Undo step");
    }
    buffer_text(""); readonly = 1; type("("); check(!*text, "read-only guard"); readonly = 0;
    language = 0; buffer_text(""); type("("); check(!strcmp(text, "("), "non-SAS input remains native"); language = SAS_LANGUAGE_ID;
    buffer_text(""); selections = 2; type("("); check(!strcmp(text, "("), "multiple selection bypasses smart edit"); selections = 1;
    _snwprintf(file, SA_PATH, L"%s\\CAT.sas", dir); write_fixture(file, "%macro CAT(a,b=); %mend CAT;");
    {
        SaLibrary *ui_library = sa_assist_test_library(); SaLibraryIndex *old, *current;
        HANDLE started = CreateEventW(NULL, TRUE, FALSE, NULL), proceed = CreateEventW(NULL, TRUE, FALSE, NULL);
        DWORD elapsed; unsigned generation;
        check(wait_macro(ui_library, "CAT", 1), "configured UI library finds existing CAT");
        buffer_text("%CAT"); baseline = groups; type("\r");
        check(!strcmp(text, "%CAT(/* a */ ,\n     b=);") && caret == 13 && groups == baseline + 1 && !depth,
            "Enter expands an exact library macro without any completion popup in one undo action");
        check(!strcmp(undo_text, "%CAT"), "one undo restores the unexpanded exact macro name");
        type("SUBJECTS"); popup = 0; type("\t");
        check(caret == (size_t)(strstr(text, "b=") - text + 2), "expanded call Tab advances after a positional value was entered");
        buffer_text("  %CAT  ;"); caret = anchor = 6; type("\r");
        check(!strcmp(text, "  %CAT(/* a */ ,\n       b=);"), "Enter preserves base indent and replaces an existing terminator only once");
        buffer_text("%CAT  "); type("\r"); check(!strcmp(text, "%CAT(/* a */ ,\n     b=);"), "Enter permits trailing horizontal whitespace");
        buffer_text("%CAT"); SendMessageW(view, SCI_AUTOCSHOW, 3, (LPARAM)"CAT_DOCUMENT"); type("\r");
        check(!strcmp(text, "%CAT(/* a */ ,\n     b=);"), "exact Enter expansion survives a foreign completion popup");
        buffer_text("%CAT()"); caret = anchor = 4; type("\r"); check(!strstr(text, "/* a */"), "Enter does not add another argument list to an existing call");
        buffer_text("x=%CAT"); type("\r"); check(!strstr(text, "/* a */"), "direct Enter does not expand an inline expression");
        buffer_text("x=%CA"); sa_assist_complete(); type("\t"); check(!strcmp(text, "x=%CAT(/* a */ ,\n     b=)"), "popup expansion of expression macro does not add a semicolon");
        buffer_text("/* %CAT"); type("\r"); check(!strstr(text, "/* a */"), "direct Enter ignores commented macro names");
        buffer_text("x='\n%CAT"); type("\r"); check(!strstr(text, "/* a */"), "direct Enter ignores macro names in strings");
        language = 0; buffer_text("%CAT"); type("\r"); check(!strcmp(text, "%CAT\n"), "direct Enter leaves non-SAS files native"); language = SAS_LANGUAGE_ID;
        buffer_text("%CAT"); readonly = 1; type("\r"); readonly = 0; check(!strcmp(text, "%CAT"), "direct Enter respects read-only files");
        buffer_text("%CAT"); selections = 2; type("\r"); selections = 1; check(!strstr(text, "/* a */"), "direct Enter respects multiple selections");
        buffer_text("%CAT"); rectangular = 1; type("\r"); rectangular = 0; check(!strstr(text, "/* a */"), "direct Enter respects rectangular selections");
        buffer_text(""); type("%CAT");
        check(popup && !strcmp(chosen, "%CAT"), "typing exact external macro name offers completion without a command");
        type("\t"); check(strstr(text, "/* a */") && strstr(text, "b="), "typed external macro accepts its signature with Tab");
        native_completion = 1; buffer_text(""); type("%CAT");
        check(popup && !strcmp(chosen, "%CAT"), "macro suggestion survives native completion after the character notification");
        native_completion = 0; type("\t");
        check(strstr(text, "/* a */") && !strstr(text, "CAT_DOCUMENT"), "Tab accepts the library signature after native competition");
        omit_modified = 1; buffer_text(""); type("%CAT"); omit_modified = 0;
        check(popup && !strcmp(chosen, "%CAT"), "character input reads the current text even without a modification notification");
        buffer_text(""); type("%cat");
        check(popup && !strcmp(chosen, "%CAT"), "external macro input is case insensitive");
        type("\r"); check(strstr(text, "/* a */") && strstr(text, "b="), "Enter also accepts the exact macro and its signature");
        buffer_text("%CA"); event(SCN_CHARADDED, 'A', caret, 0, 0);
        check(!popup, "direct notification defers completion until native input finishes");
        pump_completions(); check(popup && !strcmp(chosen, "%CAT"), "posted fallback handles notifications outside WM_CHAR");
        buffer_text("%CA"); event(SCN_CHARADDED, 'A', caret, 0, 0); caret = anchor = 0; pump_completions();
        check(!popup, "deferred completion does not reopen after caret movement");
        buffer_text("%CA"); event(SCN_CHARADDED, 'A', caret, 0, 0); buffer_text("other"); pump_completions();
        check(!popup, "deferred completion does not cross buffer changes");
        buffer_text("%CA"); event(SCN_CHARADDED, 'A', caret, 0, 0); SendMessageW(view, WM_KEYDOWN, VK_ESCAPE, 0); pump_completions();
        check(!popup, "Escape cancels queued completion");
        buffer_text("%CA"); event(SCN_CHARADDED, 'A', caret, 0, 0); editor_focus = 0; pump_completions(); editor_focus = 1;
        check(!popup, "queued completion cannot open over another focused control");
        buffer_text("%CA"); sa_assist_complete(); SendMessageW(view, SCI_AUTOCSHOW, 2, (LPARAM)"CAT_DOCUMENT");
        type("\r"); check(strstr(text, "%CA") == text && !strstr(text, "CAT_DOCUMENT"), "foreign completion list is not treated as a SAS-owned replacement");
        buffer_text("/* "); type("%CAT"); pump_completions(); check(!popup, "macro completion stays off inside a comment");
        language = 0; buffer_text(""); type("%CAT"); pump_completions(); check(!popup, "macro completion stays off in a non-SAS file"); language = SAS_LANGUAGE_ID;
        old = sa_library_acquire(ui_library); generation = old ? old->generation : 0;
        set_gate(ui_library, started, proceed);
        elapsed = GetTickCount(); sa_assist_rescan(); elapsed = GetTickCount() - elapsed;
        check(elapsed < 250 && WaitForSingleObject(started, 2500) == WAIT_OBJECT_0, "manual rescan queues work without waiting for parsing");
        current = sa_library_acquire(ui_library);
        check(current == old && has_macro(ui_library, "CAT"), "existing snapshot stays published while worker is paused"); sa_library_release(current);
        buffer_text("%CA"); sa_assist_complete();
        check(popup && strstr(candidates, "%CAT"), "external macro autocomplete works during paused update");
        type("\t"); check(strstr(text, "/* a */") && strstr(text, "b="), "old macro signature still creates full skeleton during update");
        buffer_text("%CAT()"); caret = anchor = 3; jump_line = -1; sa_assist_definition();
        check(SendDlgItemMessageW(panel, 203, LB_GETCOUNT, 0, 0) == 1, "external definition remains available during update");
        sa_assist_references(); check(SendDlgItemMessageW(panel, 203, LB_GETCOUNT, 0, 0) >= 2, "external references remain available during update");
        SendDlgItemMessageW(panel, 200, CB_SETCURSEL, 4, 0); sa_assist_command(MAKEWPARAM(200, CBN_SELCHANGE), (LPARAM)GetDlgItem(panel, 200));
        SendDlgItemMessageW(panel, 203, LB_SETCURSEL, 0, 0); sa_assist_refresh();
        check(SendDlgItemMessageW(panel, 203, LB_GETCOUNT, 0, 0) == 1 && SendDlgItemMessageW(panel, 203, LB_GETCURSEL, 0, 0) == 0,
            "library list and selection remain usable during refresh");
        _snwprintf(file, SA_PATH, L"%s\\LATE.sas", dir); write_fixture(file, "%macro LATE(x=); %mend;");
        buffer_text(""); type("%LATE"); check(!popup, "new macro is pending while its scan is paused");
        elapsed = GetTickCount(); sa_assist_rescan();
        check(GetTickCount() - elapsed < 250 && has_macro(ui_library, "CAT"), "second rescan does not block or clear macros");
        SetEvent(proceed);
        for (i = 0; i < 100; ++i) { int done; current = sa_library_acquire(ui_library); done = current && current->generation > generation; sa_library_release(current); if (done) break; Sleep(25); }
        check(i < 100, "completed replacement is published atomically");
        sa_assist_refresh(); check(popup && !strcmp(chosen, "%LATE"), "published macro appears without another keystroke");
        current = sa_library_acquire(ui_library);
        check(old && current && old->files[0].owner == current->files[0].owner && old->files[0].doc.nm == 1,
            "retained readers stay valid after swap and unchanged files reuse parsed data");
        sa_library_release(current); sa_library_release(old);
        set_gate(ui_library, NULL, NULL);
        _snwprintf(file, SA_PATH, L"%s\\Signatures.sas", dir);
        write_fixture(file, "%macro cat(A,B=); %mend;\n"
            "%macro CAT14(NAME,DAT_TOTAL,OX,DAT,DAT_AE,DAT_OUTPUT,GRP,GRP_CONDITION,VAR,VAR_FORMAT,VST,VST_FORMAT,VST_CONDITION,PCT_CONDITION); %mend;\n"
            "%macro CAT14(NAME,DAT_TOTAL,OX,DAT,DAT_AE,DAT_OUTPUT,GRP,GRP_CONDITION,VAR,VAR_FORMAT,VST,VST_FORMAT,VST_CONDITION,PCT_CONDITION); %mend;\n"
            "%macro AMBIG(a=); %mend; %macro AMBIG(b=); %mend;");
        sa_assist_rescan(); check(wait_macro(ui_library, "CAT14", 1), "duplicate-signature fixtures are published");
        buffer_text("%CAT"); type("\r"); check(!strcmp(text, "%CAT(/* a */ ,\n     b=);"), "same-signature CAT definitions in different files still expand");
        buffer_text("%CAT14"); type("\r"); check(strstr(text, "/* NAME */") && strstr(text, "/* PCT_CONDITION */ );") && !strchr(text, '='), "two identical 14-position signatures expand the actual CAT parameter shape");
        buffer_text("%AMBIG"); type("\r"); check(!strstr(text, "a=") && !strstr(text, "b="), "different duplicate signatures do not guess arguments on Enter");
        buffer_text("%AMBI"); sa_assist_complete(); type("\t"); check(!strcmp(text, "%AMBIG"), "ambiguous popup selection inserts only the name");
        buffer_text("%macro CAT(LOCAL=); %mend;\n%CAT"); type("\r"); check(strstr(text, "%CAT(LOCAL=);") != NULL, "current document signature keeps priority over library duplicates");
        buffer_text("%macro CAT(NAME=, DAT_TOTAL=); %mend;\n%CAT"); type("\r");
        check(strstr(text, "%CAT(NAME=,\n     DAT_TOTAL=);") != NULL && caret == (size_t)(strrchr(text, '(') - text + 6), "keyword declaration produces requested NAME= call and selects first value");
        set_gate(ui_library, NULL, NULL); sa_library_stop(ui_library); CloseHandle(started); CloseHandle(proceed);
    }
    {
        char *large = malloc(160000); size_t n = 0; int reads, fold_writes, clears;
        n += (size_t)sprintf(large + n, "*====;\n* Heading;\n*====;\ndata test;\n");
        for (i = 0; i < 5000; ++i) n += (size_t)sprintf(large + n, "x=1; /* ordinary code */\n");
        strcpy(large + n, "run;\n");
        SendDlgItemMessageW(panel, 200, CB_SETCURSEL, 0, 0); sa_assist_command(MAKEWPARAM(200, CBN_SELCHANGE), 0);
        buffer_text(large); free(large);
        check(folds >= 5000, "large-document performance fixture exercises enabled parser folding");
        caret = anchor = 0; event(SCN_UPDATEUI, 0, 0, 0, 0);
        reads = text_reads; fold_writes = folds; clears = indicator_clears;
        for (i = 0; i < 20; ++i) { sa_assist_refresh(); event(SCN_UPDATEUI, 0, 0, 0, 0); }
        printf("PERF idle_20: document_reads=%d fold_writes=%d indicator_clears=%d\n", text_reads - reads, folds - fold_writes, indicator_clears - clears);
        check(text_reads == reads && folds == fold_writes && indicator_clears == clears,
            "unchanged large document needs no repeated full reads fold writes or indicator clearing");
        caret = anchor = strlen("*====;\n* Heading"); reads = text_reads;
        for (i = 0; i < 40; ++i) SendMessageW(view, WM_CHAR, 'a', 0);
        printf("PERF typing_40: document_reads=%d\n", text_reads - reads);
        check(text_reads == reads, "typing a heading does not synchronously reparse the whole document per character");
        sa_assist_tick();
        check(text_reads == reads, "periodic document work waits for a pause instead of interrupting active typing");
        settle_completion();
        check(text_reads == reads + 1 && !popup, "one deferred analysis covers a typing burst and still excludes comment completion");
        fold_writes = folds; clears = indicator_clears;
        sa_assist_test_advance_time(800); sa_assist_tick();
        printf("PERF settled_heading: document_reads=%d fold_writes=%d indicator_clears=%d\n", text_reads - reads, folds - fold_writes, indicator_clears - clears);
        check(text_reads == reads + 1 && folds == fold_writes, "renaming a heading reuses analysis and unchanged fold levels after idle");
        {
            size_t start = (size_t)(strstr(text, "data test;") - text);
            baseline = indicator_fills;
            caret = anchor = start; event(SCN_UPDATEUI, 0, 0, 0, 0);
            check(indicator_fills >= baseline + 2, "caret at DATA marks the opening and closing tokens");
            clears = indicator_clears; baseline = indicator_fills;
            for (i = 0; i < 3; ++i) { caret = anchor = start + i; event(SCN_UPDATEUI, 0, 0, 0, 0); }
            check(indicator_clears == clears && indicator_fills == baseline, "moving inside one highlighted token does not redraw its pair");
            indicator_cleared_bytes = 0; caret = anchor = start + 18; event(SCN_UPDATEUI, 0, 0, 0, 0);
            check(indicator_cleared_bytes < 32, "leaving a matched token clears only the previously marked tokens");
        }
        buffer_text("");
        { const char *p = "%CAT"; while (*p) SendMessageW(view, WM_CHAR, *p++, 0); }
        check(popup && !strcmp(chosen, "%CAT"), "continuous macro input keeps its exact signature candidate available immediately");
        SendMessageW(view, WM_KEYDOWN, VK_RETURN, 0); SendMessageW(view, WM_CHAR, '\r', 0);
        check(strstr(text, "%CAT(") == text && strstr(text, ");"), "immediate Enter expands an exact macro before the completion delay expires");
    }
    ready = 0; sa_assist_shutdown();
    check((WNDPROC)GetWindowLongPtrW(view, GWLP_WNDPROC) == proc, "shutdown restores editor subclass");
    check(sa_local_path(dir, 1) && sa_local_path(file, 0), "ordinary C/D-drive paths accepted");
    /* Reject before any filesystem lookup; never visit a forbidden drive. */
    { wchar_t forbidden[10] = {L'X', L':', L'\\', L'x', 0}; check(!sa_local_path(forbidden, 1), "non-C path rejected before lookup"); }
    sa_library_init(&lib); wcscpy(paths[0], dir); sa_library_start(&lib, paths, 1, 1);
    check(wait_macro(&lib, "CAT", 1), "background library indexes macro signature");
    _snwprintf(file, SA_PATH, L"%s\\NEW.sas", dir); write_fixture(file, "%macro NEW(); %mend;");
    check(wait_macro(&lib, "NEW", 1), "folder notification discovers added macro without restart");
    { HANDLE h = CreateFileW(file, GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL); DWORD wrote; const char *s = "%macro MOD(); %mend;";
      check(h != INVALID_HANDLE_VALUE, "open existing own fixture for same-length edit"); if (h != INVALID_HANDLE_VALUE) { WriteFile(h, s, (DWORD)strlen(s), &wrote, NULL); CloseHandle(h); }
    }
    check(wait_macro(&lib, "MOD", 1), "changed macro signature replaces cached signature");
    { wchar_t renamed[SA_PATH]; _snwprintf(renamed, SA_PATH, L"%s\\Archived.txt", dir); check(MoveFileW(file, renamed), "preserve fixture by renaming it within its test directory"); }
    check(wait_macro(&lib, "MOD", 0), "renamed-away macro removed from index without deleting any file");
    {
        SaLibraryIndex *old = sa_library_acquire(&lib), *next;
        HANDLE started = CreateEventW(NULL, TRUE, FALSE, NULL), proceed = CreateEventW(NULL, TRUE, FALSE, NULL);
        DWORD elapsed;
        set_gate(&lib, started, proceed); sa_library_start(&lib, paths, 1, 0);
        check(WaitForSingleObject(started, 2500) == WAIT_OBJECT_0, "pause worker for changing-folder request test");
        elapsed = GetTickCount(); sa_library_start(&lib, paths, 0, 0);
        check(GetTickCount() - elapsed < 250 && has_macro(&lib, "CAT"), "path removal retains old index until new configuration is ready");
        SetEvent(proceed);
        check(wait_macro(&lib, "CAT", 0), "latest empty-folder configuration wins over canceled scan");
        check(old && old->nf == 3 && old->files[0].doc.nm == 1, "reader retaining removed macro stays valid after publication"); sa_library_release(old);
        set_gate(&lib, NULL, NULL); sa_library_stop(&lib); CloseHandle(started); CloseHandle(proceed);
        sa_library_start(&lib, paths, 1, 0); check(wait_macro(&lib, "CAT", 1), "manual rescan restarts worker after stop");
        old = sa_library_acquire(&lib);
        _snwprintf(file, SA_PATH, L"%s\\Invalid.sas", dir);
        { HANDLE h = CreateFileW(file, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL); DWORD wrote; const char invalid[3] = {'x', 0, 'y'};
          check(h != INVALID_HANDLE_VALUE, "create malformed fixture without deleting files"); if (h != INVALID_HANDLE_VALUE) { WriteFile(h, invalid, 3, &wrote, NULL); CloseHandle(h); }
        }
        sa_library_start(&lib, paths, 1, 0);
        for (i = 0; i < 100; ++i) { int done; EnterCriticalSection(&lib.lock); done = !lib.updating; LeaveCriticalSection(&lib.lock); if (done) break; Sleep(25); }
        next = sa_library_acquire(&lib);
        check(i < 100 && next == old && has_macro(&lib, "CAT"), "failed parse keeps the previous complete macro index"); sa_library_release(next); sa_library_release(old);
    }
    sa_library_destroy(&lib);
    DestroyWindow(host); UnregisterClassW(L"Scintilla", module); UnregisterClassW(L"AssistHiddenHost", module);
    printf("Assist native checks: %d passed, %d failed\n", checks - failures, failures); return failures ? 1 : 0;
}
