#define UNICODE
#define _UNICODE
#include "sas_library.h"
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <stdio.h>
int sa_local_path(const wchar_t *path, int directory) {
    wchar_t full[SA_PATH], part[SA_PATH], device[1024], drive_root[4], drive_name[3]; DWORD n, attributes; size_t i;
    if (!path || !((path[0] == L'C' || path[0] == L'c' || path[0] == L'D' || path[0] == L'd') && path[1] == L':' && path[2] == L'\\')) return 0;
    drive_root[0] = drive_name[0] = path[0]; drive_root[1] = drive_name[1] = L':';
    drive_root[2] = L'\\'; drive_root[3] = drive_name[2] = 0;
    if (GetDriveTypeW(drive_root) != DRIVE_FIXED || !QueryDosDeviceW(drive_name, device, 1024) ||
        wcsncmp(device, L"\\Device\\HarddiskVolume", 22)) return 0;
    n = GetFullPathNameW(path, SA_PATH, full, NULL); if (!n || n >= SA_PATH) return 0;
    if (wcschr(full + 2, L':')) return 0;
    wcscpy(part, full);
    for (i = 3; i <= wcslen(full); ++i) if (full[i] == L'\\' || !full[i]) {
        wchar_t save = part[i]; part[i] = 0; attributes = GetFileAttributesW(part); part[i] = save;
        if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) return 0;
    }
    attributes = GetFileAttributesW(full);
    return directory ? !!(attributes & FILE_ATTRIBUTE_DIRECTORY) : !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}
static SaLibraryIndex *new_index(void) {
    SaLibraryIndex *index = calloc(1, sizeof(*index));
    if (index) index->refs = 1;
    return index;
}
SaLibraryIndex *sa_library_acquire(SaLibrary *l) {
    SaLibraryIndex *index;
    EnterCriticalSection(&l->lock);
    index = l->current;
    if (index) InterlockedIncrement(&index->refs);
    LeaveCriticalSection(&l->lock);
    return index;
}
void sa_library_release(SaLibraryIndex *index) {
    int i;
    if (!index || InterlockedDecrement(&index->refs)) return;
    for (i = 0; i < index->nf; ++i) {
        SaLibraryDocument *d = index->files[i].owner;
        if (d && !InterlockedDecrement(&d->refs)) { sa_free(&d->doc); free(d); }
    }
    free(index);
}
static size_t document_memory(const SaDoc *d) {
    return d->length + (size_t)d->ct * sizeof(SaToken) + (size_t)d->cb * sizeof(SaBlock) +
        (size_t)d->cm * sizeof(SaMacro) + (size_t)d->cs * sizeof(SaSymbol) + (size_t)d->cd * sizeof(SaDiagnostic);
}
typedef struct {
    SaLibrary *library; LONG request;
    SaLibraryIndex *base, *next;
    size_t bytes, memory; int visited, failed, limited;
} Scan;
static int cancelled(Scan *s) {
    return WaitForSingleObject(s->library->stop, 0) == WAIT_OBJECT_0 ||
        InterlockedCompareExchange(&s->library->request, 0, 0) != s->request;
}
static SaLibraryFile *find_file(SaLibraryIndex *index, const wchar_t *path) {
    int i;
    if (index) for (i = 0; i < index->nf; ++i) if (!_wcsicmp(index->files[i].path, path)) return &index->files[i];
    return NULL;
}
static void reuse_file(Scan *s, SaLibraryFile *old) {
    if (old && s->memory + document_memory(&old->doc) > 128 * 1024 * 1024) { s->limited = 1; return; }
    if (old && s->next->nf < 256) {
        s->next->files[s->next->nf++] = *old;
        InterlockedIncrement(&old->owner->refs);
        s->memory += document_memory(&old->doc);
    }
}
static void scan(Scan *s, const wchar_t *path, int depth) {
    WIN32_FIND_DATAW found; HANDLE h; wchar_t pattern[SA_PATH], child[SA_PATH];
    if (cancelled(s)) return;
    if (depth > 12 || s->visited >= 2048 || wcslen(path) > SA_PATH - 8) { s->limited = 1; return; }
    _snwprintf(pattern, SA_PATH, L"%s\\*", path);
    h = FindFirstFileW(pattern, &found);
    if (h == INVALID_HANDLE_VALUE) { if (GetLastError() != ERROR_FILE_NOT_FOUND) s->failed = 1; return; }
    do {
        SaLibraryFile *old, *f; SaLibraryDocument *parsed; HANDLE file; DWORD got; char *text;
        BY_HANDLE_FILE_INFORMATION before, after;
        if (cancelled(s)) break;
        if (s->visited >= 2048) { s->limited = 1; break; }
        if (!wcscmp(found.cFileName, L".") || !wcscmp(found.cFileName, L"..") || (found.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) continue;
        if (wcslen(path) + wcslen(found.cFileName) + 2 >= SA_PATH) { s->limited = 1; continue; }
        _snwprintf(child, SA_PATH, L"%s\\%s", path, found.cFileName);
        if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { ++s->visited; if (sa_local_path(child, 1)) scan(s, child, depth + 1); continue; }
        if (wcslen(found.cFileName) < 4 || _wcsicmp(found.cFileName + wcslen(found.cFileName) - 4, L".sas")) continue;
        /* Overlapping configured folders must not duplicate definitions. */
        if (find_file(s->next, child)) continue;
        ++s->visited;
        if (s->next->nf == 256 || found.nFileSizeHigh || found.nFileSizeLow > SA_MAX_BYTES || s->bytes + found.nFileSizeLow > 32 * 1024 * 1024) { s->limited = 1; continue; }
        s->bytes += found.nFileSizeLow;
        old = find_file(s->base, child);
        if (old && old->bytes == found.nFileSizeLow && !CompareFileTime(&old->modified, &found.ftLastWriteTime)) { reuse_file(s, old); continue; }
        file = CreateFileW(child, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, NULL);
        if (file == INVALID_HANDLE_VALUE) { s->failed = 1; continue; }
        if (!GetFileInformationByHandle(file, &before) || (before.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) || before.nFileSizeHigh || before.nFileSizeLow != found.nFileSizeLow) {
            CloseHandle(file); s->failed = 1; continue;
        }
        text = malloc((size_t)before.nFileSizeLow + 1); parsed = calloc(1, sizeof(*parsed));
        if (text && parsed && ReadFile(file, text, before.nFileSizeLow, &got, NULL) && got == before.nFileSizeLow &&
            GetFileInformationByHandle(file, &after) && !CompareFileTime(&before.ftLastWriteTime, &after.ftLastWriteTime) &&
            before.nFileSizeLow == after.nFileSizeLow && !cancelled(s) && sa_parse(text, got, &parsed->doc)) {
            size_t memory = document_memory(&parsed->doc);
            if (s->memory + memory <= 128 * 1024 * 1024) {
                parsed->refs = 1; f = &s->next->files[s->next->nf++];
                wcscpy(f->path, child); f->owner = parsed; f->doc = parsed->doc;
                f->bytes = got; f->modified = after.ftLastWriteTime;
                s->memory += memory; parsed = NULL;
            } else s->limited = 1;
        } else s->failed = 1;
        if (parsed) { sa_free(&parsed->doc); free(parsed); }
        free(text); CloseHandle(file);
    } while (FindNextFileW(h, &found));
    if (!cancelled(s) && !s->limited && GetLastError() != ERROR_NO_MORE_FILES) s->failed = 1;
    FindClose(h);
}
static DWORD WINAPI worker(void *arg) {
    SaLibrary *l = arg;
    HANDLE events[SA_LIBRARY_PATHS + 2]; int n = 2, i;
    events[0] = l->stop; events[1] = l->wake;
    for (;;) {
        wchar_t paths[SA_LIBRARY_PATHS][SA_PATH]; int count, watch;
        Scan s; DWORD wait;
#ifdef SA_LIBRARY_TESTING
        HANDLE started, proceed;
#endif
        if (WaitForSingleObject(l->stop, 0) == WAIT_OBJECT_0) break;
        memset(&s, 0, sizeof(s)); s.library = l;
        EnterCriticalSection(&l->lock);
        s.request = l->request; count = l->count; watch = l->watch;
        memcpy(paths, l->paths, sizeof(paths)); l->updating = 1; ResetEvent(l->wake);
#ifdef SA_LIBRARY_TESTING
        started = l->test_scan_started; proceed = l->test_scan_continue;
#endif
        LeaveCriticalSection(&l->lock);
        for (i = 2; i < n; ++i) FindCloseChangeNotification(events[i]); n = 2;
        /* Establish watchers before scanning so changes during parsing retrigger. */
        for (i = 0; watch && i < count; ++i) if (sa_local_path(paths[i], 1)) {
            HANDLE change = FindFirstChangeNotificationW(paths[i], TRUE,
                FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_SIZE);
            if (change != INVALID_HANDLE_VALUE) events[n++] = change;
        }
        s.base = sa_library_acquire(l); s.next = new_index();
#ifdef SA_LIBRARY_TESTING
        /* Deterministic race tests pause outside every production lock. */
        if (started && proceed) { HANDLE gates[2]; gates[0] = l->stop; gates[1] = proceed; SetEvent(started); WaitForMultipleObjects(2, gates, FALSE, INFINITE); }
#endif
        if (s.next) {
            for (i = 0; i < count && !cancelled(&s); ++i) {
                if (sa_local_path(paths[i], 1)) scan(&s, paths[i], 0); else s.failed = 1;
            }
            if (!cancelled(&s)) {
                SaLibraryIndex *old = NULL;
                EnterCriticalSection(&l->lock);
                if (l->request == s.request) {
                    if (!s.failed && (!s.limited || !s.base || !s.base->nf)) {
                        s.next->generation = s.base ? s.base->generation + 1 : 1;
                        sprintf(s.next->status, "Library: %d files (%u KB)%s", s.next->nf, (unsigned)(s.bytes / 1024), s.limited ? "; scan limit reached" : "");
                        old = l->current; l->current = s.next; s.next = NULL;
                        strcpy(l->status, l->current->status);
                    } else strcpy(l->status, "Update incomplete; previous macros remain available. Check folder access / scan limits and rescan.");
                    l->updating = 0;
                }
                LeaveCriticalSection(&l->lock);
                sa_library_release(old);
            }
        } else {
            EnterCriticalSection(&l->lock);
            if (l->request == s.request) { l->updating = 0; strcpy(l->status, "Not enough memory to update. Previous macros remain available."); }
            LeaveCriticalSection(&l->lock);
        }
        sa_library_release(s.next); sa_library_release(s.base);
        if (cancelled(&s)) continue;
        wait = WaitForMultipleObjects(n, events, FALSE, watch ? 30000 : INFINITE);
        if (wait == WAIT_OBJECT_0) break;
        if (wait == WAIT_FAILED) { if (WaitForSingleObject(l->stop, 1000) == WAIT_OBJECT_0) break; }
        /* The next pass recreates directory notifications before its scan. */
        if (wait >= WAIT_OBJECT_0 + 2 && wait < WAIT_OBJECT_0 + (DWORD)n)
            if (WaitForSingleObject(l->stop, 500) == WAIT_OBJECT_0) break;
    }
    for (i = 2; i < n; ++i) FindCloseChangeNotification(events[i]);
    return 0;
}
void sa_library_init(SaLibrary *l) {
    memset(l, 0, sizeof(*l)); InitializeCriticalSection(&l->lock); l->current = new_index();
    if (l->current) strcpy(l->current->status, "No macro folders configured.");
}
void sa_library_stop(SaLibrary *l) {
    if (l->thread) { SetEvent(l->stop); WaitForSingleObject(l->thread, INFINITE); CloseHandle(l->thread); l->thread = NULL; }
    if (l->stop) { CloseHandle(l->stop); l->stop = NULL; }
    if (l->wake) { CloseHandle(l->wake); l->wake = NULL; }
}
void sa_library_start(SaLibrary *l, wchar_t paths[][SA_PATH], int count, int watch) {
    /* Queue work; do not join the worker or clear the published index in UI. */
    EnterCriticalSection(&l->lock);
    l->count = count < 0 ? 0 : count < SA_LIBRARY_PATHS ? count : SA_LIBRARY_PATHS; l->watch = watch;
    memcpy(l->paths, paths, sizeof(l->paths)); InterlockedIncrement(&l->request); l->updating = 1;
    strcpy(l->status, "Updating macro library; existing macros remain available.");
    if (!l->stop) l->stop = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!l->wake) l->wake = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (l->stop && l->wake && !l->thread) l->thread = CreateThread(NULL, 0, worker, l, 0, NULL);
    if (l->wake) SetEvent(l->wake);
    if (!l->thread) { l->updating = 0; strcpy(l->status, "Could not start update; existing macros remain available."); }
    LeaveCriticalSection(&l->lock);
}
void sa_library_destroy(SaLibrary *l) {
    SaLibraryIndex *old; sa_library_stop(l);
    EnterCriticalSection(&l->lock); old = l->current; l->current = NULL; LeaveCriticalSection(&l->lock);
    sa_library_release(old); DeleteCriticalSection(&l->lock);
}
