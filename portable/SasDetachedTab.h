#pragma once

#include <windows.h>
#include <objbase.h>
#include <string>
#include <string_view>

namespace SasDetachedTab {

inline constexpr wchar_t windowProperty[] = L"SASOutline.DetachedWorkspace";
inline constexpr INT_PTR starting = 1;
inline constexpr INT_PTR ready = 2;

inline bool isPortable()
{
    wchar_t mode[16]{};
    const DWORD length = ::GetEnvironmentVariableW(L"SAS_OUTLINE_PORTABLE_MODE", mode, 16);
    return length && length < 16 &&
        (std::wstring_view(mode) == L"minimal" || std::wstring_view(mode) == L"full");
}

inline std::wstring profilesDirectory(const std::wstring& install)
{
    return install + L"\\DetachedWindows";
}

inline bool isDetached(const std::wstring& install, const std::wstring& settings)
{
    if (!isPortable()) return false;
    const std::wstring prefix = profilesDirectory(install) + L"\\";
    return settings.size() > prefix.size() &&
        ::CompareStringOrdinal(settings.c_str(), static_cast<int>(prefix.size()),
            prefix.c_str(), static_cast<int>(prefix.size()), TRUE) == CSTR_EQUAL;
}

inline bool copySetting(const std::wstring& source, const std::wstring& destination)
{
    if (::CopyFileW(source.c_str(), destination.c_str(), TRUE)) return true;
    const DWORD error = ::GetLastError();
    return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
}

inline bool copyThemes(const std::wstring& source, const std::wstring& destination)
{
    WIN32_FIND_DATAW entry{};
    HANDLE files = ::FindFirstFileW((source + L"\\*.xml").c_str(), &entry);
    if (files == INVALID_HANDLE_VALUE) return true;
    bool ok = true;
    do {
        if (entry.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) continue;
        if (!::CopyFileW((source + L"\\" + entry.cFileName).c_str(),
            (destination + L"\\" + entry.cFileName).c_str(), FALSE)) {
            ok = false;
            break;
        }
    } while (::FindNextFileW(files, &entry));
    ::FindClose(files);
    return ok;
}

inline std::wstring prepareSettings(const std::wstring& install, const std::wstring& settings,
    const std::wstring& pluginSettings)
{
    if (install.size() < 3 || install[1] != L':' || install[2] != L'\\' ||
        (install[0] != L'C' && install[0] != L'c' && install[0] != L'D' && install[0] != L'd')) return {};
    GUID id{};
    wchar_t name[40]{};
    if (FAILED(::CoCreateGuid(&id)) || !::StringFromGUID2(id, name, 40)) return {};
    const std::wstring parent = profilesDirectory(install);
    if (!::CreateDirectoryW(parent.c_str(), nullptr)) {
        const DWORD attributes = ::GetFileAttributesW(parent.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY) ||
            (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) return {};
    }
    const std::wstring profile = parent + L"\\" + name;
    const std::wstring plugins = profile + L"\\plugins";
    const std::wstring config = plugins + L"\\Config";
    const std::wstring themes = profile + L"\\themes";
    if (!::CreateDirectoryW(profile.c_str(), nullptr) ||
        !::CreateDirectoryW(plugins.c_str(), nullptr) ||
        !::CreateDirectoryW(config.c_str(), nullptr) ||
        !::CreateDirectoryW(themes.c_str(), nullptr)) return {};
    for (const wchar_t* file : { L"\\config.xml", L"\\stylers.xml", L"\\langs.xml", L"\\shortcuts.xml", L"\\nativeLang.xml" })
        if (!copySetting(settings + file, profile + file)) return {};
    if (!copySetting(pluginSettings + L"\\SASOutline.ini", config + L"\\SASOutline.ini")) return {};
    if (!copyThemes(install + L"\\themes", themes) ||
        (settings != install && !copyThemes(settings + L"\\themes", themes))) return {};
    return profile;
}

struct StartedWindow {
    DWORD processId;
    HWND window = nullptr;
};

inline BOOL CALLBACK findReadyWindow(HWND hwnd, LPARAM data)
{
    auto& started = *reinterpret_cast<StartedWindow*>(data);
    DWORD processId = 0;
    ::GetWindowThreadProcessId(hwnd, &processId);
    if (processId != started.processId ||
        ::GetPropW(hwnd, windowProperty) != reinterpret_cast<HANDLE>(ready)) return TRUE;
    started.window = hwnd;
    return FALSE;
}

inline bool launch(const std::wstring& install, const std::wstring& settings, const std::wstring& pluginSettings,
    const std::wstring& document, const wchar_t* language, int line, int column, int x, int y, bool readOnly)
{
    const DWORD attributes = ::GetFileAttributesW(document.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY)) return false;
    const std::wstring profile = prepareSettings(install, settings, pluginSettings);
    if (profile.empty()) return false;
    const std::wstring editor = install + L"\\notepad++.exe";
    std::wstring command = L"\"" + editor + L"\" -multiInst -nosession -settingsDir=\"" + profile + L"\"";
    if (x || y) command += L" -x" + std::to_wstring(x) + L" -y" + std::to_wstring(y);
    if (language) command += std::wstring(L" -l") + language;
    if (readOnly) command += L" -ro";
    command += L" -n" + std::to_wstring(line) + L" -c" + std::to_wstring(column) + L" \"" + document + L"\"";

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION child{};
    if (!::CreateProcessW(editor.c_str(), command.data(), nullptr, nullptr, FALSE, 0,
        nullptr, install.c_str(), &startup, &child)) return false;
    ::CloseHandle(child.hThread);
    StartedWindow started{ child.dwProcessId };
    // The child marks its window only after loading the document and notifying plugins.
    const ULONGLONG deadline = ::GetTickCount64() + 8000;
    do {
        ::EnumWindows(findReadyWindow, reinterpret_cast<LPARAM>(&started));
        if (started.window || ::WaitForSingleObject(child.hProcess, 50) != WAIT_TIMEOUT) break;
    } while (::GetTickCount64() < deadline);
    ::CloseHandle(child.hProcess);
    if (!started.window) return false;
    ::SetForegroundWindow(started.window);
    return true;
}

} // namespace SasDetachedTab
