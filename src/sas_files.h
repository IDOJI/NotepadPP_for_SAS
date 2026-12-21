#ifndef SAS_FILES_H
#define SAS_FILES_H
#include "npp_api.h"

#define SA_FILES_REFRESH (WM_APP + 48)
#define SA_PIN_HEADER 175
#define SA_PIN_ADD 176
#define SA_PIN_LIST 177
#define SA_OPEN_HEADER 178
#define SA_OPEN_LIST 179
#define SA_PIN_PATH 180

void sas_files_create(NppData host, HINSTANCE instance, HWND parent, HFONT font, const wchar_t *settings);
void sas_files_destroy(void);
void sas_files_refresh(void);
int sas_files_layout(int width, int height, int margin, int gap, int row);
int sas_files_command(WPARAM wp);
int sas_files_context(HWND control, LPARAM lp);
int sas_files_drop_highlight(void);
int sas_files_draw_pin(const DRAWITEMSTRUCT *item, COLORREF foreground, COLORREF background, int dark);

#endif
