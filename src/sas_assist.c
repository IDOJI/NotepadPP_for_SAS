#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <ctype.h>
#include <limits.h>
#include "sas_assist.h"
#include "sas_scintilla.h"
#include "sas_engine.h"
#include "sas_heading.h"
#include "sas_library.h"
#include "sas_shortcuts.h"
#define ASSIST_TIMER 42
#define MODE_ID 200
#define RESULTS_ID 203
#define SETTINGS_ID 202
#define SHORTCUTS_ID 204
#define MOVE_CHILDREN_ID 205
#define ADVANCED_ID 335
#define ADVANCED_APPLY_ID 336
#define ADVANCED_CLOSE_ID 337
#define ADVANCED_STATUS_ID 338
#define ADVANCED_EQUALS_ID 102
#define ADVANCED_STARS_ID 103
static HWND move_children_checkbox;
#define NPPM_DOOPEN (NPPMSG + 77)
#define NPPM_ALLOCATEINDICATOR (NPPMSG + 113)
#define NPPM_ADDSCNMODIFIEDFLAGS (NPPMSG + 117)
enum { OPT_PAIR, OPT_QUOTES, OPT_STRUCTURE, OPT_INDENT, OPT_KEYWORDS, OPT_MACROS, OPT_SYMBOLS, OPT_SKELETON, OPT_TAB, OPT_WARN, OPT_FOLD, OPT_WATCH, OPT_COUNT };
static const wchar_t *option_labels[OPT_COUNT] = {
 L"Auto-close parentheses / wrap selection", L"Auto-close quotes / wrap selection", L"Complete SAS blocks and macro templates",
 L"Automatic indentation", L"SAS keyword / PROC / function completion", L"Current file and library macro completion",
 L"Current document symbol completion", L"Insert macro parameter skeleton", L"Tab through snippet parameters",
 L"Show structural warnings", L"Parser folding (replaces SAS view fold levels)", L"Watch macro folders automatically"
};
static int opt[OPT_COUNT] = {1,1,1,1,1,1,1,1,1,1,0,1}, semi_mode = 1;
static NppData host;
static HINSTANCE module_handle;
static HWND owner_panel, outline_tree, mode_combo, breadcrumb, settings_button, shortcuts_button, results, settings_window;
static HWND advanced_window;
static HFONT navigation_font;
static int navigation_height = 24, settings_width = 88, shortcuts_width = 110, mode_min_width = 180;
static int library_rows_valid; static unsigned library_rows_generation;
static int view_subclassed[2];
static WPARAM suppressed_char[2];
static wchar_t ini[32768], library_paths[SA_LIBRARY_PATHS][SA_PATH];
static int path_count, initialized, busy, changed = 1, mode, indicator = -1, rows_count;
static SaDoc doc;
static int painting_syntax, syntax_invalidated;
static int reference_indicator = -1, references_posted;
static LRESULT reference_top_line = -1;
static unsigned syntax_generation;
static HWND doc_view;
static LRESULT doc_id;
static unsigned doc_generation, folds_generation, rows_generation;
static size_t first_edit = (size_t)-1;
static int rows_mode = -1, fold_cache_valid, fold_cache_lines;
static int *fold_cache;
static wchar_t macro_filter[256];
static DWORD last_edit;
static DWORD tab_activated;
static int tab_pending;
#define ASSIST_IDLE_MS 750
#define COMPLETION_IDLE_MS 180
#ifdef SA_LIBRARY_TESTING
static DWORD test_time_offset;
void sa_assist_test_advance_time(DWORD ms) { test_time_offset += ms; }
static DWORD edit_clock(void) { return GetTickCount() + test_time_offset; }
#else
static DWORD edit_clock(void) { return GetTickCount(); }
#endif
static SaLibrary library;
#ifdef SA_LIBRARY_TESTING
void *sa_assist_test_library(void) { return &library; }
#endif
typedef struct { wchar_t file[SA_PATH]; int line; size_t position; } ResultRow;
static ResultRow rows[4096];
static HWND snippet_view; static LRESULT snippet_doc;
static size_t stop_start[SA_MAX_PARAMS], stop_end[SA_MAX_PARAMS], snippet_end;
static int stop_count, stop_index, snippet_internal;
static size_t pair_positions[128]; static char pair_chars[128]; static int pair_count;
static HWND pair_view; static LRESULT pair_doc;
static char completion_list[32768]; static size_t completion_start; static HWND completion_view; static LRESULT completion_doc;
static char shown_completion_list[32768];
typedef struct { int pending, posted; LRESULT doc, caret; DWORD edited; } CompletionRequest;
static CompletionRequest completion_request[2];
static UINT completion_message;
static int input_depth[2];
static HWND retry_view; static LRESULT retry_doc, retry_caret; static unsigned retry_generation;
static void complete(int manual);
static void flush_completion(HWND v);
static void retry_completion(void);
static void fast_completion(HWND v);
static char last_breadcrumb[1024];
static char current_section[256];
static unsigned section_generation;
static HWND marked_view;
static LRESULT marked_doc, display_caret = -1;
static unsigned marked_generation, display_generation, display_section;
static int marked_block = -1, marker_count, painting_markers;
static size_t marker_start[2], marker_end[2];
void sa_assist_font(HFONT font) { if (results) SendMessageW(results, WM_SETFONT, (WPARAM)font, TRUE); }
void sa_assist_section(const char *title) {
    char display[sizeof(current_section)]; size_t read,write=0; int space=0;
    if (!title) title = "";
    for(read=0;title[read] && write<sizeof(display)-1;++read) {
        char c=title[read];
        if(c=='@') continue;
        if(c==' ' || c=='\t') {if(write) space=1;continue;}
        if(space && write<sizeof(display)-2) display[write++]=' ';
        display[write++]=c;space=0;
    }
    display[write]=0;title=display;
    if (!strncmp(current_section, title, sizeof(current_section) - 1)) return;
    ++section_generation;
    strncpy(current_section, title, sizeof(current_section) - 1); current_section[sizeof(current_section) - 1] = 0;
}
static HWND active(void) { int view = 0; SendMessageW(host.npp, NPPM_GETCURRENTSCINTILLA, 0, (LPARAM)&view); return view ? host.second_view : host.main_view; }
static LRESULT buffer(void) { return SendMessageW(host.npp, NPPM_GETCURRENTBUFFERID, 0, 0); }
static int sas(void) { int lang = 0; wchar_t name[32768]; const wchar_t *dot;
 SendMessageW(host.npp, NPPM_GETCURRENTLANGTYPE, 0, (LPARAM)&lang); if (lang == SAS_LANGUAGE_ID) return 1;
 name[0] = 0; SendMessageW(host.npp, NPPM_GETFILENAME, 32768, (LPARAM)name); dot = wcsrchr(name, L'.'); return dot && !_wcsicmp(dot, L".sas"); }
static int editable(HWND v) { return sas() && !SendMessageW(v, SCI_GETREADONLY, 0, 0) && SendMessageW(v, SCI_GETSELECTIONS, 0, 0) == 1 && !SendMessageW(v, SCI_SELECTIONISRECTANGLE, 0, 0); }
static const char *eol(HWND v) { int n = (int)SendMessageW(v, SCI_GETEOLMODE, 0, 0); return n == SC_EOL_CR ? "\r" : n == SC_EOL_LF ? "\n" : "\r\n"; }
static SaIndent indent_settings(HWND v) {
    SaIndent settings;
    settings.tab_width = (int)SendMessageW(v, SCI_GETTABWIDTH, 0, 0);
    settings.width = (int)SendMessageW(v, SCI_GETINDENT, 0, 0);
    if (settings.width <= 0) settings.width = settings.tab_width;
    settings.use_tabs = (int)SendMessageW(v, SCI_GETUSETABS, 0, 0);
    return settings;
}

/* Native BackTab subtracts a whole step even from a hanging indent.
   Delegate on-grid positions and selections to Scintilla as usual. */
static int dedent_to_stop(HWND v) {
    LRESULT caret, line, columns, pos;
    int width;
    if (!editable(v) || !SendMessageW(v, SCI_GETTABINDENTS, 0, 0) ||
        SendMessageW(v, SCI_AUTOCACTIVE, 0, 0) ||
        SendMessageW(v, SCI_GETSELECTIONNCARETVIRTUALSPACE, 0, 0) ||
        SendMessageW(v, SCI_GETSELECTIONNANCHORVIRTUALSPACE, 0, 0)) return 0;
    caret = SendMessageW(v, SCI_GETCURRENTPOS, 0, 0);
    if (caret != SendMessageW(v, SCI_GETANCHOR, 0, 0)) return 0;
    line = SendMessageW(v, SCI_LINEFROMPOSITION, caret, 0);
    if (caret > SendMessageW(v, SCI_GETLINEINDENTPOSITION, line, 0)) return 0;
    columns = SendMessageW(v, SCI_GETLINEINDENTATION, line, 0);
    width = indent_settings(v).width;
    if (width <= 0 || columns % width == 0) return 0;
    SendMessageW(v, SCI_SETLINEINDENTATION, line, columns - columns % width);
    pos = SendMessageW(v, SCI_GETLINEINDENTPOSITION, line, 0);
    SendMessageW(v, SCI_SETSEL, pos, pos);
    return 1;
}
static void tell(const wchar_t *message) {
    SetWindowTextW(breadcrumb, message);
    if (!mode) SendMessageW(owner_panel, SA_OUTLINE_FEEDBACK, 0, (LPARAM)message);
}
static int macro_matches_filter(const char *name) {
    wchar_t candidate[130];
    size_t i, length, query_length = wcslen(macro_filter);
    if (!query_length) return 1;
    candidate[0] = L'%';
    for (i = 0; name[i] && i + 2 < sizeof(candidate) / sizeof(candidate[0]); ++i)
        candidate[i + 1] = (wchar_t)(unsigned char)name[i];
    candidate[i + 1] = 0;
    length = wcslen(candidate);
    if (query_length > length) return 0;
    for (i = 0; i + query_length <= length; ++i)
        if (CompareStringW(LOCALE_USER_DEFAULT, NORM_IGNORECASE, candidate + i,
                           (int)query_length, macro_filter, (int)query_length) == CSTR_EQUAL)
            return 1;
    return 0;
}
static void copy_indent(size_t pos, char *out) { size_t a = pos, i = 0; while (a && doc.text[a - 1] != '\n' && doc.text[a - 1] != '\r') --a; while (a < pos && i < 200 && (doc.text[a] == ' ' || doc.text[a] == '\t')) out[i++] = doc.text[a++]; out[i] = 0; }
static int analyze(void) {
    HWND v = active(); LRESULT id = buffer(), length; char *text; SaDoc next;
    if (!initialized || !sas()) return 0;
    if (!changed && doc.text && v == doc_view && id == doc_id) return 1;
    if (v != doc_view || id != doc_id) fold_cache_valid = 0;
    length = SendMessageW(v, SCI_GETLENGTH, 0, 0);
    if (length < 0 || length > SA_MAX_BYTES) { tell(L"Smart editing supports SAS buffers up to 4 MB."); return 0; }
    text = malloc((size_t)length + 1); if (!text) return 0;
    SendMessageW(v, SCI_GETTEXT, length + 1, (LPARAM)text); text[length] = 0;
    if (!sa_parse(text, (size_t)length, &next)) { free(text); return 0; }
    free(text); sa_free(&doc); doc = next; changed = 0; doc_view = v; doc_id = id; first_edit = (size_t)-1; ++doc_generation; return 1;
}
static void replace(HWND v, size_t a, size_t b, const char *text, size_t anchor, size_t caret) {
    ++busy;
    SendMessageW(v, SCI_BEGINUNDOACTION, 0, 0);
    SendMessageW(v, SCI_SETTARGETRANGE, a, b);
    SendMessageW(v, SCI_REPLACETARGET, strlen(text), (LPARAM)text);
    SendMessageW(v, SCI_SETSEL, anchor, caret);
    SendMessageW(v, SCI_ENDUNDOACTION, 0, 0);
    --busy; changed = 1;
}
static void insert_edit(HWND v, size_t a, size_t b, SaEdit *edit, int stops) {
    int i; stop_count = 0; snippet_internal = 1;
    replace(v, a, b, edit->text, a + edit->caret, a + edit->caret);
    snippet_internal = 0;
    if (stops && opt[OPT_TAB] && edit->count) {
        stop_count = edit->count; stop_index = 0; snippet_view = v; snippet_doc = buffer(); snippet_end = a + strlen(edit->text);
        for (i = 0; i < stop_count; ++i) { stop_start[i] = a + edit->starts[i]; stop_end[i] = a + edit->ends[i]; }
        SendMessageW(v, SCI_SETSEL, stop_start[0], stop_end[0]);
    }
}
static void go(int line, const wchar_t *file) {
    HWND v;
    if (file && *file) { if (!sa_local_path(file, 0)) { tell(L"Definition path must be an ordinary local C: file."); return; }
        if (!SendMessageW(host.npp, NPPM_DOOPEN, 0, (LPARAM)file)) return; }
    v = active(); SendMessageW(v, SCI_ENSUREVISIBLE, line, 0); SendMessageW(v, SCI_GOTOLINE, line, 0);
    SendMessageW(v, SCI_SETENDATLASTLINE, FALSE, 0); SendMessageW(v, SCI_SCROLLVERTICAL, line, 0); SetFocus(v);
}
static void clear_rows(void) { if (rows_count) SendMessageW(results, LB_RESETCONTENT, 0, 0); rows_count = 0; library_rows_valid = 0; rows_generation = 0; rows_mode = -1; }
static void add_row(const char *label, const wchar_t *file, int line, size_t position) {
    wchar_t w[2048]; UINT cp = file ? CP_UTF8 : (UINT)SendMessageW(active(), SCI_GETCODEPAGE, 0, 0);
    if (rows_count >= 4096) return;
    if (!cp) cp = CP_ACP;
    if (!MultiByteToWideChar(cp, 0, label, -1, w, 2048)) wcscpy(w, L"(entry)");
    SendMessageW(results, LB_ADDSTRING, 0, (LPARAM)w);
    rows[rows_count].line = line; rows[rows_count].position = position;
    if (file) wcsncpy(rows[rows_count].file, file, SA_PATH - 1); else rows[rows_count].file[0] = 0;
    ++rows_count;
}
static void show_mode(int n) {
    mode = n; SendMessageW(mode_combo, CB_SETCURSEL, n, 0);
    ShowWindow(outline_tree, n ? SW_HIDE : SW_SHOW); ShowWindow(results, n ? SW_SHOW : SW_HIDE);
    SendMessageW(owner_panel, SA_OUTLINE_MODE_CHANGED, n, 0);
}
static void fill_results(void) {
    int i; char label[1024]; SaLibraryIndex *index;
    if (!mode || mode == 3 || (mode != 4 && !analyze())) return;
    if (mode == 4) {
        int updating; char status[160]; wchar_t wide[200];
        EnterCriticalSection(&library.lock); updating = library.updating; strcpy(status, library.status); LeaveCriticalSection(&library.lock);
        MultiByteToWideChar(CP_UTF8, 0, updating ? "Updating library - existing macros are available." : status, -1, wide, 200);
        tell(wide);
        index = sa_library_acquire(&library);
        if (!index) return;
        if (library_rows_valid && library_rows_generation == index->generation) { sa_library_release(index); return; }
    } else { index = NULL; if (rows_generation == doc_generation && rows_mode == mode) return; }
    clear_rows();
    rows_generation = doc_generation; rows_mode = mode;
    if (mode == 1) {
        for (i = 0; i < doc.nb; ++i) { SaBlock *b = &doc.blocks[i]; SaToken *t = &doc.tokens[b->open];
            if (b->kind != SA_STEP && b->kind != SA_PROC && b->kind != SA_MACRO) continue;
            sprintf(label, "%s %s    [line %d]", b->kind == SA_STEP ? "DATA" : b->kind == SA_PROC ? "PROC" : "%MACRO", b->name, t->line + 1); add_row(label, NULL, t->line, t->start);
        }
        for (i = 0; i < doc.ns; ++i) if (doc.symbols[i].definition && doc.symbols[i].kind == SA_SYM_VAR) {
            SaToken *t = &doc.tokens[doc.symbols[i].token]; sprintf(label, "&%s    [line %d]", doc.symbols[i].name, t->line + 1); add_row(label, NULL, t->line, t->start);
        }
    } else if (mode == 2) {
        if (!opt[OPT_WARN]) { add_row("Structural warnings are disabled in Settings.", NULL, 0, 0); return; }
        for (i = 0; i < doc.nd; ++i) { SaDiagnostic *d = &doc.diagnostics[i]; SaToken *t = &doc.tokens[d->token];
            sprintf(label, "%s line %d: %s", d->severity == 2 ? "Hint" : "Warning", t->line + 1, d->message); add_row(label, NULL, t->line, t->start);
        }
        if (!doc.nd) add_row("No structural warnings found (static checks, not SAS compilation).", NULL, 0, 0);
    } else if (mode == 4) {
        if (index) {
            int f, m;
            for (f = 0; f < index->nf; ++f) for (m = 0; m < index->files[f].doc.nm; ++m) {
                SaMacro *macro = &index->files[f].doc.macros[m]; wchar_t *base = wcsrchr(index->files[f].path, L'\\'); char filename[500];
                WideCharToMultiByte(CP_UTF8, 0, base ? base + 1 : index->files[f].path, -1, filename, sizeof(filename), NULL, NULL);
                sprintf(label, "%%%s (%d parameters)    %s", macro->name, macro->count, filename);
                add_row(label, index->files[f].path, index->files[f].doc.tokens[macro->token].line, 0);
            }
            if (!rows_count) add_row(*index->status ? index->status : "No macros indexed yet.", NULL, 0, 0);
            library_rows_generation = index->generation; library_rows_valid = 1;
            sa_library_release(index);
        }
    } else if (mode == 5) {
        for (i = 0; i < doc.nm; ++i) {
            SaMacro *macro = &doc.macros[i];
            SaToken *token = &doc.tokens[macro->token];
            if (!macro_matches_filter(macro->name)) continue;
            sprintf(label, "%%%s", macro->name);
            add_row(label, NULL, token->line, token->start);
        }
        if (rows_count)
            tell(*macro_filter ? L"Matching macros in the current SAS file." : L"Macros defined in the current SAS file.");
        else
            tell(*macro_filter ? L"No matching macros." : L"No macro definitions found.");
    }
}

static SaMacro *macro_for_row(int row) {
    int i;
    if (row < 0 || row >= rows_count || rows_mode != 5) return NULL;
    for (i = 0; i < doc.nm; ++i) {
        SaMacro *macro = &doc.macros[i];
        if (macro->token >= 0 && macro->token < doc.nt &&
            doc.tokens[macro->token].start == rows[row].position) return macro;
    }
    return NULL;
}

static int copy_macro_code(int row) {
    HWND view = active();
    SaMacro *macro;
    SaBlock *block;
    const char *source;
    size_t start, end, p;
    int token, have_name = 0;
    if (mode != 5 || changed || !doc.text || view != doc_view || buffer() != doc_id ||
        (size_t)SendMessageW(view, SCI_GETLENGTH, 0, 0) != doc.length) return 0;
    macro = macro_for_row(row);
    if (!macro || macro->block < 0 || macro->block >= doc.nb) return 0;
    block = &doc.blocks[macro->block];
    if (block->kind != SA_MACRO || block->close < 0 || block->open < 0 ||
        block->open >= doc.nt || block->close >= doc.nt) return 0;
    start = doc.tokens[block->open].start;
    end = doc.tokens[block->close].end;
    /* Include indentation when it is the only text before %MACRO on its line. */
    while (start && doc.text[start - 1] != '\n' && doc.text[start - 1] != '\r') --start;
    for (p = start; p < doc.tokens[block->open].start; ++p) {
        if (doc.text[p] != ' ' && doc.text[p] != '\t') {
            start = doc.tokens[block->open].start;
            break;
        }
    }
    /* %MEND may carry the macro name before its terminating semicolon. */
    for (token = block->close + 1; token < doc.nt; ++token) {
        SaToken *ending = &doc.tokens[token];
        if (ending->kind == SA_COMMENT) continue;
        if (sa_token_is(&doc, token, ";")) { end = ending->end; break; }
        if (have_name || !sa_token_is(&doc, token, macro->name)) return 0;
        have_name = 1;
    }
    if (token == doc.nt) return 0;
    source = (const char *)SendMessageW(view, SCI_GETRANGEPOINTER, 0, (LPARAM)doc.length);
    if (!source || memcmp(source, doc.text, doc.length)) return 0;
    if (end < doc.length && doc.text[end] == '\r') {
        ++end;
        if (end < doc.length && doc.text[end] == '\n') ++end;
    } else if (end < doc.length && doc.text[end] == '\n') ++end;
    SendMessageW(view, SCI_COPYRANGE, start, (LPARAM)end);
    return 1;
}

static int result_row_at(HWND list, POINT client) {
    LRESULT hit = SendMessageW(list, LB_ITEMFROMPOINT, 0, MAKELPARAM(client.x, client.y));
    RECT rect;
    if (HIWORD(hit) || SendMessageW(list, LB_GETITEMRECT, LOWORD(hit), (LPARAM)&rect) == LB_ERR ||
        !PtInRect(&rect, client)) return -1;
    return LOWORD(hit);
}

int sa_assist_context(HWND control, LPARAM lp) {
    POINT point;
    int row, choice;
    HMENU menu;
    if (!owner_panel || control != results || mode != 5) return 0;
    if (lp == -1) {
        RECT rect;
        row = (int)SendMessageW(results, LB_GETCURSEL, 0, 0);
        if (row < 0 || SendMessageW(results, LB_GETITEMRECT, row, (LPARAM)&rect) == LB_ERR) return 1;
        point.x = rect.left + 8; point.y = rect.bottom;
        ClientToScreen(results, &point);
    } else {
        POINT client;
        point.x = (short)LOWORD(lp); point.y = (short)HIWORD(lp); client = point;
        ScreenToClient(results, &client);
        row = result_row_at(results, client);
        if (row < 0) return 1;
        SendMessageW(results, LB_SETCURSEL, row, 0);
    }
    if (!macro_for_row(row) || !(menu = CreatePopupMenu())) return 1;
    unsigned generation = doc_generation;
    size_t position = rows[row].position;
    AppendMenuW(menu, MF_STRING, 1, L"매크로 코드 복사");
    choice = TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_NONOTIFY, point.x, point.y, owner_panel, NULL);
    DestroyMenu(menu);
    if (choice == 1) {
        if (generation == doc_generation && row < rows_count && rows[row].position == position &&
            copy_macro_code(row)) tell(L"매크로 코드가 클립보드에 복사되었습니다.");
        else tell(L"매크로 코드를 복사하지 못했습니다. 문서와 매크로 정의를 확인하세요.");
    }
    return 1;
}

static void caret_display(void) {
    size_t p; int i, b, chain[128], n = 0; char label[1024] = "SAS"; wchar_t w[1024]; HWND v = active();
    if (painting_markers || changed || !doc.text || v != doc_view || buffer() != doc_id || !sas()) return;
    p = (size_t)SendMessageW(v, SCI_GETCURRENTPOS, 0, 0);
    if (display_caret == (LRESULT)p && display_generation == doc_generation && display_section == section_generation) return;
    display_caret = (LRESULT)p; display_generation = doc_generation; display_section = section_generation;
    b = sa_block_at(&doc, p);
    for (i = b; i >= 0 && n < 128; i = doc.blocks[i].parent) if (doc.blocks[i].kind != SA_PAREN) chain[n++] = i;
    while (n && strlen(label) < 700) { SaBlock *block = &doc.blocks[chain[--n]]; char token_name[128];
        sa_token_text(&doc, block->open, token_name, sizeof(token_name)); strcat(label, " > "); strcat(label, token_name);
        if (*block->name) { strcat(label, " "); strcat(label, block->name); }
    }
    if (*current_section && strlen(label) + strlen(current_section) < sizeof(label) - 4) { strcat(label, " > "); strcat(label, current_section); }
    if (strcmp(last_breadcrumb, label)) { UINT cp = (UINT)SendMessageW(v, SCI_GETCODEPAGE, 0, 0); MultiByteToWideChar(cp ? cp : CP_ACP, 0, label, -1, w, 1024); SetWindowTextW(breadcrumb, w); strcpy(last_breadcrumb, label); }
    if (indicator >= 0) {
        int desired = -1, same_document = marked_view == v && marked_doc == doc_id;
        if (b >= 0 && (p <= doc.tokens[doc.blocks[b].open].end ||
            (doc.blocks[b].close >= 0 && p >= doc.tokens[doc.blocks[b].close].start))) desired = b;
        if (same_document && marked_generation == doc_generation && marked_block == desired) return;
        painting_markers = 1;
        SendMessageW(v, SCI_SETINDICATORCURRENT, indicator, 0);
        if (!same_document || (marked_generation != doc_generation && marker_count))
            SendMessageW(v, SCI_INDICATORCLEARRANGE, 0, doc.length);
        else for (i = 0; i < marker_count; ++i)
            SendMessageW(v, SCI_INDICATORCLEARRANGE, marker_start[i], marker_end[i] - marker_start[i]);
        marker_count = 0;
        if (desired >= 0) {
            SaBlock *block = &doc.blocks[desired]; SaToken *t = &doc.tokens[block->open];
            marker_start[marker_count] = t->start; marker_end[marker_count++] = t->end;
            if (block->close >= 0) { t = &doc.tokens[block->close]; marker_start[marker_count] = t->start; marker_end[marker_count++] = t->end; }
            for (i = 0; i < marker_count; ++i) SendMessageW(v, SCI_INDICATORFILLRANGE, marker_start[i], marker_end[i] - marker_start[i]);
        }
        marked_view = v; marked_doc = doc_id; marked_generation = doc_generation; marked_block = desired;
        painting_markers = 0;
    }
}
static void dedent(void) {
    HWND v = active(); size_t p, a, first; int i;
    if (!opt[OPT_INDENT] || !editable(v) || !analyze()) return;
    p = (size_t)SendMessageW(v, SCI_GETCURRENTPOS, 0, 0); a = p;
    while (a && doc.text[a - 1] != '\r' && doc.text[a - 1] != '\n') --a;
    first = a; while (first < p && (doc.text[first] == ' ' || doc.text[first] == '\t')) ++first;
    for (i = 0; i < doc.nb; ++i) { SaBlock *b = &doc.blocks[i];
        if (b->kind != SA_PAREN && b->close >= 0 && doc.tokens[b->close].start == first) {
            char indent[201]; size_t n; copy_indent(doc.tokens[b->open].start, indent); n = strlen(indent);
            if (n != first - a || memcmp(doc.text + a, indent, n)) replace(v, a, first, indent, p - (first - a) + n, p - (first - a) + n);
            break;
        }
    }
}
static void folds(void) {
    int *levels, i, line; HWND v = active();
    if (!opt[OPT_FOLD] || !doc.text || changed || folds_generation == doc_generation) return;
    levels = calloc((size_t)doc.lines + 1, sizeof(int)); if (!levels) return;
    for (i = 0; i < doc.nb; ++i) { SaBlock *b = &doc.blocks[i]; int a, z;
        if (b->kind == SA_PAREN || b->close < 0) continue;
        a = doc.tokens[b->open].line; z = doc.tokens[b->close].line; if (z <= a) continue;
        ++levels[a + 1]; --levels[z + 1];
    }
    for (line = 0, i = 0; line < doc.lines; ++line) {
        int header; i += levels[line]; header = line + 1 < doc.lines && levels[line + 1] > 0;
        int level = SC_FOLDLEVELBASE + i + (header ? SC_FOLDLEVELHEADERFLAG : 0);
        if (!fold_cache_valid || fold_cache_lines != doc.lines || !fold_cache || fold_cache[line] != level)
            SendMessageW(v, SCI_SETFOLDLEVEL, line, level);
        levels[line] = level;
    }
    free(fold_cache); fold_cache = levels; fold_cache_lines = doc.lines; fold_cache_valid = 1; folds_generation = doc_generation;
}
static void clear_reference_colors(HWND view) {
    if (reference_indicator < 0) return;
    LRESULT previous = SendMessageW(view, SCI_GETINDICATORCURRENT, 0, 0);
    SendMessageW(view, SCI_SETINDICATORCURRENT, reference_indicator, 0);
    SendMessageW(view, SCI_INDICATORCLEARRANGE, 0, SendMessageW(view, SCI_GETLENGTH, 0, 0));
    SendMessageW(view, SCI_SETINDICATORCURRENT, previous, 0);
}

/* All coordinates except offset are relative to the start of the tokenized slice. */
static void paint_references(HWND view, const SaDoc *syntax, size_t offset, size_t from, size_t to) {
    if (reference_indicator < 0) return;
    LRESULT previous = SendMessageW(view, SCI_GETINDICATORCURRENT, 0, 0);
    LRESULT value = SendMessageW(view, SCI_GETINDICATORVALUE, 0, 0);
    COLORREF bg = (COLORREF)SendMessageW(view, SCI_STYLEGETBACK, SCE_SAS_IDENTIFIER, 0);
    int dark = GetRValue(bg) * 299 + GetGValue(bg) * 587 + GetBValue(bg) * 114 < 128000;
    COLORREF dataset = dark ? RGB(96, 218, 210) : RGB(0, 102, 96);
    COLORREF column = dark ? RGB(193, 165, 255) : RGB(106, 54, 139);
    SendMessageW(view, SCI_SETINDICATORCURRENT, reference_indicator, 0);
    size_t cursor = from;
    for (int i = 0; i < syntax->nt; ++i) {
        const SaToken *t = &syntax->tokens[i];
        if (t->start >= to) break;
        if (!t->reference_style || t->end <= from) continue;
        size_t start = t->start > from ? t->start : from;
        while (i + 1 < syntax->nt && syntax->tokens[i + 1].reference_style == t->reference_style &&
            syntax->tokens[i].end == syntax->tokens[i + 1].start) ++i;
        size_t end = syntax->tokens[i].end < to ? syntax->tokens[i].end : to;
        if (cursor < start) SendMessageW(view, SCI_INDICATORCLEARRANGE, offset + cursor, start - cursor);
        SendMessageW(view, SCI_SETINDICATORVALUE, SC_INDICVALUEBIT | (t->reference_style == SA_STYLE_DATASET ? dataset : column), 0);
        SendMessageW(view, SCI_INDICATORFILLRANGE, offset + start, end - start);
        cursor = end;
    }
    if (cursor < to) SendMessageW(view, SCI_INDICATORCLEARRANGE, offset + cursor, to - cursor);
    SendMessageW(view, SCI_SETINDICATORVALUE, value, 0);
    SendMessageW(view, SCI_SETINDICATORCURRENT, previous, 0);
}

static void queue_reference_colors(void) {
    if (reference_indicator >= 0 && !references_posted)
        references_posted = PostMessageW(owner_panel, SA_REFRESH_REFERENCE_COLORS, 0, 0);
}

void sa_assist_visible_references(void) {
    references_posted = 0;
    if (!initialized || busy || reference_indicator < 0) return;
    HWND view = active();
    reference_top_line = SendMessageW(view, SCI_GETFIRSTVISIBLELINE, 0, 0);
    if (SendMessageW(view, SCI_GETLEXER, 0, 0) != SCLEX_SAS) return;
    LRESULT length = SendMessageW(view, SCI_GETLENGTH, 0, 0);
    if (length <= 0 || length > SA_MAX_BYTES) return;
    int cached = doc.text && doc_view == view && doc_id == buffer();
    if (cached && !changed && syntax_generation == doc_generation) return;

    LRESULT rows = SendMessageW(view, SCI_LINESONSCREEN, 0, 0);
    LRESULT first = SendMessageW(view, SCI_DOCLINEFROMVISIBLE, reference_top_line, 0);
    LRESULT last = SendMessageW(view, SCI_DOCLINEFROMVISIBLE, reference_top_line + rows + 1, 0);
    LRESULT from = SendMessageW(view, SCI_POSITIONFROMLINE, first, 0);
    LRESULT to = SendMessageW(view, SCI_POSITIONFROMLINE, last + 1, 0);
    if (to < 0 || last < first) to = length;
    if (from < 0 || from >= to) return;
    if (cached && !changed) {
        paint_references(view, &doc, 0, (size_t)from, (size_t)to);
        return;
    }

    size_t offset = 0;
    int proc_sql = 0;
    if (cached && first_edit != (size_t)-1) {
        size_t unchanged = first_edit < (size_t)from ? first_edit : (size_t)from;
        offset = sa_reference_restart(&doc, unchanged, &proc_sql);
    }
    /* Look past the viewport so a parenthesis after a comment or line break
       still distinguishes a qualified function call from a column. */
    size_t end = (size_t)to;
    LRESULT next_line = last + 1, extra_lines = 1;
    SaDoc slice;
    for (;;) {
        const char *text = (const char *)SendMessageW(view, SCI_GETRANGEPOINTER, offset, end - offset);
        if (!text || !sa_lex_references(text, end - offset, proc_sql, &slice)) return;
        int last_code = slice.nt - 1;
        while (last_code >= 0 && slice.tokens[last_code].kind == SA_COMMENT) --last_code;
        if (end == (size_t)length || last_code < 0) break;
        const SaToken *tail = &slice.tokens[last_code];
        if (tail->start + offset >= (size_t)to || tail->end + offset <= (size_t)from ||
            tail->reference_style != SA_STYLE_COLUMN) break;
        sa_free(&slice);
        next_line += extra_lines;
        extra_lines *= 2;
        LRESULT next_end = SendMessageW(view, SCI_POSITIONFROMLINE, next_line, 0);
        end = next_end > (LRESULT)end ? (size_t)next_end : (size_t)length;
    }
    paint_references(view, &slice, offset, (size_t)from - offset, (size_t)to - offset);
    sa_free(&slice);
}

static void paint_syntax(void) {
    HWND view = doc_view;
    LRESULT native_end;
    int i;
    static const int styles[] = {
        [SA_STYLE_IDENTIFIER] = SCE_SAS_IDENTIFIER,
        [SA_STYLE_DATASET] = SCE_SAS_IDENTIFIER,
        [SA_STYLE_COLUMN] = SCE_SAS_IDENTIFIER,
        [SA_STYLE_FUNCTION] = SCE_SAS_BLOCK_KEYWORD,
        [SA_STYLE_STATEMENT] = SCE_SAS_STATEMENT
    };
    if (painting_syntax || (syntax_generation == doc_generation && !syntax_invalidated)) return;
    if (SendMessageW(view, SCI_GETLEXER, 0, 0) != SCLEX_SAS) return;
    painting_syntax = 1;
    /* Restore the lexer baseline after edits that may have changed another token's role. */
    if (syntax_generation != doc_generation ||
        (size_t)SendMessageW(view, SCI_GETENDSTYLED, 0, 0) < doc.length)
        SendMessageW(view, SCI_COLOURISE, 0, -1);
    native_end = SendMessageW(view, SCI_GETENDSTYLED, 0, 0);
    for (i = 0; i < doc.nt; ++i) {
        const SaToken *token = &doc.tokens[i];
        int role = sa_contextual_style(&doc, i);
        if (role == SA_STYLE_DEFAULT) continue;
        SendMessageW(view, SCI_STARTSTYLING, token->start, 0);
        SendMessageW(view, SCI_SETSTYLING, token->end - token->start, styles[role]);
    }
    /* Writing individual spans also moves Scintilla's end-of-styling position. */
    SendMessageW(view, SCI_STARTSTYLING, native_end, 0);
    if (syntax_generation != doc_generation) paint_references(view, &doc, 0, 0, doc.length);
    syntax_generation = doc_generation;
    syntax_invalidated = painting_syntax = 0;
    if (opt[OPT_FOLD]) { fold_cache_valid = 0; folds_generation = 0; }
}

void sa_assist_refresh(void) {
    if (!initialized || busy) return;
    tab_pending = 0;
    if (!sas()) { sa_free(&doc); changed = 1; stop_count = pair_count = 0; if (mode == 4) fill_results(); else { clear_rows(); tell(L"The SAS outline is available for SAS documents."); } return; }
    if (analyze()) { paint_syntax(); caret_display(); folds(); fill_results(); retry_completion(); }
}
void sa_assist_tick(void) {
    if (!initialized || busy) return;
    if (tab_pending && ((GetKeyState(VK_CONTROL) & 0x8000) || (DWORD)(edit_clock() - tab_activated) < 180)) return;
    /* Poll published library snapshots even during typing; document analysis,
       folds and diagnostics wait until editing has been idle. */
    if ((DWORD)(edit_clock() - last_edit) < ASSIST_IDLE_MS) { if (mode == 4) fill_results(); return; }
    sa_assist_refresh();
}
static int prefix(char *out, size_t *start, size_t *end) {
    size_t p, a; if (!analyze()) return 0;
    p = (size_t)SendMessageW(active(), SCI_GETCURRENTPOS, 0, 0); if (p > doc.length || sa_context(&doc, p)) return 0;
    a = p; while (a && (isalnum((unsigned char)doc.text[a - 1]) || doc.text[a - 1] == '_')) --a;
    if (a && (doc.text[a - 1] == '%' || doc.text[a - 1] == '&')) --a;
    if (p - a > 127 || a == p) return 0;
    memcpy(out, doc.text + a, p - a); out[p - a] = 0; *start = a; *end = p; return 1;
}
static void candidate(const char *value, const char *pre) {
    size_t k = strlen(pre), used = strlen(completion_list); const char *p = completion_list;
    if (_strnicmp(value, pre, k) || used + strlen(value) + 2 >= sizeof(completion_list)) return;
    if (*value != '%' && strlen(value) == k) return;
    while (*p) { const char *z = strchr(p, '\n'); size_t n = z ? (size_t)(z - p) : strlen(p);
        if (n == strlen(value) && !_strnicmp(value, p, n)) return; if (!z) break; p = z + 1;
    }
    if (used) strcat(completion_list, "\n"); strcat(completion_list, value);
}
static int list_contains(const char *list, const char *name) {
    size_t length = strlen(name);
    while (*list) { const char *end = strchr(list, '\n'); size_t n = end ? (size_t)(end - list) : strlen(list);
        if (n == length && !_strnicmp(list, name, n)) return 1;
        if (!end) break; list = end + 1;
    }
    return 0;
}
static void macro_candidates(HWND v, const char *pre, size_t caret) {
    SaLibraryIndex *index; int i; char item[160], words[1024], *word;
    unsigned generation = 0;
    static const char *builtins = "%MACRO %MEND %DO %END %IF %THEN %ELSE %LET %LOCAL %GLOBAL %PUT %INCLUDE %RETURN %GOTO %WHILE %UNTIL %SYSFUNC %QSYSFUNC %EVAL %SYSEVALF %SCAN %QSCAN %SUBSTR %QSUBSTR %UPCASE %QUPCASE %LENGTH %INDEX %SYMEXIST %SUPERQ %STR %NRSTR %QUOTE %NRQUOTE %BQUOTE %NRBQUOTE %UNQUOTE";
    if (opt[OPT_KEYWORDS]) { strcpy(words, builtins); word = strtok(words, " "); while (word) { candidate(word, pre); word = strtok(NULL, " "); } }
    if (!opt[OPT_MACROS]) return;
    for (i = 0; i < doc.nm; ++i) { sprintf(item, "%%%s", doc.macros[i].name); candidate(item, pre); }
    if ((index = sa_library_acquire(&library)) != NULL) { int f, m;
        generation = index->generation;
        for (f = 0; f < index->nf; ++f) for (m = 0; m < index->files[f].doc.nm; ++m) { sprintf(item, "%%%s", index->files[f].doc.macros[m].name); candidate(item, pre); }
        sa_library_release(index);
    }
    { int updating; EnterCriticalSection(&library.lock);
        updating = library.updating || (library.current && library.current->generation != generation);
        LeaveCriticalSection(&library.lock);
        if (updating) { retry_view = v; retry_doc = buffer(); retry_caret = (LRESULT)caret; retry_generation = generation; }
    }
}
static void show_completion(HWND v, const char *pre, size_t a, size_t b) {
    char selected[256] = ""; int owns = completion_view == v && completion_doc == buffer() && completion_start == a;
    if (owns && SendMessageW(v, SCI_AUTOCACTIVE, 0, 0)) {
        LRESULT n = SendMessageW(v, SCI_AUTOCGETCURRENTTEXT, 0, 0);
        if (n > 0 && n < sizeof(selected)) SendMessageW(v, SCI_AUTOCGETCURRENTTEXT, 0, (LPARAM)selected);
    }
    if (*completion_list) {
        int keep = *selected && list_contains(completion_list, selected) && !_strnicmp(selected, pre, strlen(pre));
        if (keep && !strcmp(completion_list, shown_completion_list)) return;
        completion_start = a; completion_view = v; completion_doc = buffer();
        SendMessageW(v, SCI_AUTOCSETSEPARATOR, '\n', 0); SendMessageW(v, SCI_AUTOCSETIGNORECASE, TRUE, 0);
        SendMessageW(v, SCI_AUTOCSETORDER, SC_ORDER_CUSTOM, 0); SendMessageW(v, SCI_AUTOCSETMAXHEIGHT, 12, 0);
        SendMessageW(v, SCI_AUTOCSETCHOOSESINGLE, FALSE, 0);
        SendMessageW(v, SCI_AUTOCSTOPS, 0, (LPARAM)""); SendMessageW(v, SCI_AUTOCSETFILLUPS, 0, (LPARAM)"");
        strcpy(shown_completion_list, completion_list);
        SendMessageW(v, SCI_AUTOCSHOW, b - a, (LPARAM)completion_list);
        if (keep) SendMessageW(v, SCI_AUTOCSELECT, 0, (LPARAM)selected);
    } else if (completion_view == v) {
        if (*selected && list_contains(shown_completion_list, selected)) SendMessageW(v, SCI_AUTOCCANCEL, 0, 0);
        completion_view = NULL;
    }
}
static void complete(int manual) {
    char pre[128], item[160], words[4096]; size_t a, b; int i; HWND v = active();
    static const char *keywords = "DATA PROC RUN QUIT DO END SELECT WHEN OTHERWISE IF THEN ELSE SET MERGE BY WHERE KEEP DROP RENAME LENGTH FORMAT INFORMAT LABEL ARRAY OUTPUT RETAIN LIBNAME FILENAME INPUT INFILE DATALINES CARDS TITLE FOOTNOTE ODS MODEL CLASS VAR TABLES WEIGHT FREQ ID MEANS STD SUM MIN MAX N NMISS CMISS MISSING CAT CATS CATX SUBSTR SCAN COMPRESS INPUT PUT INTCK INTNX TODAY DATE DATETIME LOG EXP SQRT ABS ROUND COALESCE";
    retry_view = NULL;
    if (!editable(v)) { if (manual) tell(L"Completion needs a writable SAS file (.sas) and one caret."); return; }
    if (!prefix(pre, &a, &b)) { if (manual) tell(L"Type a SAS name at the caret. Comments, strings and inline data are skipped."); return; }
    completion_list[0] = 0;
    if (*pre == '%') macro_candidates(v, pre, b);
    else {
        if (opt[OPT_KEYWORDS]) { char *p; size_t before = a; int t;
            while (before && isspace((unsigned char)doc.text[before - 1])) --before; t = before ? sa_token_at(&doc, before - 1) : -1;
            if (sa_token_is(&doc, t, "proc")) {
                for (i = 0; sa_procedures[i].name; ++i) candidate(sa_procedures[i].name, pre);
            } else {
                strcpy(words, keywords);
                p = strtok(words, " "); while (p) { candidate(p, pre); p = strtok(NULL, " "); }
            }
        }
        if (opt[OPT_SYMBOLS]) for (i = 0; i < doc.ns; ++i) if (doc.symbols[i].definition) {
            sprintf(item, "%s%s", doc.symbols[i].kind == SA_SYM_VAR ? "&" : "", doc.symbols[i].name); candidate(item, pre);
        }
    }
    show_completion(v, pre, a, b);
    if (!*completion_list && manual) tell(retry_view ? L"Library is updating. Matching macros will appear when ready." : L"No matching SAS completion. Check the macro name and Settings.");
}
void __cdecl sa_assist_complete(void) { changed = 1; complete(1); }
/* Restore macro candidates after native input without parsing the whole file.
   Cached lexical context is valid only before the earliest outstanding edit. */
static void fast_completion(HWND v) {
    CompletionRequest *request = &completion_request[v == host.second_view];
    char pre[128]; size_t a, b, i; LRESULT caret;
    if (!request->pending || busy || !initialized || v != active() || request->doc != buffer() ||
        !SendMessageW(v, SCI_GETFOCUS, 0, 0) || !editable(v) || !doc.text || doc_view != v || doc_id != buffer()) return;
    caret = SendMessageW(v, SCI_GETCURRENTPOS, 0, 0);
    if (caret < 0 || request->caret != caret || SendMessageW(v, SCI_GETANCHOR, 0, 0) != caret) return;
    a = b = (size_t)caret;
    while (a && b - a < sizeof(pre) - 1) {
        int c = (int)SendMessageW(v, SCI_GETCHARAT, a - 1, 0);
        if (!isalnum((unsigned char)c) && c != '_') break;
        --a;
    }
    if (!a || SendMessageW(v, SCI_GETCHARAT, a - 1, 0) != '%') return;
    --a;
    if (b - a >= sizeof(pre) || a > doc.length || (first_edit != (size_t)-1 && a > first_edit) || sa_context(&doc, a)) return;
    for (i = 0; i < b - a; ++i) pre[i] = (char)SendMessageW(v, SCI_GETCHARAT, a + i, 0);
    pre[i] = 0; completion_list[0] = 0; retry_view = NULL;
    macro_candidates(v, pre, b); show_completion(v, pre, a, b);
}
static void flush_completion(HWND v) {
    CompletionRequest *request = &completion_request[v == host.second_view];
    if (!request->pending || busy || !initialized) return;
    KillTimer(v, completion_message);
    request->pending = 0;
    if (v != active() || request->doc != buffer() || request->caret != SendMessageW(v, SCI_GETCURRENTPOS, 0, 0) || !SendMessageW(v, SCI_GETFOCUS, 0, 0)) return;
    changed = 1; complete(0);
}
static void queue_completion(HWND v) {
    CompletionRequest *request = &completion_request[v == host.second_view];
    request->pending = 1; request->doc = buffer(); request->caret = SendMessageW(v, SCI_GETCURRENTPOS, 0, 0);
    request->edited = edit_clock(); SetTimer(v, completion_message, COMPLETION_IDLE_MS, NULL);
    if (!request->posted && completion_message) request->posted = !!PostMessageW(v, completion_message, (WPARAM)module_handle, 0);
}
static void retry_completion(void) {
    SaLibraryIndex *index; unsigned generation;
    if (!retry_view) return;
    if (retry_view != active() || retry_doc != buffer() || retry_caret != SendMessageW(retry_view, SCI_GETCURRENTPOS, 0, 0) ||
        !SendMessageW(retry_view, SCI_GETFOCUS, 0, 0)) { retry_view = NULL; return; }
    index = sa_library_acquire(&library); generation = index ? index->generation : 0; sa_library_release(index);
    if (generation != retry_generation) complete(0);
}
static SaMacro *find_macro(const char *name, SaMacro *copy) {
    SaLibraryIndex *index; int i, f, m, found = 0, ambiguous = 0, best = -1; size_t caret = (size_t)SendMessageW(active(), SCI_GETCURRENTPOS, 0, 0), distance = (size_t)-1;
    for (i = 0; i < doc.nm; ++i) if (sa_equal(name, doc.macros[i].name)) {
        size_t p = doc.tokens[doc.macros[i].token].start, delta = p <= caret ? caret - p : doc.length + p;
        if (delta < distance) { distance = delta; best = i; }
    }
    if (best >= 0) { *copy = doc.macros[best]; return copy; }
    if ((index = sa_library_acquire(&library)) != NULL) {
        for (f = 0; f < index->nf; ++f) for (m = 0; m < index->files[f].doc.nm; ++m) if (sa_equal(name, index->files[f].doc.macros[m].name)) {
            const SaMacro *candidate = &index->files[f].doc.macros[m];
            if (!found) *copy = *candidate;
            else if (!sa_macro_signature_equal(copy, candidate)) ambiguous = 1;
            ++found;
        }
        sa_library_release(index);
    }
    if (ambiguous) tell(L"Macro signatures differ. Use Go to definition to choose.");
    return found && !ambiguous ? copy : NULL;
}
/* Only standalone calls get a final semicolon. Do not complete inside an
   existing argument list or add a terminator to a macro used in an expression. */
static int standalone_call(size_t a, size_t b, size_t *end) {
    size_t left = a, right = b, consumed = b;
    while (left && (doc.text[left - 1] == ' ' || doc.text[left - 1] == '\t')) --left;
    if (left && doc.text[left - 1] != '\n' && doc.text[left - 1] != '\r') return 0;
    while (right < doc.length && (doc.text[right] == ' ' || doc.text[right] == '\t')) ++right;
    if (right < doc.length && doc.text[right] == ';') {
        consumed = ++right;
        while (right < doc.length && (doc.text[right] == ' ' || doc.text[right] == '\t')) ++right;
    }
    if (right < doc.length && doc.text[right] != '\n' && doc.text[right] != '\r') return 0;
    *end = consumed; return 1;
}
static int expand_macro(HWND v, const char *name, size_t a, size_t b) {
    SaMacro *macro; SaEdit edit; char indent[201]; size_t end = b; int terminate, ok = 0;
    if (!opt[OPT_MACROS] || !opt[OPT_SKELETON] || name[0] != '%') return 0;
    { size_t after = b; while (after < doc.length && isspace((unsigned char)doc.text[after])) ++after;
        if (after < doc.length && doc.text[after] == '(') return 0;
    }
    macro = malloc(sizeof(*macro)); if (!macro) return 0;
    if (find_macro(name + 1, macro)) {
        terminate = standalone_call(a, b, &end); copy_indent(a, indent);
        if (sa_skeleton(macro, eol(v), indent, terminate, &edit)) {
            completion_view = retry_view = NULL;
            completion_request[v == host.second_view].pending = 0;
            SendMessageW(v, SCI_AUTOCCANCEL, 0, 0);
            insert_edit(v, a, end, &edit, 1); sa_edit_free(&edit); ok = 1;
        }
    }
    free(macro); return ok;
}
static int block_keyword(const char *name) {
    return sa_equal(name, "%MACRO") || sa_equal(name, "%DO") || sa_equal(name, "%IF") || sa_equal(name, "%LET");
}
static int expand_keyword(HWND v, const char *name, size_t a, size_t b) {
    SaEdit edit; char indent[201]; size_t end = b;
    if (!opt[OPT_STRUCTURE]) return 0;
    if (sa_function_template(name)) {
        int token = sa_token_at(&doc, a), next;
        if (token < 0 || doc.tokens[token].kind != SA_MACWORD || doc.tokens[token].end != b) return 0;
        next = token + 1;
        while (next < doc.nt && doc.tokens[next].kind == SA_COMMENT) ++next;
        if (sa_token_is(&doc, next, "(")) return 0;
    } else if (!block_keyword(name) || !standalone_call(a, b, &end)) return 0;
    copy_indent(a, indent);
    if (!sa_snippet(name, eol(v), indent, indent_settings(v), &edit)) return 0;
    completion_view = retry_view = NULL; completion_request[v == host.second_view].pending = 0;
    SendMessageW(v, SCI_AUTOCCANCEL, 0, 0);
    insert_edit(v, a, end, &edit, 1); sa_edit_free(&edit); return 1;
}
static int expand_exact_macro(HWND v) {
    size_t a, b, p, end; char name[128];
    if (!opt[OPT_STRUCTURE] && (!opt[OPT_MACROS] || !opt[OPT_SKELETON])) return 0;
    changed = 1; if (!analyze()) return 0;
    p = (size_t)SendMessageW(v, SCI_GETCURRENTPOS, 0, 0);
    if (p > doc.length || (size_t)SendMessageW(v, SCI_GETANCHOR, 0, 0) != p || sa_context(&doc, p)) return 0;
    b = p; while (b && (doc.text[b - 1] == ' ' || doc.text[b - 1] == '\t')) --b;
    a = b; while (a && (isalnum((unsigned char)doc.text[a - 1]) || doc.text[a - 1] == '_')) --a;
    if (!a || a == b || doc.text[a - 1] != '%' || b - (a - 1) >= sizeof(name)) return 0;
    --a; if (sa_context(&doc, a)) return 0;
    memcpy(name, doc.text + a, b - a); name[b - a] = 0;
    if (b == p && sa_function_template(name) && !SendMessageW(v, SCI_AUTOCACTIVE, 0, 0))
        return expand_keyword(v, name, a, b);
    if (!standalone_call(a, p, &end)) return 0;
    return expand_macro(v, name, a, p);
}
static int accept_choice(HWND v, const char *choice) {
    char name[256], pre[128]; size_t a, b; int owns, i;
    if (!choice || strlen(choice) >= sizeof(name) - 1 || !editable(v)) return 0;
    strcpy(name, choice); /* The notification text becomes invalid on cancel. */
    owns = completion_view == v && completion_doc == buffer() && list_contains(completion_list, name);
    if (!prefix(pre, &a, &b)) return 0;
    if (!owns) {
        if (*pre != '%' || !opt[OPT_KEYWORDS]) return 0;
        if (*name != '%') { memmove(name + 1, name, strlen(name) + 1); name[0] = '%'; }
        if (!block_keyword(name) && !sa_function_template(name)) return 0;
        for (i = 0; name[i]; ++i) name[i] = (char)toupper((unsigned char)name[i]);
    } else if (a != completion_start) return 0;
    if (_strnicmp(name, pre, strlen(pre))) return 0;
    if (expand_keyword(v, name, a, b)) return 1;
    if (expand_macro(v, name, a, b)) return 1;
    completion_request[v == host.second_view].pending = 0;
    retry_view = NULL; SendMessageW(v, SCI_AUTOCCANCEL, 0, 0);
    replace(v, a, b, name, a + strlen(name), a + strlen(name));
    completion_view = NULL; return 1;
}
static int accept_completion(HWND v) {
    char name[256]; LRESULT size;
    if (!SendMessageW(v, SCI_AUTOCACTIVE, 0, 0)) return 0;
    size = SendMessageW(v, SCI_AUTOCGETCURRENTTEXT, 0, 0); if (size <= 0 || size >= sizeof(name)) return 0;
    SendMessageW(v, SCI_AUTOCGETCURRENTTEXT, 0, (LPARAM)name);
    return accept_choice(v, name);
}
static int current_symbol(char *name, int *kind) {
    size_t p; int t; if (!analyze()) return 0;
    p = (size_t)SendMessageW(active(), SCI_GETCURRENTPOS, 0, 0); t = sa_token_at(&doc, p);
    if (t < 0) return 0;
    if (doc.tokens[t].kind >= SA_STRING) {
        size_t a = p, b = p;
        if (doc.tokens[t].kind != SA_STRING || doc.text[doc.tokens[t].start] != '"') return 0;
        while (a > doc.tokens[t].start && (isalnum((unsigned char)doc.text[a - 1]) || doc.text[a - 1] == '_')) --a;
        if (a > doc.tokens[t].start && (doc.text[a - 1] == '&' || doc.text[a - 1] == '%')) --a;
        if (doc.text[a] != '&' && doc.text[a] != '%') return 0;
        b = a + 1; while (b < doc.tokens[t].end && (isalnum((unsigned char)doc.text[b]) || doc.text[b] == '_')) ++b;
        if (b - a < 2 || b - a > 128) return 0;
        memcpy(name, doc.text + a + 1, b - a - 1); name[b - a - 1] = 0; *kind = doc.text[a] == '&' ? SA_SYM_VAR : SA_SYM_MACRO; return 1;
    }
    *kind = doc.tokens[t].kind == SA_VAR ? SA_SYM_VAR : SA_SYM_MACRO;
    sa_token_text(&doc, t, name, 128); if (*name == '%' || *name == '&') memmove(name, name + 1, strlen(name)); return 1;
}
void __cdecl sa_assist_definition(void) {
    char name[128]; int kind, t, f; size_t p; SaLibraryIndex *index;
    if (!current_symbol(name, &kind)) return; p = (size_t)SendMessageW(active(), SCI_GETCURRENTPOS, 0, 0);
    t = sa_definition(&doc, name, kind, p); if (t >= 0) { go(doc.tokens[t].line, NULL); return; }
    clear_rows(); show_mode(3);
    if ((index = sa_library_acquire(&library)) != NULL) {
        for (f = 0; f < index->nf; ++f) { SaDoc *d = &index->files[f].doc; t = sa_definition(d, name, kind, 0);
            if (t >= 0) { char label[1536], file[1024]; WideCharToMultiByte(CP_UTF8, 0, index->files[f].path, -1, file, sizeof(file), NULL, NULL); sprintf(label, "%s:%d    %s", file, d->tokens[t].line + 1, name); add_row(label, index->files[f].path, d->tokens[t].line, 0); }
        }
        sa_library_release(index);
    }
    if (rows_count == 1) go(rows[0].line, rows[0].file);
    else tell(rows_count ? L"Multiple definitions: choose a result." : L"No definition in current file or configured macro folders.");
}
static void refs_in(const SaDoc *d, const char *name, int kind, const wchar_t *file) {
    int i; char label[512], basename[256] = "Current file";
    if (file) { const wchar_t *p = wcsrchr(file, L'\\'); WideCharToMultiByte(CP_UTF8, 0, p ? p + 1 : file, -1, basename, sizeof(basename), NULL, NULL); }
    for (i = 0; i < d->ns; ++i) { SaSymbol *s = &d->symbols[i];
        if (s->kind == kind && sa_equal(s->name, name)) { SaToken *t = &d->tokens[s->token];
            sprintf(label, "%s:%d    %s%s%s", basename, t->line + 1, kind == SA_SYM_VAR ? "&" : "%", name, s->definition ? " [definition]" : ""); add_row(label, file, t->line, t->start);
        }
    }
}
void __cdecl sa_assist_references(void) {
    char name[128]; int kind, f; SaLibraryIndex *index; if (!current_symbol(name, &kind)) return;
    clear_rows(); show_mode(3); refs_in(&doc, name, kind, NULL);
    if ((index = sa_library_acquire(&library)) != NULL) { for (f = 0; f < index->nf; ++f) refs_in(&index->files[f].doc, name, kind, index->files[f].path); sa_library_release(index); }
    tell(L"References: current buffer and configured macro folders; click a row to jump.");
}
void __cdecl sa_assist_structure(void) { show_mode(1); sa_assist_refresh(); }
void __cdecl sa_assist_diagnostics(void) { show_mode(2); sa_assist_refresh(); }
static void format_range(int choice) {
    HWND v = active(); size_t a, b, p; char *text; int block;
    if (!editable(v) || !analyze()) return; stop_count = 0;
    p = (size_t)SendMessageW(v, SCI_GETCURRENTPOS, 0, 0);
    if (choice == 2) { a = 0; b = doc.length; }
    else if (choice == 1) { block = sa_block_at(&doc, p); if (block < 0 || doc.blocks[block].close < 0) return; a = doc.tokens[doc.blocks[block].open].start; b = doc.tokens[doc.blocks[block].close].end;
        while (a && doc.text[a - 1] != '\r' && doc.text[a - 1] != '\n') --a; while (b < doc.length && doc.text[b] != '\r' && doc.text[b] != '\n') ++b;
    } else { size_t q = (size_t)SendMessageW(v, SCI_GETANCHOR, 0, 0); a = p < q ? p : q; b = p > q ? p : q; if (a == b) return; }
    text = sa_format(&doc, a, b, indent_settings(v)); if (text) { replace(v, a, b, text, a, a + strlen(text)); free(text); }
}
void __cdecl sa_assist_format_selection(void) { format_range(0); }
void __cdecl sa_assist_format_block(void) { format_range(1); }
void __cdecl sa_assist_format_document(void) { format_range(2); }
void __cdecl sa_assist_align_assignments(void) {
    HWND v = active();
    if (!editable(v) || SendMessageW(v, SCI_GETSELECTIONNCARETVIRTUALSPACE, 0, 0) ||
        SendMessageW(v, SCI_GETSELECTIONNANCHORVIRTUALSPACE, 0, 0)) return;
    size_t caret = (size_t)SendMessageW(v, SCI_GETCURRENTPOS, 0, 0);
    size_t anchor = (size_t)SendMessageW(v, SCI_GETANCHOR, 0, 0);
    size_t start = caret < anchor ? caret : anchor;
    size_t end = caret > anchor ? caret : anchor;
    if (start == end || !analyze()) return;
    char *text = sa_align_assignments(&doc, start, end, eol(v), indent_settings(v));
    if (!text) return;
    size_t new_end = start + strlen(text);
    stop_count = 0;
    replace(v, start, end, text, anchor == start ? start : new_end, caret == start ? start : new_end);
    free(text);
}
void __cdecl sa_assist_rescan(void) { if (initialized) sa_library_start(&library, library_paths, path_count, opt[OPT_WATCH]); }
static int finish_section_comment(HWND v) {
    size_t p, line, first, marker, length, right, indent, n;
    const char *text, *newline;
    char *replacement;
    int macro;
    if (!semi_mode || !editable(v)) return 0;
    p = (size_t)SendMessageW(v, SCI_GETCURRENTPOS, 0, 0);
    if (!p || p != (size_t)SendMessageW(v, SCI_GETANCHOR, 0, 0)) return 0;
    line = (size_t)SendMessageW(v, SCI_LINEFROMPOSITION, p, 0);
    first = (size_t)SendMessageW(v, SCI_GETLINEINDENTPOSITION, line, 0);
    if (first >= p) return 0;
    macro = SendMessageW(v, SCI_GETCHARAT, first, 0) == '%';
    marker = first + macro;
    if (p - first <= (size_t)macro + 1 || SendMessageW(v, SCI_GETCHARAT, marker, 0) != '*') return 0;
    switch (SendMessageW(v, SCI_GETCHARAT, marker + 1, 0)) {
    case '*': case '=': case '-': break;
    default: return 0;
    }
    newline = eol(v);
    length = (size_t)SendMessageW(v, SCI_GETLENGTH, 0, 0);
    text = (const char *)SendMessageW(v, SCI_GETRANGEPOINTER, 0, length);
    if (!text || p > length || memchr(text + first, ';', p - first)) return 0;
    right = p;
    while (right < length && (text[right] == ' ' || text[right] == '\t')) ++right;
    if ((right < length && text[right] != '\r' && text[right] != '\n') ||
        !sa_section_position(text, first, !macro)) return 0;
    if (!macro && sas_statement_banner_border(text + first, p - first, SAS_MIN_BANNER_EQUALS, 0)) return 0;
    indent = 0;
    if (opt[OPT_INDENT] || opt[OPT_STRUCTURE]) {
        indent = first;
        while (indent && (text[indent - 1] == ' ' || text[indent - 1] == '\t')) --indent;
        indent = first - indent;
    }
    n = strlen(newline);
    replacement = malloc(1 + n + indent + 1);
    if (!replacement) return 0;
    replacement[0] = ';';
    memcpy(replacement + 1, newline, n);
    memcpy(replacement + 1 + n, text + first - indent, indent);
    replacement[1 + n + indent] = 0;
    stop_count = 0; completion_view = NULL;
    SendMessageW(v, SCI_AUTOCCANCEL, 0, 0);
    replace(v, p, p, replacement, p + 1 + n + indent, p + 1 + n + indent);
    free(replacement);
    return 1;
}

static int comment_separator(HWND v) {
    size_t p, a, first, last, end, indent, count, n, cursor;
    size_t length; const char *text, *newline; char marker, *replacement;
    if (!editable(v)) return 0;
    p = (size_t)SendMessageW(v, SCI_GETCURRENTPOS, 0, 0);
    if (p != (size_t)SendMessageW(v, SCI_GETANCHOR, 0, 0) || !p) return 0;
    /* Do not move Scintilla's gap for ordinary Enter presses. */
    marker = (char)SendMessageW(v, SCI_GETCHARAT, p - 1, 0);
    if (marker != '-' && marker != '=' && marker != '#' && marker != ' ' && marker != '\t') return 0;
    newline = eol(v);
    length = (size_t)SendMessageW(v, SCI_GETLENGTH, 0, 0);
    text = (const char *)SendMessageW(v, SCI_GETRANGEPOINTER, 0, length);
    if (!text || p > length) return 0;
    a = p; while (a && text[a - 1] != '\r' && text[a - 1] != '\n') --a;
    first = a; while (first < p && (text[first] == ' ' || text[first] == '\t')) ++first;
    if (first == p) return 0;
    marker = text[first];
    if (marker != '-' && marker != '=' && marker != '#') return 0;
    last = first; while (last < p && text[last] == marker) ++last;
    if (last - first < 4) return 0;
    end = last; while (end < length && (text[end] == ' ' || text[end] == '\t')) ++end;
    if (p > end || (end < length && text[end] != '\r' && text[end] != '\n') || !sa_section_position(text, first, 1)) return 0;
    indent = first - a; count = last - first;
    if (count < 196) count = 196;
    n = strlen(newline);
    replacement = malloc(1 + count + 1 + n + indent + 1);
    if (!replacement) return 0;
    replacement[0] = '*'; memset(replacement + 1, marker, count); replacement[count + 1] = ';';
    memcpy(replacement + count + 2, newline, n);
    memcpy(replacement + count + 2 + n, text + a, indent);
    replacement[count + 2 + n + indent] = 0;
    cursor = first + count + 2 + n + indent;
    stop_count = 0; completion_view = NULL;
    SendMessageW(v, SCI_AUTOCCANCEL, 0, 0);
    replace(v, first, end, replacement, cursor, cursor);
    free(replacement); return 1;
}

static int wrap_hash_heading(HWND v) {
    static const char border[] = SAS_HEADING_BORDER;
    size_t p = (size_t)SendMessageW(v, SCI_GETCURRENTPOS, 0, 0), s = p, line, end;
    int count = 0; char heading[24], *banner = NULL;
    const char *text, *newline; size_t length;
    size_t cursor;
    if (!editable(v) || p != (size_t)SendMessageW(v, SCI_GETANCHOR, 0, 0)) return 0;
    /* Cheap character checks avoid parsing ordinary spaces while typing. */
    while (s && count < 7 && SendMessageW(v, SCI_GETCHARAT, s - 1, 0) == '#') { --s; ++count; }
    if (!count || count > 6) return 0;
    newline = eol(v);
    length = (size_t)SendMessageW(v, SCI_GETLENGTH, 0, 0);
    text = (const char *)SendMessageW(v, SCI_GETRANGEPOINTER, 0, length);
    if (!text || p > length) return 0;
    line = s;
    while (line && (text[line - 1] == ' ' || text[line - 1] == '\t')) --line;
    if (line && text[line - 1] != '\r' && text[line - 1] != '\n') return 0;
    if (!sa_section_position(text, line, 0)) return 0;
    end = p;
    while (end < length && (text[end] == ' ' || text[end] == '\t')) ++end;
    if (end < length && text[end] != '\r' && text[end] != '\n') return 0;
    memcpy(heading, "/* ", 3); memset(heading + 3, '#', count);
    strcpy(heading + 3 + count, "  */");
    cursor = s + count + 4;
    if (count == 1) {
        if (s - line > INT_MAX) return 0;
        int indent = (int)(s - line);
        size_t border_and_break = sizeof(border) - 1 + strlen(newline) + indent;
        banner = malloc(2 * border_and_break + strlen(heading) + 1);
        if (!banner) return 0;
        sprintf(banner, "%s%s%.*s%s%s%.*s%s", border, newline, indent, text + line,
                heading, newline, indent, text + line, border);
        cursor += border_and_break;
    }
    stop_count = 0;
    SendMessageW(v, SCI_AUTOCCANCEL, 0, 0);
    replace(v, s, p, banner ? banner : heading, cursor, cursor);
    free(banner);
    return 1;
}

static int paired_delimiter(HWND v, size_t pos, char delimiter) {
    if (pair_view == v && pair_doc == buffer())
        for (int i = pair_count - 1; i >= 0; --i)
            if (pair_positions[i] == pos && pair_chars[i] == delimiter) return i;
    return -1;
}

static int complete_line_break(HWND v, size_t pos, int direct) {
    SaEdit edit;
    if (!(opt[OPT_INDENT] || opt[OPT_STRUCTURE] || semi_mode)) return 0;
    const char *newline = eol(v);
    size_t end = pos;
    int before_pair = semi_mode && pos < doc.length && doc.text[pos] == ')' && paired_delimiter(v, pos, ')') >= 0;
    if (direct || before_pair) {
        LRESULT line = SendMessageW(v, SCI_LINEFROMPOSITION, pos, 0);
        LRESULT first = SendMessageW(v, SCI_GETLINEINDENTPOSITION, line, 0);
        int token = first < 0 ? -1 : sa_token_at(&doc, (size_t)first);
        int drop = sa_token_is(&doc, token, "DROP");
        if (direct && (!semi_mode || (!drop && !sa_token_is(&doc, token, "DATA")))) return 0;
        if (drop && before_pair) ++end;
    }
    if (!sa_enter(&doc, end, newline, indent_settings(v), opt[OPT_STRUCTURE], semi_mode, &edit)) return 0;
    if (!edit.replace_before && (end != pos || (direct && edit.text[0] != ';'))) { sa_edit_free(&edit); return 0; }
    if (!opt[OPT_INDENT] && !opt[OPT_STRUCTURE]) {
        char *break_start = strpbrk(edit.text, "\r\n");
        if (break_start) {
            char *break_end = break_start + strlen(newline);
            *break_end = 0;
            edit.caret = (size_t)(break_end - edit.text);
        }
    }
    insert_edit(v, end - edit.replace_before, end, &edit, 1);
    sa_edit_free(&edit);
    return 1;
}

static LRESULT CALLBACK editor_proc(HWND v, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR subclass_id, DWORD_PTR ref) {
    int handled = 0, vi = v == host.second_view, key_input = 0;
    UINT native_msg = msg; WPARAM native_wp = wp;
    (void)subclass_id; (void)ref;
    if (msg == completion_message && wp == (WPARAM)module_handle) {
        completion_request[vi].posted = 0;
        fast_completion(v);
        return 0;
    }
    if (msg == WM_TIMER && wp == completion_message) {
        CompletionRequest *request = &completion_request[vi];
        DWORD elapsed = edit_clock() - request->edited;
        if (!request->pending) KillTimer(v, completion_message);
        else if (elapsed >= COMPLETION_IDLE_MS && !input_depth[vi]) flush_completion(v);
        return 0;
    }
    if (msg == WM_KILLFOCUS || msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN ||
        (msg == WM_KEYDOWN && (wp == VK_ESCAPE || (wp >= VK_PRIOR && wp <= VK_DOWN)))) {
        completion_request[vi].pending = 0; retry_view = NULL;
    }
    /* Scintilla performs Return/Tab on WM_KEYDOWN, before WM_CHAR.
       Consume both messages only when we actually replace the key action. */
    if (msg == WM_CHAR && suppressed_char[vi] == wp) { suppressed_char[vi] = 0; return 0; }
    if ((msg == SCI_BACKTAB || (msg == WM_KEYDOWN && wp == VK_TAB && (GetKeyState(VK_SHIFT) & 0x8000) &&
        !(GetKeyState(VK_CONTROL) & 0x8000) && !(GetKeyState(VK_MENU) & 0x8000))) &&
        initialized && !busy && v == active() && !(stop_count && snippet_view == v && snippet_doc == buffer()) &&
        dedent_to_stop(v)) {
        if (msg == WM_KEYDOWN) suppressed_char[vi] = '\t';
        return 0;
    }
    if (msg == WM_KEYDOWN) {
        suppressed_char[vi] = 0;
        if ((wp == VK_RETURN || wp == VK_TAB) && !(GetKeyState(VK_CONTROL) & 0x8000) && !(GetKeyState(VK_MENU) & 0x8000) &&
            !(wp == VK_TAB && (GetKeyState(VK_SHIFT) & 0x8000) && !stop_count)) {
            key_input = 1; msg = WM_CHAR; wp = wp == VK_TAB ? '\t' : '\r';
        }
    }
    if (!busy && v == active() && initialized) {
        const int line_break = msg == SCI_NEWLINE || (msg == WM_CHAR && wp == '\r' &&
            !(GetKeyState(VK_CONTROL) & 0x8000) && !(GetKeyState(VK_MENU) & 0x8000));
        if ((msg == WM_CHAR || msg == WM_UNICHAR) && wp == ' ' && wrap_hash_heading(v)) return 0;
        if (msg == WM_LBUTTONDOWN && (wp & MK_CONTROL) && sas()) {
            LRESULT p = SendMessageW(v, SCI_POSITIONFROMPOINTCLOSE, (short)LOWORD(lp), (short)HIWORD(lp));
            if (p >= 0) { SendMessageW(v, SCI_SETSEL, p, p); sa_assist_definition(); return 0; }
        }
        if (msg == WM_KEYDOWN && wp == VK_ESCAPE) { stop_count = 0; completion_view = NULL; }
        if (key_input) flush_completion(v);
        if (line_break && (comment_separator(v) || finish_section_comment(v))) {
            if (key_input) suppressed_char[vi] = wp;
            return 0;
        }
        if (key_input && wp == '\r' && editable(v) && expand_exact_macro(v)) { suppressed_char[vi] = wp; return 0; }
        if (key_input && editable(v) && accept_completion(v)) { suppressed_char[vi] = wp; return 0; }
        if (key_input && wp == '\t' && stop_count && snippet_view == v && snippet_doc == buffer()) {
            size_t p = (size_t)SendMessageW(v, SCI_GETCURRENTPOS, 0, 0);
            if (p < stop_start[stop_index] || p > stop_end[stop_index]) stop_count = 0;
            else { int back = !!(GetKeyState(VK_SHIFT) & 0x8000); stop_index += back ? -1 : 1;
                if (stop_index < 0) stop_index = 0;
                if (stop_index >= stop_count) { SendMessageW(v, SCI_SETSEL, snippet_end, snippet_end); stop_count = 0; }
                else SendMessageW(v, SCI_SETSEL, stop_start[stop_index], stop_end[stop_index]); suppressed_char[vi] = wp; return 0;
            }
        }
        if ((line_break || (msg == WM_CHAR && (wp == '(' || wp == ')' || wp == '\'' || wp == '"' || key_input))) &&
            editable(v) && analyze()) {
            size_t p = (size_t)SendMessageW(v, SCI_GETCURRENTPOS, 0, 0), q = (size_t)SendMessageW(v, SCI_GETANCHOR, 0, 0), a = p < q ? p : q, b = p > q ? p : q;
            int context = sa_context(&doc, p); SaEdit edit;
            if (p <= doc.length && a <= b && b <= doc.length) {
                if (wp == '\t' && !context && a == b) {
                    char name[128], indent[201]; size_t s, z;
                    if (prefix(name, &s, &z)) {
                        if (*name == '%') handled = expand_keyword(v, name, s, z);
                        else { copy_indent(s, indent); if (sa_snippet(name, eol(v), indent, indent_settings(v), &edit)) { insert_edit(v, s, z, &edit, 1); sa_edit_free(&edit); handled = 1; } }
                    }
                } else if (line_break && a == b) {
                    handled = complete_line_break(v, p, !key_input);
                } else if (a == b && p < doc.length && doc.text[p] == (char)wp &&
                    ((wp == ')' && opt[OPT_PAIR] && !context) || ((wp == '\'' || wp == '"') && opt[OPT_QUOTES] && context == SA_STRING))) {
                    int n = paired_delimiter(v, p, (char)wp);
                    if (wp == ')' || n >= 0) { SendMessageW(v, SCI_SETSEL, p + 1, p + 1); handled = 1; if (n >= 0) { pair_positions[n] = pair_positions[--pair_count]; pair_chars[n] = pair_chars[pair_count]; } }
                } else if (!context && ((wp == '(' && opt[OPT_PAIR]) || ((wp == '\'' || wp == '"') && opt[OPT_QUOTES]))) {
                    char *paired = malloc(b - a + 3); if (paired) {
                        paired[0] = (char)wp; memcpy(paired + 1, doc.text + a, b - a); paired[b - a + 1] = wp == '(' ? ')' : (char)wp; paired[b - a + 2] = 0;
                        replace(v, a, b, paired, a + 1, b + 1);
                        if (pair_view != v || pair_doc != buffer()) pair_count = 0;
                        if (pair_count < 128) { pair_positions[pair_count] = b + 1; pair_chars[pair_count++] = paired[b - a + 1]; pair_view = v; pair_doc = buffer(); }
                        free(paired); handled = 1;
                    }
                }
            }
        }
    }
    if (handled && key_input) suppressed_char[vi] = wp;
    if (handled) return 0;
    /* Scintilla and Notepad++ both continue processing after SCN_CHARADDED.
       Show our list after that whole input operation, with a posted fallback
       for IME/direct notifications. Nested SCI_* queries must not flush it. */
    if (native_msg == WM_CHAR || native_msg == WM_IME_COMPOSITION || native_msg == WM_IME_CHAR) {
        LRESULT result; ++input_depth[vi]; result = DefSubclassProc(v, native_msg, native_wp, lp);
        --input_depth[vi]; if (!input_depth[vi]) fast_completion(v); return result;
    }
    return DefSubclassProc(v, native_msg, native_wp, lp);
}
static void load_options(void) {
    int i; wchar_t key[40];
    for (i = 0; i < OPT_COUNT; ++i) { _snwprintf(key, 40, L"Option%d", i); opt[i] = !!GetPrivateProfileIntW(L"Assist", key, opt[i], ini); }
    semi_mode = GetPrivateProfileIntW(L"Assist", L"Semicolon", 1, ini); if (semi_mode < 0 || semi_mode > 2) semi_mode = 1;
    path_count = 0; for (i = 0; i < SA_LIBRARY_PATHS; ++i) { _snwprintf(key, 40, L"Path%d", i); GetPrivateProfileStringW(L"MacroLibrary", key, L"", library_paths[path_count], SA_PATH, ini); if (*library_paths[path_count] && sa_local_path(library_paths[path_count], 1)) ++path_count; }
}
static HWND control(HWND window, const wchar_t *class_name, const wchar_t *text, DWORD style, int x, int y, int w, int h, int id) {
    HWND c = CreateWindowExW(0, class_name, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, window, (HMENU)(INT_PTR)id, module_handle, NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE); return c;
}
static HWND recognition_combo(HWND w, int id, int minimum, int top)
{
    HWND combo = control(w, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 420, top, 90, 240, id);
    int i; wchar_t label[16];
    for (i = minimum; i <= 30; ++i) {
        wsprintfW(label, L"%d", i);
        SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)label);
    }
    return combo;
}
static LRESULT CALLBACK advanced_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_CREATE) {
        control(w, L"STATIC", L"제목 인식에 필요한 기호의 최소 개수입니다.\n일반적으로 변경할 필요가 없습니다.", 0, 14, 12, 500, 40, 0);
        control(w, L"STATIC", L"등호 구분선의 최소 = 개수", 0, 14, 64, 390, 24, 0);
        recognition_combo(w, ADVANCED_EQUALS_ID, 3, 60);
        control(w, L"STATIC", L"별표 제목·구분선의 최소 * 개수", 0, 14, 98, 390, 24, 0);
        recognition_combo(w, ADVANCED_STARS_ID, 2, 94);
        control(w, L"BUTTON", L"적용", BS_PUSHBUTTON | WS_TABSTOP, 14, 137, 150, 30, ADVANCED_APPLY_ID);
        control(w, L"BUTTON", L"닫기", BS_PUSHBUTTON | WS_TABSTOP, 385, 137, 125, 30, ADVANCED_CLOSE_ID);
        control(w, L"STATIC", L"", 0, 14, 181, 500, 40, ADVANCED_STATUS_ID);
        return 0;
    }
    if (msg == WM_COMMAND && LOWORD(wp) == ADVANCED_APPLY_ID) {
        SaOutlineRecognition options;
        LRESULT equals = SendDlgItemMessageW(w, ADVANCED_EQUALS_ID, CB_GETCURSEL, 0, 0);
        LRESULT stars = SendDlgItemMessageW(w, ADVANCED_STARS_ID, CB_GETCURSEL, 0, 0), result;
        if (equals < 0 || equals > 27 || stars < 0 || stars > 28) return 0;
        options.minimum_equals = (int)equals + 3;
        options.minimum_stars = (int)stars + 2;
        result = SendMessageW(owner_panel, SA_OUTLINE_SET_RECOGNITION, 0, (LPARAM)&options);
        SetDlgItemTextW(w, ADVANCED_STATUS_ID, result == 1 ? L"저장했습니다. 아웃라인에 바로 적용됩니다." :
            result == 2 ? L"아웃라인에 적용했지만 설정을 저장하지 못했습니다." : L"설정을 적용하지 못했습니다.");
        return 0;
    }
    if ((msg == WM_COMMAND && LOWORD(wp) == ADVANCED_CLOSE_ID) || msg == WM_CLOSE) {
        ShowWindow(w, SW_HIDE); return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static void show_advanced(void)
{
    SaOutlineRecognition options = {0};
    if (!SendMessageW(owner_panel, SA_OUTLINE_GET_RECOGNITION, 0, (LPARAM)&options)) return;
    if (!advanced_window) {
        WNDCLASSW c = {0}; RECT bounds = {0, 0, 530, 235};
        c.lpfnWndProc = advanced_proc; c.hInstance = module_handle;
        c.lpszClassName = L"SASOutlineAdvancedSettings";
        c.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); c.hCursor = LoadCursor(NULL, IDC_ARROW);
        RegisterClassW(&c);
        AdjustWindowRectEx(&bounds, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, FALSE, WS_EX_CONTROLPARENT);
        advanced_window = CreateWindowExW(WS_EX_CONTROLPARENT, c.lpszClassName, L"고급 옵션 - 제목 인식", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
            CW_USEDEFAULT, CW_USEDEFAULT, bounds.right - bounds.left, bounds.bottom - bounds.top, settings_window, NULL, module_handle, NULL);
        if (advanced_window) SendMessageW(host.npp, NPPM_MODELESSDIALOG, 0, (LPARAM)advanced_window);
    }
    if (!advanced_window) return;
    SendDlgItemMessageW(advanced_window, ADVANCED_EQUALS_ID, CB_SETCURSEL, options.minimum_equals - 3, 0);
    SendDlgItemMessageW(advanced_window, ADVANCED_STARS_ID, CB_SETCURSEL, options.minimum_stars - 2, 0);
    SetDlgItemTextW(advanced_window, ADVANCED_STATUS_ID, L"값을 바꾼 뒤 [적용]을 누르세요. # 제목의 단계는 바뀌지 않습니다.");
    if (IsWindowVisible(host.npp)) { ShowWindow(advanced_window, SW_SHOW); SetForegroundWindow(advanced_window); }
}
static LRESULT CALLBACK settings_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    int i; (void)lp;
    if (msg == WM_CREATE) {
        HWND combo; wchar_t text[SA_LIBRARY_PATHS * (SA_PATH + 2)] = L"";
        for (i = 0; i < OPT_COUNT; ++i) { HWND c = control(w, L"BUTTON", option_labels[i], BS_AUTOCHECKBOX | WS_TABSTOP, 14, 12 + i * 24, 560, 23, 300 + i); SendMessageW(c, BM_SETCHECK, opt[i] ? BST_CHECKED : BST_UNCHECKED, 0); }
        control(w, L"STATIC", L"Smart semicolon", 0, 14, 310, 150, 24, 0);
        combo = control(w, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, 175, 305, 360, 130, 330);
        SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)L"Off");
        SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)L"Safe (comments and common statements)");
        SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)L"Aggressive (also SET, MERGE and BY)");
        SendMessageW(combo, CB_SETCURSEL, semi_mode, 0);
        control(w, L"STATIC", L"Macro folders: one local C: folder per line (up to 8).\nAdd or remove a line, then Apply. Files are never deleted.", 0, 14, 340, 560, 40, 0);
        for (i = 0; i < path_count; ++i) { wcscat(text, library_paths[i]); wcscat(text, L"\r\n"); }
        control(w, L"EDIT", text, ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL | WS_BORDER | WS_TABSTOP, 14, 388, 555, 125, 331);
        control(w, L"BUTTON", L"Apply and rescan", BS_PUSHBUTTON | WS_TABSTOP, 14, 526, 200, 30, 332);
        control(w, L"BUTTON", L"고급 옵션...", BS_PUSHBUTTON | WS_TABSTOP, 230, 526, 190, 30, ADVANCED_ID);
        control(w, L"BUTTON", L"Close", BS_PUSHBUTTON | WS_TABSTOP, 435, 526, 134, 30, 333);
        control(w, L"STATIC", L"Warnings are static hints. SAS and macro expansion are not executed.", 0, 14, 565, 555, 40, 334);
        return 0;
    }
    if (msg == WM_COMMAND && LOWORD(wp) == 332) {
        wchar_t text[SA_LIBRARY_PATHS * (SA_PATH + 2)], next_paths[SA_LIBRARY_PATHS][SA_PATH] = {{0}}, key[40], value[16], *p; int n = 0, ok = 1;
        GetDlgItemTextW(w, 331, text, sizeof(text) / sizeof(*text)); p = text;
        while (*p) { wchar_t *end = p; size_t len; while (*end && *end != L'\r' && *end != L'\n') ++end; len = end - p;
            while (len && (p[len - 1] == L' ' || p[len - 1] == L'\t')) --len;
            while (len && (*p == L' ' || *p == L'\t')) { ++p; --len; }
            if (len) { if (n == SA_LIBRARY_PATHS || len >= SA_PATH) { ok = 0; break; } wcsncpy(next_paths[n], p, len); next_paths[n][len] = 0; if (!sa_local_path(next_paths[n], 1)) { ok = 0; break; } ++n; }
            p = end; while (*p == L'\r' || *p == L'\n') ++p;
        }
        if (!ok) { SetDlgItemTextW(w, 334, L"Use existing local C: or D: folders only. Junctions, links and other drives are not scanned."); return 0; }
        for (i = 0; i < OPT_COUNT; ++i) { opt[i] = SendDlgItemMessageW(w, 300 + i, BM_GETCHECK, 0, 0) == BST_CHECKED; _snwprintf(key, 40, L"Option%d", i); _snwprintf(value, 16, L"%d", opt[i]); ok &= WritePrivateProfileStringW(L"Assist", key, value, ini); }
        semi_mode = (int)SendDlgItemMessageW(w, 330, CB_GETCURSEL, 0, 0); _snwprintf(value, 16, L"%d", semi_mode); ok &= WritePrivateProfileStringW(L"Assist", L"Semicolon", value, ini);
        memcpy(library_paths, next_paths, sizeof(library_paths)); path_count = n;
        for (i = 0; i < SA_LIBRARY_PATHS; ++i) { _snwprintf(key, 40, L"Path%d", i); ok &= WritePrivateProfileStringW(L"MacroLibrary", key, i < n ? library_paths[i] : L"", ini); }
        sa_assist_rescan(); changed = 1; sa_assist_refresh(); SetDlgItemTextW(w, 334, ok ? L"Settings saved. Macro library is updating in the background." : L"Settings apply now, but could not be saved."); return 0;
    }
    if (msg == WM_COMMAND && LOWORD(wp) == ADVANCED_ID) { show_advanced(); return 0; }
    if ((msg == WM_COMMAND && LOWORD(wp) == 333) || msg == WM_CLOSE) {
        if (advanced_window) ShowWindow(advanced_window, SW_HIDE);
        ShowWindow(w, SW_HIDE); return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
void __cdecl sa_assist_settings(void) {
    WNDCLASSW c; if (!initialized) return;
    if (!settings_window) { memset(&c, 0, sizeof(c)); c.lpfnWndProc = settings_proc; c.hInstance = module_handle; c.lpszClassName = L"SASOutlineAssistSettings"; c.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); c.hCursor = LoadCursor(NULL, IDC_ARROW); RegisterClassW(&c);
        settings_window = CreateWindowExW(WS_EX_CONTROLPARENT, c.lpszClassName, L"SASOutline Settings", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
            CW_USEDEFAULT, CW_USEDEFAULT, 610, 660, host.npp, NULL, module_handle, NULL);
        SendMessageW(host.npp, NPPM_MODELESSDIALOG, 0, (LPARAM)settings_window);
    }
    if (IsWindowVisible(host.npp)) { ShowWindow(settings_window, SW_SHOW); SetForegroundWindow(settings_window); }
}
static void size_navigation(void) {
    LOGFONTW font; HDC dc; HFONT previous; TEXTMETRICW metrics; SIZE label; int i, drop_width = 0;
    if (!GetObjectW(GetStockObject(DEFAULT_GUI_FONT), sizeof(font), &font)) return;
    font.lfWidth = 0;
    lstrcpyW(font.lfFaceName, L"Segoe UI");
    navigation_font = CreateFontIndirectW(&font); if (!navigation_font) return;
    SendMessageW(mode_combo, WM_SETFONT, (WPARAM)navigation_font, FALSE);
    SendMessageW(settings_button, WM_SETFONT, (WPARAM)navigation_font, FALSE);
    SendMessageW(shortcuts_button, WM_SETFONT, (WPARAM)navigation_font, FALSE);
    dc = GetDC(mode_combo); previous = SelectObject(dc, navigation_font);
    GetTextMetricsW(dc, &metrics); navigation_height = metrics.tmHeight + 10;
    GetTextExtentPoint32W(dc, L"Settings", 8, &label); settings_width = label.cx + 8;
    GetTextExtentPoint32W(dc, L"Shortcuts", 9, &label); shortcuts_width = label.cx + 8;
    GetTextExtentPoint32W(dc, L"Macro library", 13, &label); mode_min_width = label.cx + 16;
    for (i = 0; i < 6; ++i) { wchar_t value[128]; SendMessageW(mode_combo, CB_GETLBTEXT, i, (LPARAM)value); GetTextExtentPoint32W(dc, value, lstrlenW(value), &label); if (label.cx > drop_width) drop_width = label.cx; }
    if (drop_width + 16 > mode_min_width) mode_min_width = drop_width + 16;
    SelectObject(dc, previous); ReleaseDC(mode_combo, dc);
    SendMessageW(mode_combo, CB_SETITEMHEIGHT, (WPARAM)-1, metrics.tmHeight + 4);
    SendMessageW(mode_combo, CB_SETITEMHEIGHT, 0, metrics.tmHeight + 4);
    SendMessageW(mode_combo, CB_SETDROPPEDWIDTH, drop_width + 40, 0);
}
int sa_assist_layout(int width, int height, int top, int margin) {
    int content = width - margin * 2, gap = margin > 4 ? margin : 4, stacked, buttons_stacked, buttons_width, rows, result_top, buttons_top;
    if (!initialized) return 56;
    if (content < 1) content = 1;
    if (mode == 5) {
        ShowWindow(mode_combo, SW_HIDE);
        ShowWindow(settings_button, SW_HIDE);
        ShowWindow(shortcuts_button, SW_HIDE);
        ShowWindow(move_children_checkbox, SW_HIDE);
        ShowWindow(breadcrumb, SW_SHOW);
        MoveWindow(breadcrumb, margin, top, content, navigation_height, TRUE);
        result_top = top + navigation_height + gap;
        MoveWindow(results, margin, result_top, content, height > result_top + margin ? height - result_top - margin : 1, TRUE);
        return result_top - top;
    }
    ShowWindow(mode_combo, SW_SHOW);
    ShowWindow(settings_button, SW_SHOW);
    ShowWindow(shortcuts_button, SW_SHOW);
    ShowWindow(move_children_checkbox, SW_SHOW);
    buttons_width = settings_width + shortcuts_width + gap;
    stacked = content < mode_min_width + buttons_width + gap;
    buttons_stacked = stacked && content < buttons_width;
    rows = navigation_height + (stacked ? navigation_height + gap : 0) + (buttons_stacked ? navigation_height + gap : 0);
    buttons_top = stacked ? top + navigation_height + gap : top;
    MoveWindow(mode_combo, margin, top, stacked ? content : content - buttons_width - gap, navigation_height * 7, TRUE);
    MoveWindow(settings_button, stacked ? margin : width - margin - buttons_width,
        buttons_top, content < settings_width ? content : settings_width, navigation_height, TRUE);
    MoveWindow(shortcuts_button, buttons_stacked ? margin : stacked ? margin + settings_width + gap : width - margin - shortcuts_width,
        buttons_top + (buttons_stacked ? navigation_height + gap : 0), content < shortcuts_width ? content : shortcuts_width, navigation_height, TRUE);
    MoveWindow(move_children_checkbox, margin, top + rows + gap, content, 28, TRUE);
    rows += 28 + gap;
    MoveWindow(breadcrumb, margin, top + rows + gap, content, 26, TRUE);
    result_top = top + rows + gap + 26 + gap;
    MoveWindow(results, margin, result_top, content, height > result_top + margin ? height - result_top - margin : 1, TRUE);
    return result_top - top;
}
void sa_assist_compact_layout(int width, int height, int top, int bottom, int margin) {
    int content = width > 2 * margin ? width - 2 * margin : 1;
    int caption = navigation_height + margin / 2;
    if (!initialized) return;
    ShowWindow(mode_combo, SW_HIDE);
    ShowWindow(settings_button, SW_HIDE);
    ShowWindow(shortcuts_button, SW_HIDE);
    ShowWindow(move_children_checkbox, SW_HIDE);
    ShowWindow(breadcrumb, mode ? SW_SHOW : SW_HIDE);
    MoveWindow(breadcrumb, margin, top, content, caption, TRUE);
    top += caption;
    MoveWindow(results, margin, top, content, height > top + bottom ? height - top - bottom : 1, TRUE);
}

void sa_assist_show_mode(int next) {
    if (!initialized || next < 0 || next > 5) return;
    if (next == 3 && mode != 3) {
        clear_rows();
        show_mode(next);
        tell(L"Run Find References to list occurrences here.");
        return;
    }
    show_mode(next);
    fill_results();
}

void sa_assist_filter_macros(const wchar_t *query) {
    if (!initialized) return;
    if (!query) query = L"";
    wcsncpy(macro_filter, query, sizeof(macro_filter) / sizeof(macro_filter[0]) - 1);
    macro_filter[sizeof(macro_filter) / sizeof(macro_filter[0]) - 1] = 0;
    if (mode == 5) {
        clear_rows();
        fill_results();
    }
}

int sa_assist_command(WPARAM wp, LPARAM lp) {
    (void)lp;
    if (LOWORD(wp) == MOVE_CHILDREN_ID && HIWORD(wp) == BN_CLICKED) {
        WritePrivateProfileStringW(L"Outline", L"MoveChildren",
            SendMessageW(move_children_checkbox,BM_GETCHECK,0,0)==BST_CHECKED ? L"1" : L"0",ini);
        return 1;
    }
    if (LOWORD(wp) == SETTINGS_ID) { sa_assist_settings(); return 1; }
    if (LOWORD(wp) == SHORTCUTS_ID) { sa_shortcuts_show(); return 1; }
    if (LOWORD(wp) == MODE_ID && HIWORD(wp) == CBN_SELCHANGE) { show_mode((int)SendMessageW(mode_combo, CB_GETCURSEL, 0, 0)); fill_results(); return 1; }
    if (LOWORD(wp) == RESULTS_ID && HIWORD(wp) == LBN_SELCHANGE) { int i = (int)SendMessageW(results, LB_GETCURSEL, 0, 0); if (i >= 0 && i < rows_count) go(rows[i].line, rows[i].file); return 1; }
    return 0;
}
void sa_assist_init(NppData data, HINSTANCE module, HWND owner, HWND tree, const wchar_t *settings) {
    int i; const wchar_t *modes[] = {L"Sections", L"SAS objects", L"Diagnostics", L"References", L"Macro library", L"File macros"};
    if (initialized) return; host = data; module_handle = module; owner_panel = owner; outline_tree = tree; wcsncpy(ini, settings, 32767);
    sa_library_init(&library); load_options(); initialized = 1; syntax_generation = 0;
    completion_message = RegisterWindowMessageW(L"SASOutline.CompleteAfterInput.v1");
    memset(completion_request, 0, sizeof(completion_request)); memset(input_depth, 0, sizeof(input_depth)); retry_view = NULL;
    mode_combo = control(owner, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, 0, 0, 180, 180, MODE_ID);
    for (i = 0; i < 6; ++i) SendMessageW(mode_combo, CB_ADDSTRING, 0, (LPARAM)modes[i]); SendMessageW(mode_combo, CB_SETCURSEL, 0, 0);
    settings_button = control(owner, L"BUTTON", L"Settings", BS_OWNERDRAW | WS_TABSTOP, 0, 0, 88, 24, SETTINGS_ID);
    shortcuts_button = control(owner, L"BUTTON", L"Shortcuts", BS_OWNERDRAW | WS_TABSTOP, 0, 0, 110, 24, SHORTCUTS_ID);
    move_children_checkbox = control(owner,L"BUTTON",L"하위 섹션 함께 이동",BS_AUTOCHECKBOX | WS_TABSTOP,0,0,240,28,MOVE_CHILDREN_ID);
    SendMessageW(move_children_checkbox,BM_SETCHECK,
        GetPrivateProfileIntW(L"Outline",L"MoveChildren",1,ini) ? BST_CHECKED : BST_UNCHECKED,0);
    size_navigation();
    breadcrumb = control(owner, L"STATIC", L"SAS", SS_LEFTNOWORDWRAP, 0, 0, 200, 24, 201);
    results = control(owner, L"LISTBOX", L"", LBS_NOTIFY | WS_VSCROLL | WS_HSCROLL | WS_TABSTOP, 0, 0, 200, 100, RESULTS_ID);
    SendMessageW(results, LB_SETHORIZONTALEXTENT, 1400, 0); ShowWindow(results, SW_HIDE);
    for (i = 0; i < 2; ++i) { HWND v = i ? host.second_view : host.main_view; wchar_t cls[64];
        /* Do not subclass unrelated host windows. */
        if (GetClassNameW(v, cls, 64) && !_wcsicmp(cls, L"Scintilla")) view_subclassed[i] = SetWindowSubclass(v, editor_proc, (UINT_PTR)module_handle, 0);
    }
    if (!SendMessageW(host.npp, NPPM_ALLOCATEINDICATOR, 1, (LPARAM)&indicator)) indicator = -1;
    if (indicator >= 0) for (i = 0; i < 2; ++i) { HWND v = i ? host.second_view : host.main_view; SendMessageW(v, SCI_INDICSETSTYLE, indicator, INDIC_ROUNDBOX); SendMessageW(v, SCI_INDICSETFORE, indicator, RGB(20,120,200)); SendMessageW(v, SCI_INDICSETALPHA, indicator, 60); }
    if (SendMessageW(host.npp, NPPM_ALLOCATEINDICATOR, 1, (LPARAM)&reference_indicator) && reference_indicator != indicator) {
        for (i = 0; i < 2; ++i) {
            HWND view = i ? host.second_view : host.main_view;
            SendMessageW(view, SCI_INDICSETSTYLE, reference_indicator, INDIC_TEXTFORE);
            SendMessageW(view, SCI_INDICSETFLAGS, reference_indicator, SC_INDICFLAG_VALUEFORE);
        }
    } else reference_indicator = -1;
    SendMessageW(host.npp, NPPM_ADDSCNMODIFIEDFLAGS, 0, SC_MOD_CHANGESTYLE);
    references_posted = 0;
    queue_reference_colors();
    sa_assist_rescan(); SetTimer(owner, ASSIST_TIMER, ASSIST_IDLE_MS, NULL);
}
void sa_assist_notify(NotificationPrefix *prefix_event) {
    struct SCNotification *e = (struct SCNotification *)prefix_event; UINT code = prefix_event->header.code;
    if (!initialized) return;
    if (code == SCN_MODIFIED && (e->modificationType & SC_MOD_CHANGESTYLE) &&
        e->nmhdr.hwndFrom == doc_view && !painting_syntax) syntax_invalidated = 1;
    if (code == SCN_MODIFIED && (prefix_event->modification_type & (SC_MOD_INSERTTEXT | SC_MOD_DELETETEXT))) {
        if (e->nmhdr.hwndFrom == doc_view && buffer() == doc_id && e->position >= 0 && (size_t)e->position < first_edit)
            first_edit = (size_t)e->position;
        if (e->nmhdr.hwndFrom != doc_view) first_edit = 0;
        changed = 1; last_edit = edit_clock();
        queue_reference_colors();
        if (e->linesAdded) fold_cache_valid = 0;
        if (pair_count && e->nmhdr.hwndFrom == pair_view) {
            int i; intptr_t delta = (e->modificationType & SC_MOD_INSERTTEXT) ? e->length : -e->length;
            if (e->modificationType & (SC_PERFORMED_UNDO | SC_PERFORMED_REDO)) pair_count = 0;
            for (i = pair_count - 1; i >= 0; --i) {
                if (delta < 0 && (size_t)e->position <= pair_positions[i] && pair_positions[i] < (size_t)(e->position - delta)) { pair_positions[i] = pair_positions[--pair_count]; pair_chars[i] = pair_chars[pair_count]; }
                else if ((size_t)e->position <= pair_positions[i]) pair_positions[i] += delta;
            }
        }
        if (mode >= 1 && mode <= 3) { clear_rows(); if (mode == 3) tell(L"Document changed. Run Find References again."); }
        if (stop_count && !snippet_internal && e->nmhdr.hwndFrom == snippet_view && buffer() == snippet_doc) {
            int i; intptr_t delta = (e->modificationType & SC_MOD_INSERTTEXT) ? e->length : -e->length;
            if (e->modificationType & (SC_PERFORMED_UNDO | SC_PERFORMED_REDO) || e->position < (intptr_t)stop_start[stop_index] || e->position > (intptr_t)stop_end[stop_index] ||
                (delta < 0 && e->position - delta > (intptr_t)stop_end[stop_index])) stop_count = 0;
            else { stop_end[stop_index] += delta; for (i = stop_index + 1; i < stop_count; ++i) { stop_start[i] += delta; stop_end[i] += delta; } snippet_end += delta; }
        }
    }
    if (code == NPPN_BUFFERACTIVATED || code == NPPN_LANGCHANGED) { first_edit = 0; queue_reference_colors(); tab_pending = 1; tab_activated = edit_clock(); changed = 1; fold_cache_valid = 0; stop_count = 0; pair_count = 0; completion_view = NULL; retry_view = NULL; completion_request[0].pending = completion_request[1].pending = 0; clear_rows(); last_breadcrumb[0] = 0; }
    if (code == NPPN_LANGCHANGED && SendMessageW(active(), SCI_GETLEXER, 0, 0) != SCLEX_SAS) clear_reference_colors(active());
    if (code == NPPN_DARKMODECHANGED || code == NPPN_WORDSTYLESUPDATED) { syntax_generation = 0; queue_reference_colors(); }
    if (busy) return;
    if (code == SCN_UPDATEUI && e->nmhdr.hwndFrom == active()) {
        if ((changed || syntax_generation != doc_generation) && reference_indicator >= 0 &&
            reference_top_line != SendMessageW(e->nmhdr.hwndFrom, SCI_GETFIRSTVISIBLELINE, 0, 0)) queue_reference_colors();
        caret_display();
    }
    if (code == SCN_CHARADDED && e->nmhdr.hwndFrom == active()) {
        LRESULT caret = SendMessageW(e->nmhdr.hwndFrom, SCI_GETCURRENTPOS, 0, 0);
        if (caret > 0 && (size_t)(caret - 1) < first_edit) first_edit = (size_t)(caret - 1);
        retry_view = NULL; changed = 1; last_edit = edit_clock();
        queue_reference_colors();
        if ((e->ch >= 0 && e->ch < 128 && isalnum(e->ch)) || e->ch == '%' || e->ch == '&' || e->ch == '_') queue_completion(e->nmhdr.hwndFrom);
        else completion_request[e->nmhdr.hwndFrom == host.second_view].pending = 0;
    }
    if (code == SCN_CHARADDED && e->nmhdr.hwndFrom == active() && e->ch == ';') dedent();
    if (code == SCN_AUTOCSELECTION && e->nmhdr.hwndFrom == active() && e->text) accept_choice(e->nmhdr.hwndFrom, e->text);
}
void sa_assist_shutdown(void) {
    int i; if (!initialized) return; KillTimer(owner_panel, ASSIST_TIMER); initialized = 0; retry_view = completion_view = NULL;
    for (i = 0; i < 2; ++i) { HWND v = i ? host.second_view : host.main_view;
        KillTimer(v, completion_message);
        clear_reference_colors(v);
        if (view_subclassed[i]) { RemoveWindowSubclass(v, editor_proc, (UINT_PTR)module_handle); view_subclassed[i] = 0; }
        if (indicator >= 0) { SendMessageW(v, SCI_SETINDICATORCURRENT, indicator, 0); SendMessageW(v, SCI_INDICATORCLEARRANGE, 0, SendMessageW(v, SCI_GETLENGTH, 0, 0)); }
    }
    if (advanced_window) { SendMessageW(host.npp, NPPM_MODELESSDIALOG, 1, (LPARAM)advanced_window); DestroyWindow(advanced_window); advanced_window = NULL; }
    if (settings_window) { SendMessageW(host.npp, NPPM_MODELESSDIALOG, 1, (LPARAM)settings_window); DestroyWindow(settings_window); settings_window = NULL; }
    if (navigation_font) {
        SendMessageW(mode_combo, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), FALSE);
        SendMessageW(settings_button, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), FALSE);
        SendMessageW(shortcuts_button, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), FALSE);
        DeleteObject(navigation_font); navigation_font = NULL;
    }
    UnregisterClassW(L"SASOutlineAssistSettings", module_handle); sa_library_destroy(&library); sa_free(&doc); free(fold_cache); fold_cache = NULL; fold_cache_valid = 0; stop_count = 0;
    UnregisterClassW(L"SASOutlineAdvancedSettings", module_handle);
}
