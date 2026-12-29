// Test-only DLL for isolating Windows hook loading from display dependencies.
#include <windows.h>

void RecordHook() {
    static bool recorded{};
    if (recorded) return;
    wchar_t image[32768]{};
    if (!GetModuleFileNameW(nullptr, image, 32768)) return;
    const wchar_t* name = wcsrchr(image, L'\\');
    if (!name || (_wcsicmp(name + 1, L"NotchLauncher.exe") && _wcsicmp(name + 1, L"NotchIndie.exe"))) return;
    recorded = true;
    wchar_t path[32768]{};
    const DWORD length = GetEnvironmentVariableW(L"NOTCH_CHINESE_STATUS_LOG", path, 32768);
    if (!length || length >= 32768) return;
    HANDLE file = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    char line[128]{};
    const int count = wsprintfA(line, "{\"fixtureHook\":true,\"success\":true,\"pid\":%lu}\n", GetCurrentProcessId());
    DWORD written{};
    WriteFile(file, line, static_cast<DWORD>(count), &written, nullptr);
    CloseHandle(file);
    wchar_t eventName[512]{};
    const wchar_t* readyVariable = _wcsicmp(name + 1, L"NotchIndie.exe") == 0 ?
        L"NOTCH_CHINESE_EDITOR_READY_EVENT" : L"NOTCH_CHINESE_READY_EVENT";
    if (GetEnvironmentVariableW(readyVariable, eventName, 512)) {
        HANDLE ready = OpenEventW(EVENT_MODIFY_STATE, FALSE, eventName);
        if (ready) { SetEvent(ready); CloseHandle(ready); }
    }
}

extern "C" __declspec(dllexport) LRESULT CALLBACK NotchChinese_LaunchHook(int code, WPARAM wp, LPARAM lp) {
    if (code >= 0) RecordHook();
    return CallNextHookEx(nullptr, code, wp, lp);
}
extern "C" __declspec(dllexport) LRESULT CALLBACK NotchChinese_EarlyHook(int code, WPARAM wp, LPARAM lp) {
    if (code >= 0) RecordHook();
    return CallNextHookEx(nullptr, code, wp, lp);
}

BOOL WINAPI DllMain(HINSTANCE, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) RecordHook();
    return TRUE;
}
