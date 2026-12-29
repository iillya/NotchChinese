#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace notch_chinese::matching {

inline bool Space(wchar_t value) {
    return (value >= 9 && value <= 13) || value == 32 || value == 0x85 || value == 0xA0 ||
        value == 0x1680 || (value >= 0x2000 && value <= 0x200A) || value == 0x2028 ||
        value == 0x2029 || value == 0x202F || value == 0x205F || value == 0x3000;
}

inline std::wstring Normalize(std::wstring_view source) {
    std::wstring result;
    bool pending{};
    for (wchar_t value : source) {
        if ((value >= 0xFF10 && value <= 0xFF19) || (value >= 0xFF21 && value <= 0xFF3A) ||
            (value >= 0xFF41 && value <= 0xFF5A)) value -= 0xFEE0;
        if (Space(value)) {
            pending = !result.empty();
            continue;
        }
        if (pending) result.push_back(L' ');
        pending = false;
        if (value >= L'A' && value <= L'Z') value += L'a' - L'A';
        result.push_back(value);
    }
    return result;
}

inline std::wstring NameKey(std::wstring_view text) {
    if (text.size() > 64) return {};
    std::wstring key;
    for (const wchar_t value : text) {
        if (value >= L'a' && value <= L'z') key.push_back(value);
        else if (value != L' ' && value != L'_' && value != L'-') return {};
    }
    return key.size() >= 3 ? key : std::wstring{};
}

inline bool Eligible(std::wstring_view text) {
    if (text.size() <= 5 || text.size() > 192) return false;
    int letters{};
    for (const wchar_t value : text) {
        if (value >= L'a' && value <= L'z') ++letters;
        else if (!(value >= L'0' && value <= L'9') && value != L' ' && value != L'_' && value != L'-')
            return false;
    }
    return letters > 5;
}

inline std::wstring Signature(std::wstring_view text) {
    static const std::vector<std::wstring_view> critical{
        L"enable", L"enabled", L"disable", L"disabled", L"on", L"off", L"not", L"no",
        L"with", L"without", L"true", L"false", L"input", L"output", L"minimum",
        L"maximum", L"min", L"max", L"left", L"right", L"up", L"down", L"before",
        L"after", L"include", L"exclude", L"add", L"remove", L"upper", L"lower",
        L"high", L"low", L"front", L"back", L"forward", L"backward", L"show", L"hide",
        L"more", L"less", L"increase", L"decrease", L"positive", L"negative"};
    std::wstring result;
    std::size_t start{};
    for (std::size_t end = 0; end <= text.size(); ++end) {
        if (end != text.size() && text[end] != L' ' && text[end] != L'_' && text[end] != L'-') continue;
        const auto word = text.substr(start, end - start);
        if (std::find(critical.begin(), critical.end(), word) != critical.end()) {
            result.append(word);
            result.push_back(L'|');
        }
        start = end + 1;
    }
    bool inNumber{};
    for (std::size_t index = 0; index < text.size(); ++index) {
        const wchar_t value = text[index];
        if (value >= L'0' && value <= L'9') {
            if (!inNumber) {
                result.push_back(L'#');
                if (index && text[index - 1] == L'-') result.push_back(L'-');
            }
            result.push_back(value);
            inNumber = true;
        } else {
            inNumber = false;
        }
    }
    return result;
}

inline std::vector<unsigned> Grams(std::wstring_view text) {
    std::vector<unsigned> result;
    for (std::size_t index = 2; index < text.size(); ++index)
        result.push_back((unsigned(text[index - 2]) << 16) |
                         (unsigned(text[index - 1]) << 8) | unsigned(text[index]));
    std::sort(result.begin(), result.end());
    result.erase(std::unique(result.begin(), result.end()), result.end());
    return result;
}

struct Result final { bool decided{}; std::wstring translation; };

inline bool TechnicalIdentifier(std::wstring_view text) {
    static constexpr std::wstring_view identifiers[]{
        L"GPU", L"CPU", L"RGB", L"RGBA", L"HSV", L"XYZ", L"UV", L"NDI", L"MIDI",
        L"OSC", L"ASIO", L"TCP", L"UDP", L"JSON", L"XML", L"FBX", L"USD"};
    return std::find(std::begin(identifiers), std::end(identifiers), text) != std::end(identifiers);
}

class Catalog final {
    struct Entry final { std::wstring text, translation, guard; };
    std::map<std::wstring, std::wstring, std::less<>> normalized_;
    std::map<std::wstring, std::wstring, std::less<>> names_;
    std::map<unsigned, std::vector<int>> postings_;
    std::vector<Entry> entries_;

    static void Insert(std::map<std::wstring, std::wstring, std::less<>>& values,
                       const std::wstring& key, const std::wstring& value) {
        if (key.empty()) return;
        const auto entry = values.emplace(key, value);
        if (!entry.second && entry.first->second != value) entry.first->second.clear();
    }

public:
    void Add(const std::wstring& source, const std::wstring& target) {
        if (source.empty() || target.empty() || source.find(L'%') != source.npos) return;
        const auto key = Normalize(source);
        Insert(normalized_, key, target);
        Insert(names_, NameKey(key), target);
    }

    void Finalize() {
        postings_.clear();
        entries_.clear();
        for (const auto& pair : normalized_) {
            if (!Eligible(pair.first) || pair.second.empty()) continue;
            const int id = static_cast<int>(entries_.size());
            entries_.push_back({pair.first, pair.second, Signature(pair.first)});
            for (const unsigned gram : Grams(pair.first)) postings_[gram].push_back(id);
        }
    }

    Result Equivalent(std::wstring_view source) const {
        if (TechnicalIdentifier(source)) return {true, std::wstring(source)};
        const auto key = Normalize(source);
        auto item = normalized_.find(key);
        if (item != normalized_.end()) return {true, item->second};
        item = names_.find(NameKey(key));
        return item == names_.end() ? Result{} : Result{true, item->second};
    }

    std::wstring Fuzzy(std::wstring_view source) const {
        if (TechnicalIdentifier(source)) return {};
        const auto key = Normalize(source);
        if (!Eligible(key)) return {};
        constexpr int threshold = 90;
        constexpr int margin = 5;
        constexpr int floor = threshold - margin;
        const auto guard = Signature(key);
        const auto queryGrams = Grams(key);
        std::vector<unsigned> hits(entries_.size());
        std::vector<int> ids;
        std::size_t visited{};
        const int queryLength = static_cast<int>(key.size());
        for (const unsigned gram : queryGrams) {
            const auto posting = postings_.find(gram);
            if (posting == postings_.end()) continue;
            visited += posting->second.size();
            if (visited > 200000) return {};
            for (const int id : posting->second) {
                const int candidateLength = static_cast<int>(entries_[static_cast<std::size_t>(id)].text.size());
                if (std::abs(queryLength - candidateLength) <=
                        (100 - floor) * std::max(queryLength, candidateLength) / 100 &&
                    hits[static_cast<std::size_t>(id)]++ == 0) ids.push_back(id);
            }
        }
        std::sort(ids.begin(), ids.end());
        std::vector<int> candidates;
        for (const int id : ids) {
            const int maximum = std::max(queryLength,
                static_cast<int>(entries_[static_cast<std::size_t>(id)].text.size()));
            const int limit = (100 - floor) * maximum / 100;
            const int required = std::max(1, static_cast<int>(queryGrams.size()) - 3 * limit);
            if (hits[static_cast<std::size_t>(id)] >= static_cast<unsigned>(required)) candidates.push_back(id);
        }
        if (candidates.size() > 8192) return {};
        double best = -1.0;
        double second = -1.0;
        std::wstring winner;
        int cells{};
        for (const int id : candidates) {
            const auto& entry = entries_[static_cast<std::size_t>(id)];
            const std::size_t candidateIndex = entry.text.size();
            if (!candidateIndex || candidateIndex >= 193) continue;
            const int candidateLength = static_cast<int>(candidateIndex);
            const int maximum = std::max(queryLength, candidateLength);
            const int limit = (100 - floor) * maximum / 100;
            if (std::abs(queryLength - candidateLength) > limit || entry.guard != guard) continue;
            std::array<int, 193> previous{}, current{};
            for (int index = 0; index <= candidateLength; ++index) previous[index] = index;
            bool rejected{};
            for (int left = 1; left <= queryLength; ++left) {
                current.fill(limit + 1);
                current[0] = left;
                int minimum = limit + 1;
                for (int right = std::max(1, left - limit);
                     right <= std::min(candidateLength, left + limit); ++right) {
                    if (++cells > 1000000) return {};
                    current[right] = std::min({previous[right] + 1, current[right - 1] + 1,
                        previous[right - 1] + (key[left - 1] == entry.text[right - 1] ? 0 : 1)});
                    minimum = std::min(minimum, current[right]);
                }
                previous.swap(current);
                if (minimum > limit) { rejected = true; break; }
            }
            if (rejected || previous.at(candidateIndex) > limit) continue;
            const int distance = previous.at(candidateIndex);
            const double score = 100.0 * (maximum - distance) / maximum;
            if (score > best) {
                if (entry.translation != winner) second = best;
                best = score;
                winner = entry.translation;
            } else if (entry.translation != winner) {
                second = std::max(second, score);
            }
        }
        return best > threshold && (second < 0 || best - second >= margin) ? winner : std::wstring{};
    }
};

}  // namespace notch_chinese::matching
