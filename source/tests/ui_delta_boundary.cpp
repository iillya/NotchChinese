#include "../native/ui_package_format.h"
#include <filesystem>
#include <fstream>
#include <chrono>
#include <cassert>
#include <iostream>
#include <map>

using Files = std::map<std::string, std::vector<unsigned char>>;
Files Unpack(const std::vector<unsigned char>& bytes) {
    Files files;
    const auto count = notch_chinese::ui_package::Read<std::uint32_t>(bytes.data() + 4);
    const std::size_t table = 8 + count * 2064ull;
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto* record = bytes.data() + 8 + i * 2064ull;
        const auto offset = notch_chinese::ui_package::Read<std::uint64_t>(record + 2048);
        const auto size = notch_chinese::ui_package::Read<std::uint64_t>(record + 2056);
        files.emplace(reinterpret_cast<const char*>(record), std::vector<unsigned char>(
            bytes.begin() + static_cast<std::ptrdiff_t>(table + offset),
            bytes.begin() + static_cast<std::ptrdiff_t>(table + offset + size)));
    }
    return files;
}
std::vector<unsigned char> Pack(const Files& files) {
    std::vector<unsigned char> bytes(8 + files.size() * 2064, 0);
    const std::uint32_t version = 1, count = static_cast<std::uint32_t>(files.size());
    memcpy(bytes.data(), &version, 4); memcpy(bytes.data() + 4, &count, 4);
    std::size_t index = 0; std::uint64_t offset = 0;
    for (const auto& entry : files) {
        auto* record = bytes.data() + 8 + index++ * 2064;
        const std::uint64_t size = entry.second.size();
        memcpy(record, entry.first.c_str(), entry.first.size());
        memcpy(record + 2048, &offset, 8); memcpy(record + 2056, &size, 8);
        bytes.insert(bytes.end(), entry.second.begin(), entry.second.end()); offset += size;
    }
    return bytes;
}
void Check(const std::vector<unsigned char>& base, const std::vector<unsigned char>& patch) {
    const auto saved = base;
    std::wstring error; std::vector<unsigned char> result;
    assert(notch_chinese::ui_package::Merge(base, patch, result, error));
    auto expected = Unpack(base);
    for (const auto& entry : Unpack(patch)) expected[entry.first] = entry.second;
    assert(Unpack(result) == expected && base == saved);
}
int wmain(int argc, wchar_t** argv) {
    const auto base = Pack({{"index.html", {'o','l','d'}}, {"main.js", {1,2,3}}, {"font.woff", {4,5}}});
    const auto patch = Pack({{"index.html", {'n','e','w'}}, {"notch-chinese-display.js", {6,7}}});
    Check(base, patch);
    std::wstring error; std::vector<unsigned char> output;
    assert(!notch_chinese::ui_package::Merge(base, Pack({{"main.js", {9}}}), output, error));
    assert(!notch_chinese::ui_package::Merge(std::vector<unsigned char>{1,2}, patch, output, error));
    assert(!notch_chinese::ui_package::Merge(base, Pack({{"index.html", {9}}}), output, error));
    assert(!notch_chinese::ui_package::Merge(base, Pack({{"index.html", {}}, {"notch-chinese-display.js", {9}}}), output, error));
    auto duplicate = patch;
    std::memcpy(duplicate.data() + 8 + 2064, "index.html", 11);
    std::memset(duplicate.data() + 8 + 2064 + 11, 0, 2048 - 11);
    assert(!notch_chinese::ui_package::Merge(base, duplicate, output, error));
    assert(!notch_chinese::ui_package::SafeName("/index.html"));
    assert(!notch_chinese::ui_package::SafeName("a/../index.html"));
    assert(!notch_chinese::ui_package::SafeName("a/./index.html"));
    assert(!notch_chinese::ui_package::SafeName("a//index.html"));
    assert(!notch_chinese::ui_package::Merge(Pack({{"main.js", {1}}}), patch, output, error));
    unsigned checked = 0;
    if (argc == 3) {
        const auto started = std::chrono::steady_clock::now();
        std::size_t totalBytes = 0;
        const auto load = [](const std::filesystem::path& path) {
            std::ifstream file(path, std::ios::binary);
            assert(file.good());
            return std::vector<unsigned char>(std::istreambuf_iterator<char>(file), {});
        };
        for (const auto& file : std::filesystem::directory_iterator(argv[2])) {
            if (file.path().extension() != L".uipak") continue;
            const auto original = load(std::filesystem::path(argv[1]) / file.path().filename());
            auto delta = load(file.path());
            assert(delta.size() >= 8 && delta[0] == 2);
            delta[0] = 1;
            assert(Unpack(delta).size() == 2);
            Check(original, delta); ++checked; totalBytes += original.size();
        }
        const auto elapsed = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
        std::cout << "Real asset verification bytes=" << totalBytes << " elapsed_ms=" << elapsed << '\n';
        assert(checked == 34);
    }
    std::cout << "PASS: display deltas preserve every original asset, reject non-display changes; real packages=" << checked << '\n';
    return 0;
}
