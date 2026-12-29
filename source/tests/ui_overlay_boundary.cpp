#include "../native/ui_package_overlay.h"
#include "../native/ui_package_format.h"
#include "../native/ui_file_bridge.h"

#include <windows.h>

#include <cassert>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>
#include <array>
#include <thread>

namespace Demolition::UI {

extern __declspec(dllimport) const unsigned char MenuUiPakFileData[];
extern __declspec(dllimport) const unsigned int MenuUiPakFileSize;

}  // namespace Demolition::UI

namespace {
const void* copiedData{};
size_t copiedSize{};
unsigned copies{}, commands{};
struct BufferResult {
    std::vector<unsigned char>* bytes;
    BufferResult(const void* data, size_t size) : bytes(new std::vector<unsigned char>(
        static_cast<const unsigned char*>(data), static_cast<const unsigned char*>(data) + size)) {}
    BufferResult(const BufferResult&) = delete;
    ~BufferResult() { delete bytes; }
};
__declspec(noinline) BufferResult CopyBuffer(const void* data, size_t size) {
    assert(GetLastError() == 1234);
    copiedData = data; copiedSize = size; ++copies;
    return BufferResult(data, size);
}
int DisplayCommand(unsigned command, unsigned key) {
    assert(command == 0 && key == 0);
    ++commands;
    SetLastError(5678);
    return 230;
}

void Append32(std::vector<unsigned char>& value, std::uint32_t item) {
    for (unsigned shift = 0; shift < 32; shift += 8) value.push_back(static_cast<unsigned char>(item >> shift));
}

void Append64(std::vector<unsigned char>& value, std::uint64_t item) {
    for (unsigned shift = 0; shift < 64; shift += 8) value.push_back(static_cast<unsigned char>(item >> shift));
}

std::vector<unsigned char> Package() {
    std::vector<unsigned char> value;
    Append32(value, 1);
    Append32(value, 2);
    unsigned offset = 0;
    for (const std::string name : {"index.html", "notch-chinese-display.js"}) {
        const auto start = value.size();
        value.insert(value.end(), name.begin(), name.end());
        value.resize(start + 2048, 0);
        Append64(value, offset);
        Append64(value, 4);
        offset += 4;
    }
    value.insert(value.end(), {'T', 'E', 'S', 'T', 'C', 'O', 'D', 'E'});
    return value;
}

void Write(const std::filesystem::path& path, const std::vector<unsigned char>& value) {
    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char*>(value.data()), static_cast<std::streamsize>(value.size()));
    assert(file.good());
}

}  // namespace

int wmain() {
    assert(Demolition::UI::MenuUiPakFileSize == 2072);
    assert(Demolition::UI::MenuUiPakFileData[0] == 1);
    const unsigned char* originalData = Demolition::UI::MenuUiPakFileData;
    const unsigned int* originalSize = &Demolition::UI::MenuUiPakFileSize;
    const auto root = std::filesystem::temp_directory_path() /
        (L"NotchChineseUiOverlayTest-" + std::to_wstring(GetCurrentProcessId()));
    std::filesystem::create_directories(root);
    const auto package = root / L"menu.uipak";
    Write(package, {1, 0, 0, 0});
    std::wstring error;
    assert(!notch_chinese::InstallUiPackageOverlays(root, error));
    assert(!error.empty());
    assert(Demolition::UI::MenuUiPakFileData == originalData);
    assert(&Demolition::UI::MenuUiPakFileSize == originalSize);
    assert(originalData[0] == 1 && *originalSize == 2072);

    auto valid = Package();
    Write(package, valid);
    assert(!notch_chinese::InstallUiPackageOverlays(root, error));
    valid[0] = 2;
    Write(package, valid);
    error.clear();
    std::array<std::thread, 8> installers;
    std::array<bool, 8> installed{};
    for (size_t index = 0; index < installers.size(); ++index) {
        installers[index] = std::thread([&, index] {
            std::wstring threadError;
            installed[index] = notch_chinese::InstallUiPackageOverlays(root, threadError);
            assert(threadError.empty());
        });
    }
    for (auto& installer : installers) installer.join();
    for (const bool success : installed) assert(success);
    assert(error.empty());
    assert(notch_chinese::UiPackageOverlayCount() == 1);
    assert(Demolition::UI::MenuUiPakFileData != originalData);
    assert(&Demolition::UI::MenuUiPakFileSize != originalSize);
    assert(Demolition::UI::MenuUiPakFileSize > valid.size());
    assert(Demolition::UI::MenuUiPakFileData[0] == 1);
    std::vector<notch_chinese::ui_package::Entry> entries;
    assert(notch_chinese::ui_package::Parse({Demolition::UI::MenuUiPakFileData,
        Demolition::UI::MenuUiPakFileSize}, entries, error));
    std::vector<unsigned char> stateToken, updateToken;
    for (const auto& entry : entries) {
        if (entry.name == "index.html") assert(std::string(entry.data.begin(), entry.data.end()) == "TEST");
        if (entry.name == "notch-chinese-display.js") assert(std::string(entry.data.begin(), entry.data.end()) == "CODE");
        if (entry.name == "notch-chinese-display-state.txt") stateToken.assign(entry.data.begin(), entry.data.end());
        if (entry.name == "notch-chinese-display-updated.txt") updateToken.assign(entry.data.begin(), entry.data.end());
    }
    assert(stateToken.size() == 40);
    unsigned command{}, key{};
    assert(notch_chinese::UiDisplayCommand(stateToken.data(), stateToken.size(), command, key));
    assert(command == 0 && key == 0);
    assert(notch_chinese::UiDisplayCommand(updateToken.data(), updateToken.size(), command, key));
    assert(command == 6 && key == 0);
    notch_chinese::ui_file::displayCommand = DisplayCommand;
    notch_chinese::ui_file::originalCopy = reinterpret_cast<notch_chinese::ui_file::CopyBuffer>(
        reinterpret_cast<void*>(&CopyBuffer));
    alignas(BufferResult) unsigned char storage[sizeof(BufferResult)];
    SetLastError(1234);
    assert(notch_chinese::ui_file::CopyHook(storage, stateToken.data(), stateToken.size()) == storage);
    auto* result = reinterpret_cast<BufferResult*>(storage);
    assert(std::string(result->bytes->begin(), result->bytes->end()) == "0230");
    assert(copiedSize == 4 && commands == 1 && copies == 1);
    result->~BufferResult();
    stateToken[16] ^= 1;
    assert(!notch_chinese::UiDisplayCommand(stateToken.data(), stateToken.size(), command, key));
    SetLastError(1234);
    assert(notch_chinese::ui_file::CopyHook(storage, stateToken.data(), stateToken.size()) == storage);
    result = reinterpret_cast<BufferResult*>(storage);
    assert(*result->bytes == stateToken && copiedData == stateToken.data() && commands == 1 && copies == 2);
    result->~BufferResult();
    assert(originalData[0] == 1 && *originalSize == 2072);
    std::filesystem::remove_all(root);
    std::cout << "PASS: UI package DATA-IAT replacement, validation and source preservation\n";
    return 0;
}

