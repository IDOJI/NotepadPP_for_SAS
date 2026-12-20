#ifndef SAS_ASSIST_H
#define SAS_ASSIST_H
#include "npp_api.h"
/* Synchronous settings messages to the outline panel; lp points to this struct.
   SET returns 1 when saved, 2 when applied without persistence, or 0 on failure. */
#define SA_OUTLINE_GET_RECOGNITION (WM_APP + 36)
#define SA_OUTLINE_SET_RECOGNITION (WM_APP + 37)
#define SA_OUTLINE_MODE_CHANGED (WM_APP + 38)
#define SA_OUTLINE_FEEDBACK (WM_APP + 39)
#define SA_REFRESH_REFERENCE_COLORS (WM_APP + 40)
typedef struct SaOutlineRecognition {
    int minimum_equals;
    int minimum_stars;
} SaOutlineRecognition;
void sa_assist_init(NppData data, HINSTANCE module, HWND owner, HWND tree, const wchar_t *settings);
int sa_assist_layout(int width, int height, int top, int margin);
#ifdef SA_LIBRARY_TESTING
void *sa_assist_test_library(void);
void sa_assist_test_advance_time(DWORD ms);
#endif
void sa_assist_font(HFONT font);
void sa_assist_compact_layout(int width, int height, int top, int bottom, int margin);
void sa_assist_show_mode(int mode);
void sa_assist_filter_macros(const wchar_t *query);
void sa_assist_section(const char *title);
int sa_assist_command(WPARAM wp, LPARAM lp);
void sa_assist_notify(NotificationPrefix *event);
void sa_assist_refresh(void);
void sa_assist_tick(void);
void sa_assist_visible_references(void);
int sa_assist_context(HWND control, LPARAM point);
void sa_assist_shutdown(void);
void __cdecl sa_assist_settings(void);
void __cdecl sa_assist_complete(void);
void __cdecl sa_assist_definition(void);
void __cdecl sa_assist_references(void);
void __cdecl sa_assist_structure(void);
void __cdecl sa_assist_diagnostics(void);
void __cdecl sa_assist_format_selection(void);
void __cdecl sa_assist_format_block(void);
void __cdecl sa_assist_format_document(void);
void __cdecl sa_assist_align_assignments(void);
void __cdecl sa_assist_rescan(void);
#endif
