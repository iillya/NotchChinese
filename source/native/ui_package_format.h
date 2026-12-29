#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <set>
#include <span>
#include <string>
#include <vector>

namespace notch_chinese::ui_package {
inline constexpr std::size_t maximumBytes = 256u * 1024u * 1024u;
inline constexpr std::size_t nameBytes = 2048;
inline constexpr std::size_t recordBytes = nameBytes + 16;
using Bytes = std::span<const unsigned char>;
struct Entry final { std::string name; Bytes data; };

template<class T> T Read(const unsigned char* value) noexcept {
    T decodedValue{};
    std::memcpy(&decodedValue, value, sizeof(decodedValue));
    return decodedValue;
}
inline std::string Key(std::string value) {
    for (char& c : value) {
        if (c == '/') c = '\\';
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    }
    return value;
}
inline bool SafeName(const std::string& name) {
    const auto key = Key(name);
    if (key.empty() || key.front() == '\\' || key.back() == '\\') return false;
    for (const unsigned char c : key) if (c < 0x20 || c == ':') return false;
    std::size_t begin = 0;
    while (begin < key.size()) {
        const auto end = key.find('\\', begin);
        const auto part = key.substr(begin, end == key.npos ? end : end - begin);
        if (part.empty() || part == "." || part == "..") return false;
        if (end == key.npos) break;
        begin = end + 1;
    }
    return true;
}
inline bool Parse(Bytes bytes, std::vector<Entry>& entries, std::wstring& error) {
    entries.clear();
    if (bytes.size() < 8 || bytes.size() > maximumBytes) { error = L"UI 包大小无效"; return false; }
    const auto count = Read<std::uint32_t>(bytes.data() + 4);
    if (Read<std::uint32_t>(bytes.data()) != 1 || !count || count > 10000) {
        error = L"UI 包版本或文件数量无效"; return false;
    }
    const std::size_t table = 8 + static_cast<std::size_t>(count) * recordBytes;
    if (table > bytes.size()) { error = L"UI 包目录表超出文件"; return false; }
    struct Range { std::uint64_t begin, end; };
    std::vector<Range> ranges;
    std::set<std::string> names;
    entries.reserve(count); ranges.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto* record = bytes.data() + 8 + static_cast<std::size_t>(i) * recordBytes;
        const auto* end = static_cast<const unsigned char*>(std::memchr(record, 0, nameBytes));
        if (!end) { error = L"UI 文件名未终止"; return false; }
        std::string name(reinterpret_cast<const char*>(record), static_cast<std::size_t>(end - record));
        if (!SafeName(name) || !names.insert(Key(name)).second) {
            error = L"UI 文件名不安全或重复"; return false;
        }
        const auto offset = Read<std::uint64_t>(record + nameBytes);
        const auto size = Read<std::uint64_t>(record + nameBytes + 8);
        if (offset > bytes.size() - table || size > bytes.size() - table - offset) {
            error = L"UI 内容范围超出文件"; return false;
        }
        if (size) ranges.push_back({offset, offset + size});
        entries.push_back({std::move(name), bytes.subspan(table + static_cast<std::size_t>(offset), static_cast<std::size_t>(size))});
    }
    std::sort(ranges.begin(), ranges.end(), [](const Range& a, const Range& b) { return a.begin < b.begin; });
    for (std::size_t i = 1; i < ranges.size(); ++i)
        if (ranges[i - 1].end > ranges[i].begin) { error = L"UI 内容范围重叠"; return false; }
    return true;
}
inline bool Validate(Bytes bytes, std::wstring& error) {
    std::vector<Entry> entries;
    return Parse(bytes, entries, error);
}
inline bool Merge(Bytes original, Bytes patch, std::vector<unsigned char>& result, std::wstring& error) {
    result.clear();
    std::vector<Entry> entries, changes;
    if (!Parse(original, entries, error) || !Parse(patch, changes, error)) return false;
    if (changes.size() != 2) { error = L"显示增量必须包含入口和脚本"; return false; }
    bool indexFound = false, scriptFound = false;
    for (const auto& change : changes) {
        if (change.name == "index.html") indexFound = true;
        else if (change.name == "notch-chinese-display.js") scriptFound = true;
        else { error = L"显示增量包含非显示文件"; return false; }
        if (change.data.empty()) { error = L"显示增量文件为空"; return false; }
    }
    if (!indexFound || !scriptFound) { error = L"显示增量缺少入口或脚本"; return false; }
    bool originalIndexFound = false;
    for (auto& entry : entries) {
        if (Key(entry.name) == "notch-chinese-display.js") { error = L"原版资源已有显示脚本"; return false; }
        if (Key(entry.name) == "index.html") {
            originalIndexFound = true;
            for (const auto& change : changes) if (change.name == "index.html") entry = change;
        }
    }
    if (!originalIndexFound || entries.size() >= 10000) { error = L"原版 UI 入口或文件数量无效"; return false; }
    for (const auto& change : changes) if (change.name == "notch-chinese-display.js") entries.push_back(change);
    const std::size_t table = 8 + entries.size() * recordBytes;
    std::size_t total = table;
    for (const auto& entry : entries) {
        if (entry.data.size() > maximumBytes - total) { error = L"合并 UI 包过大"; return false; }
        total += entry.data.size();
    }
    result.assign(total, 0);
    const std::uint32_t version = 1, count = static_cast<std::uint32_t>(entries.size());
    std::memcpy(result.data(), &version, 4); std::memcpy(result.data() + 4, &count, 4);
    std::uint64_t offset = 0;
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const auto& entry = entries[i];
        auto* record = result.data() + 8 + i * recordBytes;
        const std::uint64_t size = entry.data.size();
        std::memcpy(record, entry.name.data(), entry.name.size());
        std::memcpy(record + nameBytes, &offset, 8); std::memcpy(record + nameBytes + 8, &size, 8);
        if (size) std::memcpy(result.data() + table + offset, entry.data.data(), entry.data.size());
        offset += size;
    }
    return true;
}
} // namespace notch_chinese::ui_package
