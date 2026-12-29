#pragma once

#include "translation_matching.h"
#include "translation_templates.h"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>

namespace notch_chinese {

class TranslationDictionary final {
public:
    bool Load(const std::filesystem::path& path, std::wstring& error);
    const std::wstring* Find(std::wstring_view source) const noexcept;
    bool Resolve(std::wstring_view source, std::wstring& translated) const noexcept;
    std::size_t Size() const noexcept { return translations_.size(); }

private:
    struct Hash {
        using is_transparent = void;
        std::size_t operator()(std::wstring_view value) const noexcept {
            return std::hash<std::wstring_view>{}(value);
        }
    };
    std::unordered_map<std::wstring, std::wstring, Hash, std::equal_to<>> translations_;
    matching::Catalog matching_;
    templates::Catalog templates_;
    std::atomic<std::uint64_t> generation_{1};
};

}  // namespace notch_chinese

