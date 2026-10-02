#ifndef SAS_ASSIST_H
#define SAS_ASSIST_H
#include "npp_api.h"
void sa_assist_init(NppData data, HINSTANCE module, HWND owner, HWND tree, const wchar_t *settings);
int sa_assist_layout(int width, int height, int top, int margin);
#ifdef SA_LIBRARY_TESTING
void *sa_assist_test_library(void);
void sa_assist_test_advance_time(DWORD ms);
#endif
void sa_assist_font(HFONT font);
void sa_assist_section(const char *title);
int sa_assist_command(WPARAM wp, LPARAM lp);
void sa_assist_notify(NotificationPrefix *event);
void sa_assist_refresh(void);
void sa_assist_tick(void);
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
void __cdecl sa_assist_rescan(void);
#endif
