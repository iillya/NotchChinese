// Task-owned surrogate for diagnosing cross-process display-hook startup.
#include <windows.h>
#include <filesystem>
#include <fstream>

LRESULT CALLBACK WindowProcedure(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_TIMER && wparam == 1) {
        KillTimer(window, 1);
        wchar_t image[32768]{};
        if (GetModuleFileNameW(nullptr, image, 32768)) {
            const auto child = std::filesystem::path(image).parent_path() / L"NotchIndie.exe";
            STARTUPINFOW startup{sizeof(startup)};
            PROCESS_INFORMATION process{};
            if (CreateProcessW(child.c_str(), nullptr, nullptr, nullptr, FALSE, 0, nullptr,
                               child.parent_path().c_str(), &startup, &process)) {
                CloseHandle(process.hThread);
                CloseHandle(process.hProcess);
            }
        }
        return 0;
    }
    if (message == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcW(window, message, wparam, lparam);
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR, int) {
    wchar_t temporary[32768]{}, status[32768]{};
    const DWORD temporaryLength = GetTempPathW(32768, temporary);
    const DWORD statusLength = GetEnvironmentVariableW(L"NOTCH_CHINESE_STATUS_LOG", status, 32768);
    if (temporaryLength && temporaryLength < 32768) {
        std::ofstream report(std::filesystem::path(temporary) / L"hook-fixture-startup.json");
        report << "{\"pid\":" << GetCurrentProcessId() << ",\"statusLength\":" << statusLength << "}\n";
    }
    if (statusLength && statusLength < 32768) {
        std::ofstream report(std::filesystem::path(status), std::ios::app);
        report << "{\"fixtureStarted\":true,\"pid\":" << GetCurrentProcessId() << "}\n";
    }
    WNDCLASSW type{};
    type.hInstance = instance;
    type.lpfnWndProc = WindowProcedure;
    type.lpszClassName = L"NotchChineseOwnedHookFixture";
    if (!RegisterClassW(&type)) return 1;
    HWND window = CreateWindowW(type.lpszClassName, L"Notch Launcher", WS_OVERLAPPEDWINDOW,
        0, 0, 400, 300, nullptr, nullptr, instance, nullptr);
    if (!window) return 2;
    ShowWindow(window, SW_SHOWNOACTIVATE);
    wchar_t delayed[2]{};
    wchar_t image[32768]{};
    if (GetEnvironmentVariableW(L"NOTCH_CHINESE_FIXTURE_DELAYED_CHILD", delayed, 2) == 1 &&
        delayed[0] == L'1' && GetModuleFileNameW(nullptr, image, 32768) &&
        std::filesystem::path(image).filename() == L"NotchLauncher.exe")
        SetTimer(window, 1, 12000, nullptr);
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return 0;
}
