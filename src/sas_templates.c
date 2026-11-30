#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "sas_templates.h"
#include "sas_library.h"

#define IDM_FILE_NEW 41001
#define NPPM_SETBUFFERENCODING (NPPMSG + 67)
#define NPPM_SETBUFFERFORMAT (NPPMSG + 69)
#define UTF8_WITHOUT_BOM 4
#ifndef WC_ERR_INVALID_CHARS
#define WC_ERR_INVALID_CHARS 0x80
#endif

static char *utf8_from_wide(const wchar_t *text, int count) {
    int length;
    char *result;
    if (!count) return _strdup("");
    if (wmemchr(text, 0, count)) return NULL;
    length = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, count, NULL, 0, NULL, NULL);
    if (!length) return NULL;
    result = malloc((size_t)length + 1);
    if (!result) return NULL;
    if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, count, result, length, NULL, NULL)) {
        free(result);
        return NULL;
    }
    result[length] = 0;
    return result;
}

static char *decode_template(unsigned char *bytes, int length) {
    int bom = length >= 3 && !memcmp(bytes, "\xef\xbb\xbf", 3);
    int count, i;
    wchar_t *wide;
    char *result = NULL;
    if (length >= 2 && (!memcmp(bytes, "\xff\xfe", 2) || !memcmp(bytes, "\xfe\xff", 2))) {
        if (length % 2) return NULL;
        if (bytes[0] == 0xfe) {
            for (i = 2; i < length; i += 2) {
                unsigned char high = bytes[i];
                bytes[i] = bytes[i + 1];
                bytes[i + 1] = high;
            }
        }
        return utf8_from_wide((const wchar_t *)(bytes + 2), (length - 2) / 2);
    }
    if (bom) { bytes += 3; length -= 3; }
    if (memchr(bytes, 0, length)) return NULL;
    if (!length || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (char *)bytes, length, NULL, 0))
        return _strdup((char *)bytes);
    if (bom) return NULL;
    count = MultiByteToWideChar(CP_ACP, MB_ERR_INVALID_CHARS, (char *)bytes, length, NULL, 0);
    if (!count) return NULL;
    wide = malloc((size_t)count * sizeof(*wide));
    if (wide && MultiByteToWideChar(CP_ACP, MB_ERR_INVALID_CHARS, (char *)bytes, length, wide, count))
        result = utf8_from_wide(wide, count);
    free(wide);
    return result;
}

static char *read_template(const wchar_t *path) {
    DWORD got, high = 0, length;
    char *text = NULL;
    HANDLE file;
    if (!sa_local_path(path, 0)) return NULL;
    file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return NULL;
    length = GetFileSize(file, &high);
    if (!high && length < INT_MAX) {
        unsigned char *bytes = malloc((size_t)length + 1);
        if (bytes && ReadFile(file, bytes, length, &got, NULL) && got == length) {
            bytes[length] = 0;
            text = decode_template(bytes, (int)length);
        }
        free(bytes);
    }
    CloseHandle(file);
    return text;
}

static int new_template_tab(NppData host, const char *text) {
    LRESULT previous = SendMessageW(host.npp, NPPM_GETCURRENTBUFFERID, 0, 0);
    LRESULT buffer;
    int index = 0;
    HWND view;
    const char *eol;
    SendMessageW(host.npp, NPPM_MENUCOMMAND, 0, IDM_FILE_NEW);
    buffer = SendMessageW(host.npp, NPPM_GETCURRENTBUFFERID, 0, 0);
    if (!buffer || buffer == previous) return 0;
    SendMessageW(host.npp, NPPM_GETCURRENTSCINTILLA, 0, (LPARAM)&index);
    view = index ? host.second_view : host.main_view;
    if (SendMessageW(view, SCI_GETLENGTH, 0, 0) || SendMessageW(view, SCI_GETREADONLY, 0, 0)) return 0;
    if (!SendMessageW(host.npp, NPPM_SETBUFFERENCODING, buffer, UTF8_WITHOUT_BOM) ||
        !SendMessageW(host.npp, NPPM_SETBUFFERLANGTYPE, buffer, SAS_LANGUAGE_ID)) return 0;
    eol = strpbrk(text, "\r\n");
    if (eol) {
        int format = *eol == '\n' ? 2 : (eol[1] == '\n' ? 0 : 1);
        SendMessageW(host.npp, NPPM_SETBUFFERFORMAT, buffer, format);
    }
    SendMessageW(view, SCI_REPLACESEL, 0, (LPARAM)text);
    SendMessageW(view, SCI_SETSEL, 0, 0);
    SendMessageW(view, SCI_SCROLLCARET, 0, 0);
    SetFocus(view);
    return (size_t)SendMessageW(view, SCI_GETLENGTH, 0, 0) == strlen(text);
}

void sas_choose_template(NppData host, HWND owner) {
    wchar_t directory[SA_PATH], path[SA_PATH] = L"";
    OPENFILENAMEW dialog = {0};
    DWORD length = GetEnvironmentVariableW(L"SAS_OUTLINE_TEMPLATE_DIR", directory, SA_PATH);
    char *text;
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = owner;
    dialog.lpstrTitle = L"Choose a SAS template";
    dialog.lpstrFilter = L"SAS templates (*.sas)\0*.sas\0\0";
    dialog.lpstrFile = path;
    dialog.nMaxFile = SA_PATH;
    dialog.lpstrInitialDir = length && length < SA_PATH ? directory : NULL;
    dialog.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
    if (!GetOpenFileNameW(&dialog)) return;
    text = read_template(path);
    if (!text)
        MessageBoxW(owner, L"Choose a readable SAS text file in a local C: or D: folder.", L"SAS Template", MB_OK | MB_ICONWARNING);
    else if (!new_template_tab(host, text))
        MessageBoxW(owner, L"Could not load the template into a new SAS tab.", L"SAS Template", MB_OK | MB_ICONWARNING);
    free(text);
}
