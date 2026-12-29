#include "../native/display_cache.h"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    notch_chinese::DisplayCache<3> cache;
    std::wstring borrowed = L"first";
    cache.Put(borrowed, L"translated");
    borrowed.assign(1000, L'x');
    assert(cache.Find(L"first") && *cache.Find(L"first") == L"translated");
    cache.Put(L"empty", L"");
    cache.Put(L"third", L"3");
    assert(cache.Find(L"empty") && cache.Find(L"empty")->empty());
    assert(cache.Find(L"first"));
    cache.Put(L"fourth", L"4");
    assert(!cache.Find(L"third") && cache.Find(L"first") && cache.Find(L"empty"));
    assert(cache.Size() == 3);
    cache.Put(L"first", L"updated");
    assert(*cache.Find(L"first") == L"updated" && cache.Size() == 3);
    for (int index = 0; index < 10000; ++index) {
        assert(cache.Find(L"first") && *cache.Find(L"first") == L"updated");
        cache.Put(L"new-" + std::to_wstring(index), L"");
        assert(cache.Size() == 3);
    }
    cache.Clear();
    assert(cache.Size() == 0 && !cache.Find(L"first"));
    std::cout << "PASS: bounded LRU display cache ownership, recency and negative results\n";
    return 0;
}
