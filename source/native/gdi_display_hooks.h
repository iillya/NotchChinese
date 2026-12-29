#pragma once

#include <windows.h>

#include <cstddef>
#include <string>

namespace notch_chinese {

class TranslationDictionary;

bool InstallDisplayHooks(const TranslationDictionary* dictionary, std::wstring& error);
std::size_t RefreshDisplayHooks() noexcept;
std::size_t DisplayHookSlotCount() noexcept;
bool SetDisplayTranslationEnabled(bool enabled) noexcept; // Returns the previous language.
bool DisplayTranslationEnabled() noexcept;
void InvalidateDisplayThreadWindows(bool languageChanged = false) noexcept;

}  // namespace notch_chinese

