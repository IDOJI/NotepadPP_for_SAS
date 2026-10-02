#ifndef SAS_SHORTCUTS_H
#define SAS_SHORTCUTS_H
#include "npp_api.h"
void sa_shortcuts_init(NppData data, HINSTANCE module, FuncItem *commands, int count);
void __cdecl sa_shortcuts_show(void);
void sa_shortcuts_notify(NotificationPrefix *event);
void sa_shortcuts_shutdown(void);
#endif
