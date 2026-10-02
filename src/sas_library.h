#ifndef SAS_LIBRARY_H
#define SAS_LIBRARY_H
#include <windows.h>
#include "sas_engine.h"
#define SA_LIBRARY_PATHS 8
#define SA_PATH 1024
typedef struct { LONG refs; SaDoc doc; } SaLibraryDocument;
typedef struct { wchar_t path[SA_PATH]; SaDoc doc; FILETIME modified; DWORD bytes; SaLibraryDocument *owner; } SaLibraryFile;
/* Published indexes are immutable. Readers retain a snapshot, so a background
   scan never invalidates a macro signature or blocks a completion request. */
typedef struct {
    LONG refs;
    SaLibraryFile files[256]; int nf; unsigned generation;
    char status[160];
} SaLibraryIndex;
typedef struct {
    CRITICAL_SECTION lock; HANDLE thread, stop, wake;
    wchar_t paths[SA_LIBRARY_PATHS][SA_PATH]; int count, watch;
    LONG request; int updating;
    SaLibraryIndex *current;
    char status[160];
#ifdef SA_LIBRARY_TESTING
    HANDLE test_scan_started, test_scan_continue;
#endif
} SaLibrary;
SaLibraryIndex *sa_library_acquire(SaLibrary *lib);
void sa_library_release(SaLibraryIndex *index);
int sa_local_path(const wchar_t *path, int directory);
void sa_library_init(SaLibrary *lib);
void sa_library_start(SaLibrary *lib, wchar_t paths[][SA_PATH], int count, int watch);
void sa_library_stop(SaLibrary *lib);
void sa_library_destroy(SaLibrary *lib);
#endif
