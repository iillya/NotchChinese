#pragma once
#include <windows.h>
#include <string>
namespace notch_chinese {
class TranslationDictionary;
void ConfigureSlugDisplay(const TranslationDictionary* dictionary,DWORD uiThread) noexcept;
// Patches only verified display vtable slots; unknown builds keep originals.
bool TryInstallSlugDisplay() noexcept;
// Opt-in numeric diagnostics only; never includes node/project/display text.
std::string SlugDisplayDiagnostics();
unsigned long long SlugTranslatedDisplayCount() noexcept;
}
