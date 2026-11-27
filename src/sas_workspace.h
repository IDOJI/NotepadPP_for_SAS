#ifndef SAS_WORKSPACE_H
#define SAS_WORKSPACE_H
#include "npp_api.h"

enum { SAS_WORKSPACE_HOST, SAS_WORKSPACE_MINIMAL, SAS_WORKSPACE_FULL };
enum { SAS_MENU_EXAMPLE = 61001, SAS_MENU_LIBRARY, SAS_MENU_SECTIONS };

int sas_workspace_mode(void);
void sas_workspace_attach(NppData host, FuncItem *commands, void (*action)(UINT));
void sas_workspace_refresh(void);
void sas_workspace_detach(void);

#endif
