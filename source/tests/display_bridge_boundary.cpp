#include "../native/display_bridge.h"
#include <cassert>
#include <iostream>
#include <limits>
#include <fstream>

namespace {
bool enabled = true;
double result{};
unsigned invalidations{};
bool bound{};
bool overlayReady{};
bool reenterRegistration{};
unsigned allocations{};
unsigned released{};
unsigned stringsCreated{};
unsigned contexts{};
int objectToken{};
int overlayToken{};
int scriptToken{};
int probeToken{};
double probeEligibility{1};
unsigned evaluations{};
notch_chinese::bridge::Context Original(void*) { ++contexts; return &objectToken; }
notch_chinese::bridge::Object Global(notch_chinese::bridge::Context) { return &objectToken; }
notch_chinese::bridge::String Name(const char* value) {
    ++stringsCreated;
    if (std::string(value).starts_with("typeof document!==")) return &probeToken;
    if (std::string(value) == "scoped settings display test") return &scriptToken;
    if (std::string(value) == "notchChineseDisplay") return &overlayToken;
    assert(std::string(value) == "__notchChineseNativeDisplay"); return &objectToken;
}
void Release(notch_chinese::bridge::String) { ++released; }
notch_chinese::bridge::Value ForwardEvaluation(notch_chinese::bridge::Context context,
    notch_chinese::bridge::String script, notch_chinese::bridge::Object receiver,
    notch_chinese::bridge::String source, int line, notch_chinese::bridge::Value* exception) {
    assert(context == &objectToken && script == &scriptToken && receiver == &objectToken);
    assert(source == &overlayToken && line == 37 && exception);
    *exception = &scriptToken;
    return &result;
}
notch_chinese::bridge::Value Evaluate(notch_chinese::bridge::Context context,
    notch_chinese::bridge::String script, notch_chinese::bridge::Object,
    notch_chinese::bridge::String, int, notch_chinese::bridge::Value*) {
    if (script == &probeToken) return &probeEligibility;
    assert(script == &scriptToken);
    ++evaluations;
    notch_chinese::bridge::ExposeContext(context, true);
    overlayReady = true;
    return nullptr;
}
bool Has(notch_chinese::bridge::Context, notch_chinese::bridge::Object, notch_chinese::bridge::String name) { return name == &overlayToken ? overlayReady : bound; }
notch_chinese::bridge::Object Function(notch_chinese::bridge::Context, notch_chinese::bridge::String,
                                      notch_chinese::bridge::Callback callback) {
    assert(callback == notch_chinese::bridge::Invoke); ++allocations; return &objectToken;
}
void Property(notch_chinese::bridge::Context context, notch_chinese::bridge::Object,
              notch_chinese::bridge::String, notch_chinese::bridge::Value, unsigned flags,
              notch_chinese::bridge::Value*) {
    assert(flags == 10);
    if (reenterRegistration) {
        reenterRegistration = false;
        assert(notch_chinese::bridge::NumberHook(context, 0.125) == &result);
    }
    bound = true;
    SetLastError(911);
}
bool Number(notch_chinese::bridge::Context, notch_chinese::bridge::Value value) { return value != nullptr; }
double Convert(notch_chinese::bridge::Context, notch_chinese::bridge::Value value,
               notch_chinese::bridge::Value*) { return *static_cast<const double*>(value); }
notch_chinese::bridge::Value Result(notch_chinese::bridge::Context, double value) { result = value; return &result; }
notch_chinese::bridge::Value OriginalJson(notch_chinese::bridge::Context, notch_chinese::bridge::String) { return &result; }
double Call(double command, double key = 0, size_t count = 1) {
    const notch_chinese::bridge::Value args[]{&command, &key};
    notch_chinese::bridge::Invoke(nullptr, nullptr, nullptr, count, args, nullptr);
    return result;
}
}
namespace notch_chinese {
bool DisplayTranslationEnabled() noexcept { return enabled; }
bool SetDisplayTranslationEnabled(bool value) noexcept { return std::exchange(enabled, value); }
unsigned languageLayouts{};
bool reenterRepaint{};
void InvalidateDisplayThreadWindows(bool changed) noexcept {
    ++invalidations;
    if (changed) ++languageLayouts;
    if (!std::exchange(reenterRepaint, false)) return;
    display_redraw::ToggleLanguage();
    MSG nested{};
    assert(PeekMessageW(&nested, display_redraw::mailbox.load(), display_redraw::requestMessage,
        display_redraw::requestMessage, PM_REMOVE));
    DispatchMessageW(&nested);
}
}
int wmain(int argc, wchar_t** argv) {
    assert(argc == 2);
    using namespace notch_chinese::bridge;
    assert(notch_chinese::display_redraw::Initialize(GetModuleHandleW(nullptr)));
    isNumber = Number; toNumber = Convert; makeNumber = Result;
    originalContext = Original; globalObject = Global; makeString = Name;
    releaseString = Release; hasProperty = Has; makeFunction = Function; setProperty = Property;
    assert(PrepareDisplayKeys());
    assert(ContextHook(nullptr) == &objectToken);
    assert(ContextHook(nullptr) == &objectToken);
    assert(contexts == 2 && allocations == 0 && released == 0 && !bound);
    originalNumber = Result;
    bound = false;
    const auto before = allocations;
    assert(NumberHook(&objectToken, -0.0) == &result && std::signbit(result));
    assert(!bound && allocations == before); // Internal/non-overlay context.
    overlayReady = true;
    reenterRegistration = true;
    SetLastError(587);
    assert(NumberHook(&objectToken, 7.5) == &result && result == 7.5 && bound);
    assert(GetLastError() == 587 && allocations == before + 1);
    assert(NumberHook(&objectToken, 8.5) == &result && result == 8.5 && allocations == before + 1);
    const auto stringsBefore = stringsCreated;
    const auto releasesBefore = released;
    const auto hotPathStarted = GetTickCount64();
    for (unsigned index = 0; index < 100000; ++index)
        assert(NumberHook(&objectToken, 8.5) == &result);
    std::cout << "bridgeHotPath calls=100000 stringsCreated=" << stringsCreated - stringsBefore
              << " stringsReleased=" << released - releasesBefore
              << " elapsedMs=" << GetTickCount64() - hotPathStarted << '\n';
    assert(stringsCreated == stringsBefore && released == releasesBefore);
    // Reused context addresses must still register after document replacement.
    bound = false;
    assert(NumberHook(&objectToken, 9.5) == &result && result == 9.5 && bound && allocations == before + 2);
    assert(NumberHook(nullptr, 4.5) == &result && result == 4.5);
    auto* image = static_cast<unsigned char*>(VirtualAlloc(nullptr,4096,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
    assert(image);
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(image);
    dos->e_magic = IMAGE_DOS_SIGNATURE; dos->e_lfanew = 128;
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(image + 128);
    nt->Signature = IMAGE_NT_SIGNATURE;
    nt->OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
    nt->OptionalHeader.SizeOfImage = 4096;
    nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT] = {512,40};
    auto* descriptor = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(image + 512);
    descriptor->Name = 600; descriptor->OriginalFirstThunk = 640; descriptor->FirstThunk = 704;
    strcpy_s(reinterpret_cast<char*>(image + 600),32,"WebCore.dll");
    reinterpret_cast<IMAGE_THUNK_DATA64*>(image + 640)->u1.AddressOfData = 768;
    strcpy_s(reinterpret_cast<char*>(image + 770),40,"JSValueMakeNumber");
    auto** slot = reinterpret_cast<void**>(image + 704);
    *slot = reinterpret_cast<void*>(&Result);
    DWORD protection{};
    assert(VirtualProtect(image,4096,PAGE_READONLY,&protection));
    decltype(originalNumber) saved{};
    assert(!PatchImport(reinterpret_cast<HMODULE>(image),"WebCore.dll","missing",&NumberHook,saved));
    assert(*slot == reinterpret_cast<void*>(&Result));
    assert(PatchImport(reinterpret_cast<HMODULE>(image),"WebCore.dll","JSValueMakeNumber",&NumberHook,saved) && saved == Result);
    assert(PatchImport(reinterpret_cast<HMODULE>(image),"WebCore.dll","JSValueMakeNumber",&NumberHook,saved) && saved == Result);
    MEMORY_BASIC_INFORMATION memory{};
    assert(VirtualQuery(image,&memory,sizeof(memory)) && memory.Protect == PAGE_READONLY);
    assert(reinterpret_cast<decltype(originalNumber)>(*slot)(&objectToken,42.75) == &result && result == 42.75);
    assert(VirtualFree(image,0,MEM_RELEASE));
    const std::filesystem::path directory(argv[1]);
    std::filesystem::create_directories(directory);
    std::wstring scriptError;
    assert(!LoadEmbeddedSettings(directory / L"missing", scriptError));
    const auto scriptPackage = directory / L"node-settings.uipak";
    {
        std::ofstream file(scriptPackage, std::ios::binary | std::ios::trunc);
        file << "invalid package";
    }
    assert(!LoadEmbeddedSettings(directory, scriptError));
    {
        const std::string script = "globalThis.notchChineseDisplay={};";
        constexpr size_t table = 8 + notch_chinese::ui_package::recordBytes;
        std::vector<unsigned char> bytes(table + script.size());
        const std::uint32_t one = 1;
        const std::uint32_t deltaVersion = 2;
        const std::uint64_t size = script.size();
        std::memcpy(bytes.data(), &deltaVersion, sizeof(deltaVersion));
        std::memcpy(bytes.data() + 4, &one, sizeof(one));
        const char name[] = "notch-chinese-display.js";
        std::memcpy(bytes.data() + 8, name, sizeof(name));
        std::memcpy(bytes.data() + table - 8, &size, sizeof(size));
        std::memcpy(bytes.data() + table, script.data(), script.size());
        std::ofstream file(scriptPackage, std::ios::binary | std::ios::trunc);
        file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    assert(LoadEmbeddedSettings(directory, scriptError));
    assert(embeddedSettingsScript.find("/node-settings/index.html") != std::string::npos);
    assert(embeddedSettingsScript.find("globalThis.notchChineseDisplay={};") != std::string::npos);
    {
        std::ofstream file(directory / L"embedded-settings.js", std::ios::binary);
        file << embeddedSettingsScript;
    }
    const auto launcherPackage = directory / L"launcher.uipak";
    std::filesystem::copy_file(scriptPackage, launcherPackage, std::filesystem::copy_options::overwrite_existing);
    assert(LoadEmbeddedLauncher(directory, scriptError));
    {
        std::ofstream file(directory / L"embedded-launcher.js", std::ios::binary);
        file << embeddedLauncherScript;
    }
    embeddedLauncherScript.clear();
    assert(std::filesystem::remove(launcherPackage));
    embeddedSettingsScript.clear();
    assert(std::filesystem::remove(scriptPackage));
    LoadSettings(directory);
    const HWND mailbox = notch_chinese::display_redraw::mailbox.load();
    const auto request = notch_chinese::display_redraw::requestMessage;
    const auto deliver = [&] {
        MSG queued{};
        assert(PeekMessageW(&queued, mailbox, request, request, PM_REMOVE));
        DispatchMessageW(&queued);
        assert(!PeekMessageW(&queued, mailbox, request, request, PM_REMOVE));
    };
    assert(Call(0) == VK_F12 * 2 + 1);
    assert(Call(1) == VK_F12 * 2 + 1 && enabled && invalidations == 0);
    Call(1); assert(invalidations == 0);
    deliver();
    assert(Call(0) == VK_F12 * 2 && !enabled);
    translationReady.store(false);
    assert(Call(2) == VK_F12 * 2 && !enabled);
    translationReady.store(true);
    assert(Call(2) == VK_F12 * 2 && !enabled);
    deliver();
    assert(Call(0) == VK_F12 * 2 + 1 && enabled);
    assert(Call(3, VK_F8, 2) == VK_F8 * 2 + 1);
    {
        std::ofstream file(settingsPath, std::ios::binary | std::ios::trunc);
        file << "[display]\nhotkey=65junk\n";
    }
    LoadSettings(directory);
    assert(hotkey.load() == VK_F12);
    assert(Call(3, VK_F8, 2) == VK_F8 * 2 + 1);
    hotkey.store(VK_F12); LoadSettings(directory);
    assert(hotkey.load() == VK_F8);
    assert(Call(3, VK_ESCAPE, 2) == -1 && hotkey.load() == VK_F8);
    assert(Call(3, 'A', 2) == 'A' * 2 + 1 && hotkey.load() == 'A');
    assert(Call(3, VK_F8, 2) == VK_F8 * 2 + 1);
    assert(Call(3, VK_F24, 1) == -1);
    assert(Call(0, 0, 2) == -1);
    assert(Call(std::numeric_limits<double>::quiet_NaN()) == -1);
    assert(Call(1.5) == -1);
    assert(Call(4) == VK_F8 * 2 + 1 && WebEditing());
    assert(Call(5) == VK_F8 * 2 + 1);
    assert(!WebEditing());
    assert(Call(4, 0, 2) == -1);
    assert(Call(7) == -1);
    settingsPath = directory / L"missing-parent" / L"settings.ini";
    assert(Call(3, VK_F1, 2) == -1 && hotkey.load() == VK_F8);
    bound = false;
    overlayReady = false;
    evaluate = Evaluate;
    embeddedSettingsScript = "scoped settings display test";
    ExposeContext(&objectToken);
    assert(evaluations == 0 && !bound);
    probeEligibility = 0;
    originalJson = OriginalJson;
    result = 17.25;
    assert(JsonHook(&objectToken, nullptr) == &result && result == 17.25);
    assert(evaluations == 0 && !bound);
    probeEligibility = 1;
    result = 18.25;
    assert(JsonHook(&objectToken, nullptr) == &result && result == 18.25);
    assert(evaluations == 1 && bound);
    ExposeContext(&objectToken, true);
    assert(evaluations == 1);
    embeddedSettingsScript.clear();
    std::cout << "PASS: shared display state, hotkey persistence, invalid commands and save failure\n";
    const auto beforeDeferred = invalidations;
    const auto beforeLayout = notch_chinese::languageLayouts;
    assert(DisplayCommand(1) == VK_F8 * 2 + 1);
    assert(Call(2) == VK_F8 * 2 + 1);
    assert(DisplayCommand(0, 1) == -1 && DisplayCommand(7) == -1);
    assert(notch_chinese::display_redraw::pending.load() && invalidations == beforeDeferred);
    deliver();
    assert(invalidations == beforeDeferred + 1);
    assert(notch_chinese::languageLayouts == beforeLayout);
    const auto completed = webDisplayUpdates.load();
    assert(Call(6) == VK_F8 * 2 + 1);
    assert(webDisplayUpdates.load() == completed + 1 && invalidations == beforeDeferred + 1);
    deliver();
    assert(notch_chinese::DisplayTranslationEnabled() && invalidations == beforeDeferred + 2);
    assert(notch_chinese::languageLayouts == beforeLayout);
    notch_chinese::reenterRepaint = true;
    Toggle();
    deliver();
    assert(!notch_chinese::DisplayTranslationEnabled() && notch_chinese::display_redraw::pending.load());
    assert(notch_chinese::languageLayouts == beforeLayout + 1 && invalidations == beforeDeferred + 3);
    notch_chinese::display_redraw::Dispatch(mailbox, WM_TIMER, notch_chinese::display_redraw::retryTimer, 0);
    assert(notch_chinese::DisplayTranslationEnabled() && !notch_chinese::display_redraw::pending.load());
    assert(notch_chinese::languageLayouts == beforeLayout + 2 && invalidations == beforeDeferred + 4);
    std::cout << "PASS: both language changes lay out once; web-only redraw does not; nested pumps defer new commits\n";
    assert(DestroyWindow(mailbox));
    evaluate = ForwardEvaluation;
    bound = true;
    overlayReady = true;
    Value exception{};
    assert(EvaluateHook(&objectToken, &scriptToken, &objectToken, &overlayToken, 37, &exception) == &result);
    assert(exception == &scriptToken && evaluationCalls.load() == 1);
    std::cout << "PASS: public script evaluation preserves arguments, result identity and exception output\n";
}

