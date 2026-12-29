#pragma once

#include <filesystem>
#include <cstddef>
#include <string>

namespace notch_chinese {

bool InstallUiPackageOverlays(const std::filesystem::path& directory, std::wstring& error);
unsigned UiPackageOverlayCount() noexcept;
bool UiDisplayCommand(const void* data, std::size_t size, unsigned& command, unsigned& key) noexcept;

}  // namespace notch_chinese

