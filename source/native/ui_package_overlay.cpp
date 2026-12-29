#include "ui_package_overlay.h"
#include "ui_package_format.h"
#include "import_slots.h"
#include "hotkey_keys.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <memory>
#include <mutex>
#include <array>
#include <random>
#include <vector>

namespace notch_chinese {
namespace {

constexpr auto kMaximumPackageBytes = ui_package::maximumBytes;

struct KnownPackage final {
    const wchar_t* file;
    const char* dataImport;
    const char* sizeImport;
};

constexpr KnownPackage knownPackages[] = {
    {L"centerbar.uipak", "?CenterbarUiPakFileData@UI@Demolition@@3QBEB",
     "?CenterbarUiPakFileSize@UI@Demolition@@3IB"},
    {L"curve-editor.uipak", "?CurveEditorUiPakFileData@UI@Demolition@@3QBEB",
     "?CurveEditorUiPakFileSize@UI@Demolition@@3IB"},
    {L"exposed-property.uipak", "?ExposedPropertyUiPakFileData@UI@Demolition@@3QBEB",
     "?ExposedPropertyUiPakFileSize@UI@Demolition@@3IB"},
    {L"floating-search.uipak", "?FloatingSearchUiPakFileData@UI@Demolition@@3QBEB",
     "?FloatingSearchUiPakFileSize@UI@Demolition@@3IB"},
    {L"infobox.uipak", "?InfoboxUiPakFileData@UI@Demolition@@3QBEB",
     "?InfoboxUiPakFileSize@UI@Demolition@@3IB"},
    {L"inspector-bottombar.uipak", "?InspectorBottombarUiPakFileData@UI@Demolition@@3QBEB",
     "?InspectorBottombarUiPakFileSize@UI@Demolition@@3IB"},
    {L"inspector-centerbar.uipak", "?InspectorCenterbarUiPakFileData@UI@Demolition@@3QBEB",
     "?InspectorCenterbarUiPakFileSize@UI@Demolition@@3IB"},
    {L"inspector-timecode.uipak", "?InspectorTimecodeUiPakFileData@UI@Demolition@@3QBEB",
     "?InspectorTimecodeUiPakFileSize@UI@Demolition@@3IB"},
    {L"inspector-viewport-topbar.uipak", "?InspectorViewportTopbarUiPakFileData@UI@Demolition@@3QBEB",
     "?InspectorViewportTopbarUiPakFileSize@UI@Demolition@@3IB"},
    {L"intro-tour.uipak", "?IntroTourUiPakFileData@UI@Demolition@@3QBEB",
     "?IntroTourUiPakFileSize@UI@Demolition@@3IB"},
    {L"log.uipak", "?LogUiPakFileData@UI@Demolition@@3QBEB",
     "?LogUiPakFileSize@UI@Demolition@@3IB"},
    {L"materials-browser.uipak", "?MaterialsBrowserUiPakFileData@UI@Demolition@@3QBEB",
     "?MaterialsBrowserUiPakFileSize@UI@Demolition@@3IB"},
    {L"menu.uipak", "?MenuUiPakFileData@UI@Demolition@@3QBEB",
     "?MenuUiPakFileSize@UI@Demolition@@3IB"},
    {L"network-edit-dialog.uipak", "?NetworkEditDialogUiPakFileData@UI@Demolition@@3QBEB",
     "?NetworkEditDialogUiPakFileSize@UI@Demolition@@3IB"},
    {L"node-settings.uipak", "?NodeSettingsUiPakFileData@UI@Demolition@@3QBEB",
     "?NodeSettingsUiPakFileSize@UI@Demolition@@3IB"},
    {L"nodes-browser.uipak", "?NodesBrowserUiPakFileData@UI@Demolition@@3QBEB",
     "?NodesBrowserUiPakFileSize@UI@Demolition@@3IB"},
    {L"profiler.uipak", "?ProfilerUiPakFileData@UI@Demolition@@3QBEB",
     "?ProfilerUiPakFileSize@UI@Demolition@@3IB"},
    {L"project-settings.uipak", "?ProjectSettingsUiPakFileData@UI@Demolition@@3QBEB",
     "?ProjectSettingsUiPakFileSize@UI@Demolition@@3IB"},
    {L"property-editor.uipak", "?PropertyEditorUiPakFileData@UI@Demolition@@3QBEB",
     "?PropertyEditorUiPakFileSize@UI@Demolition@@3IB"},
    {L"range-field.uipak", "?RangeFieldUiPakFileData@UI@Demolition@@3QBEB",
     "?RangeFieldUiPakFileSize@UI@Demolition@@3IB"},
    {L"render-details.uipak", "?RenderDetailsUiPakFileData@UI@Demolition@@3QBEB",
     "?RenderDetailsUiPakFileSize@UI@Demolition@@3IB"},
    {L"render-queue.uipak", "?RenderQueueUiPakFileData@UI@Demolition@@3QBEB",
     "?RenderQueueUiPakFileSize@UI@Demolition@@3IB"},
    {L"render-topbar.uipak", "?RenderTopbarUiPakFileData@UI@Demolition@@3QBEB",
     "?RenderTopbarUiPakFileSize@UI@Demolition@@3IB"},
    {L"resource-browser.uipak", "?ResourceBrowserUiPakFileData@UI@Demolition@@3QBEB",
     "?ResourceBrowserUiPakFileSize@UI@Demolition@@3IB"},
    {L"resource-details.uipak", "?ResourceDetailsUiPakFileData@UI@Demolition@@3QBEB",
     "?ResourceDetailsUiPakFileSize@UI@Demolition@@3IB"},
    {L"scopes.uipak", "?ScopesUiPakFileData@UI@Demolition@@3QBEB",
     "?ScopesUiPakFileSize@UI@Demolition@@3IB"},
    {L"standalone.uipak", "?StandaloneUiPakFileData@UI@Demolition@@3QBEB",
     "?StandaloneUiPakFileSize@UI@Demolition@@3IB"},
    {L"timecode.uipak", "?TimecodeUiPakFileData@UI@Demolition@@3QBEB",
     "?TimecodeUiPakFileSize@UI@Demolition@@3IB"},
    {L"toaster.uipak", "?ToasterUiPakFileData@UI@Demolition@@3QBEB",
     "?ToasterUiPakFileSize@UI@Demolition@@3IB"},
    {L"tooltip.uipak", "?TooltipUiPakFileData@UI@Demolition@@3QBEB",
     "?TooltipUiPakFileSize@UI@Demolition@@3IB"},
    {L"view-tabs.uipak", "?ViewTabsUiPakFileData@UI@Demolition@@3QBEB",
     "?ViewTabsUiPakFileSize@UI@Demolition@@3IB"},
    {L"viewport-ruler.uipak", "?ViewportRulerUiPakFileData@UI@Demolition@@3QBEB",
     "?ViewportRulerUiPakFileSize@UI@Demolition@@3IB"},
    {L"viewport-sidebar.uipak", "?ViewportSidebarUiPakFileData@UI@Demolition@@3QBEB",
     "?ViewportSidebarUiPakFileSize@UI@Demolition@@3IB"},
    {L"viewport-topbar.uipak", "?ViewportTopbarUiPakFileData@UI@Demolition@@3QBEB",
     "?ViewportTopbarUiPakFileSize@UI@Demolition@@3IB"},
};

struct Overlay final {
    const KnownPackage* known{};
    std::vector<unsigned char> bytes;
    unsigned size{};
};

std::vector<std::unique_ptr<Overlay>> overlays;
unsigned appliedOverlayCount{};
std::vector<std::unique_ptr<Overlay>> retainedOverlays;
bool rollbackIncomplete{};
std::mutex installMutex;
constexpr char displayMagic[16] = "NotchChineseUI";
std::array<unsigned char, 16> displayNonce{};
bool nonceReady{}, displayFilesActive{};
struct DisplayToken {
    char magic[16];
    std::array<unsigned char, 16> nonce;
    std::uint32_t command, key;
};
static_assert(sizeof(DisplayToken) == 40);

bool AppendDisplayFiles(std::vector<unsigned char>& bytes, std::wstring& error) {
    std::vector<ui_package::Entry> entries;
    if (!ui_package::Parse(bytes, entries, error)) return false;
    struct File { std::string name; unsigned command, key; };
    std::vector<File> files = {{"notch-chinese-display-state.txt", 0, 0},
        {"notch-chinese-display-english.txt", 1, 0}, {"notch-chinese-display-chinese.txt", 2, 0},
        {"notch-chinese-display-editing.txt", 4, 0}, {"notch-chinese-display-idle.txt", 5, 0},
        {"notch-chinese-display-updated.txt", 6, 0}};
    for (unsigned key = 0; key <= 255; ++key)
        if (notch_chinese_settings::hotkey::valid(key))
            files.push_back({"notch-chinese-display-key-" + std::to_string(key) + ".txt", 3, key});
    for (const auto& entry : entries)
        for (const auto& file : files)
            if (ui_package::Key(entry.name) == file.name) { error = L"显示状态资源名称冲突"; return false; }
    const auto extra = files.size() * (ui_package::recordBytes + sizeof(DisplayToken));
    if (entries.size() + files.size() > 10000 || extra > ui_package::maximumBytes - bytes.size()) {
        error = L"显示状态资源超过包上限"; return false;
    }
    if (!nonceReady) {
        std::random_device random;
        for (auto& byte : displayNonce) byte = static_cast<unsigned char>(random());
        nonceReady = true;
    }
    const auto oldTable = 8 + entries.size() * ui_package::recordBytes;
    const auto table = oldTable + files.size() * ui_package::recordBytes;
    const auto dataSize = bytes.size() - oldTable;
    std::vector<unsigned char> result(bytes.size() + extra, 0);
    std::memcpy(result.data(), bytes.data(), oldTable);
    const auto count = static_cast<std::uint32_t>(entries.size() + files.size());
    std::memcpy(result.data() + 4, &count, sizeof(count));
    std::memcpy(result.data() + table, bytes.data() + oldTable, dataSize);
    DisplayToken token{};
    std::memcpy(token.magic, displayMagic, sizeof(displayMagic));
    token.nonce = displayNonce;
    for (size_t index = 0; index < files.size(); ++index) {
        const auto& file = files[index];
        auto* record = result.data() + oldTable + index * ui_package::recordBytes;
        const std::uint64_t offset = dataSize + index * sizeof(DisplayToken), size = sizeof(DisplayToken);
        std::memcpy(record, file.name.data(), file.name.size());
        std::memcpy(record + ui_package::nameBytes, &offset, sizeof(offset));
        std::memcpy(record + ui_package::nameBytes + 8, &size, sizeof(size));
        token.command = file.command; token.key = file.key;
        std::memcpy(result.data() + table + offset, &token, sizeof(token));
    }
    bytes = std::move(result);
    return true;
}

using ui_package::Read;
using ui_package::Validate;

bool Load(const std::filesystem::path& path, std::vector<unsigned char>& bytes, bool& delta,
          std::wstring& error) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        error = L"无法打开 UI 显示包：" + path.wstring();
        return false;
    }
    const std::streamoff length = file.tellg();
    if (length <= 0 || static_cast<std::uint64_t>(length) > kMaximumPackageBytes) {
        error = L"UI 显示包为空或超过 256 MiB";
        return false;
    }
    file.seekg(0);
    bytes.resize(static_cast<std::size_t>(length));
    if (!file.read(reinterpret_cast<char*>(bytes.data()), length)) {
        error = L"读取 UI 显示包失败";
        return false;
    }
    delta = bytes.size() >= 8 && Read<std::uint32_t>(bytes.data()) == 2;
    if (delta) { const std::uint32_t version = 1; memcpy(bytes.data(), &version, 4); }
    return Validate(bytes, error);
}

bool ModuleRange(HMODULE module, const void* value, std::size_t length) noexcept {
    if (!module || !value) return false;
    const auto* image = reinterpret_cast<const unsigned char*>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 || dos->e_lfanew > 4096) return false;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(image + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return false;
    const auto base = reinterpret_cast<std::uintptr_t>(module);
    const auto address = reinterpret_cast<std::uintptr_t>(value);
    const std::size_t size = nt->OptionalHeader.SizeOfImage;
    return address >= base && address - base <= size && length <= size - (address - base);
}

template <typename T>
T* Rva(unsigned char* image, std::size_t imageSize, DWORD rva, std::size_t bytes = sizeof(T)) noexcept {
    if (!rva || rva > imageSize || bytes > imageSize - rva) return nullptr;
    return reinterpret_cast<T*>(image + rva);
}

bool StringInside(const char* value, const unsigned char* image, std::size_t imageSize) noexcept {
    const auto* begin = reinterpret_cast<const unsigned char*>(value);
    if (begin < image || begin >= image + imageSize) return false;
    const std::size_t limit = static_cast<std::size_t>(image + imageSize - begin);
    return strnlen_s(value, limit) < limit;
}

bool PatchMainImports(std::wstring& error) {
    HMODULE module = GetModuleHandleW(nullptr);
    auto* image = reinterpret_cast<unsigned char*>(module);
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(image);
    if (!module || dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 || dos->e_lfanew > 4096) {
        error = L"宿主 PE 头无效";
        return false;
    }
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(image + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
        error = L"宿主不是 x64 PE";
        return false;
    }
    const std::size_t imageSize = nt->OptionalHeader.SizeOfImage;
    const auto& directory = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    auto* descriptor = Rva<IMAGE_IMPORT_DESCRIPTOR>(image, imageSize, directory.VirtualAddress, directory.Size);
    if (!descriptor || directory.Size < sizeof(IMAGE_IMPORT_DESCRIPTOR)) {
        error = L"宿主缺少导入表";
        return false;
    }
    const std::size_t descriptorCount = directory.Size / sizeof(IMAGE_IMPORT_DESCRIPTOR);
    IMAGE_IMPORT_DESCRIPTOR* uiDescriptor{};
    for (std::size_t index = 0; index < descriptorCount; ++index) {
        if (!descriptor[index].Name) break;
        const char* library = Rva<char>(image, imageSize, descriptor[index].Name, 1);
        if (library && StringInside(library, image, imageSize) && _stricmp(library, "Notch-UI.dll") == 0) {
            uiDescriptor = &descriptor[index];
            break;
        }
    }
    if (!uiDescriptor || !uiDescriptor->OriginalFirstThunk || !uiDescriptor->FirstThunk) {
        error = L"宿主未导入 Notch UI 包";
        return false;
    }
    auto* names = Rva<IMAGE_THUNK_DATA64>(image, imageSize, uiDescriptor->OriginalFirstThunk);
    auto* slots = Rva<IMAGE_THUNK_DATA64>(image, imageSize, uiDescriptor->FirstThunk);
    if (!names || !slots) {
        error = L"Notch UI 导入槽无效";
        return false;
    }
    struct Pair { void** data{}; void** size{}; };
    std::vector<Pair> pairs(overlays.size());
    const std::size_t maximum = std::min(
        (imageSize - uiDescriptor->OriginalFirstThunk) / sizeof(IMAGE_THUNK_DATA64),
        (imageSize - uiDescriptor->FirstThunk) / sizeof(IMAGE_THUNK_DATA64));
    for (std::size_t thunk = 0; thunk < maximum && names[thunk].u1.AddressOfData; ++thunk) {
        if (IMAGE_SNAP_BY_ORDINAL64(names[thunk].u1.Ordinal) || names[thunk].u1.AddressOfData > MAXDWORD)
            continue;
        auto* imported = Rva<IMAGE_IMPORT_BY_NAME>(image, imageSize,
            static_cast<DWORD>(names[thunk].u1.AddressOfData), 3);
        if (!imported) break;
        const char* name = reinterpret_cast<const char*>(imported->Name);
        if (!StringInside(name, image, imageSize)) break;
        for (std::size_t index = 0; index < overlays.size(); ++index) {
            if (strcmp(name, overlays[index]->known->dataImport) == 0)
                pairs[index].data = reinterpret_cast<void**>(&slots[thunk].u1.Function);
            else if (strcmp(name, overlays[index]->known->sizeImport) == 0)
                pairs[index].size = reinterpret_cast<void**>(&slots[thunk].u1.Function);
        }
    }
    for (std::size_t index = 0; index < pairs.size(); ++index) {
        if (static_cast<bool>(pairs[index].data) != static_cast<bool>(pairs[index].size)) {
            error = L"宿主 UI 包导入不完整：" + std::wstring(overlays[index]->known->file);
            return false;
        }
    }
    std::vector<ImportChange> changes;
    changes.reserve(overlays.size() * 2);
    unsigned applied{};
    for (std::size_t index = 0; index < overlays.size(); ++index) {
        if (!pairs[index].data) continue;
        Overlay& overlay = *overlays[index];
        for (const auto& item : {std::pair{pairs[index].data, static_cast<void*>(overlay.bytes.data())},
                                 std::pair{pairs[index].size, static_cast<void*>(&overlay.size)}}) {
            changes.push_back({item.first, *item.first, item.second});
        }
        ++applied;
    }
    if (!applied) {
        error = L"宿主未导入任何已提供的 UI 显示包";
        return false;
    }
    if (!ApplyImportSlots(changes, rollbackIncomplete, &VirtualProtect)) {
        error = L"无法安全提交 UI 显示包导入槽，已回退或保留必要资源";
        return false;
    }
    appliedOverlayCount = applied;
    return true;
}

}  // namespace

bool InstallUiPackageOverlays(const std::filesystem::path& directory, std::wstring& error) {
    std::lock_guard lock(installMutex);
    error.clear();
    if (!overlays.empty()) return true;
    if (!retainedOverlays.empty()) { error = L"UI 导入槽回退未完成，已保留资源以保证宿主安全"; return false; }
    std::vector<std::unique_ptr<Overlay>> loaded;
    for (const auto& known : knownPackages) {
        const std::filesystem::path path = directory / known.file;
        if (!std::filesystem::exists(path)) continue;
        auto overlay = std::make_unique<Overlay>();
        overlay->known = &known;
        bool delta = false;
        if (!Load(path, overlay->bytes, delta, error)) return false;
        if (!delta) { error = L"需要当前显示增量格式"; return false; }
        HMODULE ui = GetModuleHandleW(L"Notch-UI.dll");
        if (!ui) { error = L"Notch UI 模块未加载"; return false; }
        const auto* data = reinterpret_cast<const unsigned char*>(GetProcAddress(ui, known.dataImport));
        const auto* size = reinterpret_cast<const unsigned*>(GetProcAddress(ui, known.sizeImport));
        if (!ModuleRange(ui, size, sizeof(unsigned)) || *size < 8 || *size > kMaximumPackageBytes ||
            !ModuleRange(ui, data, *size)) {
            error = L"找不到原始 UI 资源"; return false;
        }
        std::vector<unsigned char> merged;
        if (!ui_package::Merge(ui_package::Bytes(data, *size), overlay->bytes, merged, error)) return false;
        if (!AppendDisplayFiles(merged, error)) return false;
        overlay->bytes = std::move(merged);
        if (overlay->bytes.size() > MAXDWORD) {
            error = L"UI 显示包超过 32 位长度";
            return false;
        }
        overlay->size = static_cast<unsigned>(overlay->bytes.size());
        loaded.push_back(std::move(overlay));
    }
    if (loaded.empty()) {
        error = L"没有找到 UI 显示包";
        return false;
    }
    overlays = std::move(loaded);
    if (!PatchMainImports(error)) {
        appliedOverlayCount = 0;
        if (rollbackIncomplete) retainedOverlays = std::move(overlays);
        overlays.clear();
        return false;
    }
    displayFilesActive = true;
    return true;
}

bool UiDisplayCommand(const void* data, std::size_t size, unsigned& command, unsigned& key) noexcept {
    if (!data || size != sizeof(DisplayToken) || std::memcmp(data, displayMagic, sizeof(displayMagic))) return false;
    try {
        std::lock_guard lock(installMutex);
        DisplayToken token{};
        std::memcpy(&token, data, sizeof(token));
        if (!displayFilesActive || token.nonce != displayNonce || token.command > 6 ||
            (token.command == 3 ? !notch_chinese_settings::hotkey::valid(token.key) : token.key != 0)) return false;
        command = token.command; key = token.key;
        return true;
    } catch (...) { return false; }
}

unsigned UiPackageOverlayCount() noexcept {
    return appliedOverlayCount;
}

}  // namespace notch_chinese

