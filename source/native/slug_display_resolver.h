#pragma once

#include "display_image.h"
#include "display_signature_search.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <vector>
#include <span>

namespace notch_chinese::slug {

struct Region final {
    unsigned char* begin{};
    size_t size{};
    bool contains(const void* pointer, size_t length = 1) const noexcept {
        const auto address = reinterpret_cast<std::uintptr_t>(pointer);
        const auto base = reinterpret_cast<std::uintptr_t>(begin);
        return begin && address >= base && length <= size && address - base <= size - length;
    }
};

struct DisplayImage final {
    Region code, data;
    std::vector<Region> codeSections, tableSections;
    std::span<const Region> codeRegions() const noexcept {
        return codeSections.empty() ? std::span<const Region>(&code, 1) : std::span<const Region>(codeSections);
    }
    std::span<const Region> tableRegions() const noexcept {
        return tableSections.empty() ? std::span<const Region>(&data, 1) : std::span<const Region>(tableSections);
    }
    bool executable(const void* pointer) const noexcept {
        for (const auto& region : codeRegions()) if (region.contains(pointer)) return true;
        return false;
    }
    const unsigned char* unique(const std::vector<int>& signature) const {
        const unsigned char* result{};
        for (const auto& region : codeRegions()) {
            bool ambiguous{};
            const auto* found = NotchSignatures::unique(region.begin, region.size, signature, &ambiguous);
            if (ambiguous) return nullptr;
            if (!found) continue;
            if (result) return nullptr;
            result = found;
        }
        return result;
    }
    static bool Load(HMODULE module, DisplayImage& result, bool includeTables = true) {
        result = {};
        if (!module) return false;
        auto* base = reinterpret_cast<unsigned char*>(module);
        MEMORY_BASIC_INFORMATION memory{};
        if (!VirtualQuery(base, &memory, sizeof(memory)) || memory.AllocationBase != module ||
            memory.Type != MEM_IMAGE || memory.State != MEM_COMMIT ||
            (memory.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
        std::vector<unsigned char> header((std::min)(memory.RegionSize, size_t{65536}));
        NotchImage::Layout layout{};
        if (!ReadProcessMemory(GetCurrentProcess(), base, header.data(), header.size(), nullptr) ||
            !NotchImage::parse(header.data(), header.size(), layout) ||
            layout.size > (std::numeric_limits<std::uintptr_t>::max)() - reinterpret_cast<std::uintptr_t>(base)) return false;
        DisplayImage image;
        std::vector<Region> regions;
        for (size_t index = 0; index < layout.executableCount; ++index) {
            const auto section = layout.executable[index];
            image.codeSections.push_back({base + section.offset, section.size});
        }
        if (includeTables) {
            for (size_t index = 0; index < layout.readOnlyCount; ++index) {
                const auto section = layout.readOnly[index];
                image.tableSections.push_back({base + section.offset, section.size});
            }
            if (image.tableSections.empty()) return false;
        }
        regions = image.codeSections;
        regions.insert(regions.end(), image.tableSections.begin(), image.tableSections.end());
        for (const auto& region : regions) {
            auto cursor = reinterpret_cast<std::uintptr_t>(region.begin);
            const auto end = cursor + region.size;
            while (cursor < end) {
                if (!VirtualQuery(reinterpret_cast<void*>(cursor), &memory, sizeof(memory)) ||
                    memory.AllocationBase != module || memory.Type != MEM_IMAGE || memory.State != MEM_COMMIT ||
                    (memory.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
                const auto next = reinterpret_cast<std::uintptr_t>(memory.BaseAddress) + memory.RegionSize;
                if (next <= cursor) return false;
                cursor = next;
            }
        }
        result = image;
        return true;
    }
};

enum class DisplayMethod : size_t { draw, width, height, upload, bitmap, count };
struct DisplayBinding final {
    void** table{};
    std::array<void*, static_cast<size_t>(DisplayMethod::count)> methods{};
    std::array<size_t, static_cast<size_t>(DisplayMethod::count)> slots{};
    std::array<const void*, 3> callers{};
};

// Function signatures validate the calling contract. Relative references and
// source-line immediates are masked. Image addresses and timestamps are derived
// from the loaded PE sections, following the TouchDesigner resolver approach.
inline constexpr const char* displayMethodPatterns[]{
    "48 8B C4 48 89 58 20 55 56 57 41 54 41 55 41 56 41 57 48 8D A8 08 F2 FF FF 48 81 EC D0 0E 00 00 0F 29 70 B8 0F 29 78 A8 44 0F 29 40 98 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 85 80 0D 00 00 45 8B F9 44 89 4D 84 0F 28 FA 48 8B FA 4C 8B F1 48 8B 85 20 0E 00 00 48 89 45 10 8B 9D 38 0E 00 00 89 5D B0",
    "40 53 55 56 57 41 56 48 81 EC C0 08 00 00 0F 29 B4 24 B0 08 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 84 24 A0 08 00 00 41 8B D9 0F 28 F2 4C 8B F2 48 8B F1 8B AC 24 10 09 00 00 41 B9 ?? ?? ?? ?? 4C 8D 05 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? 48 8D 8C 24 90 00 00 00 FF 15 ?? ?? ?? ?? 90 F3 0F 11 B6 E4 09 00 00",
    "48 8B C4 53 55 56 57 41 56 48 81 EC D0 08 00 00 0F 29 70 C8 0F 29 78 B8 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 84 24 A0 08 00 00 41 8B D9 0F 28 FA 48 8B EA 48 8B F9 8B B4 24 20 09 00 00 41 B9 ?? ?? ?? ?? 4C 8D 05 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? 48 8D 8C 24 90 00 00 00 FF 15 ?? ?? ?? ?? 90",
    "48 89 5C 24 10 55 56 57 41 54 41 55 41 56 41 57 48 81 EC A0 00 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 84 24 98 00 00 00 49 8B F1 49 8B E8 89 54 24 64 48 8B D9 41 B9 ?? ?? ?? ?? 4C 8D 05 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? 48 8D 4C 24 60 FF 15 ?? ?? ?? ?? 90 45 33 C9 45 8B E9 41 8B F9 49 C7 C7 FF FF FF FF",
    "48 8B C4 48 89 58 18 55 56 57 41 56 41 57 48 81 EC 00 01 00 00 0F 29 70 C8 0F 29 78 B8 44 0F 29 40 A8 44 0F 29 48 98 4D 8B F1 4D 8B F8 48 8B F2 48 8B F9 48 8B 9C 24 60 01 00 00 41 B9 ?? ?? ?? ?? 4C 8D 05 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? 48 8D 4C 24 31 FF 15 ?? ?? ?? ?? 90 48 85 F6 0F 84 ?? ?? ?? ?? 48 8D 6F F8 48 8B 8D 88 08 00 00 48 85 C9 0F 84 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 85 C0 74 ?? 48 8B D3 48 8B C8 E8 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? 48 8B 8F 80 08 00 00 E8 ?? ?? ?? ?? 48 85 C0 74 ?? 48 8B D6 48 8B C8 E8 ?? ?? ?? ?? 4C 8D 47 50 48 8D 4F 10 48 8D 94 24 80 00 00 00 E8 ?? ?? ?? ?? F3 0F 10 00 F3 0F 11 44 24 40 F3 0F 10 48 04 F3 0F 11 4C 24 44"
};

inline bool ResolveDisplayMethods(const DisplayImage& image, DisplayBinding& result) {
    result = {};
    for (size_t index = 0; index < result.methods.size(); ++index) {
        const auto signature = NotchSignatures::pattern(displayMethodPatterns[index]);
        const auto* function = image.unique(signature);
        if (!function) return false;
        result.methods[index] = const_cast<unsigned char*>(function);
    }
    return true;
}

inline bool ResolveDisplayTable(const DisplayImage& image, DisplayBinding& binding) {
    void** found{};
    std::array<size_t, static_cast<size_t>(DisplayMethod::count)> foundSlots{};
    for (const auto& region : image.tableRegions()) {
        for (size_t offset = 0; offset + sizeof(void*) <= region.size; offset += sizeof(void*)) {
            auto** candidate = reinterpret_cast<void**>(region.begin + offset);
            if (*candidate != binding.methods[0]) continue;
            size_t start = offset;
            size_t before{};
            while (before < 256 && start >= sizeof(void*)) {
                auto** previous = reinterpret_cast<void**>(region.begin + start - sizeof(void*));
                if (!image.executable(*previous)) break;
                start -= sizeof(void*);
                ++before;
            }
            if (before == 256) return false;
            auto** first = reinterpret_cast<void**>(region.begin + start);
            std::array<size_t, static_cast<size_t>(DisplayMethod::count)> slots{};
            std::array<unsigned, static_cast<size_t>(DisplayMethod::count)> counts{};
            size_t length{};
            while (length < 256 && (length + 1) * sizeof(void*) <= region.size - start && image.executable(first[length])) {
                for (size_t role = 0; role < binding.methods.size(); ++role) {
                    if (first[length] == binding.methods[role]) {
                        slots[role] = length;
                        ++counts[role];
                    }
                }
                ++length;
            }
            if (length == 256 || std::any_of(counts.begin(), counts.end(), [](unsigned count) { return count != 1; })) continue;
            if (found) return false;
            found = first;
            foundSlots = slots;
        }
    }
    if (!found) return false;
    binding.table = found;
    binding.slots = foundSlots;
    return true;
}

inline constexpr const char* displayCallerPatterns[]{
        "48 8B 07 48 8B CF FF 90 30 02 00 00 44 8B CE 0F 28 D6 48 8B D5 48 8B 08 4C 8B 41 ?? 8B 8C 24 A0 00 00 00 89 4C 24 38 48 8D 4C 24 40 44 89 74 24 30 89 5C 24 28 48 89 4C 24 20 48 8B C8 41 FF D0",
        "48 8B 0B 48 8B 91 30 02 00 00 48 8B CB FF D2 44 8B CF 0F 28 D6 48 8B D6 48 8B 08 4C 8B 81 ?? ?? ?? ?? 8B 4C 24 70 89 4C 24 20 48 8B C8 41 FF D0"
};

inline bool ResolveDisplayCallers(const DisplayImage& image, DisplayBinding& binding) {
    for (size_t role = 0; role < binding.callers.size(); ++role) {
        auto signature = NotchSignatures::pattern(displayCallerPatterns[role == 0 ? 0 : 1]);
        if (binding.slots[role] > 255) return false;
        const size_t displacement = binding.slots[role] * sizeof(void*);
        if (!role && displacement > 127) return false;
        // Scope the unique search to the independently resolved interface
        // method. Similar wrappers invoking another slot are separate callers.
        auto operand = std::find(signature.begin(), signature.end(), -1);
        const size_t width = role ? sizeof(std::uint32_t) : 1;
        for (size_t index = 0; index < width; ++index) {
            if (operand == signature.end() || *operand != -1) return false;
            *operand++ = static_cast<int>((displacement >> (index * 8)) & 255);
        }
        const auto* call = image.unique(signature);
        if (!call) return false;
        binding.callers[role] = call + signature.size();
    }
    return true;
}

inline DisplayBinding displayBinding;

} // namespace notch_chinese::slug
