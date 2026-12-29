#include "../native/translation_dictionary.h"
#include <windows.h>
#include <psapi.h>
#include <cassert>
#include <chrono>
#include <iomanip>
#include <iostream>

using Clock = std::chrono::steady_clock;
double Milliseconds(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}
SIZE_T PrivateBytes() {
    PROCESS_MEMORY_COUNTERS_EX memory{};
    assert(GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory), sizeof(memory)));
    return memory.PrivateUsage;
}
int wmain(int argc, wchar_t** argv) {
    assert(argc == 2);
    notch_chinese::TranslationDictionary dictionary;
    std::wstring error, target;
    const auto started = Clock::now();
    assert(dictionary.Load(argv[1], error));
    const double load = Milliseconds(started);
    const auto repeat = [&](std::wstring_view source) {
        assert(dictionary.Resolve(source, target));
        const auto begin = Clock::now();
        for (int i = 0; i < 100000; ++i) assert(dictionary.Resolve(source, target));
        return Milliseconds(begin) * 1000.0 / 100000;
    };
    const double exact = repeat(L"Position X"), normalized = repeat(L"POSITION X");
    const double dynamic = repeat(L"GPU: 1.4 ms");
    const auto fuzzyStarted = Clock::now();
    for (int i = 0; i < 2000; ++i) dictionary.Resolve(L"Unmapped Caption " + std::to_wstring(i), target);
    const double coldMiss = Milliseconds(fuzzyStarted) * 1000.0 / 2000;
    for (int i = 0; i < 15000; ++i) dictionary.Resolve(L"counter:" + std::to_wstring(i), target);
    const SIZE_T before = PrivateBytes();
    for (int i = 15000; i < 30000; ++i) dictionary.Resolve(L"counter:" + std::to_wstring(i), target);
    const SIZE_T after = PrivateBytes();
    const SIZE_T growth = after > before ? after - before : 0;
    assert(growth < 8u * 1024u * 1024u);
    std::cout << std::fixed << std::setprecision(3)
              << "{\"dictionaryLoadMs\":" << load << ",\"hotExactUs\":" << exact
              << ",\"hotNormalizedUs\":" << normalized << ",\"hotTemplateUs\":" << dynamic
              << ",\"coldMissUs\":" << coldMiss << ",\"cacheChurnGrowthBytes\":" << growth << "}\n";
}
