#pragma once
#include <windows.h>
#include <string>
#include <string_view>

namespace notch_chinese {
inline bool StatusLoggingEnabled() noexcept {
    const DWORD saved = GetLastError();
    const DWORD required = GetEnvironmentVariableW(L"NOTCH_CHINESE_STATUS_LOG", nullptr, 0);
    SetLastError(saved);
    return required && required <= 32768;
}
// Each process appends one complete record with a single kernel write.
inline void AppendStatusLine(std::string_view line) noexcept {
    const DWORD saved = GetLastError();
    try {
        const DWORD required = GetEnvironmentVariableW(L"NOTCH_CHINESE_STATUS_LOG", nullptr, 0);
        if (required && required <= 32768 && line.size() <= MAXDWORD) {
            std::wstring path(required, L'\0');
            const DWORD length = GetEnvironmentVariableW(L"NOTCH_CHINESE_STATUS_LOG", path.data(), required);
            if (length && length < required) {
                HANDLE file = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                    nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
                if (file != INVALID_HANDLE_VALUE) {
                    DWORD written{};
                    WriteFile(file, line.data(), static_cast<DWORD>(line.size()), &written, nullptr);
                    CloseHandle(file);
                }
            }
        }
    } catch (...) {}
    SetLastError(saved);
}
}
