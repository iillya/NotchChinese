// Exercise the actual runtime message handlers in an owned test fixture.
#include "../native/runtime.cpp"
#include <array>
#include <iostream>
#include <thread>

struct ToggleFixture { HWND window; POINT button; };
thread_local bool insideEntry{};
unsigned synchronousPaints{};
unsigned unsafeMessages{};

LRESULT CALLBACK FixtureWindow(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (insideEntry && (message == WM_NCPAINT || message == WM_PAINT)) ++synchronousPaints;
    if (message == WM_SIZE || message == WM_GETTEXT || message == WM_NCPAINT) ++unsafeMessages;
    return DefWindowProcW(window, message, wparam, lparam);
}

DWORD WINAPI ExerciseEntries(void* value) {
    const auto& fixture = *static_cast<ToggleFixture*>(value);
    BYTE keys[256]{};
    if (!SetKeyboardState(keys)) return 1;
    notch_chinese::bridge::translationReady.store(true);
    for (unsigned index = 0; index < 1000; ++index) {
        notch_chinese::display_redraw::SetLanguage((index & 1) != 0);
        const bool desired = notch_chinese::display_redraw::requested.load();
        const bool before = notch_chinese::DisplayTranslationEnabled();
        MSG down{};
        down.hwnd = fixture.window;
        down.lParam = MAKELPARAM(fixture.button.x, fixture.button.y);
        down.message = WM_LBUTTONDOWN;
        ControlHook(0, PM_REMOVE, reinterpret_cast<LPARAM>(&down));
        if (index == 0) {
            notch_chinese::menu_controls::Poll(nullptr, WM_TIMER, 0, 0);
            if (notch_chinese::menu_controls::pressed.load() != 1) return 33;
        }
        MSG up = down;
        up.message = WM_LBUTTONUP;
        ControlHook(0, PM_REMOVE, reinterpret_cast<LPARAM>(&up));
        if (notch_chinese::display_redraw::requested.load() == desired ||
            notch_chinese::DisplayTranslationEnabled() != before) return 2;
        MSG key{};
        key.hwnd = fixture.window;
        key.message = WM_KEYDOWN;
        key.wParam = VK_F12;
        ControlHook(0, PM_REMOVE, reinterpret_cast<LPARAM>(&key));
        if (key.message != WM_NULL) return 9;
        key.message = WM_KEYUP;
        key.wParam = VK_F12;
        ControlHook(0, PM_REMOVE, reinterpret_cast<LPARAM>(&key));
        if (key.message != WM_NULL) return 10;
        if (!pendingHotkey) return 3;
        const auto expectedTimer = pendingHotkey;
        ApplyHotkey(nullptr, WM_TIMER, expectedTimer + 1, 0);
        if (pendingHotkey != expectedTimer || notch_chinese::display_redraw::requested.load() == desired) return 14;
        ApplyHotkey(nullptr, WM_TIMER, pendingHotkey, 0);
        if (notch_chinese::display_redraw::requested.load() != desired ||
            notch_chinese::DisplayTranslationEnabled() != before) return 4;
    }
    const bool beforeBurst = notch_chinese::display_redraw::requested.load();
    for (unsigned index = 0; index < 10; ++index) {
        MSG key{};
        key.hwnd = fixture.window;
        key.message = WM_KEYUP;
        key.wParam = VK_F12;
        ControlHook(0, PM_REMOVE, reinterpret_cast<LPARAM>(&key));
        if (key.message != WM_NULL) return 11;
    }
    if (!pendingHotkey) return 12;
    ApplyHotkey(nullptr, WM_TIMER, pendingHotkey, 0);
    if (notch_chinese::display_redraw::requested.load() != beforeBurst) return 13;
    MSG key{};
    key.hwnd = fixture.window;
    key.message = WM_KEYUP;
    key.wParam = VK_F12;
    ControlHook(0, PM_REMOVE, reinterpret_cast<LPARAM>(&key));
    if (!pendingHotkey) return 22;
    notch_chinese::bridge::hotkey.store(VK_F11);
    ApplyHotkey(nullptr, WM_TIMER, pendingHotkey, 0);
    notch_chinese::bridge::hotkey.store(VK_F12);
    if (pendingHotkey || notch_chinese::display_redraw::requested.load() != beforeBurst) return 23;
    key.message = WM_KEYUP;
    ControlHook(0, PM_REMOVE, reinterpret_cast<LPARAM>(&key));
    if (!pendingHotkey) return 24;
    notch_chinese::bridge::webEditing.store(true);
    ApplyHotkey(nullptr, WM_TIMER, pendingHotkey, 0);
    notch_chinese::bridge::webEditing.store(false);
    if (pendingHotkey || notch_chinese::display_redraw::requested.load() != beforeBurst) return 25;
    return 0;
}

int wmain() {
    WNDCLASSW type{};
    type.hInstance = GetModuleHandleW(nullptr);
    type.lpfnWndProc = FixtureWindow;
    type.lpszClassName = L"NotchChineseToggleEntryBoundary";
    if (!RegisterClassW(&type)) return 1;
    HWND window = CreateWindowW(type.lpszClassName, L"Notch - language switch regression",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 0, 300, 200,
        nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!window) return 1;
    HMENU menu = CreateMenu();
    if (!menu || !AppendMenuW(menu, MF_STRING, 1, L"File") || !SetMenu(window, menu)) return 2;
    UpdateWindow(window);
    unsafeMessages = 0;
    using namespace notch_chinese::display_redraw;
    if (!Initialize(type.hInstance)) return 26;
    const HWND redrawWindow = mailbox.load();
    {
        std::lock_guard lock(notch_chinese::menu_controls::geometryMutex);
        notch_chinese::menu_controls::hitGeometry = {window, {0, 0, 100, 30}, {}, {}};
    }
    ToggleFixture fixture{window, {50, 15}};
    const auto pointer = [window](UINT type, int x, WPARAM buttons = 0) {
        MSG message{};
        message.hwnd = window;
        message.wParam = buttons;
        message.message = type;
        message.lParam = MAKELPARAM(x, 15);
        ControlHook(0, PM_REMOVE, reinterpret_cast<LPARAM>(&message));
        return message.message;
    };
    if (pointer(WM_LBUTTONDOWN, 150) != WM_LBUTTONDOWN || pointer(WM_MOUSEMOVE, 50, MK_LBUTTON) != WM_MOUSEMOVE ||
        pointer(WM_LBUTTONUP, 50) != WM_LBUTTONUP ||
        pointer(WM_RBUTTONDOWN, 150) != WM_RBUTTONDOWN || pointer(WM_RBUTTONUP, 50) != WM_RBUTTONUP)
        return 39;
    SetCapture(window);
    if (GetCapture() != window || pointer(WM_MOUSEMOVE, 50) != WM_MOUSEMOVE ||
        pointer(WM_LBUTTONDOWN, 50) != WM_LBUTTONDOWN || pointer(WM_LBUTTONUP, 50) != WM_LBUTTONUP)
        return 40;
    ReleaseCapture();
    if (pointer(WM_LBUTTONDOWN, 50) != WM_NULL || pointer(WM_LBUTTONUP, 150) != WM_NULL ||
        pointer(WM_LBUTTONDOWN, 50) != WM_NULL || pointer(WM_CANCELMODE, 50) != WM_CANCELMODE ||
        pointer(WM_LBUTTONUP, 50) != WM_LBUTTONUP || pending.load()) return 41;
    std::cout << "PASS: native drag, captured release and cancelled gestures retain input ownership\n";
    insideEntry = true;
    const DWORD sameThreadResult = ExerciseEntries(&fixture);
    insideEntry = false;
    if (sameThreadResult || synchronousPaints) {
        std::cerr << "FAIL: language input synchronously reentered host painting\n";
        return 7;
    }
    MSG queued{};
    if (!ValidateRect(window, nullptr) || !pending.load()) return 8;
    SetCapture(window);
    if (GetCapture() != window) return 15;
    if (!PeekMessageW(&queued, redrawWindow, requestMessage, requestMessage, PM_REMOVE)) return 16;
    DispatchMessageW(&queued);
    if (!pending.load() || GetUpdateRect(window, nullptr, FALSE)) return 17;
    for (unsigned index = 0; index < 1000; ++index) Request();
    if (PeekMessageW(&queued, redrawWindow, requestMessage, requestMessage, PM_REMOVE)) return 27;
    ReleaseCapture();
    Dispatch(redrawWindow, WM_TIMER, retryTimer, 0);
    if (pending.load() || !GetUpdateRect(window, nullptr, FALSE)) return 8;
    ValidateRect(window, nullptr);
    Dispatch(redrawWindow, WM_TIMER, retryTimer, 0);
    if (GetUpdateRect(window, nullptr, FALSE)) return 28;
    insideEntry = true;
    while (PeekMessageW(&queued, window, WM_SIZE, WM_SIZE, PM_REMOVE)) return 18;
    insideEntry = false;
    UpdateWindow(window);
    if (unsafeMessages) return 19;
    HANDLE worker = CreateThread(nullptr, 0, ExerciseEntries, &fixture, 0, nullptr);
    if (!worker) return 4;
    // Deliberately wait without pumping, reproducing a host UI/render wait.
    if (WaitForSingleObject(worker, 15000) != WAIT_OBJECT_0) {
        std::cerr << "FAIL: menu/F12 entry stress blocked\n";
        ExitProcess(5);
    }
    DWORD result{};
    if (!GetExitCodeThread(worker, &result)) result = 6;
    CloseHandle(worker);
    if (!pending.load() || GetUpdateRect(window, nullptr, FALSE)) return 20;
    if (!PeekMessageW(&queued, redrawWindow, requestMessage, requestMessage, PM_REMOVE)) return 21;
    DispatchMessageW(&queued);
    if (pending.load() || !GetUpdateRect(window, nullptr, FALSE) ||
        PeekMessageW(&queued, redrawWindow, requestMessage, requestMessage, PM_REMOVE)) return 29;
    const bool beforeConcurrentToggle = notch_chinese::DisplayTranslationEnabled();
    std::array<std::thread, 6> sources;
    for (auto& source : sources) source = std::thread([] {
        for (unsigned index = 0; index < 1001; ++index) notch_chinese::bridge::Toggle();
    });
    for (auto& source : sources) source.join();
    if (notch_chinese::DisplayTranslationEnabled() != beforeConcurrentToggle) return 30;
    if (!PeekMessageW(&queued, redrawWindow, requestMessage, requestMessage, PM_REMOVE)) return 31;
    DispatchMessageW(&queued);
    if (pending.load() || PeekMessageW(&queued, redrawWindow, requestMessage, requestMessage, PM_REMOVE)) return 32;
    WNDCLASSW popupType = type;
    popupType.lpszClassName = L"XTPPopupBar";
    popupType.lpfnWndProc = DefWindowProcW;
    if (!RegisterClassW(&popupType)) return 34;
    HWND popup = CreateWindowW(popupType.lpszClassName, L"Fixture Popup",
        WS_POPUP | WS_VISIBLE, 10, 10, 100, 100, window, nullptr, type.hInstance, nullptr);
    if (!popup || !IsWindowVisible(popup)) return 35;
    const bool beforePopup = notch_chinese::DisplayTranslationEnabled();
    notch_chinese::bridge::Toggle();
    if (!PeekMessageW(&queued, redrawWindow, requestMessage, requestMessage, PM_REMOVE)) return 36;
    DispatchMessageW(&queued);
    if (!pending.load() || notch_chinese::DisplayTranslationEnabled() != beforePopup) return 37;
    DestroyWindow(popup);
    Dispatch(redrawWindow, WM_TIMER, retryTimer, 0);
    if (pending.load() || notch_chinese::DisplayTranslationEnabled() == beforePopup) return 38;
    UnregisterClassW(popupType.lpszClassName, popupType.hInstance);
    DestroyWindow(redrawWindow);
    DestroyWindow(window);
    UnregisterClassW(type.lpszClassName, type.hInstance);
    if (result) return static_cast<int>(result);
    std::cout << "PASS: 1000 menu clicks and 1000 F12 callbacks through runtime entries without UI/render deadlock\n";
    std::cout << "PASS: same-thread menu/F12 bursts coalesce without reentering host painting\n";
    std::cout << "PASS: busy UI and mouse capture coalesce to one client repaint; no resize, title query or frame paint\n";
    std::cout << "PASS: pending shortcuts cancel when key binding or editing focus changes\n";
    std::cout << "PASS: 6006 concurrent toggles preserve parity and coalesce one redraw\n";
    std::cout << "PASS: XTP menu remains in the original language until it closes\n";
    return 0;
}
