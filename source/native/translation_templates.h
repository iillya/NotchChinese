#pragma once

#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace notch_chinese::templates {

struct Part final { std::wstring literal; int capture{}; };

inline bool Split(std::wstring_view text, std::vector<Part>& parts, std::map<int, int>& counts) {
    std::size_t offset{};
    for (std::size_t index = 0; index < text.size(); ++index) {
        if (text[index] != L'%' || index + 1 == text.size() ||
            text[index + 1] < L'1' || text[index + 1] > L'9') continue;
        std::size_t end = index + 2;
        int capture = text[index + 1] - L'0';
        if (end < text.size() && text[end] >= L'0' && text[end] <= L'9')
            capture = capture * 10 + text[end++] - L'0';
        if (end < text.size() && text[end] >= L'0' && text[end] <= L'9') return false;
        parts.push_back({std::wstring(text.substr(offset, index - offset)), capture});
        ++counts[capture];
        offset = end;
        index = end - 1;
    }
    parts.push_back({std::wstring(text.substr(offset)), 0});
    return !counts.empty();
}

class Catalog final {
    struct Entry final { std::vector<Part> source, target; bool command{}, status{}; };
    std::map<std::wstring, std::vector<Entry>, std::less<>> buckets_;
    std::set<std::size_t> lengths_;

    static bool CaptureValid(std::wstring_view text, const Entry& entry) {
        if (text.empty() || text.size() > 256) return false;
        if (entry.command) {
            int words{};
            bool first = true;
            for (const wchar_t value : text) {
                if (value == L' ') {
                    if (first || ++words > 5) return false;
                    first = true;
                    continue;
                }
                if (first) {
                    if (!(value == L'_' || (value >= L'A' && value <= L'Z') ||
                          (value >= L'a' && value <= L'z'))) return false;
                    first = false;
                } else if (!(value == L'_' || (value >= L'A' && value <= L'Z') ||
                             (value >= L'a' && value <= L'z') || (value >= L'0' && value <= L'9'))) {
                    return false;
                }
            }
            if (first) return false;
        } else if (entry.status) {
            for (const wchar_t value : text)
                if (!((value >= L'A' && value <= L'Z') || (value >= L'a' && value <= L'z') ||
                      (value >= L'0' && value <= L'9') || value == L' ' || value == L'.' ||
                      value == L':' || value == L'/' || value == L'%' || value == L'+' ||
                      value == L'-')) return false;
        } else {
            for (const wchar_t value : text)
                if (value == L'\r' || value == L'\n' || value == L'<' || value == L'>') return false;
        }
        return true;
    }

    static bool Match(const Entry& entry, std::wstring_view text, std::size_t index,
                      std::size_t offset, std::map<int, std::wstring>& captures,
                      int& budget, std::wstring& result, bool& ambiguous) {
        if (--budget < 0) return false;
        const auto& part = entry.source[index];
        if (text.substr(offset, part.literal.size()) != part.literal) return false;
        offset += part.literal.size();
        if (!part.capture) {
            if (offset != text.size()) return false;
            std::wstring candidate;
            for (const auto& output : entry.target) {
                candidate.append(output.literal);
                if (output.capture) candidate.append(captures.at(output.capture));
            }
            if (!result.empty() && result != candidate) ambiguous = true;
            else result = std::move(candidate);
            return true;
        }
        const auto existing = captures.find(part.capture);
        if (existing != captures.end()) {
            if (text.substr(offset, existing->second.size()) != existing->second) return false;
            return Match(entry, text, index + 1, offset + existing->second.size(),
                         captures, budget, result, ambiguous);
        }
        const auto& next = entry.source[index + 1].literal;
        bool matched{};
        for (std::size_t length = 1; length <= 256 && offset + length <= text.size(); ++length) {
            if (--budget < 0) return false;
            if (text.substr(offset + length, next.size()) != next) continue;
            const auto value = text.substr(offset, length);
            if (!CaptureValid(value, entry)) continue;
            captures[part.capture] = value;
            if (Match(entry, text, index + 1, offset + length, captures, budget, result, ambiguous))
                matched = true;
            captures.erase(part.capture);
            if (ambiguous || budget < 0) break;
        }
        return matched;
    }

public:
    void Add(const std::wstring& source, const std::wstring& target) {
        if (source.size() > 1024 || source.find(L'\n') != source.npos) return;
        Entry entry;
        entry.command = (source == L"Undo %1" && target == L"撤销 %1") ||
                        (source == L"Redo %1" && target == L"重做 %1");
        entry.status = source == L"GPU: %1 ms" || source == L"CPU: %1 ms" ||
                       source == L"RAM: %1 mb" || source == L"VRAM: %1 mb / %2 mb" ||
                       source == L"Resolution: %1" || source == L"Refine: %1" ||
                       source == L"Render Time: %1" || source == L"Autosave: %1 ago" ||
                       source == L"Refine: %1, Render Time: %2";
        static constexpr std::wstring_view allowed[]{
            L"When ", L"Show ", L"Select ", L"Unable to ", L"Could not ", L"Cannot ",
            L"Create ", L"Delete ", L"Remove ", L"File ", L"Open in ", L"Duplicate ",
            L"Copy Node: <",
            L"Resolution: ", L"Autosave: ", L"GPU: ", L"CPU: ", L"RAM: ", L"VRAM: ",
            L"Refine: ", L"Render Time: ", L"FPS: "};
        bool permitted = entry.command || entry.status;
        for (const auto prefix : allowed)
            if (source.compare(0, prefix.size(), prefix) == 0) permitted = true;
        if (!permitted) return;
        std::map<int, int> sourceCounts, targetCounts;
        if (!Split(source, entry.source, sourceCounts) || !Split(target, entry.target, targetCounts) ||
            sourceCounts != targetCounts || sourceCounts.size() > 4) return;
        const auto& prefix = entry.source.front().literal;
        if (!entry.command && !entry.status && prefix.size() < 8) return;
        std::size_t literals{};
        for (std::size_t index = 0; index < entry.source.size(); ++index) {
            literals += entry.source[index].literal.size();
            if (index && entry.source[index].capture && entry.source[index].literal.empty()) return;
        }
        if (literals < 10 && !entry.command && !entry.status) return;
        buckets_[prefix].push_back(std::move(entry));
        lengths_.insert(prefix.size());
    }

    std::wstring Translate(std::wstring_view text) const {
        if (text.size() > 2048) return {};
        std::wstring result;
        int candidates{};
        int budget = 10000;
        for (const std::size_t length : lengths_) {
            if (length > text.size()) continue;
            const auto bucket = buckets_.find(text.substr(0, length));
            if (bucket == buckets_.end()) continue;
            candidates += static_cast<int>(bucket->second.size());
            if (candidates > 32) return {};
            for (const auto& entry : bucket->second) {
                std::map<int, std::wstring> captures;
                std::wstring candidate;
                bool ambiguous{};
                const bool found = Match(entry, text, 0, 0, captures, budget, candidate, ambiguous);
                if (budget < 0 || ambiguous) return {};
                if (!found) continue;
                if (!result.empty() && result != candidate) return {};
                result = std::move(candidate);
            }
        }
        return result;
    }
};

}  // namespace notch_chinese::templates
