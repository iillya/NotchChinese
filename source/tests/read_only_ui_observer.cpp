// Test-only observer. It chains public JS APIs and never installs draw hooks.
#include "../native/display_bridge.h"

namespace {
std::atomic<bool> installed{};

void InstallObserver() noexcept {
    if (installed.exchange(true)) return;
    HMODULE pinned{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
            reinterpret_cast<LPCWSTR>(&InstallObserver), &pinned)) return;
    notch_chinese::bridge::Install();
}
}

extern "C" __declspec(dllexport) LRESULT CALLBACK NotchChinese_LaunchHook(
    int code, WPARAM wparam, LPARAM lparam) {
    if (code >= 0 && wparam == PM_REMOVE) InstallObserver();
    return CallNextHookEx(nullptr, code, wparam, lparam);
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(instance);
    return TRUE;
}
