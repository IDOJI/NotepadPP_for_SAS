/* Constants copied from pinned Notepad++ Scintilla.h; C-compatible notification prefix. */
#ifndef SAS_SCINTILLA_H
#define SAS_SCINTILLA_H
#define INDIC_ROUNDBOX 7
#define SC_EOL_CR 1
#define SC_EOL_CRLF 0
#define SC_EOL_LF 2
#define SC_FOLDLEVELBASE 0x400
#define SC_FOLDLEVELHEADERFLAG 0x2000
#define SC_ORDER_CUSTOM 2
#define SC_PERFORMED_REDO 0x40
#define SC_PERFORMED_UNDO 0x20
#define SCI_AUTOCACTIVE 2102
#define SCI_AUTOCCANCEL 2101
#define SCI_AUTOCGETCURRENTTEXT 2610
#define SCI_AUTOCSETIGNORECASE 2115
#define SCI_AUTOCSETCHOOSESINGLE 2113
#define SCI_AUTOCSETMAXHEIGHT 2210
#define SCI_AUTOCSETORDER 2660
#define SCI_AUTOCSETSEPARATOR 2106
#define SCI_AUTOCSHOW 2100
#define SCI_AUTOCSTOPS 2105
#define SCI_AUTOCSELECT 2108
#define SCI_AUTOCSETFILLUPS 2112
#define SCI_GETCHARAT 2007
#define SCI_GETEOLMODE 2030
#define SCI_GETINDENT 2123
#define SCI_GETFOCUS 2381
#define SCI_INDICATORCLEARRANGE 2505
#define SCI_INDICATORFILLRANGE 2504
#define SCI_INDICSETALPHA 2523
#define SCI_INDICSETFORE 2082
#define SCI_INDICSETSTYLE 2080
#define SCI_POSITIONFROMPOINTCLOSE 2023
#define SCI_REPLACETARGET 2194
#define SCI_SETFOLDLEVEL 2222
#define SCI_SETINDICATORCURRENT 2500
#define SCI_SETTARGETRANGE 2686
#define SCN_AUTOCSELECTION 2022
#define SCN_CHARADDED 2001
struct SCNotification { NMHDR nmhdr; intptr_t position; int ch; int modifiers; int modificationType; const char *text; intptr_t length; intptr_t linesAdded; int message; uintptr_t wParam; intptr_t lParam; intptr_t line; int foldLevelNow; int foldLevelPrev; int margin; int listType; };
#endif
