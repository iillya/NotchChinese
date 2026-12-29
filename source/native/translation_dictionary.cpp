#include "translation_dictionary.h"
#include "display_cache.h"

#include <windows.h>

#include <cstdint>
#include <fstream>
#include <unordered_map>
#include <utility>

namespace notch_chinese {
namespace {

constexpr std::size_t kMaximumDictionaryBytes = 64u * 1024u * 1024u;
constexpr std::size_t kMaximumEntries = 200000u;
constexpr std::size_t kMaximumStringCharacters = 1u * 1024u * 1024u;
std::atomic<std::uint64_t> nextGeneration{1};

bool Utf8ToWide(std::string_view input, std::wstring& output) {
    output.clear();
    if (input.empty()) return true;
    if (input.size() > static_cast<std::size_t>(INT_MAX)) return false;
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, input.data(),
                                          static_cast<int>(input.size()), nullptr, 0);
    if (count <= 0) return false;
    output.resize(static_cast<std::size_t>(count));
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, input.data(),
                               static_cast<int>(input.size()), output.data(), count) == count;
}

class JsonReader final {
public:
    explicit JsonReader(const std::wstring& source) : source_(source) {}

    bool Read(std::unordered_map<std::wstring, std::wstring>& translations,
              std::wstring& error) {
        SkipWhitespace();
        if (!Consume(L'{')) return Fail(L"词典根节点必须是对象", error);
        bool sawSchema = false;
        bool sawTranslations = false;
        SkipWhitespace();
        if (Consume(L'}')) return Fail(L"词典缺少 schema 和 translations", error);
        for (;;) {
            std::wstring key;
            if (!ReadString(key)) return Fail(L"根节点键不是有效字符串", error);
            SkipWhitespace();
            if (!Consume(L':')) return Fail(L"根节点键后缺少冒号", error);
            SkipWhitespace();
            if (key == L"schema") {
                if (sawSchema) return Fail(L"schema 重复", error);
                sawSchema = true;
                std::wstring schema;
                if (!ReadString(schema) || schema != L"notch-display-translation-v1")
                    return Fail(L"词典 schema 不受支持", error);
            } else if (key == L"translations") {
                if (sawTranslations) return Fail(L"translations 重复", error);
                sawTranslations = true;
                if (!ReadTranslations(translations, error)) return false;
            } else {
                return Fail(L"词典包含未知根节点键：" + key, error);
            }
            SkipWhitespace();
            if (Consume(L'}')) break;
            if (!Consume(L',')) return Fail(L"根节点条目之间缺少逗号", error);
            SkipWhitespace();
        }
        SkipWhitespace();
        if (position_ != source_.size()) return Fail(L"词典根节点后存在多余内容", error);
        if (!sawSchema || !sawTranslations) return Fail(L"词典缺少 schema 或 translations", error);
        if (translations.empty()) return Fail(L"translations 不能为空", error);
        return true;
    }

private:
    bool ReadTranslations(std::unordered_map<std::wstring, std::wstring>& output,
                          std::wstring& error) {
        if (!Consume(L'{')) return Fail(L"translations 必须是对象", error);
        SkipWhitespace();
        if (Consume(L'}')) return true;
        for (;;) {
            if (output.size() >= kMaximumEntries) return Fail(L"词条数量超过限制", error);
            std::wstring source;
            std::wstring translated;
            if (!ReadString(source) || source.empty()) return Fail(L"词条英文键为空或无效", error);
            SkipWhitespace();
            if (!Consume(L':')) return Fail(L"词条英文键后缺少冒号", error);
            SkipWhitespace();
            if (!ReadString(translated) || translated.empty()) return Fail(L"词条中文值为空或无效", error);
            if (!output.emplace(std::move(source), std::move(translated)).second)
                return Fail(L"词典包含重复英文键", error);
            SkipWhitespace();
            if (Consume(L'}')) break;
            if (!Consume(L',')) return Fail(L"词条之间缺少逗号", error);
            SkipWhitespace();
        }
        return true;
    }

    bool ReadString(std::wstring& output) {
        output.clear();
        if (!Consume(L'\"')) return false;
        while (position_ < source_.size()) {
            const wchar_t value = source_[position_++];
            if (value == L'\"') return true;
            if (value < 0x20 || output.size() >= kMaximumStringCharacters) return false;
            if (value != L'\\') {
                output.push_back(value);
                continue;
            }
            if (position_ >= source_.size()) return false;
            const wchar_t escape = source_[position_++];
            switch (escape) {
                case L'\"': output.push_back(L'\"'); break;
                case L'\\': output.push_back(L'\\'); break;
                case L'/': output.push_back(L'/'); break;
                case L'b': output.push_back(L'\b'); break;
                case L'f': output.push_back(L'\f'); break;
                case L'n': output.push_back(L'\n'); break;
                case L'r': output.push_back(L'\r'); break;
                case L't': output.push_back(L'\t'); break;
                case L'u': {
                    std::uint16_t first = 0;
                    if (!ReadHex(first)) return false;
                    if (first >= 0xD800 && first <= 0xDBFF) {
                        if (position_ + 2 > source_.size() || source_[position_] != L'\\' ||
                            source_[position_ + 1] != L'u') return false;
                        position_ += 2;
                        std::uint16_t second = 0;
                        if (!ReadHex(second) || second < 0xDC00 || second > 0xDFFF) return false;
#if WCHAR_MAX <= 0xFFFF
                        output.push_back(static_cast<wchar_t>(first));
                        output.push_back(static_cast<wchar_t>(second));
#else
                        const std::uint32_t scalar = 0x10000u +
                            ((static_cast<std::uint32_t>(first) - 0xD800u) << 10u) +
                            (static_cast<std::uint32_t>(second) - 0xDC00u);
                        output.push_back(static_cast<wchar_t>(scalar));
#endif
                    } else if (first >= 0xDC00 && first <= 0xDFFF) {
                        return false;
                    } else {
                        output.push_back(static_cast<wchar_t>(first));
                    }
                    break;
                }
                default: return false;
            }
        }
        return false;
    }

    bool ReadHex(std::uint16_t& output) {
        if (position_ + 4 > source_.size()) return false;
        output = 0;
        for (int index = 0; index < 4; ++index) {
            const wchar_t value = source_[position_++];
            unsigned digit = 0;
            if (value >= L'0' && value <= L'9') digit = static_cast<unsigned>(value - L'0');
            else if (value >= L'a' && value <= L'f') digit = 10u + static_cast<unsigned>(value - L'a');
            else if (value >= L'A' && value <= L'F') digit = 10u + static_cast<unsigned>(value - L'A');
            else return false;
            output = static_cast<std::uint16_t>((output << 4u) | digit);
        }
        return true;
    }

    void SkipWhitespace() {
        while (position_ < source_.size()) {
            const wchar_t value = source_[position_];
            if (value != L' ' && value != L'\t' && value != L'\r' && value != L'\n') break;
            ++position_;
        }
    }

    bool Consume(wchar_t expected) {
        if (position_ >= source_.size() || source_[position_] != expected) return false;
        ++position_;
        return true;
    }

    bool Fail(const std::wstring& message, std::wstring& error) const {
        error = message + L"，位置 " + std::to_wstring(position_);
        return false;
    }

    const std::wstring& source_;
    std::size_t position_{};
};

}  // namespace

bool TranslationDictionary::Load(const std::filesystem::path& path, std::wstring& error) {
    error.clear();
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        error = L"无法打开词典：" + path.wstring();
        return false;
    }
    const std::streamoff length = file.tellg();
    if (length <= 0 || static_cast<std::uint64_t>(length) > kMaximumDictionaryBytes) {
        error = L"词典为空或超过 64 MiB";
        return false;
    }
    file.seekg(0);
    std::string bytes(static_cast<std::size_t>(length), '\0');
    if (!file.read(bytes.data(), length)) {
        error = L"读取词典失败";
        return false;
    }
    if (bytes.size() >= 3 && static_cast<unsigned char>(bytes[0]) == 0xEF &&
        static_cast<unsigned char>(bytes[1]) == 0xBB &&
        static_cast<unsigned char>(bytes[2]) == 0xBF) bytes.erase(0, 3);
    std::wstring json;
    if (!Utf8ToWide(bytes, json)) {
        error = L"词典不是严格有效的 UTF-8";
        return false;
    }
    std::unordered_map<std::wstring, std::wstring> parsed;
    JsonReader reader(json);
    if (!reader.Read(parsed, error)) return false;
    decltype(translations_) stable;
    stable.reserve(parsed.size());
    for (auto& [source, translated] : parsed)
        stable.emplace(std::move(source), std::move(translated));
    matching::Catalog matchingCatalog;
    templates::Catalog templateCatalog;
    for (const auto& [source, translated] : stable) {
        matchingCatalog.Add(source, translated);
        templateCatalog.Add(source, translated);
    }
    matchingCatalog.Finalize();
    translations_ = std::move(stable);
    matching_ = std::move(matchingCatalog);
    templates_ = std::move(templateCatalog);
    generation_.store(nextGeneration.fetch_add(1, std::memory_order_relaxed), std::memory_order_release);
    return true;
}

const std::wstring* TranslationDictionary::Find(std::wstring_view source) const noexcept {
    const auto found = translations_.find(source);
    return found == translations_.end() ? nullptr : &found->second;
}

bool TranslationDictionary::Resolve(std::wstring_view source, std::wstring& translated) const noexcept {
    translated.clear();
    if (source.empty() || source.size() > 2048) return false;
    try {
        struct ThreadCache final {
            const TranslationDictionary* owner{};
            std::uint64_t generation{};
            DisplayCache<> values;
        };
        thread_local ThreadCache cache;
        const std::uint64_t currentGeneration = generation_.load(std::memory_order_acquire);
        if (cache.owner != this || cache.generation != currentGeneration) {
            cache.owner = this;
            cache.generation = currentGeneration;
            cache.values.Clear();
        }
        const std::wstring* cached = cache.values.Find(source);
        if (cached) {
            if (cached->empty()) return false;
            translated = *cached;
            return true;
        }
        auto remember = [&](const std::wstring& value) {
            cache.values.Put(source, value);
        };
        if (!matching::TechnicalIdentifier(source)) {
            if (const auto* exact = Find(source)) {
                if (*exact == source) {
                    remember({});
                    return false;
                }
                translated = *exact;
                remember(translated);
                return true;
            }
        }
        const auto equivalent = matching_.Equivalent(source);
        if (equivalent.decided) {
            if (equivalent.translation.empty() || equivalent.translation == source) {
                remember({});
                return false;
            }
            translated = equivalent.translation;
            remember(translated);
            return true;
        }
        // Native menu strings may append a shortcut to a dynamic caption.
        // Translate the complete caption, preserving the shortcut verbatim.
        const auto shortcut = source.find(L'\t');
        if (shortcut != source.npos && shortcut > 0 && source.size() - shortcut <= 80 &&
            source.find_first_of(L"\r\n", shortcut) == source.npos &&
            Resolve(source.substr(0, shortcut), translated)) {
            translated.append(source.substr(shortcut));
            remember(translated);
            return true;
        }
        translated = templates_.Translate(source);
        if (!translated.empty() && translated != source) {
            remember(translated);
            return true;
        }
        translated = matching_.Fuzzy(source);
        if (!translated.empty() && translated != source) {
            remember(translated);
            return true;
        }
        remember({});
    } catch (...) {
    }
    translated.clear();
    return false;
}

}  // namespace notch_chinese

