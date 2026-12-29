#pragma once
#include <windows.h>
#include <string>

namespace notch_chinese_settings::hotkey {
constexpr UINT defaultKey = VK_F12;
inline bool valid(UINT key) {
    if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9') ||
        (key >= VK_F1 && key <= VK_F24)) return true;
    switch (key) {
    case VK_SPACE: case VK_TAB: case VK_RETURN: case VK_BACK:
    case VK_INSERT: case VK_DELETE: case VK_HOME: case VK_END:
    case VK_PRIOR: case VK_NEXT: case VK_LEFT: case VK_UP: case VK_RIGHT: case VK_DOWN:
        return true;
    default: return false;
    }
}
inline std::wstring name(UINT key) {
    if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9')) return std::wstring(1, static_cast<wchar_t>(key));
    if (key >= VK_F1 && key <= VK_F24) return L"F" + std::to_wstring(key - VK_F1 + 1);
    switch (key) {
    case VK_SPACE: return L"Space"; case VK_TAB: return L"Tab"; case VK_RETURN: return L"Return";
    case VK_BACK: return L"Backspace"; case VK_INSERT: return L"Insert"; case VK_DELETE: return L"Delete";
    case VK_HOME: return L"Home"; case VK_END: return L"End"; case VK_PRIOR: return L"Page Up";
    case VK_NEXT: return L"Page Down"; case VK_LEFT: return L"Left"; case VK_UP: return L"Up";
    case VK_RIGHT: return L"Right"; case VK_DOWN: return L"Down";
    default: return L"";
    }
}
}
