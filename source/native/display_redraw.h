#pragma once

#include <windows.h>
#include <atomic>
#include <iterator>

#include "gdi_display_hooks.h"

namespace notch_chinese::display_redraw {
inline constexpr UINT requestMessage = WM_APP + 1;
inline constexpr UINT_PTR retryTimer = 1;
inline constexpr wchar_t windowClass[] = L"NotchChinese.DisplayRedraw";
inline std::atomic<HWND> mailbox{};
inline std::atomic<bool> pending{};
inline std::atomic<bool> requested{true};
inline thread_local bool dispatching{};

inline void Request() noexcept {
    const HWND window = mailbox.load(std::memory_order_acquire);
    if (window && !pending.exchange(true, std::memory_order_acq_rel) &&
        !PostMessageW(window, requestMessage, 0, 0))
        pending.store(false, std::memory_order_release);
}

inline bool CanRedraw() noexcept {
    GUITHREADINFO info{sizeof(info)};
    if (!GetGUIThreadInfo(GetCurrentThreadId(), &info) || info.hwndCapture ||
        (info.flags & (GUI_INMENUMODE | GUI_POPUPMENUMODE | GUI_SYSTEMMENUMODE | GUI_INMOVESIZE)))
        return false;
    return EnumThreadWindows(GetCurrentThreadId(), [](HWND window, LPARAM) -> BOOL {
        if (!IsWindowVisible(window)) return TRUE;
        wchar_t name[64]{};
        return !GetClassNameW(window, name, static_cast<int>(std::size(name))) ||
            (_wcsicmp(name, L"XTPPopupBar") != 0 && _wcsicmp(name, L"#32768") != 0);
    }, 0) != FALSE;
}

inline void SetLanguage(bool value) noexcept {
    if (requested.exchange(value, std::memory_order_acq_rel) != value) Request();
}

inline void ToggleLanguage() noexcept {
    bool previous = requested.load(std::memory_order_acquire);
    while (!requested.compare_exchange_weak(previous, !previous, std::memory_order_acq_rel)) {}
    Request();
}

inline void DisableTranslation() noexcept {
    requested.store(false, std::memory_order_release);
    if (SetDisplayTranslationEnabled(false)) Request();
}

inline LRESULT CALLBACK Dispatch(HWND window, UINT message, WPARAM wparam, LPARAM lparam) noexcept {
    if (message == requestMessage || (message == WM_TIMER && wparam == retryTimer)) {
        if (message == WM_TIMER) KillTimer(window, retryTimer);
        if (mailbox.load(std::memory_order_acquire) != window || !pending.load(std::memory_order_acquire)) return 0;
        if (dispatching || !CanRedraw()) {
            if (!SetTimer(window, retryTimer, 100, nullptr)) pending.store(false, std::memory_order_release);
            return 0;
        }
        dispatching = true;
        pending.store(false, std::memory_order_release);
        const bool language = requested.load(std::memory_order_acquire);
        const bool changed = SetDisplayTranslationEnabled(language) != language;
        InvalidateDisplayThreadWindows(changed);
        dispatching = false;
        return 0;
    }
    if (message == WM_NCDESTROY) {
        HWND expected = window;
        if (mailbox.compare_exchange_strong(expected, nullptr, std::memory_order_acq_rel)) {
            KillTimer(window, retryTimer);
            pending.store(false, std::memory_order_release);
        }
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

inline bool Initialize(HINSTANCE instance) noexcept {
    const WNDCLASSW type{0, Dispatch, 0, 0, instance, nullptr, nullptr, nullptr, nullptr, windowClass};
    if (!RegisterClassW(&type)) return false;
    const HWND window = CreateWindowExW(0, windowClass, L"", 0, 0, 0, 0, 0, HWND_MESSAGE,
        nullptr, instance, nullptr);
    if (!window) {
        UnregisterClassW(windowClass, instance);
        return false;
    }
    requested.store(DisplayTranslationEnabled(), std::memory_order_release);
    mailbox.store(window, std::memory_order_release);
    return true;
}
}
