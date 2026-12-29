#pragma once
#include <windows.h>
#include <tlhelp32.h>

namespace notch_chinese {
inline bool CurrentThreadIsOldestProcessThread() noexcept {
    FILETIME current{}, exit{}, kernel{}, user{};
    if (!GetThreadTimes(GetCurrentThread(), &current, &exit, &kernel, &user)) return false;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return false;
    THREADENTRY32 entry{sizeof(entry)};
    bool oldest = Thread32First(snapshot, &entry) != FALSE;
    if (oldest) {
        do {
            if (entry.th32OwnerProcessID != GetCurrentProcessId() ||
                entry.th32ThreadID == GetCurrentThreadId()) continue;
            HANDLE thread = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ThreadID);
            if (!thread) { oldest = false; break; }
            FILETIME created{};
            const bool queried = GetThreadTimes(thread, &created, &exit, &kernel, &user) != FALSE;
            CloseHandle(thread);
            if (!queried || CompareFileTime(&created, &current) <= 0) { oldest = false; break; }
        } while (Thread32Next(snapshot, &entry));
        if (oldest && GetLastError() != ERROR_NO_MORE_FILES) oldest = false;
    }
    CloseHandle(snapshot);
    return oldest;
}
// Builder's MFC frame and Launcher's Ultralight frame are the display owners.
// IME, message-only and renderer worker windows must not choose the UI thread.
inline bool IsDisplayHostWindow(HWND window, const CREATESTRUCTW* creation = nullptr) noexcept {
    DWORD process{};
    if (!window || GetWindowThreadProcessId(window, &process) != GetCurrentThreadId() ||
        process != GetCurrentProcessId()) return false;
    const auto style = creation ? static_cast<DWORD_PTR>(creation->style) :
        static_cast<DWORD_PTR>(GetWindowLongPtrW(window, GWL_STYLE));
    if (style & WS_CHILD) return false;
    wchar_t name[128]{};
    if (!GetClassNameW(window, name, 128)) return false;
    return _wcsicmp(name, L"NOTCHBUILDERWINDOW") == 0 ||
        (_wcsnicmp(name, L"Afx:", 4) == 0 && (style & WS_CAPTION) == WS_CAPTION);
}

inline bool CurrentThreadOwnsDisplayHost() noexcept {
    bool found{};
    EnumThreadWindows(GetCurrentThreadId(), [](HWND window, LPARAM value) -> BOOL {
        if (!IsDisplayHostWindow(window)) return TRUE;
        *reinterpret_cast<bool*>(value) = true;
        return FALSE;
    }, reinterpret_cast<LPARAM>(&found));
    return found;
}
}
