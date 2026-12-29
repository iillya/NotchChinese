#pragma once

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <cmath>
#include <filesystem>
#include <mutex>
#include <string>
#include <fstream>
#include <vector>
#include "ui_package_format.h"
#if defined(NOTCH_CHINESE_CAPTURE)
#include <map>
#include <set>
#include <vector>
#endif

#include "display_redraw.h"
#include "hotkey_keys.h"
#include "display_settings.h"

namespace notch_chinese::bridge {
// JavaScriptCore's public C ABI. Contexts/values are never retained: the host
// owns the locked context and its lifetime. Only our presentation API is added.
using Context = const void*;
using Value = const void*;
using Object = void*;
using String = void*;
using Callback = Value (*)(Context, Object, Object, size_t, const Value[], Value*);
inline Context (*originalContext)(void*){};
inline Value (*originalNumber)(Context, double){};
inline Value (*originalJson)(Context, String){};
inline std::atomic<unsigned long long> boundContexts{};
inline std::atomic<unsigned long long> numberCalls{};
inline std::atomic<unsigned long long> contextCalls{};
inline std::atomic<unsigned long long> evaluationCalls{};
inline std::atomic<unsigned long long> jsonCalls{};
inline std::atomic<unsigned long long> embeddedRequests{};
inline std::atomic<unsigned long long> nativeQueries{};
inline std::atomic<unsigned long long> webDisplayUpdates{};
inline bool numberImportInstalled{};
inline bool contextImportInstalled{};
inline Object (*globalObject)(Context){};
inline String (*makeString)(const char*){};
inline void (*releaseString)(String){};
inline Object (*makeFunction)(Context, String, Callback){};
inline bool (*hasProperty)(Context, Object, String){};
inline void (*setProperty)(Context, Object, String, Value, unsigned, Value*){};
inline bool (*isNumber)(Context, Value){};
inline double (*toNumber)(Context, Value, Value*){};
inline Value (*makeNumber)(Context, double){};
inline std::atomic<unsigned> hotkey{VK_F12};
inline std::atomic<bool> translationReady{true};
inline std::atomic<bool> webEditing{};
inline bool WebEditing() noexcept { return webEditing.load(std::memory_order_acquire); }
inline std::mutex settingsMutex;
inline std::filesystem::path settingsPath;
inline Value (*evaluate)(Context, String, Object, String, int, Value*){};
inline std::string embeddedSettingsScript;
inline std::string embeddedLauncherScript;
// JSC strings are context-independent. Keep these two fixed keys for the
// pinned runtime's process lifetime, without retaining any host context.
inline String nativeDisplayKey{};
inline String displayOverlayKey{};
inline bool PrepareDisplayKeys() noexcept {
    if (nativeDisplayKey && displayOverlayKey) return true;
    const String name = makeString("__notchChineseNativeDisplay");
    const String overlay = makeString("notchChineseDisplay");
    if (!name || !overlay) {
        if (name) releaseString(name);
        if (overlay) releaseString(overlay);
        return false;
    }
    nativeDisplayKey = name;
    displayOverlayKey = overlay;
    return true;
}
inline bool LoadEmbeddedDisplay(const std::filesystem::path& path, const char* routeCondition,
    const char* title, std::string& destination, std::wstring& error) {
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    if (!stream) { error = L"无法读取内嵌设置显示覆盖"; return false; }
    const auto length = stream.tellg();
    if (length <= 0 || length > 4 * 1024 * 1024) {
        error = L"内嵌设置显示覆盖大小无效"; return false;
    }
    std::vector<unsigned char> bytes(static_cast<size_t>(length));
    stream.seekg(0);
    if (!stream.read(reinterpret_cast<char*>(bytes.data()), length)) {
        error = L"内嵌设置显示覆盖读取失败"; return false;
    }
    std::vector<ui_package::Entry> entries;
    if (bytes.size() < 8 || ui_package::Read<std::uint32_t>(bytes.data()) != 2) {
        error = L"内嵌设置需要当前显示增量格式"; return false;
    }
    const std::uint32_t archiveVersion = 1;
    std::memcpy(bytes.data(), &archiveVersion, sizeof(archiveVersion));
    if (!ui_package::Parse(bytes, entries, error)) return false;
    for (const auto& entry : entries) {
        if (entry.name != "notch-chinese-display.js") continue;
        std::string script =
            "(()=>{if(typeof document==='undefined'||typeof location==='undefined')return;"
            "if(location.protocol!=='file:'||!(";
        script += routeCondition;
        script += ")||document.title!=='";
        script += title;
        script += "'||globalThis.notchChineseDisplay||globalThis.__notchChineseDisplayPending)return;"
            "globalThis.__notchChineseDisplayPending=true;setTimeout(()=>{try{";
        script.append(reinterpret_cast<const char*>(entry.data.data()), entry.data.size());
        script += "\n}finally{delete globalThis.__notchChineseDisplayPending;}},0);})();";
        destination = std::move(script);
        return true;
    }
    error = L"内嵌设置显示覆盖缺少脚本";
    return false;
}
inline bool LoadEmbeddedSettings(const std::filesystem::path& directory, std::wstring& error) {
    return LoadEmbeddedDisplay(directory / L"node-settings.uipak", "location.pathname==='/node-settings/index.html'",
        "NOTCH Builder - Node Settings", embeddedSettingsScript, error);
}
inline bool LoadEmbeddedLauncher(const std::filesystem::path& directory, std::wstring& error) {
    return LoadEmbeddedDisplay(directory / L"launcher.uipak",
        "['/launcher/index.html','/welcome','/discover','/new','/open_file','/learning','/licence','/settings','/anonymous_mode_loading'].includes(location.pathname)",
        "NOTCH Builder - Launcher", embeddedLauncherScript, error);
}
#if defined(NOTCH_CHINESE_CAPTURE)
inline String (*valueString)(Context, Value, Value*){};
inline size_t (*maximumUtf8)(String){};
inline size_t (*stringUtf8)(String, char*, size_t){};

inline void ObserveDocument(Context context) noexcept {
    static std::mutex mutex;
    static std::map<Context, ULONGLONG> next;
    static std::set<std::string> recorded;
    thread_local bool observing{};
    if (observing || !evaluate) return;
    observing = true;
    try {
        std::lock_guard lock(mutex);
        const auto now = GetTickCount64();
        auto item = next.find(context);
        if (item == next.end() && next.size() < 256) item = next.emplace(context, 0).first;
        if (item != next.end() && now >= item->second && recorded.size() < 256) {
            item->second = now + 300;
            // Read only visible presentation text; no model access, event
            // dispatch, input values, source rewriting or global properties.
            String script = makeString("(function(){try{return JSON.stringify({stage:typeof document,url:typeof location==='undefined'?'':String(location.href),text:typeof document!=='undefined'&&document.body?(document.body.innerText||'').slice(0,4096):'',canvases:typeof document==='undefined'?0:document.querySelectorAll('canvas').length})}catch(e){return JSON.stringify({error:String(e)})}})()");
            Value exception{};
            const Value value = script ? evaluate(context, script, nullptr, nullptr, 1, &exception) : nullptr;
            if (script) releaseString(script);
            String string = value && !exception ? valueString(context, value, &exception) : nullptr;
            if (string) {
                const size_t capacity = maximumUtf8(string);
                if (!exception && capacity > 1 && capacity <= 32768) {
                    std::vector<char> bytes(capacity);
                    const size_t count = stringUtf8(string, bytes.data(), bytes.size());
                    if (count > 2 && bytes[0] == '{') {
                        const std::string content(bytes.data(), count-1);
                        if (recorded.emplace(content).second) {
                            std::vector<wchar_t> path(32768);
                            const DWORD length = GetEnvironmentVariableW(L"NOTCH_CHINESE_PROBE_LOG", path.data(), static_cast<DWORD>(path.size()));
                            if (length && length < path.size()) {
                                const std::string line = "{\"kind\":\"ui-document\",\"content\":" + content + "}\r\n";
                                HANDLE file = CreateFileW(path.data(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                                          nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
                                if (file != INVALID_HANDLE_VALUE) {
                                    DWORD written{};
                                    WriteFile(file, line.data(), static_cast<DWORD>(line.size()), &written, nullptr);
                                    CloseHandle(file);
                                }
                            }
                        }
                    }
                }
                releaseString(string);
            }
        }
    } catch (...) {}
    observing = false;
}
inline Value ObserveNumber(Context context, double value) {
    const DWORD previousError = GetLastError();
    ObserveDocument(context);
    SetLastError(previousError);
    return makeNumber(context, value);
}
#endif

inline bool ValidKey(unsigned key) noexcept { return notch_chinese_settings::hotkey::valid(key); }

inline bool SaveKey(unsigned key) noexcept {
    if (!ValidKey(key)) return false;
    try {
        std::lock_guard lock(settingsMutex);
        if (settingsPath.empty()) return false;
        if (!notch_chinese_settings::saveDisplayKey(settingsPath, key)) return false;
        hotkey.store(key, std::memory_order_release);
        return true;
    } catch (...) { return false; }
}

inline void LoadSettings(const std::filesystem::path& directory) {
    settingsPath = directory / L"display-settings.ini";
    const unsigned key = notch_chinese_settings::loadDisplayKey(settingsPath);
    hotkey.store(ValidKey(key) ? key : VK_F12, std::memory_order_release);
}

inline void SetEnabled(bool value) noexcept {
    if (!translationReady.load(std::memory_order_acquire)) return;
    display_redraw::SetLanguage(value);
}
inline void Toggle() noexcept {
    if (!translationReady.load(std::memory_order_acquire)) return;
    display_redraw::ToggleLanguage();
}
inline int DisplayCommand(unsigned command, unsigned key = 0) noexcept {
    if (command > 6 || (command != 3 && key != 0)) return -1;
    if (command == 0) nativeQueries.fetch_add(1, std::memory_order_relaxed);
    if (command == 1 || command == 2) SetEnabled(command == 2);
    if (command == 3 && !SaveKey(key)) return -1;
    if (command == 4 || command == 5) webEditing.store(command == 4, std::memory_order_release);
    if (command == 6 && translationReady.load(std::memory_order_acquire)) {
        webDisplayUpdates.fetch_add(1, std::memory_order_relaxed);
        display_redraw::Request();
    }
    return static_cast<int>(hotkey.load(std::memory_order_acquire) * 2u + (DisplayTranslationEnabled() ? 1u : 0u));
}

// No strings, paths, script execution or host objects cross this API. Commands:
// 0=query, 1=English, 2=Chinese, 3=save key, 4=editing, 5=focus left,
// 6=the document finished updating its display language.
// Native pointer/close actions also release cached-document input protection.
inline Value Invoke(Context context, Object, Object, size_t count,
                    const Value arguments[], Value*) {
    bool valid = count <= 2;
    unsigned command{};
    unsigned key{};
    for (size_t index = 0; valid && index < count; ++index) {
        if (!isNumber(context, arguments[index])) { valid = false; break; }
        Value exception{};
        const double number = toNumber(context, arguments[index], &exception);
        if (exception || !std::isfinite(number) || number < 0 || number > 255 || std::floor(number) != number) {
            valid = false; break;
        }
        if (index == 0) command = static_cast<unsigned>(number);
        else key = static_cast<unsigned>(number);
    }
    if (!valid || command > 6 || (command == 3 ? count != 2 : count > 1))
        return makeNumber(context, -1);
    return makeNumber(context, DisplayCommand(command, key));
}

inline void ExposeContext(Context context, bool initializeDocument = false) noexcept {
    if (!context) return;
#if defined(NOTCH_CHINESE_CAPTURE)
    if (initializeDocument) ObserveDocument(context);
#else
    thread_local bool registering{};
    if (registering) return;
    struct Scope {
        bool& flag;
        DWORD error;
        explicit Scope(bool& value):flag(value),error(GetLastError()) {flag=true;}
        ~Scope() {flag=false;SetLastError(error);}
    } scope(registering);
    struct Key {
        String value;
        explicit Key(const char* text):value(makeString(text)) {}
        ~Key() {if(value)releaseString(value);}
    };
    try {
        const Object global = globalObject(context);
        if (!global) return;
        if (!nativeDisplayKey || hasProperty(context, global, nativeDisplayKey)) return;
        {
            // Ultralight also makes numbers in internal contexts. Only our
            // own presentation documents may receive this optional bridge.
            if (!displayOverlayKey) return;
            if (!hasProperty(context, global, displayOverlayKey)) {
                if (!initializeDocument || !evaluate) return;
                if (embeddedSettingsScript.empty() && embeddedLauncherScript.empty()) return;
                const Key probe(
                    "typeof document!=='undefined'&&typeof location!=='undefined'&&"
                    "location.protocol==='file:'&&(document.title==='NOTCH Builder - Node Settings'||"
                    "document.title==='NOTCH Builder - Launcher')?1:0");
                if (!probe.value) return;
                Value probeException{};
                const Value eligible = evaluate(context, probe.value, nullptr, nullptr, 1, &probeException);
                if (probeException || !eligible || !isNumber(context, eligible) ||
                    toNumber(context, eligible, &probeException) != 1 || probeException) return;
                embeddedRequests.fetch_add(1, std::memory_order_relaxed);
                for (const auto* source : {&embeddedSettingsScript, &embeddedLauncherScript}) {
                    if (source->empty()) continue;
                    const Key script(source->c_str());
                    if (!script.value) return;
                    Value exception{};
                    evaluate(context, script.value, nullptr, nullptr, 1, &exception);
                    if (exception) return;
                    if (hasProperty(context, global, displayOverlayKey)) break;
                }
                if (!hasProperty(context, global, displayOverlayKey)) return;
            }
        }
        const Object function = makeFunction(context, nativeDisplayKey, Invoke);
        if (function) {
            Value exception{};
            setProperty(context, global, nativeDisplayKey, function, 10, &exception);
            if (!exception) boundContexts.fetch_add(1, std::memory_order_relaxed);
        }
    } catch (...) {}
#endif
}

inline Context ContextHook(void* object) {
    contextCalls.fetch_add(1, std::memory_order_relaxed);
    const Context context = originalContext(object);
    ExposeContext(context, true);
    return context;
}
inline Value NumberHook(Context context, double number) {
    // No numeric value, return identity, context lifetime or host model changes.
    // Recursive factory calls during registration simply forward unchanged.
    numberCalls.fetch_add(1, std::memory_order_relaxed);
    ExposeContext(context);
    return originalNumber(context, number);
}

inline Value JsonHook(Context context, String json) {
    jsonCalls.fetch_add(1, std::memory_order_relaxed);
    const Value value = originalJson(context, json);
    // The host's JSON bridge has completed its public JSC operation here.
    // Do not evaluate DOM scripts from an internal numeric factory call.
    ExposeContext(context, true);
    return value;
}

inline Value EvaluateHook(Context context, String script, Object receiver, String source, int line, Value* exception) {
    evaluationCalls.fetch_add(1, std::memory_order_relaxed);
    const Value value = evaluate(context, script, receiver, source, line, exception);
    ExposeContext(context, true);
    return value;
}

template<typename T> inline bool Bind(HMODULE module, const char* name, T& target) noexcept {
    target = reinterpret_cast<T>(GetProcAddress(module, name));
    return target != nullptr;
}

template<typename Function>
inline bool PatchImport(HMODULE module, const char* expectedLibrary, const char* expectedName,
                        Function replacement, Function& original) noexcept {
    auto* image = reinterpret_cast<unsigned char*>(module);
    if (!image) return false;
    const auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(image);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0) return false;
    const auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(image + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return false;
    const size_t size = nt->OptionalHeader.SizeOfImage;
    const auto inside = [size](size_t rva, size_t bytes) { return rva && rva < size && bytes <= size - rva; };
    const auto& imports = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!inside(imports.VirtualAddress, imports.Size)) return false;
    const auto* descriptors = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(image + imports.VirtualAddress);
    for (size_t index = 0; index < imports.Size / sizeof(IMAGE_IMPORT_DESCRIPTOR); ++index) {
        const auto& descriptor = descriptors[index];
        if (!descriptor.Name) break;
        if (!inside(descriptor.Name, 1) || !inside(descriptor.OriginalFirstThunk, sizeof(IMAGE_THUNK_DATA64)) ||
            !inside(descriptor.FirstThunk, sizeof(IMAGE_THUNK_DATA64))) continue;
        const char* library = reinterpret_cast<const char*>(image + descriptor.Name);
        if (strnlen_s(library, size - descriptor.Name) == size - descriptor.Name || _stricmp(library, expectedLibrary)) continue;
        const auto* names = reinterpret_cast<IMAGE_THUNK_DATA64*>(image + descriptor.OriginalFirstThunk);
        auto* slots = reinterpret_cast<IMAGE_THUNK_DATA64*>(image + descriptor.FirstThunk);
        const size_t limit = (std::min)((size - descriptor.FirstThunk) / sizeof(*slots),
                                      (size - descriptor.OriginalFirstThunk) / sizeof(*names));
        for (size_t item = 0; item < limit && names[item].u1.AddressOfData; ++item) {
            const auto rva = names[item].u1.AddressOfData;
            if (IMAGE_SNAP_BY_ORDINAL64(rva) || !inside(rva, 3)) continue;
            const char* name = reinterpret_cast<const char*>(image + rva + 2);
            const size_t available = size - static_cast<size_t>(rva) - 2;
            if (strnlen_s(name, available) == available ||
                strcmp(name, expectedName)) continue;
            auto** slot = reinterpret_cast<void**>(&slots[item].u1.Function);
            if (*slot == reinterpret_cast<void*>(replacement)) return true;
            original = reinterpret_cast<Function>(*slot);
            DWORD protection{};
            if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &protection)) return false;
            const bool changed = InterlockedCompareExchangePointer(slot, reinterpret_cast<void*>(replacement),
                                    reinterpret_cast<void*>(original)) == reinterpret_cast<void*>(original);
            DWORD ignored{};
            if (!VirtualProtect(slot, sizeof(void*), protection, &ignored)) {
                if (changed) InterlockedCompareExchangePointer(slot, reinterpret_cast<void*>(original), reinterpret_cast<void*>(replacement));
                VirtualProtect(slot, sizeof(void*), protection, &ignored);
                return false;
            }
            return changed;
        }
    }
    return false;
}

inline bool Install() noexcept {
    static std::mutex installMutex;
    static bool installed{};
    std::lock_guard lock(installMutex);
    if (installed) return true;
    HMODULE web = GetModuleHandleW(L"WebCore.dll");
    if (!web || !Bind(web, "JSContextGetGlobalObject", globalObject) ||
        !Bind(web, "JSStringCreateWithUTF8CString", makeString) ||
        !Bind(web, "JSStringRelease", releaseString) ||
        !Bind(web, "JSObjectMakeFunctionWithCallback", makeFunction) ||
        !Bind(web, "JSObjectHasProperty", hasProperty) ||
        !Bind(web, "JSObjectSetProperty", setProperty) ||
        !Bind(web, "JSValueIsNumber", isNumber) || !Bind(web, "JSValueToNumber", toNumber) ||
        !Bind(web, "JSValueMakeNumber", makeNumber) ||
        !Bind(web, "JSEvaluateScript", evaluate)) return false;
#if defined(NOTCH_CHINESE_CAPTURE)
    if (!Bind(web, "JSEvaluateScript", evaluate) || !Bind(web, "JSValueToStringCopy", valueString) ||
        !Bind(web, "JSStringGetMaximumUTF8CStringSize", maximumUtf8) ||
        !Bind(web, "JSStringGetUTF8CString", stringUtf8)) return false;
#endif
    if (!PrepareDisplayKeys()) return false;
    numberImportInstalled = PatchImport(GetModuleHandleW(L"Ultralight.dll"), "WebCore.dll", "JSValueMakeNumber", &NumberHook, originalNumber);
    contextImportInstalled = PatchImport(GetModuleHandleW(nullptr), "Ultralight.dll",
        "??BJSContext@ultralight@@QEAAPEBUOpaqueJSContext@@XZ", &ContextHook, originalContext);
    PatchImport(GetModuleHandleW(L"Ultralight.dll"), "WebCore.dll", "JSEvaluateScript", &EvaluateHook, evaluate);
    PatchImport(GetModuleHandleW(nullptr), "WebCore.dll", "JSValueMakeFromJSONString", &JsonHook, originalJson);
    installed = numberImportInstalled || contextImportInstalled;
    return installed;
}
} // namespace notch_chinese::bridge

