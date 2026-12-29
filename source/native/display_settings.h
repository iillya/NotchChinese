#pragma once
#include "hotkey_keys.h"
#include <atomic>
#include <filesystem>

namespace notch_chinese_settings {
inline UINT loadDisplayKey(const std::filesystem::path& path) {
    WIN32_FILE_ATTRIBUTE_DATA info{};
    if (path.empty() || !GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &info) ||
        (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || info.nFileSizeHigh || info.nFileSizeLow > 4096)
        return hotkey::defaultKey;
    wchar_t text[16]{};
    const DWORD length = GetPrivateProfileStringW(L"display", L"hotkey", L"", text, 16, path.c_str());
    if (!length || length >= 15) return hotkey::defaultKey;
    UINT key = 0;
    for (DWORD i = 0; i < length; ++i) {
        if (text[i] < L'0' || text[i] > L'9' || key > 25) return hotkey::defaultKey;
        key = key * 10 + static_cast<UINT>(text[i] - L'0');
    }
    return hotkey::valid(key) ? key : hotkey::defaultKey;
}
inline bool saveDisplayKey(const std::filesystem::path& path, UINT key) {
    if (path.empty() || !hotkey::valid(key)) return false;
    static std::atomic<unsigned long long> serial{};
    const auto temporary = path.wstring() + L".tmp-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
        std::to_wstring(serial.fetch_add(1, std::memory_order_relaxed));
    const std::string bytes = "[display]\nhotkey=" + std::to_string(key) + "\n";
    HANDLE file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written{};
    const bool saved = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr) &&
        written == bytes.size() && FlushFileBuffers(file);
    const bool closed = CloseHandle(file) != FALSE;
    if (saved && closed && MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    DeleteFileW(temporary.c_str());
    return false;
}
}
