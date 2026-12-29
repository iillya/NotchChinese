#pragma once

#include <list>
#include <map>
#include <string>
#include <string_view>

namespace notch_chinese {

// One cache per display thread and dictionary generation. Empty results are
// cached too. Evict only the least recently used item so a transient stream of
// labels cannot flush the entire visible UI working set.
template<std::size_t Capacity = 4096>
class DisplayCache final {
    static_assert(Capacity > 0, "cache requires a positive capacity");
    using Entries = std::list<std::pair<std::wstring, std::wstring>>;
    Entries entries_;
    std::map<std::wstring_view, typename Entries::iterator, std::less<>> index_;

public:
    DisplayCache() = default;
    DisplayCache(const DisplayCache&) = delete;
    DisplayCache& operator=(const DisplayCache&) = delete;

    const std::wstring* Find(std::wstring_view key) {
        const auto found = index_.find(key);
        if (found == index_.end()) return nullptr;
        entries_.splice(entries_.begin(), entries_, found->second);
        return &found->second->second;
    }

    void Put(std::wstring_view key, const std::wstring& value) {
        const auto found = index_.find(key);
        if (found != index_.end()) {
            found->second->second = value;
            entries_.splice(entries_.begin(), entries_, found->second);
            return;
        }
        entries_.emplace_front(std::wstring(key), value);
        try {
            index_.emplace(entries_.front().first, entries_.begin());
        } catch (...) {
            entries_.pop_front();
            throw;
        }
        if (entries_.size() > Capacity) {
            index_.erase(std::wstring_view(entries_.back().first));
            entries_.pop_back();
        }
    }

    void Clear() {
        index_.clear();
        entries_.clear();
    }

    std::size_t Size() const noexcept { return entries_.size(); }
};

}  // namespace notch_chinese
