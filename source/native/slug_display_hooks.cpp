#include "slug_display_hooks.h"
#include "slug_display_resolver.h"
#include "slug_display_slots.h"
#if !defined(NOTCH_CHINESE_SLUG_TEST)
#include "cjk_display_renderer.h"
#endif
#include "gdi_display_hooks.h"
#include "translation_dictionary.h"
#include <algorithm>
#include <atomic>
#include <map>
#include <list>
#include <mutex>
#include <string>
#if defined(NOTCH_CHINESE_SLUG_TEST)
extern "C" bool NotchSlugTestCallerApproved(const void*) noexcept;
#endif

extern "C" {
void* NotchSlugDrawOriginal{};
void* NotchSlugWidthOriginal{};
void* NotchSlugHeightOriginal{};
#if defined(NOTCH_CHINESE_SLUG_TEST)
void NotchSlugDrawHook();
void NotchSlugWidthHook();
void NotchSlugHeightHook();
#endif
}

namespace {
const notch_chinese::TranslationDictionary* dictionary{};
DWORD uiThread{};
std::mutex cacheMutex;
std::map<std::string,std::string,std::less<>> cache;
std::list<std::string> misses;
std::map<std::string_view,std::list<std::string>::iterator,std::less<>> missIndex;
size_t cacheBytes{};
bool diagnostics{};
std::array<std::atomic<unsigned long long>,8> counters{};
std::atomic<int> hookState{};
std::atomic<int> hookError{};
std::atomic<int> hookMethod{-1};
std::atomic<int> hookStage{};
void Count(size_t index) noexcept { if (diagnostics) counters[index].fetch_add(1,std::memory_order_relaxed); }

bool DisplayCaller(unsigned kind,const void* caller) noexcept {
    if (kind>2 || GetCurrentThreadId()!=uiThread) {Count(2);return false;}
#if defined(NOTCH_CHINESE_SLUG_TEST)
    // Exercise the actual observer/copy/font boundary without depending on a
    // proprietary host executable in the standalone regression process.
    return NotchSlugTestCallerApproved(caller);
#else
    // Observed Builder nodegraph drawing and its text measurement wrapper.
    // Scene rendering, exports and arbitrary renderer clients are excluded.
    if (caller != notch_chinese::slug::displayBinding.callers[kind]) {Count(4);return false;}
    GUITHREADINFO gui{sizeof(gui)};
    GetGUIThreadInfo(uiThread,&gui);
    for (HWND window:{gui.hwndActive,gui.hwndFocus,gui.hwndCapture,gui.hwndMenuOwner}) {
        DWORD process{};
        if (window && IsWindowVisible(window) && GetWindowThreadProcessId(window,&process)==uiThread &&
            process==GetCurrentProcessId()) return true;
    }
    // Focus may belong to a popup or another application while this UI still
    // repaints. Keep the exact caller/thread gates above, but do not interpret
    // a missing active/focus HWND as a change of display language.
    bool visible{};
    EnumThreadWindows(uiThread,[](HWND window,LPARAM value)->BOOL {
        DWORD process{};
        GetWindowThreadProcessId(window,&process);
        if(process==GetCurrentProcessId() && IsWindowVisible(window)) {
            *reinterpret_cast<bool*>(value)=true;
            return FALSE;
        }
        return TRUE;
    },reinterpret_cast<LPARAM>(&visible));
    if(visible) return true;
    Count(5);
    return false;
#endif
}

bool ReadUtf8(const char* text,std::string& source) {
    if (!text) return false;
    for (size_t offset=0;offset<4096;) {
        MEMORY_BASIC_INFORMATION region{};
        if (!VirtualQuery(text+offset,&region,sizeof(region)) || region.State!=MEM_COMMIT ||
            region.Protect&(PAGE_NOACCESS|PAGE_GUARD)) return false;
        const auto remaining=reinterpret_cast<const char*>(region.BaseAddress)+region.RegionSize-(text+offset);
        const size_t count=(std::min)({size_t{256},4096-offset,static_cast<size_t>(remaining)});
        char bytes[256]{};
        SIZE_T read{};
        if (!ReadProcessMemory(GetCurrentProcess(),text+offset,bytes,count,&read) || read!=count) return false;
        for (size_t i=0;i<count;++i) {
            if (!bytes[i]) return !source.empty();
            source+=bytes[i];
        }
        offset+=count;
    }
    return false;
}

const char* Translated(const char* text) {
    std::string source;
    if (!ReadUtf8(text,source)) return nullptr;
    std::lock_guard lock(cacheMutex);
    if (const auto found=cache.find(source);found!=cache.end())
        return found->second.c_str();
    if (const auto found=missIndex.find(source);found!=missIndex.end()) {
        misses.splice(misses.begin(),misses,found->second);
        return nullptr;
    }
    // No eviction: an original draw can measure recursively while still using
    // a returned pointer. Stable immutable entries retain their full lifetime.
    if (cache.size()>=16384 || cacheBytes+source.size()>16*1024*1024) return nullptr;
    std::string target;
    const int length=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,source.data(),static_cast<int>(source.size()),nullptr,0);
    if (length>0) {
        std::wstring wide(static_cast<size_t>(length),L'\0');
        if (MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,source.data(),static_cast<int>(source.size()),wide.data(),length)==length) {
            // Graph captions can be user names. Require an exact maintained
            // caption instead of fuzzily rewriting arbitrary project names.
            const auto* value=dictionary->Find(wide);
            // Native tooltips may insert line breaks before drawing. Match
            // their complete sentence after folding whitespace, retaining
            // exact spelling and punctuation and preserving graph captions.
            if (!value && wide.size()>40 && wide.back()==L'.' &&
                wide.find_first_of(L"\r\n")!=wide.npos) {
                std::wstring sentence;
                bool pending{};
                for (wchar_t character:wide) {
                    if (notch_chinese::matching::Space(character)) pending=!sentence.empty();
                    else {
                        if (pending) sentence.push_back(L' ');
                        pending=false;
                        sentence.push_back(character);
                    }
                }
                value=dictionary->Find(sentence);
            }
            if (value && *value!=wide) {
                const int bytes=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value->data(),static_cast<int>(value->size()),nullptr,0,nullptr,nullptr);
                if (bytes>0 && cacheBytes+source.size()+static_cast<size_t>(bytes)<=16*1024*1024) {
                    target.resize(static_cast<size_t>(bytes));
                    if (WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value->data(),static_cast<int>(value->size()),target.data(),bytes,nullptr,nullptr)!=bytes) target.clear();
                }
            }
        }
    }
    if (target.empty()) {
        // Unmatched custom names must not exhaust the permanent display-copy
        // budget. Negative entries can be evicted because no pointer escapes.
        misses.push_front(std::move(source));
        try { missIndex.emplace(std::string_view(misses.front()),misses.begin()); }
        catch (...) { misses.pop_front();throw; }
        if (misses.size()>4096) {
            missIndex.erase(std::string_view(misses.back()));
            misses.pop_back();
        }
        return nullptr;
    }
    const auto [entry,inserted]=cache.emplace(std::move(source),std::move(target));
    if (inserted) cacheBytes+=entry->first.size()+entry->second.size();
    return entry->second.c_str();
}
}

extern "C" const char* NotchSlugObserve(unsigned kind,const char* text,const void* caller,
                                       const void*,const void* stack) noexcept {
    const DWORD error=GetLastError();
    const char* result=text;
    Count(0);
    try {
        if (!notch_chinese::DisplayTranslationEnabled()) Count(1);
        if (dictionary && stack && notch_chinese::DisplayTranslationEnabled() && DisplayCaller(kind,caller)) {
            if (const char* translated=Translated(text)) {
                // Automatic CJK font selection must match on drawing and
                // measurement. Only the outgoing display argument is changed.
                const int automaticFont=3;
                std::memcpy(const_cast<char*>(static_cast<const char*>(stack))+(kind==0?0x40:0x28),&automaticFont,sizeof(automaticFont));
                result=translated;
                Count(7);
            } else Count(6);
        }
    } catch (...) {}
    SetLastError(error);
    return result;
}

namespace notch_chinese {
void ConfigureSlugDisplay(const TranslationDictionary* value,DWORD thread) noexcept {
    dictionary=value;
    uiThread=thread;
    wchar_t flag[2]{};
    diagnostics=GetEnvironmentVariableW(L"NOTCH_CHINESE_DISPLAY_DIAGNOSTICS",flag,2)==1 && flag[0]==L'1';
}
std::string SlugDisplayDiagnostics() {
    if (!diagnostics) return {};
    std::string json="{\"hookState\":"+std::to_string(hookState.load())+",\"hookError\":"+std::to_string(hookError.load())+
        ",\"hookMethod\":"+std::to_string(hookMethod.load())+",\"hookStage\":"+std::to_string(hookStage.load())+",\"uiThread\":"+std::to_string(uiThread)+
        ",\"enabled\":"+(DisplayTranslationEnabled()?"true":"false");
    constexpr const char* names[]{"calls","disabled","threadRejected","buildRejected","callerRejected","windowRejected","lookupMiss","translated"};
    for (size_t i=0;i<std::size(names);++i) json+=",\""+std::string(names[i])+"\":"+std::to_string(counters[i].load());
    return json+"}";
}
unsigned long long SlugTranslatedDisplayCount() noexcept { return counters[7].load(std::memory_order_relaxed); }
bool TryInstallSlugDisplay() noexcept {
    static bool complete{};
    static bool attempted{};
    if (complete) return false;
    if (attempted) return false;
    HMODULE module{};
    if (!GetModuleHandleExW(0,L"Notch-FwdFX.fx",&module)) {hookState=1;return false;}
    struct Reference {
        HMODULE value;
        ~Reference() {FreeLibrary(value);}
    } reference{module};
    attempted = true;
    slug::DisplayImage renderer, builder;
    slug::DisplayBinding binding;
    try {
        hookStage=1;
        if (!slug::DisplayImage::Load(module, renderer)) {hookState=-1;return false;}
        hookStage=2;
        if (!slug::DisplayImage::Load(GetModuleHandleW(nullptr), builder, false)) {hookState=-1;return false;}
        hookStage=3;
        if (!slug::ResolveDisplayMethods(renderer, binding)) {hookState=-1;return false;}
        hookStage=4;
        if (!slug::ResolveDisplayTable(renderer, binding)) {hookState=-1;return false;}
        hookStage=5;
        if (!slug::ResolveDisplayCallers(builder, binding)) {hookState=-1;return false;}
    } catch (...) {hookState=-1;return false;}
#if defined(NOTCH_CHINESE_SLUG_TEST)
    void* hooks[]{reinterpret_cast<void*>(&NotchSlugDrawHook),reinterpret_cast<void*>(&NotchSlugWidthHook),reinterpret_cast<void*>(&NotchSlugHeightHook)};
#else
    void* hooks[]{reinterpret_cast<void*>(&NotchCjkDraw),reinterpret_cast<void*>(&NotchCjkWidth),reinterpret_cast<void*>(&NotchCjkHeight)};
#endif
    void* expected[]{binding.methods[0],binding.methods[1],binding.methods[2]};
    void** slots[]{binding.table + binding.slots[0], binding.table + binding.slots[1], binding.table + binding.slots[2]};
    for (size_t index=0;index<3;++index) {
        if(*slots[index]!=expected[index]) {
            hookMethod=static_cast<int>(index);hookStage=4;hookError=ERROR_INVALID_DATA;hookState=-2;return false;
        }
    }
    NotchSlugDrawOriginal=expected[0];
    NotchSlugWidthOriginal=expected[1];
    NotchSlugHeightOriginal=expected[2];
    hookStage=6;
    DWORD error{};
    slug::displayBinding = binding;
    if(slug::SwapDisplaySlots(slots,expected,hooks,error)) {
        complete=true;hookState=3;hookError=0;return true;
    }
    hookError=static_cast<int>(error);
    hookState=-2;
    return false;
}
}
