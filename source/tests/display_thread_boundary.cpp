#include "../native/display_host_window.h"
#include <cassert>
#include <iostream>

namespace {
HWND Create(const wchar_t* name, DWORD style, HWND parent = nullptr) {
    WNDCLASSW type{};
    type.hInstance = GetModuleHandleW(nullptr);
    type.lpfnWndProc = DefWindowProcW;
    type.lpszClassName = name;
    assert(RegisterClassW(&type) || GetLastError() == ERROR_CLASS_ALREADY_EXISTS);
    HWND window = CreateWindowW(name, L"Display owner test", style, 0, 0, 100, 100,
                               parent, nullptr, type.hInstance, nullptr);
    assert(window);
    return window;
}
DWORD WINAPI Worker(void* display) {
    assert(!notch_chinese::CurrentThreadIsOldestProcessThread());
    HWND window = Create(L"NotchChineseWorkerFirst", WS_OVERLAPPEDWINDOW);
    assert(!notch_chinese::IsDisplayHostWindow(window));
    assert(!notch_chinese::IsDisplayHostWindow(static_cast<HWND>(display)));
    assert(!notch_chinese::CurrentThreadOwnsDisplayHost());
    DestroyWindow(window);
    return 0;
}
void CheckWorker(HWND display) {
    HANDLE thread = CreateThread(nullptr, 0, Worker, display, 0, nullptr);
    assert(thread && WaitForSingleObject(thread, 5000) == WAIT_OBJECT_0);
    DWORD code{};
    assert(GetExitCodeThread(thread, &code) && code == 0);
    CloseHandle(thread);
}
}

int main() {
    using namespace notch_chinese;
    assert(CurrentThreadIsOldestProcessThread());
    CheckWorker(nullptr);
    assert(!CurrentThreadOwnsDisplayHost());
    HWND launcher = Create(L"NOTCHBUILDERWINDOW", WS_OVERLAPPEDWINDOW);
    assert(IsDisplayHostWindow(launcher) && CurrentThreadOwnsDisplayHost());
    CheckWorker(launcher);
    HWND child = Create(L"NOTCHBUILDERWINDOW", WS_CHILD, launcher);
    assert(!IsDisplayHostWindow(child));
    DestroyWindow(child);
    DestroyWindow(launcher);
    HWND message = Create(L"NotchChineseWorkerFirst", 0, HWND_MESSAGE);
    assert(!IsDisplayHostWindow(message) && !CurrentThreadOwnsDisplayHost());
    DestroyWindow(message);
    HWND mfc = Create(L"Afx:NotchChineseFrame", WS_OVERLAPPEDWINDOW);
    assert(IsDisplayHostWindow(mfc) && CurrentThreadOwnsDisplayHost());
    CREATESTRUCTW creation{};
    creation.style = WS_CHILD;
    assert(!IsDisplayHostWindow(mfc, &creation));
    creation.style = WS_OVERLAPPEDWINDOW;
    assert(IsDisplayHostWindow(mfc, &creation));
    DestroyWindow(mfc);
    HWND utility = Create(L"Afx:NotchChineseUtility", WS_POPUP);
    assert(!IsDisplayHostWindow(utility) && !CurrentThreadOwnsDisplayHost());
    DestroyWindow(utility);
    std::cout << "PASS: background-first, message-only, child and foreign-thread windows cannot choose the display owner\n";
}
