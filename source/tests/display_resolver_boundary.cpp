#include "../native/slug_display_resolver.h"
#include <cassert>
#include <iostream>

using namespace notch_chinese::slug;

namespace {
void CopyPattern(unsigned char* destination, const char* definition) {
    const auto pattern = NotchSignatures::pattern(definition);
    for (size_t index = 0; index < pattern.size(); ++index)
        destination[index] = pattern[index] < 0 ? 0x44 : static_cast<unsigned char>(pattern[index]);
}

void CheckRelocated(unsigned shift) {
    std::array<unsigned char, 4096> rendererCode{}, builderCode{};
    std::array<void*, 128> data{};
    DisplayImage renderer{{rendererCode.data(), rendererCode.size()},
                          {reinterpret_cast<unsigned char*>(data.data()), sizeof(data)}};
    DisplayImage builder{{builderCode.data(), builderCode.size()}, {}};
    DisplayBinding binding;
    for (size_t role = 0; role < binding.methods.size(); ++role)
        CopyPattern(rendererCode.data() + 128 + shift + role * 256, displayMethodPatterns[role]);
    assert(ResolveDisplayMethods(renderer, binding));
    const auto methods = binding.methods;
    const size_t start = 3 + shift % 11;
    const std::array<size_t, 5> slots{1 + shift % 3, 4 + shift % 3, 7 + shift % 3, 10 + shift % 3, 13 + shift % 3};
    for (size_t index = 0; index < 20; ++index) data[start + index] = rendererCode.data() + 7;
    for (size_t role = 0; role < methods.size(); ++role) data[start + slots[role]] = methods[role];
    assert(ResolveDisplayTable(renderer, binding));
    assert(binding.table == data.data() + start && binding.slots == slots);
    for (size_t role = 0; role < binding.callers.size(); ++role) {
        auto* call = builderCode.data() + 64 + shift + role * 256;
        CopyPattern(call, displayCallerPatterns[role == 0 ? 0 : 1]);
        const auto pattern = NotchSignatures::pattern(displayCallerPatterns[role == 0 ? 0 : 1]);
        const auto operand = std::find(pattern.begin(), pattern.end(), -1) - pattern.begin();
        const auto displacement = static_cast<std::uint32_t>(slots[role] * sizeof(void*));
        if (role) std::memcpy(call + operand, &displacement, sizeof(displacement));
        else call[operand] = static_cast<unsigned char>(displacement);
    }
    assert(ResolveDisplayCallers(builder, binding));
    for (size_t role = 0; role < binding.callers.size(); ++role)
        assert(binding.callers[role] == builderCode.data() + 64 + shift + role * 256 +
               NotchSignatures::pattern(displayCallerPatterns[role == 0 ? 0 : 1]).size());

    // Duplicate signatures in a second executable section remain ambiguous.
    renderer.codeSections = {{rendererCode.data(), 2048}, {rendererCode.data() + 2048, 2048}};
    assert(ResolveDisplayMethods(renderer, binding));
    CopyPattern(rendererCode.data() + 2048, displayMethodPatterns[0]);
    assert(!ResolveDisplayMethods(renderer, binding));
    std::fill_n(rendererCode.data() + 2048, 128, static_cast<unsigned char>(0));
    assert(ResolveDisplayMethods(renderer, binding));
    assert(ResolveDisplayTable(renderer, binding));

    const auto bitmapPattern = NotchSignatures::pattern(displayMethodPatterns[4]);
    assert(bitmapPattern.size() > 128);
    const auto* bitmap = static_cast<const unsigned char*>(methods[4]);
    std::copy_n(bitmap, 96, rendererCode.data() + 3000);
    assert(ResolveDisplayMethods(renderer, binding));
    std::copy_n(bitmap, bitmapPattern.size(), rendererCode.data() + 3000);
    assert(!ResolveDisplayMethods(renderer, binding));
    std::fill_n(rendererCode.data() + 3000, 256, static_cast<unsigned char>(0));
    assert(ResolveDisplayMethods(renderer, binding));
    assert(ResolveDisplayTable(renderer, binding));

    data[start + slots[4]] = rendererCode.data() + 7;
    assert(!ResolveDisplayTable(renderer, binding));
    data[start + slots[4]] = methods[4];
    std::copy_n(data.data() + start, 20, data.data() + 64);
    assert(!ResolveDisplayTable(renderer, binding));
    std::fill_n(data.data() + 64, 20, nullptr);
    assert(ResolveDisplayTable(renderer, binding));

    auto* draw = builderCode.data() + 64 + shift;
    const auto drawPattern = NotchSignatures::pattern(displayCallerPatterns[0]);
    const auto operand = std::find(drawPattern.begin(), drawPattern.end(), -1) - drawPattern.begin();
    ++draw[operand];
    assert(!ResolveDisplayCallers(builder, binding));
    --draw[operand];
    std::copy_n(draw, drawPattern.size(), builderCode.data() + 2048);
    ++builderCode[2048 + operand];
    assert(ResolveDisplayCallers(builder, binding));
    --builderCode[2048 + operand];
    assert(!ResolveDisplayCallers(builder, binding));

    CopyPattern(rendererCode.data() + 2048, displayMethodPatterns[0]);
    assert(!ResolveDisplayMethods(renderer, binding));
    rendererCode[2048] ^= 1;
    rendererCode[128 + shift] ^= 1;
    assert(!ResolveDisplayMethods(renderer, binding));
}

void CheckImageHeaders() {
    alignas(16) std::array<unsigned char, 1024> bytes{};
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(bytes.data());
    dos->e_magic = IMAGE_DOS_SIGNATURE;
    dos->e_lfanew = 128;
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(bytes.data() + dos->e_lfanew);
    nt->Signature = IMAGE_NT_SIGNATURE;
    nt->FileHeader.Machine = IMAGE_FILE_MACHINE_AMD64;
    nt->FileHeader.NumberOfSections = 3;
    nt->FileHeader.SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER64);
    nt->OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
    nt->OptionalHeader.SizeOfHeaders = static_cast<DWORD>(bytes.size());
    nt->OptionalHeader.SizeOfImage = 0x8000;
    nt->OptionalHeader.NumberOfRvaAndSizes = IMAGE_NUMBEROF_DIRECTORY_ENTRIES;
    auto* sections = IMAGE_FIRST_SECTION(nt);
    const char* names[]{".text", ".data", ".rdata"};
    for (size_t index = 0; index < 3; ++index) {
        std::memcpy(sections[index].Name, names[index], std::strlen(names[index]));
        sections[index].VirtualAddress = 0x1000 + static_cast<DWORD>(index) * 0x2000;
        sections[index].Misc.VirtualSize = 0x1000;
        sections[index].Characteristics = IMAGE_SCN_MEM_READ;
    }
    sections[0].Characteristics |= IMAGE_SCN_MEM_EXECUTE;
    NotchImage::Layout layout;
    assert(NotchImage::parse(bytes.data(), bytes.size(), layout));
    nt->FileHeader.TimeDateStamp = 0x12345678;
    assert(NotchImage::parse(bytes.data(), bytes.size(), layout));
    nt->OptionalHeader.SizeOfImage = 0x9000;
    assert(NotchImage::parse(bytes.data(), bytes.size(), layout));
    for (auto& section : std::span(sections, 3)) std::memcpy(section.Name, "custom00", 8);
    assert(NotchImage::parse(bytes.data(), bytes.size(), layout) && layout.executableCount == 1);
    sections[1].VirtualAddress = sections[0].VirtualAddress;
    assert(!NotchImage::parse(bytes.data(), bytes.size(), layout));
    sections[1].VirtualAddress = 0x3000;
    nt->FileHeader.Machine = IMAGE_FILE_MACHINE_I386;
    assert(!NotchImage::parse(bytes.data(), bytes.size(), layout));
    assert(!NotchImage::parse(bytes.data(), 32, layout));
}
}

int main() {
    for (unsigned shift : {0u, 37u, 173u}) CheckRelocated(shift);
    CheckImageHeaders();
    std::cout << "PASS: relocated display methods/tables/callers, changed timestamps, ambiguity, missing roles, wrong slots and malformed PE boundaries\n";
}
