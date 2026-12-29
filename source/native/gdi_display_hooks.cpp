#include "gdi_display_hooks.h"
#include "display_redraw.h"

#include "translation_dictionary.h"
#include "menu_display_controls.h"
#if defined(NOTCH_CHINESE_MEASURE_ENTRY) && !defined(NOTCH_CHINESE_CAPTURE) && !defined(NOTCH_CHINESE_TEST)
#include "slug_display_hooks.h"
#endif
#if defined(NOTCH_CHINESE_CAPTURE) && defined(NOTCH_CHINESE_ENTRY_DIAGNOSTIC)
#include "display_bridge.h"
#include <dwrite.h>
#endif

#include <psapi.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <cwchar>
#include <intrin.h>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <vector>
#if defined(NOTCH_CHINESE_MEASURE_ENTRY) || (defined(NOTCH_CHINESE_CAPTURE) && defined(NOTCH_CHINESE_ENTRY_DIAGNOSTIC))
#include "../third_party/minhook/include/MinHook.h"
#endif

namespace notch_chinese {
namespace {

using DrawTextWFn = int(WINAPI*)(HDC, LPCWSTR, int, LPRECT, UINT);
using DrawTextExWFn = int(WINAPI*)(HDC, LPWSTR, int, LPRECT, UINT, LPDRAWTEXTPARAMS);
using TextOutWFn = BOOL(WINAPI*)(HDC, int, int, LPCWSTR, int);
using ExtTextOutWFn = BOOL(WINAPI*)(HDC, int, int, UINT, const RECT*, LPCWSTR, UINT, const INT*);
using TabbedTextOutWFn = LONG(WINAPI*)(HDC, int, int, LPCWSTR, int, int, const INT*, int);
using GetTabbedTextExtentWFn = DWORD(WINAPI*)(HDC, LPCWSTR, int, int, const INT*);
using GetTextExtentPointWFn = BOOL(WINAPI*)(HDC, LPCWSTR, int, LPSIZE);
using GetTextExtentPoint32WFn = BOOL(WINAPI*)(HDC, LPCWSTR, int, LPSIZE);
using GetTextExtentExPointWFn = BOOL(WINAPI*)(HDC, LPCWSTR, int, int, LPINT, LPINT, LPSIZE);

DrawTextWFn realDrawTextW{};
DrawTextExWFn realDrawTextExW{};
TextOutWFn realTextOutW{};
ExtTextOutWFn realExtTextOutW{};
TabbedTextOutWFn realTabbedTextOutW{};
GetTabbedTextExtentWFn realGetTabbedTextExtentW{};
GetTextExtentPointWFn realGetTextExtentPointW{};
GetTextExtentPoint32WFn realGetTextExtentPoint32W{};
GetTextExtentExPointWFn realGetTextExtentExPointW{};
decltype(&GetTextExtentPoint32A) realGetTextExtentPoint32A{};
decltype(&DrawTextA) realDrawTextA{};
#if defined(NOTCH_CHINESE_CAPTURE)
decltype(&GetCharWidthW) realGetCharWidthW{};
struct FloatRect final { float x, y, width, height; };
using GdipMeasureFn = int(WINAPI*)(void*, LPCWSTR, int, const void*, const FloatRect*, const void*, FloatRect*, int*, int*);
using GdipDrawFn = int(WINAPI*)(void*, LPCWSTR, int, const void*, const FloatRect*, const void*, const void*);
GdipMeasureFn realGdipMeasureString{};
GdipDrawFn realGdipDrawString{};
decltype(&GetProcAddress) realGetProcAddress{};
#if defined(NOTCH_CHINESE_ENTRY_DIAGNOSTIC)
using CreateLayoutFn = HRESULT (STDMETHODCALLTYPE*)(IDWriteFactory*, const WCHAR*, UINT32,
    IDWriteTextFormat*, FLOAT, FLOAT, IDWriteTextLayout**);
using CreateGdiLayoutFn = HRESULT (STDMETHODCALLTYPE*)(IDWriteFactory*, const WCHAR*, UINT32,
    IDWriteTextFormat*, FLOAT, FLOAT, FLOAT, const DWRITE_MATRIX*, BOOL, IDWriteTextLayout**);
CreateLayoutFn realCreateLayout{};
CreateGdiLayoutFn realCreateGdiLayout{};
IDWriteFactory* observedFactory{};
#endif
#endif

const TranslationDictionary* dictionary{};
std::atomic<bool> enabled{true};
std::atomic<std::size_t> patchedSlots{};
std::atomic<DWORD> displayThread{};
std::mutex patchMutex;
std::mutex fontMutex;
std::map<std::array<unsigned char, sizeof(LOGFONTW)>, HFONT> displayFonts;

struct TextView final {
    LPCWSTR text{};
    int length{};
    bool translated{};
};

HFONT DisplayFont(HDC dc) noexcept {
    try {
        const HGDIOBJ current = GetCurrentObject(dc, OBJ_FONT);
        LOGFONTW definition{};
        if (!current || GetObjectW(current, sizeof(definition), &definition) != sizeof(definition))
            return nullptr;
        if (_wcsicmp(definition.lfFaceName, L"Microsoft YaHei UI") == 0 && definition.lfWidth == 0)
            return reinterpret_cast<HFONT>(current);
        wcscpy_s(definition.lfFaceName, L"Microsoft YaHei UI");
        // A Latin LOGFONT can carry an explicit narrow average glyph width.
        // Carrying it to a CJK face compresses glyphs and disagrees with the
        // natural Chinese menu metrics. Draw and measurement share this font.
        definition.lfWidth = 0;
        definition.lfCharSet = DEFAULT_CHARSET;
        std::array<unsigned char, sizeof(LOGFONTW)> key{};
        std::memcpy(key.data(), &definition, sizeof(definition));
        std::lock_guard lock(fontMutex);
        const auto found = displayFonts.find(key);
        if (found != displayFonts.end()) return found->second;
        // Font handles remain valid while any display thread uses them. Never
        // evict a possibly selected handle; bound growth and use GDI fallback.
        if (displayFonts.size() >= 256) return nullptr;
        const HFONT created = CreateFontIndirectW(&definition);
        if (!created) return nullptr;
        try { displayFonts.emplace(key, created); }
        catch (...) { DeleteObject(created); throw; }
        return created;
    } catch (...) {
        return nullptr;
    }
}

class ScopedDisplayFont final {
    HDC dc_{};
    HGDIOBJ previous_{};

public:
    ScopedDisplayFont(HDC dc, bool translated) noexcept {
        if (!translated) return;
        const HFONT font = DisplayFont(dc);
        if (!font || font == GetCurrentObject(dc, OBJ_FONT)) return;
        const HGDIOBJ previous = SelectObject(dc, font);
        if (!previous || previous == HGDI_ERROR) return;
        dc_ = dc;
        previous_ = previous;
    }

    ~ScopedDisplayFont() {
        if (dc_ && previous_) SelectObject(dc_, previous_);
    }

    ScopedDisplayFont(const ScopedDisplayFont&) = delete;
    ScopedDisplayFont& operator=(const ScopedDisplayFont&) = delete;
};

std::wstring_view BaseName(HMODULE module, wchar_t (&name)[MAX_PATH]) noexcept {
    if (!module) return {};
    const DWORD count = GetModuleBaseNameW(GetCurrentProcess(), module, name, MAX_PATH);
    return !count || count >= MAX_PATH ? std::wstring_view{} : std::wstring_view{name, count};
}

bool ModuleNameIs(std::wstring_view name, const wchar_t* expected) noexcept {
    return !name.empty() && CompareStringOrdinal(name.data(), static_cast<int>(name.size()), expected, -1, TRUE) == CSTR_EQUAL;
}

#if defined(NOTCH_CHINESE_CAPTURE)
std::wstring CaptureBaseName(HMODULE module) {
    wchar_t buffer[MAX_PATH];
    std::wstring name(BaseName(module, buffer));
    std::transform(name.begin(), name.end(), name.begin(),
                   [](wchar_t item) { return static_cast<wchar_t>(towlower(item)); });
    return name;
}
#endif

HMODULE AddressModule(const void* address) noexcept {
    HMODULE module{};
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                          GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                      reinterpret_cast<LPCWSTR>(address), &module);
    return module;
}

bool IsPatchTarget(HMODULE module) {
#if defined(NOTCH_CHINESE_CAPTURE)
    const std::wstring name = CaptureBaseName(module);
#else
    wchar_t buffer[MAX_PATH];
    const auto name = BaseName(module, buffer);
#endif
    if (ModuleNameIs(name, L"mfc140u.dll") || ModuleNameIs(name, L"notch-guicomponents.dll")) return true;
#if defined(NOTCH_CHINESE_TEST)
    if (ModuleNameIs(name, L"notchdisplayboundary.exe")) return true;
#endif
#if defined(NOTCH_CHINESE_CAPTURE)
    if (name.starts_with(L"notch") && (name.ends_with(L".exe") || name.ends_with(L".dll")))
        return true;
#else
    if (ModuleNameIs(name, L"notchlauncher.exe") || ModuleNameIs(name, L"notchindie.exe") ||
        ModuleNameIs(name, L"notchedu.exe") || ModuleNameIs(name, L"notchvfx.exe") || ModuleNameIs(name, L"notchrfx.exe"))
        return true;
#endif
    return false;
}

bool IsScreenDevice(HDC dc) noexcept {
    if (!dc) return false;
    const DWORD previousError = GetLastError();
    const DWORD type = GetObjectType(dc);
    const bool result = (type == OBJ_DC || type == OBJ_MEMDC) &&
                        GetDeviceCaps(dc, TECHNOLOGY) == DT_RASDISPLAY;
    SetLastError(previousError);
    return result;
}

bool CurrentThreadOwnsVisibleWindow() noexcept {
    GUITHREADINFO information{sizeof(information)};
    GetGUIThreadInfo(GetCurrentThreadId(), &information);
    const HWND candidates[] = {information.hwndActive, information.hwndFocus,
                               information.hwndCapture, information.hwndMenuOwner,
                               information.hwndMoveSize};
    for (const HWND window : candidates) {
        if (!window || !IsWindowVisible(window)) continue;
        DWORD process{};
        GetWindowThreadProcessId(window, &process);
        if (process == GetCurrentProcessId()) return true;
    }
    // Buffered UI repaints also occur while another application has focus.
    // Enumerate only this GUI thread's own visible windows, never workers.
    bool visible{};
    EnumThreadWindows(GetCurrentThreadId(), [](HWND window, LPARAM value)->BOOL {
        DWORD process{};
        GetWindowThreadProcessId(window, &process);
        if (process == GetCurrentProcessId() && IsWindowVisible(window)) {
            *reinterpret_cast<bool*>(value) = true;
            return FALSE;
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&visible));
    return visible;
}

bool IsSafeDisplayCaller(const void* returnAddress, HDC dc, bool earlyMenuMeasure = false) noexcept {
    // MFC and GUIComponents are also called from rendering and resource
    // workers. Module identity alone never confers ownership of a display DC.
    if (GetCurrentThreadId() != displayThread.load(std::memory_order_acquire)) return false;
    thread_local HMODULE cachedModule{};
    thread_local int cachedPolicy{};
    const HMODULE module = AddressModule(returnAddress);
    if (module != cachedModule) {
        cachedModule = module;
        wchar_t buffer[MAX_PATH];
        const auto name = BaseName(module, buffer);
        if (ModuleNameIs(name, L"mfc140u.dll") || ModuleNameIs(name, L"notch-guicomponents.dll")) cachedPolicy = 2;
#if defined(NOTCH_CHINESE_TEST)
        else if (ModuleNameIs(name, L"notchdisplayboundary.exe")) cachedPolicy = 2;
#endif
        else if (ModuleNameIs(name, L"notchlauncher.exe") || ModuleNameIs(name, L"notchindie.exe") ||
                 ModuleNameIs(name, L"notchedu.exe") || ModuleNameIs(name, L"notchvfx.exe") || ModuleNameIs(name, L"notchrfx.exe"))
            cachedPolicy = 1;
        else cachedPolicy = 0;
    }
    if (cachedPolicy == 2) return true;
    if (cachedPolicy != 1) return false;
    const DWORD type = GetObjectType(dc);
    if (type == OBJ_DC && WindowFromDC(dc) != nullptr) return true;
    // The menu uses GetDC(nullptr) for layout before it has a window-bound DC.
    // Accept only the known heading measurements on the initialization thread;
    // IsScreenDevice already excludes printer/metafile devices.
    if (earlyMenuMeasure && (type == OBJ_DC || type == OBJ_MEMDC)) return true;
    // Notch double-buffers its native UI in a raster memory DC. Accept that
    // path only on a GUI thread currently owning a visible process window;
    // worker-thread render/export surfaces remain excluded.
    return type == OBJ_MEMDC && CurrentThreadOwnsVisibleWindow();
}

bool ShouldLookup(LPCWSTR text, int length) noexcept {
    if (!text || length <= 0 || length > 65535) return false;
    if (length >= 3 && ((text[0] >= L'A' && text[0] <= L'Z') ||
                        (text[0] >= L'a' && text[0] <= L'z')) &&
        text[1] == L':' && (text[2] == L'\\' || text[2] == L'/')) return false;
    if (length >= 2 && text[0] == L'\\' && text[1] == L'\\') return false;
    bool latin = false;
    for (int index = 0; index < length; ++index) {
        const wchar_t value = text[index];
        if (!value) return false;
        // Mixed-language dynamic captions still contain an English command
        // prefix. Exact/template matching preserves the captured user text.
        if ((value >= L'A' && value <= L'Z') || (value >= L'a' && value <= L'z')) latin = true;
    }
    return latin;
}

#if defined(NOTCH_CHINESE_CAPTURE)
std::mutex captureMutex;
std::set<std::wstring> captured;
std::wstring capturePath;

std::string Utf8(std::wstring_view value) {
    if (value.empty()) return {};
    const int count = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
                                          static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    if (count <= 0) return {};
    std::string result(static_cast<std::size_t>(count), '\0');
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
                            static_cast<int>(value.size()), result.data(), count, nullptr, nullptr) != count)
        return {};
    return result;
}

std::string JsonEscape(std::wstring_view value) {
    const std::string source = Utf8(value);
    std::string result;
    result.reserve(source.size() + 8);
    for (const unsigned char item : source) {
        switch (item) {
            case '\\': result += "\\\\"; break;
            case '"': result += "\\\""; break;
            case '\b': result += "\\b"; break;
            case '\f': result += "\\f"; break;
            case '\n': result += "\\n"; break;
            case '\r': result += "\\r"; break;
            case '\t': result += "\\t"; break;
            default:
                if (item < 0x20) {
                    static constexpr char hex[] = "0123456789abcdef";
                    result += "\\u00";
                    result += hex[item >> 4u];
                    result += hex[item & 15u];
                } else result.push_back(static_cast<char>(item));
        }
    }
    return result;
}

void Capture(std::wstring_view api, LPCWSTR text, int length, const void* returnAddress, HDC dc) noexcept {
    if (capturePath.empty() || !ShouldLookup(text, length)) return;
    try {
        const HMODULE caller = AddressModule(returnAddress);
        const std::wstring module = CaptureBaseName(caller);
        std::wstring key(module);
        key.push_back(L'\0');
        key.append(api);
        key.push_back(L'\0');
        key.append(text, static_cast<std::size_t>(length));
        std::lock_guard lock(captureMutex);
        if (!captured.emplace(std::move(key)).second) return;
        const DWORD type = GetObjectType(dc);
        LOGFONTW definition{};
        const HGDIOBJ font = GetCurrentObject(dc, OBJ_FONT);
        const bool hasFont = font && GetObjectW(font, sizeof(definition), &definition) == sizeof(definition);
        SIZE extent{};
        const bool measured = realGetTextExtentPoint32W && realGetTextExtentPoint32W(dc, text, length, &extent);
        std::string line = "{\"pid\":" + std::to_string(GetCurrentProcessId()) +
            ",\"tid\":" + std::to_string(GetCurrentThreadId()) +
            ",\"api\":\"" + JsonEscape(api) + "\",\"module\":\"" + JsonEscape(module) +
            "\",\"dcType\":" + std::to_string(type) +
            ",\"callerRva\":" + std::to_string(reinterpret_cast<ULONG_PTR>(returnAddress) - reinterpret_cast<ULONG_PTR>(caller)) +
            ",\"fontHeight\":" + std::to_string(hasFont ? definition.lfHeight : 0) +
            ",\"fontWidth\":" + std::to_string(hasFont ? definition.lfWidth : 0) +
            ",\"fontFace\":\"" + JsonEscape(hasFont ? definition.lfFaceName : L"") +
            "\",\"measuredWidth\":" + std::to_string(measured ? extent.cx : -1) + ",\"text\":\"" +
            JsonEscape(std::wstring_view(text, static_cast<std::size_t>(length))) + "\"}\r\n";
        HANDLE file = CreateFileW(capturePath.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                  nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            DWORD written{};
            WriteFile(file, line.data(), static_cast<DWORD>(line.size()), &written, nullptr);
            CloseHandle(file);
        }
    } catch (...) {
    }
}
#endif

TextView DisplayText(HDC dc, LPCWSTR text, int length, const void* returnAddress,
                     std::wstring_view api, std::wstring& resolved, bool mnemonicPrefix = false) noexcept {
    if (length == -1 && text) length = static_cast<int>(wcsnlen_s(text, 65536));
    const TextView original{text, length, false};
    if (!text || !ShouldLookup(text, length)) return original;
#if defined(NOTCH_CHINESE_CAPTURE)
    (void)resolved;
    (void)mnemonicPrefix;
    Capture(api, text, length, returnAddress, dc);
    return original;
#else
    (void)api;
    const std::wstring_view source(text, static_cast<std::size_t>(length));
    const bool heading = menu_controls::Heading(source);
    const bool earlyMenuMeasure = heading && (api.find(L"Extent") != api.npos || api.find(L"Measure") != api.npos);
    if (!enabled.load(std::memory_order_relaxed) || !dictionary || !IsScreenDevice(dc) ||
        !IsSafeDisplayCaller(returnAddress, dc, earlyMenuMeasure)) return original;
    const std::wstring* translated = dictionary->Find(source);
    if (translated && *translated != source)
        return {translated->c_str(), static_cast<int>(translated->size()), true};
    if (!dictionary->Resolve(source, resolved)) {
        // Keyboard-opened Win32 menus pass a leading mnemonic marker that
        // DrawText consumes. Literal-ampersand drawing keeps its original path.
        if (!mnemonicPrefix || source.size() < 2 || source.front() != L'&' || source[1] == L'&' ||
            !dictionary->Resolve(source.substr(1), resolved)) return original;
    }
    return {resolved.c_str(), static_cast<int>(resolved.size()), true};
#endif
}

#if !defined(NOTCH_CHINESE_CAPTURE)
bool MenuHeadingAllowed(HDC dc, std::wstring_view source, const void* caller) noexcept {
    return dictionary && menu_controls::Heading(source) && IsScreenDevice(dc) &&
        IsSafeDisplayCaller(caller, dc, true) && menu_controls::OwnsMenuLayout();
}

bool MeasureCaption(HDC dc, std::wstring_view caption, SIZE& size) noexcept {
    return realGetTextExtentPoint32W(dc, caption.data(), static_cast<int>(caption.size()), &size) &&
        size.cx>0 && size.cy>0 && size.cx<32768 && size.cy<32768;
}

bool MeasureHelp(HDC dc, menu_controls::HelpMetrics& metrics) noexcept {
    // Reserve the difference after the last heading. The pointer stays on
    // the same control while the five native headings take their own widths.
    LONG englishRow{}, chineseRow{};
    for (const auto caption : menu_controls::headings) {
        SIZE extent{};
        if (!MeasureCaption(dc, caption, extent)) return false;
        englishRow += extent.cx;
    }
    const ScopedDisplayFont font(dc, true);
    for (const auto caption : menu_controls::headings) {
        SIZE extent{};
        const auto* label = dictionary->Find(caption);
        if (!MeasureCaption(dc, label ? std::wstring_view(*label) : caption, extent)) return false;
        chineseRow += extent.cx;
    }
    SIZE english{}, chinese{}, language{}, author{};
    if (!MeasureCaption(dc, menu_controls::englishHelp, english) ||
        !MeasureCaption(dc, menu_controls::chineseHelp, chinese) ||
        !MeasureCaption(dc, menu_controls::languageLabel, language) ||
        !MeasureCaption(dc, menu_controls::authorLabel, author)) return false;
    const LONG height = (std::max)({english.cy, chinese.cy, language.cy, author.cy});
    const LONG inset = (std::max)(2L, height / 4);
    const LONG row = (std::max)(englishRow + english.cx, chineseRow + chinese.cx);
    const bool enabledChinese = DisplayTranslationEnabled();
    const LONG help = enabledChinese ? chinese.cx : english.cx;
    const LONG spacer = row - (enabledChinese ? chineseRow : englishRow) - help;
    metrics = {help + spacer + inset * 2,
        language.cx + inset * 2, author.cx + inset * 2, height, inset, spacer};
    return true;
}

bool MenuHeadingExtent(HDC dc, std::wstring_view source, const void* caller, LPSIZE size) noexcept {
    if (!size || !MenuHeadingAllowed(dc, source, caller)) return false;
    if (menu_controls::Help(source)) {
        menu_controls::HelpMetrics metrics;
        if (!MeasureHelp(dc, metrics)) return false;
        *size = {metrics.heading + metrics.language + metrics.author, metrics.height};
        return true;
    }
    if (source.starts_with(L"&")) source.remove_prefix(1);
    const auto* translated = DisplayTranslationEnabled() ? dictionary->Find(source) : nullptr;
    const ScopedDisplayFont font(dc, translated != nullptr);
    return MeasureCaption(dc, translated ? std::wstring_view(*translated) : source, *size);
}

std::wstring_view ShortHeading(LPCWSTR text, int count) noexcept {
    if (!text || count < -1 || count > 8) return {};
    const auto length = count == -1 ? wcsnlen_s(text, 9) : static_cast<size_t>(count);
    return length <= 8 ? std::wstring_view{text, length} : std::wstring_view{};
}

bool HandleHeadingDraw(HDC dc, std::wstring_view source, const void* caller, LPRECT rect,
    UINT format, int& result) noexcept {
    constexpr UINT complex = DT_WORDBREAK | DT_EXPANDTABS | DT_TABSTOP | DT_EXTERNALLEADING |
        DT_MODIFYSTRING | DT_END_ELLIPSIS | DT_PATH_ELLIPSIS | DT_WORD_ELLIPSIS | DT_EDITCONTROL |
        DT_INTERNAL | DT_PREFIXONLY;
    if (!rect || source.empty() || (format & complex) ||
        ((format & DT_NOPREFIX) && source.starts_with(L"&"))) return false;
    if (format & DT_CALCRECT) {
        SIZE extent{};
        if (!MenuHeadingExtent(dc, source, caller, &extent) ||
            rect->left > MAXLONG - extent.cx || rect->top > MAXLONG - extent.cy) return false;
        rect->right = rect->left + extent.cx;
        rect->bottom = rect->top + extent.cy;
        result = extent.cy;
        return true;
    }
    if (rect->top < 0 || rect->top > 100 || !menu_controls::Help(source) ||
        !MenuHeadingAllowed(dc, source, caller)) return false;
    const HWND owner = menu_controls::HelpOwner(dc);
    if (!owner) return false;
    menu_controls::HelpMetrics metrics;
    menu_controls::Geometry geometry;
    if (!MeasureHelp(dc, metrics) || !menu_controls::PlaceHelp(owner, *rect, metrics, geometry)) return false;
    const ScopedDisplayFont font(dc, true);
    if (!menu_controls::PaintControls(dc, geometry, metrics, DisplayTranslationEnabled(), realDrawTextW, result))
        return false;
    menu_controls::PublishGeometry(dc, geometry);
    return true;
}
#endif

int WINAPI HookDrawTextW(HDC dc, LPCWSTR text, int count, LPRECT rect, UINT format) {
    // A writable text buffer is part of the host's API result. Keep that
    // operation on the original buffer with its original flags and count.
    if (format & DT_MODIFYSTRING) return realDrawTextW(dc, text, count, rect, format);
#if !defined(NOTCH_CHINESE_CAPTURE)
    int headingResult{};
    if (HandleHeadingDraw(dc, ShortHeading(text,count), _ReturnAddress(), rect, format, headingResult)) return headingResult;
#endif
    std::wstring resolved;
    const TextView value = DisplayText(dc, text, count, _ReturnAddress(), (format & DT_CALCRECT) ? L"DrawTextWMeasure" : L"DrawTextW", resolved, !(format & DT_NOPREFIX));
    const ScopedDisplayFont font(dc, value.translated);
    return realDrawTextW(dc, value.text, value.translated ? value.length : count, rect, format);
}

bool AsciiSource(LPCSTR text, int count, std::wstring& source) {
    if (!text) return false;
    if (count == -1) count = static_cast<int>(strnlen_s(text, 65536));
    if (count <= 0 || count > 2048) return false;
    source.reserve(static_cast<std::size_t>(count));
    for (int index = 0; index < count; ++index) {
        const auto value = static_cast<unsigned char>(text[index]);
        if (!value || value > 127) return false; // preserve the host's ACP semantics
        source.push_back(static_cast<wchar_t>(value));
    }
    return true;
}

BOOL WINAPI HookGetTextExtentPoint32A(HDC dc, LPCSTR text, int count, LPSIZE size) {
#if defined(NOTCH_CHINESE_CAPTURE)
    constexpr std::wstring_view marker = L"ANSI measurement entry";
    Capture(L"GetTextExtentPoint32AEntered", marker.data(), static_cast<int>(marker.size()), _ReturnAddress(), dc);
#endif
    try {
        std::wstring source;
        if (AsciiSource(text, count, source)) {
#if !defined(NOTCH_CHINESE_CAPTURE)
            if (MenuHeadingExtent(dc, source, _ReturnAddress(), size)) return TRUE;
#endif
            std::wstring resolved;
            const TextView value = DisplayText(dc, source.data(), static_cast<int>(source.size()),
                                              _ReturnAddress(), L"GetTextExtentPoint32A", resolved);
            if (value.translated) {
                const ScopedDisplayFont font(dc, true);
                return realGetTextExtentPoint32W(dc, value.text, value.length, size);
            }
        }
    } catch (...) {}
    return realGetTextExtentPoint32A(dc, text, count, size);
}

int WINAPI HookDrawTextA(HDC dc, LPCSTR text, int count, LPRECT rect, UINT format) {
    if (format & DT_MODIFYSTRING) return realDrawTextA(dc, text, count, rect, format);
    try {
        std::wstring source;
        if (AsciiSource(text, count, source)) {
#if !defined(NOTCH_CHINESE_CAPTURE)
            int headingResult{};
            if (HandleHeadingDraw(dc, source, _ReturnAddress(), rect, format, headingResult)) return headingResult;
#endif
            std::wstring resolved;
            const TextView value = DisplayText(dc, source.data(), static_cast<int>(source.size()),
                                              _ReturnAddress(), (format & DT_CALCRECT) ? L"DrawTextAMeasure" : L"DrawTextA", resolved, !(format & DT_NOPREFIX));
            if (value.translated) {
                const ScopedDisplayFont font(dc, true);
                return realDrawTextW(dc, value.text, value.length, rect, format);
            }
        }
    } catch (...) {}
    return realDrawTextA(dc, text, count, rect, format);
}

int WINAPI HookDrawTextExW(HDC dc, LPWSTR text, int count, LPRECT rect, UINT format,
                           LPDRAWTEXTPARAMS parameters) {
    if (format & DT_MODIFYSTRING) return realDrawTextExW(dc, text, count, rect, format, parameters);
#if !defined(NOTCH_CHINESE_CAPTURE)
    if (parameters) return realDrawTextExW(dc, text, count, rect, format, parameters);
    int headingResult{};
    if (HandleHeadingDraw(dc, ShortHeading(text,count), _ReturnAddress(), rect, format, headingResult)) return headingResult;
#endif
    std::wstring resolved;
    const TextView value = DisplayText(dc, text, count, _ReturnAddress(), (format & DT_CALCRECT) ? L"DrawTextExWMeasure" : L"DrawTextExW", resolved, !(format & DT_NOPREFIX));
    const ScopedDisplayFont font(dc, value.translated);
    return realDrawTextExW(dc, const_cast<LPWSTR>(value.text), value.translated ? value.length : count, rect, format, parameters);
}

BOOL WINAPI HookTextOutW(HDC dc, int x, int y, LPCWSTR text, int count) {
    std::wstring resolved;
    const TextView value = DisplayText(dc, text, count, _ReturnAddress(), L"TextOutW", resolved);
    const ScopedDisplayFont font(dc, value.translated);
    return realTextOutW(dc, x, y, value.text, value.length);
}

BOOL WINAPI HookExtTextOutW(HDC dc, int x, int y, UINT options, const RECT* rect,
                            LPCWSTR text, UINT count, const INT* spacing) {
    if ((options & ETO_GLYPH_INDEX) || count > 65535)
        return realExtTextOutW(dc, x, y, options, rect, text, count, spacing);
    std::wstring resolved;
    const TextView value = DisplayText(dc, text, static_cast<int>(count), _ReturnAddress(), L"ExtTextOutW", resolved);
    const ScopedDisplayFont font(dc, value.translated);
    return realExtTextOutW(dc, x, y, options, rect, value.text, static_cast<UINT>(value.length),
                           value.text == text ? spacing : nullptr);
}

LONG WINAPI HookTabbedTextOutW(HDC dc, int x, int y, LPCWSTR text, int count, int tabCount,
                               const INT* tabs, int tabOrigin) {
    std::wstring resolved;
    const TextView value = DisplayText(dc, text, count, _ReturnAddress(), L"TabbedTextOutW", resolved);
    const ScopedDisplayFont font(dc, value.translated);
    return realTabbedTextOutW(dc, x, y, value.text, value.length, tabCount, tabs, tabOrigin);
}

DWORD WINAPI HookGetTabbedTextExtentW(HDC dc, LPCWSTR text, int count, int tabCount,
                                      const INT* tabs) {
    std::wstring resolved;
    const TextView value = DisplayText(dc, text, count, _ReturnAddress(), L"GetTabbedTextExtentW", resolved);
    const ScopedDisplayFont font(dc, value.translated);
    return realGetTabbedTextExtentW(dc, value.text, value.length, tabCount, tabs);
}

BOOL WINAPI HookGetTextExtentPointW(HDC dc, LPCWSTR text, int count, LPSIZE size) {
#if defined(NOTCH_CHINESE_CAPTURE)
    constexpr std::wstring_view marker = L"Unicode measurement entry";
    Capture(L"GetTextExtentPointWEntered", marker.data(), static_cast<int>(marker.size()), _ReturnAddress(), dc);
#endif
#if !defined(NOTCH_CHINESE_CAPTURE)
    if (MenuHeadingExtent(dc, ShortHeading(text,count), _ReturnAddress(), size)) return TRUE;
#endif
    std::wstring resolved;
    const TextView value = DisplayText(dc, text, count, _ReturnAddress(), L"GetTextExtentPointW", resolved);
    const ScopedDisplayFont font(dc, value.translated);
    return realGetTextExtentPointW(dc, value.text, value.length, size);
}

BOOL WINAPI HookGetTextExtentPoint32W(HDC dc, LPCWSTR text, int count, LPSIZE size) {
#if defined(NOTCH_CHINESE_CAPTURE)
    constexpr std::wstring_view marker = L"Unicode measurement entry";
    Capture(L"GetTextExtentPoint32WEntered", marker.data(), static_cast<int>(marker.size()), _ReturnAddress(), dc);
#endif
#if !defined(NOTCH_CHINESE_CAPTURE)
    if (MenuHeadingExtent(dc, ShortHeading(text,count), _ReturnAddress(), size)) return TRUE;
#endif
    std::wstring resolved;
    const TextView value = DisplayText(dc, text, count, _ReturnAddress(), L"GetTextExtentPoint32W", resolved);
    const ScopedDisplayFont font(dc, value.translated);
    return realGetTextExtentPoint32W(dc, value.text, value.length, size);
}

BOOL WINAPI HookGetTextExtentExPointW(HDC dc, LPCWSTR text, int count, int maximumExtent,
                                      LPINT fit, LPINT dx, LPSIZE size) {
#if defined(NOTCH_CHINESE_CAPTURE)
    constexpr std::wstring_view marker = L"extended measurement entry";
    Capture(L"GetTextExtentExPointWEntered", marker.data(), static_cast<int>(marker.size()), _ReturnAddress(), dc);
#endif
    // The caller owns fit/dx arrays sized for the English source. Never change
    // the character count while those arrays are requested.
    if (fit || dx) return realGetTextExtentExPointW(dc, text, count, maximumExtent, fit, dx, size);
#if !defined(NOTCH_CHINESE_CAPTURE)
    if (MenuHeadingExtent(dc, ShortHeading(text,count), _ReturnAddress(), size)) return TRUE;
#endif
    std::wstring resolved;
    const TextView value = DisplayText(dc, text, count, _ReturnAddress(), L"GetTextExtentExPointW", resolved);
    const ScopedDisplayFont font(dc, value.translated);
    return realGetTextExtentExPointW(dc, value.text, value.length, maximumExtent, fit, dx, size);
}

struct Replacement final {
    const char* name;
    void* original;
    void* hook;
};

#if defined(NOTCH_CHINESE_CAPTURE)
int WINAPI HookGdipMeasureString(void* graphics, LPCWSTR text, int count, const void* font,
    const FloatRect* layout, const void* format, FloatRect* bounds, int* fitted, int* lines) {
    const int result = realGdipMeasureString(graphics, text, count, font, layout, format, bounds, fitted, lines);
    const int length = count == -1 && text ? static_cast<int>(wcsnlen_s(text, 65536)) : count;
    Capture(L"GdipMeasureString", text, length, _ReturnAddress(), nullptr);
    return result;
}

int WINAPI HookGdipDrawString(void* graphics, LPCWSTR text, int count, const void* font,
    const FloatRect* layout, const void* format, const void* brush) {
    const int length = count == -1 && text ? static_cast<int>(wcsnlen_s(text, 65536)) : count;
    Capture(L"GdipDrawString", text, length, _ReturnAddress(), nullptr);
    return realGdipDrawString(graphics, text, count, font, layout, format, brush);
}

BOOL WINAPI HookGetCharWidthW(HDC dc, UINT first, UINT last, LPINT widths) {
    const BOOL result = realGetCharWidthW(dc, first, last, widths);
    try {
        LOGFONTW font{};
        GetObjectW(GetCurrentObject(dc, OBJ_FONT), sizeof(font), &font);
        const std::wstring label = L"character widths " + std::to_wstring(first) + L"-" +
            std::to_wstring(last) + L" (" + font.lfFaceName + L")";
        Capture(L"GetCharWidthW", label.c_str(), static_cast<int>(label.size()), _ReturnAddress(), dc);
    } catch (...) {}
    return result;
}
#endif

#if defined(NOTCH_CHINESE_CAPTURE)
void CaptureImport(HMODULE module, const char* name, void* actual, void* expected, bool changed) noexcept {
    if (capturePath.empty()) return;
    try {
        const std::wstring owner = CaptureBaseName(module);
        std::wstring api;
        for (const char* value = name; *value; ++value) api.push_back(static_cast<wchar_t>(*value));
        std::lock_guard lock(captureMutex);
        if (!captured.emplace(L"@import:" + owner + L":" + api).second) return;
        const std::string line = "{\"kind\":\"import\",\"module\":\"" + JsonEscape(owner) +
            "\",\"api\":\"" + JsonEscape(api) + "\",\"actualModule\":\"" +
            JsonEscape(CaptureBaseName(AddressModule(actual))) + "\",\"expectedModule\":\"" +
            JsonEscape(CaptureBaseName(AddressModule(expected))) + "\",\"changed\":" +
            (changed ? "true" : "false") + "}\r\n";
        HANDLE file = CreateFileW(capturePath.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                  nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            DWORD written{};
            WriteFile(file, line.data(), static_cast<DWORD>(line.size()), &written, nullptr);
            CloseHandle(file);
        }
    } catch (...) {}
}

FARPROC WINAPI HookGetProcAddress(HMODULE module, LPCSTR name) {
    const FARPROC result = realGetProcAddress(module, name);
    const DWORD error = GetLastError();
    if (reinterpret_cast<ULONG_PTR>(name) > 65535) {
        if (strcmp(name, "GetTextExtentPoint32W") == 0 || strcmp(name, "GetTextExtentPoint32A") == 0 ||
            strcmp(name, "GdipMeasureString") == 0 || strcmp(name, "GdipDrawString") == 0 ||
            strcmp(name, "DWriteCreateFactory") == 0) {
            try {
                const std::string label = "dynamic:" + std::string(name);
                CaptureImport(AddressModule(_ReturnAddress()), label.c_str(), reinterpret_cast<void*>(result),
                              reinterpret_cast<void*>(result), false);
            } catch (...) {}
        }
    }
    SetLastError(error);
    return result;
}
#endif

bool PatchSlot(void** slot, void* expected, void* hook) noexcept {
    if (!slot || !expected || !hook) return false;
    // A locked compare/exchange is a write operation even when the comparison
    // fails, so it must not be used to inspect the normally read-only IAT page.
    void* current = *slot;
    if (current == hook) return false;
    if (current != expected) return false;
    DWORD oldProtection{};
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &oldProtection)) return false;
    const bool changed = InterlockedCompareExchangePointer(slot, hook, expected) == expected;
    DWORD ignored{};
    VirtualProtect(slot, sizeof(void*), oldProtection, &ignored);
    FlushInstructionCache(GetCurrentProcess(), slot, sizeof(void*));
    return changed;
}

template <typename T>
T* Rva(unsigned char* image, std::size_t imageSize, DWORD rva, std::size_t bytes = sizeof(T)) noexcept {
    if (!rva || rva > imageSize || bytes > imageSize - rva) return nullptr;
    return reinterpret_cast<T*>(image + rva);
}

std::size_t PatchModule(HMODULE module) {
    if (!module || !IsPatchTarget(module)) return 0;
    HMODULE retained{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
            reinterpret_cast<LPCWSTR>(module), &retained)) return 0;
    struct Reference {
        HMODULE module;
        ~Reference() { FreeLibrary(module); }
    } reference{retained};
    if (retained != module) return 0;
    auto* image = reinterpret_cast<unsigned char*>(module);
    MODULEINFO mapped{};
    MEMORY_BASIC_INFORMATION header{};
    if (!GetModuleInformation(GetCurrentProcess(), module, &mapped, sizeof(mapped)) ||
        !VirtualQuery(image, &header, sizeof(header)) || header.State != MEM_COMMIT ||
        header.AllocationBase != module || (header.Protect & (PAGE_NOACCESS | PAGE_GUARD)) ||
        header.RegionSize < sizeof(IMAGE_DOS_HEADER)) return 0;
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(image);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < static_cast<LONG>(sizeof(*dos)) ||
        sizeof(IMAGE_NT_HEADERS64) > header.RegionSize ||
        static_cast<std::size_t>(dos->e_lfanew) > header.RegionSize - sizeof(IMAGE_NT_HEADERS64))
        return 0;
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(image + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
        nt->FileHeader.SizeOfOptionalHeader < sizeof(IMAGE_OPTIONAL_HEADER64) ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
        nt->OptionalHeader.NumberOfRvaAndSizes <= IMAGE_DIRECTORY_ENTRY_IMPORT ||
        nt->OptionalHeader.SizeOfImage > mapped.SizeOfImage)
        return 0;
    const std::size_t imageSize = nt->OptionalHeader.SizeOfImage;
    const auto& directoryEntry = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (directoryEntry.Size < sizeof(IMAGE_IMPORT_DESCRIPTOR)) return 0;
    auto* descriptor = Rva<IMAGE_IMPORT_DESCRIPTOR>(image, imageSize, directoryEntry.VirtualAddress, directoryEntry.Size);
    if (!descriptor) return 0;
    const std::size_t descriptorCount = std::min<std::size_t>(4096,
        directoryEntry.Size / sizeof(IMAGE_IMPORT_DESCRIPTOR));
    const Replacement user[] = {
        {"DrawTextA", reinterpret_cast<void*>(realDrawTextA), reinterpret_cast<void*>(&HookDrawTextA)},
        {"DrawTextW", reinterpret_cast<void*>(realDrawTextW), reinterpret_cast<void*>(&HookDrawTextW)},
        {"DrawTextExW", reinterpret_cast<void*>(realDrawTextExW), reinterpret_cast<void*>(&HookDrawTextExW)},
        {"TabbedTextOutW", reinterpret_cast<void*>(realTabbedTextOutW), reinterpret_cast<void*>(&HookTabbedTextOutW)},
        {"GetTabbedTextExtentW", reinterpret_cast<void*>(realGetTabbedTextExtentW), reinterpret_cast<void*>(&HookGetTabbedTextExtentW)},
    };
    const Replacement gdi[] = {
#if defined(NOTCH_CHINESE_CAPTURE)
        {"GetCharWidthW", reinterpret_cast<void*>(realGetCharWidthW), reinterpret_cast<void*>(&HookGetCharWidthW)},
#endif
        {"GetTextExtentPoint32A", reinterpret_cast<void*>(realGetTextExtentPoint32A), reinterpret_cast<void*>(&HookGetTextExtentPoint32A)},
        {"TextOutW", reinterpret_cast<void*>(realTextOutW), reinterpret_cast<void*>(&HookTextOutW)},
        {"ExtTextOutW", reinterpret_cast<void*>(realExtTextOutW), reinterpret_cast<void*>(&HookExtTextOutW)},
        {"GetTextExtentPointW", reinterpret_cast<void*>(realGetTextExtentPointW), reinterpret_cast<void*>(&HookGetTextExtentPointW)},
        {"GetTextExtentPoint32W", reinterpret_cast<void*>(realGetTextExtentPoint32W), reinterpret_cast<void*>(&HookGetTextExtentPoint32W)},
        {"GetTextExtentExPointW", reinterpret_cast<void*>(realGetTextExtentExPointW), reinterpret_cast<void*>(&HookGetTextExtentExPointW)},
    };
#if defined(NOTCH_CHINESE_CAPTURE)
    const Replacement gdiplus[] = {
        {"GdipMeasureString", reinterpret_cast<void*>(realGdipMeasureString), reinterpret_cast<void*>(&HookGdipMeasureString)},
        {"GdipDrawString", reinterpret_cast<void*>(realGdipDrawString), reinterpret_cast<void*>(&HookGdipDrawString)},
    };
    const Replacement kernel[] = {
        {"GetProcAddress", reinterpret_cast<void*>(realGetProcAddress), reinterpret_cast<void*>(&HookGetProcAddress)},
    };
#endif
    std::size_t changed{};
    for (std::size_t index = 0; index < descriptorCount; ++index, ++descriptor) {
        if (!descriptor->Name) break;
        const char* library = Rva<char>(image, imageSize, descriptor->Name, 1);
        if (!library) break;
        const std::size_t libraryLimit = imageSize - descriptor->Name;
        if (strnlen_s(library, libraryLimit) == libraryLimit) break;
        const Replacement* replacements{};
        std::size_t replacementCount{};
        if (_stricmp(library, "USER32.dll") == 0) {
            replacements = user;
            replacementCount = std::size(user);
        } else if (_stricmp(library, "GDI32.dll") == 0) {
            replacements = gdi;
            replacementCount = std::size(gdi);
        }
#if defined(NOTCH_CHINESE_CAPTURE)
        else if (_stricmp(library, "gdiplus.dll") == 0) {
            replacements = gdiplus;
            replacementCount = std::size(gdiplus);
        }
        else if (_stricmp(library, "kernel32.dll") == 0) {
            replacements = kernel;
            replacementCount = std::size(kernel);
        }
#endif
        else continue;
        if (!descriptor->OriginalFirstThunk || !descriptor->FirstThunk) continue;
        auto* names = Rva<IMAGE_THUNK_DATA64>(image, imageSize, descriptor->OriginalFirstThunk);
        auto* slots = Rva<IMAGE_THUNK_DATA64>(image, imageSize, descriptor->FirstThunk);
        if (!names || !slots) continue;
        const std::size_t maximum = std::min(
            (imageSize - descriptor->OriginalFirstThunk) / sizeof(IMAGE_THUNK_DATA64),
            (imageSize - descriptor->FirstThunk) / sizeof(IMAGE_THUNK_DATA64));
        for (std::size_t thunk = 0; thunk < maximum && names[thunk].u1.AddressOfData; ++thunk) {
            if (IMAGE_SNAP_BY_ORDINAL64(names[thunk].u1.Ordinal)) continue;
            if (names[thunk].u1.AddressOfData > MAXDWORD) break;
            const DWORD importRva = static_cast<DWORD>(names[thunk].u1.AddressOfData);
            auto* import = Rva<IMAGE_IMPORT_BY_NAME>(image, imageSize,
                                                    importRva, 3);
            if (!import) break;
            const DWORD nameRva = importRva + static_cast<DWORD>(offsetof(IMAGE_IMPORT_BY_NAME, Name));
            const std::size_t nameLimit = imageSize - nameRva;
            const char* importName = reinterpret_cast<const char*>(import->Name);
            if (strnlen_s(importName, nameLimit) == nameLimit) break;
            for (std::size_t item = 0; item < replacementCount; ++item) {
                if (strcmp(importName, replacements[item].name) != 0)
                    continue;
                auto** slot = reinterpret_cast<void**>(&slots[thunk].u1.Function);
                void* before = *slot;
                const bool patched = PatchSlot(slot, replacements[item].original, replacements[item].hook);
                if (patched) ++changed;
#if defined(NOTCH_CHINESE_CAPTURE)
                CaptureImport(module, importName, before, replacements[item].original, patched);
#else
                (void)before;
#endif
                break;
            }
        }
    }
    return changed;
}

#if defined(NOTCH_CHINESE_CAPTURE) && defined(NOTCH_CHINESE_ENTRY_DIAGNOSTIC)
HRESULT STDMETHODCALLTYPE HookCreateLayout(IDWriteFactory* factory, const WCHAR* text, UINT32 length,
    IDWriteTextFormat* format, FLOAT width, FLOAT height, IDWriteTextLayout** layout) {
    const DWORD previousError = GetLastError();
    if (length <= 65535) Capture(L"DirectWriteCreateTextLayout", text, static_cast<int>(length), _ReturnAddress(), nullptr);
    SetLastError(previousError);
    return realCreateLayout(factory, text, length, format, width, height, layout);
}
HRESULT STDMETHODCALLTYPE HookCreateGdiLayout(IDWriteFactory* factory, const WCHAR* text, UINT32 length,
    IDWriteTextFormat* format, FLOAT width, FLOAT height, FLOAT dip, const DWRITE_MATRIX* transform,
    BOOL natural, IDWriteTextLayout** layout) {
    const DWORD previousError = GetLastError();
    if (length <= 65535) Capture(L"DirectWriteCreateGdiCompatibleTextLayout", text, static_cast<int>(length), _ReturnAddress(), nullptr);
    SetLastError(previousError);
    return realCreateGdiLayout(factory, text, length, format, width, height, dip, transform, natural, layout);
}

bool InstallEntryDiagnostic(std::wstring& error) {
    if (MH_Initialize() != MH_OK) { error = L"入口诊断初始化失败"; return false; }
    struct Entry { void* target; void* hook; void** original; };
    std::vector<Entry> entries = {
        {reinterpret_cast<void*>(realGetTextExtentPoint32W), reinterpret_cast<void*>(&HookGetTextExtentPoint32W), reinterpret_cast<void**>(&realGetTextExtentPoint32W)},
        {reinterpret_cast<void*>(realGetTextExtentPoint32A), reinterpret_cast<void*>(&HookGetTextExtentPoint32A), reinterpret_cast<void**>(&realGetTextExtentPoint32A)},
        {reinterpret_cast<void*>(realGetTextExtentPointW), reinterpret_cast<void*>(&HookGetTextExtentPointW), reinterpret_cast<void**>(&realGetTextExtentPointW)},
        {reinterpret_cast<void*>(realGetTextExtentExPointW), reinterpret_cast<void*>(&HookGetTextExtentExPointW), reinterpret_cast<void**>(&realGetTextExtentExPointW)},
        {reinterpret_cast<void*>(realDrawTextW), reinterpret_cast<void*>(&HookDrawTextW), reinterpret_cast<void**>(&realDrawTextW)},
        {reinterpret_cast<void*>(realDrawTextA), reinterpret_cast<void*>(&HookDrawTextA), reinterpret_cast<void**>(&realDrawTextA)},
        {reinterpret_cast<void*>(realDrawTextExW), reinterpret_cast<void*>(&HookDrawTextExW), reinterpret_cast<void**>(&realDrawTextExW)},
        {reinterpret_cast<void*>(realTextOutW), reinterpret_cast<void*>(&HookTextOutW), reinterpret_cast<void**>(&realTextOutW)},
        {reinterpret_cast<void*>(realExtTextOutW), reinterpret_cast<void*>(&HookExtTextOutW), reinterpret_cast<void**>(&realExtTextOutW)},
    };
    if (bridge::originalContext) entries.push_back({reinterpret_cast<void*>(bridge::originalContext),
        reinterpret_cast<void*>(&bridge::ContextHook), reinterpret_cast<void**>(&bridge::originalContext)});
    if (bridge::makeNumber) entries.push_back({reinterpret_cast<void*>(bridge::makeNumber),
        reinterpret_cast<void*>(&bridge::ObserveNumber), reinterpret_cast<void**>(&bridge::makeNumber)});
if (HMODULE write = GetModuleHandleW(L"dwrite.dll")) {
        using CreateFactoryFn = HRESULT (WINAPI*)(DWRITE_FACTORY_TYPE, REFIID, IUnknown**);
        const auto create = reinterpret_cast<CreateFactoryFn>(GetProcAddress(write, "DWriteCreateFactory"));
        if (create && SUCCEEDED(create(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                       reinterpret_cast<IUnknown**>(&observedFactory)))) {
            auto** table = *reinterpret_cast<void***>(observedFactory);
            realCreateLayout = reinterpret_cast<CreateLayoutFn>(table[18]);
            realCreateGdiLayout = reinterpret_cast<CreateGdiLayoutFn>(table[19]);
            entries.push_back({table[18], reinterpret_cast<void*>(&HookCreateLayout), reinterpret_cast<void**>(&realCreateLayout)});
            entries.push_back({table[19], reinterpret_cast<void*>(&HookCreateGdiLayout), reinterpret_cast<void**>(&realCreateGdiLayout)});
            CaptureImport(GetModuleHandleW(nullptr), "IDWriteFactory::CreateTextLayout", table[18], table[18], true);
        }
    }
if (realGdipMeasureString && realGdipDrawString) {
        entries.push_back({reinterpret_cast<void*>(realGdipMeasureString), reinterpret_cast<void*>(&HookGdipMeasureString), reinterpret_cast<void**>(&realGdipMeasureString)});
        entries.push_back({reinterpret_cast<void*>(realGdipDrawString), reinterpret_cast<void*>(&HookGdipDrawString), reinterpret_cast<void**>(&realGdipDrawString)});
    }
    std::size_t created{};
    for (auto& entry : entries) {
        if (MH_CreateHook(entry.target, entry.hook, entry.original) != MH_OK) break;
        ++created;
        if (MH_QueueEnableHook(entry.target) != MH_OK) break;
    }
    if (created != std::size(entries) || MH_ApplyQueued() != MH_OK) {
        for (std::size_t index = 0; index < created; ++index) {
            MH_DisableHook(entries[index].target);
            MH_RemoveHook(entries[index].target);
            *entries[index].original = entries[index].target;
        }
        MH_Uninitialize();
        error = L"Windows 测宽入口诊断安装失败";
        return false;
    }
    return true;
}
#endif

#if defined(NOTCH_CHINESE_MEASURE_ENTRY) && !defined(NOTCH_CHINESE_CAPTURE)
bool InstallMeasureEntry(std::wstring& error) {
    // Menu measurement can retain a function pointer copied before our IAT
    // installation. Intercept its actual Windows entry as well. Caller/DC
    // policies in DisplayText still gate every translation; no model changes.
    const auto initialized = MH_Initialize();
    if (initialized != MH_OK && initialized != MH_ERROR_ALREADY_INITIALIZED) { error = L"测量入口初始化失败"; return false; }
    struct Entry { void* target; void* hook; void** original; };
    const Entry entries[]{
        {reinterpret_cast<void*>(realGetTextExtentPoint32W), reinterpret_cast<void*>(&HookGetTextExtentPoint32W), reinterpret_cast<void**>(&realGetTextExtentPoint32W)},
        {reinterpret_cast<void*>(realGetTextExtentPoint32A), reinterpret_cast<void*>(&HookGetTextExtentPoint32A), reinterpret_cast<void**>(&realGetTextExtentPoint32A)},
    };
    std::size_t created{}, queued{};
    for (const auto& entry : entries) {
        if (MH_CreateHook(entry.target, entry.hook, entry.original) != MH_OK) break;
        ++created;
        if (MH_QueueEnableHook(entry.target) != MH_OK) break;
        ++queued;
    }
    if (queued == std::size(entries) && MH_ApplyQueued() == MH_OK) return true;
    for (std::size_t index = 0; index < created; ++index) {
        MH_DisableHook(entries[index].target);
        if (MH_RemoveHook(entries[index].target) == MH_OK)
            *entries[index].original = entries[index].target;
    }
    // A retained hook still needs its trampoline and the pinned runtime.
    // Other initialization paths can share this MinHook instance.
    error = L"无法启用配对中文测量入口";
    return false;
}
#endif

bool ResolveOriginals(std::wstring& error) {
    HMODULE user = GetModuleHandleW(L"USER32.dll");
    HMODULE gdi = GetModuleHandleW(L"GDI32.dll");
    if (!user || !gdi) {
        error = L"无法解析 Windows 绘制模块";
        return false;
    }
#define RESOLVE(module, variable, name) \
    variable = reinterpret_cast<decltype(variable)>(GetProcAddress(module, name))
    RESOLVE(user, realDrawTextW, "DrawTextW");
    RESOLVE(user, realDrawTextA, "DrawTextA");
    RESOLVE(user, realDrawTextExW, "DrawTextExW");
    RESOLVE(user, realTabbedTextOutW, "TabbedTextOutW");
    RESOLVE(user, realGetTabbedTextExtentW, "GetTabbedTextExtentW");
    RESOLVE(gdi, realTextOutW, "TextOutW");
    RESOLVE(gdi, realExtTextOutW, "ExtTextOutW");
    RESOLVE(gdi, realGetTextExtentPointW, "GetTextExtentPointW");
    RESOLVE(gdi, realGetTextExtentPoint32W, "GetTextExtentPoint32W");
    RESOLVE(gdi, realGetTextExtentPoint32A, "GetTextExtentPoint32A");
#if defined(NOTCH_CHINESE_CAPTURE)
    RESOLVE(gdi, realGetCharWidthW, "GetCharWidthW");
    RESOLVE(GetModuleHandleW(L"kernel32.dll"), realGetProcAddress, "GetProcAddress");
    if (HMODULE gdiplus = GetModuleHandleW(L"gdiplus.dll")) {
        RESOLVE(gdiplus, realGdipMeasureString, "GdipMeasureString");
        RESOLVE(gdiplus, realGdipDrawString, "GdipDrawString");
    }
#endif
    RESOLVE(gdi, realGetTextExtentExPointW, "GetTextExtentExPointW");
#undef RESOLVE
    if (!realDrawTextW || !realDrawTextA || !realDrawTextExW || !realTabbedTextOutW || !realGetTabbedTextExtentW ||
        !realTextOutW || !realExtTextOutW || !realGetTextExtentPointW ||
        !realGetTextExtentPoint32W || !realGetTextExtentPoint32A || !realGetTextExtentExPointW) {
        error = L"Windows Unicode 绘制入口不完整";
        return false;
    }
    return true;
}

}  // namespace

bool InstallDisplayHooks(const TranslationDictionary* value, std::wstring& error) {
    error.clear();
#if defined(NOTCH_CHINESE_CAPTURE)
    std::vector<wchar_t> path(32768);
    const DWORD count = GetEnvironmentVariableW(L"NOTCH_CHINESE_PROBE_LOG", path.data(),
                                                 static_cast<DWORD>(path.size()));
    if (!count || count >= path.size()) {
        error = L"探针日志路径缺失或过长";
        return false;
    }
    capturePath.assign(path.data(), count);
#else
    if (!value || value->Size() == 0) {
        error = L"显示词典为空";
        return false;
    }
#endif
    dictionary = value;
    displayThread.store(GetCurrentThreadId(), std::memory_order_release);
#if defined(NOTCH_CHINESE_MEASURE_ENTRY) && !defined(NOTCH_CHINESE_CAPTURE) && !defined(NOTCH_CHINESE_TEST)
    ConfigureSlugDisplay(value,GetCurrentThreadId());
#endif
    if (!ResolveOriginals(error)) return false;
#if defined(NOTCH_CHINESE_MEASURE_ENTRY) && !defined(NOTCH_CHINESE_CAPTURE)
    if (!InstallMeasureEntry(error)) return false;
#endif
#if defined(NOTCH_CHINESE_CAPTURE) && defined(NOTCH_CHINESE_ENTRY_DIAGNOSTIC)
    if (!InstallEntryDiagnostic(error)) return false;
#endif
    const std::size_t changed = RefreshDisplayHooks();
    if (!changed && !patchedSlots.load(std::memory_order_relaxed)) {
        error = L"未找到兼容的 Unicode GDI 导入槽";
        return false;
    }
    return true;
}

std::size_t RefreshDisplayHooks() noexcept {
    try {
        std::lock_guard lock(patchMutex);
        std::vector<HMODULE> modules(2048);
        DWORD bytes{};
        if (!EnumProcessModules(GetCurrentProcess(), modules.data(),
                                static_cast<DWORD>(modules.size() * sizeof(HMODULE)), &bytes))
            return 0;
        const std::size_t count = std::min<std::size_t>(bytes / sizeof(HMODULE), modules.size());
        std::size_t changed{};
        for (std::size_t index = 0; index < count; ++index) changed += PatchModule(modules[index]);
#if defined(NOTCH_CHINESE_MEASURE_ENTRY) && !defined(NOTCH_CHINESE_CAPTURE) && !defined(NOTCH_CHINESE_TEST)
        if (TryInstallSlugDisplay()) display_redraw::Request();
#endif
        patchedSlots.fetch_add(changed, std::memory_order_relaxed);
        return changed;
    } catch (...) {
        return 0;
    }
}

std::size_t DisplayHookSlotCount() noexcept {
    return patchedSlots.load(std::memory_order_relaxed);
}

bool SetDisplayTranslationEnabled(bool value) noexcept {
    return enabled.exchange(value, std::memory_order_relaxed);
}

bool DisplayTranslationEnabled() noexcept {
    return enabled.load(std::memory_order_relaxed);
}

void InvalidateDisplayThreadWindows(bool languageChanged) noexcept {
    const DWORD owner = GetCurrentThreadId();
    if (languageChanged) menu_controls::RequestMenuLayout();
    EnumThreadWindows(owner, [](HWND window, LPARAM) -> BOOL {
        if (!IsWindowVisible(window)) return TRUE;
        InvalidateRect(window, nullptr, FALSE);
        EnumChildWindows(window, [](HWND child, LPARAM parentThread) -> BOOL {
            if (GetWindowThreadProcessId(child, nullptr) == static_cast<DWORD>(parentThread) &&
                IsWindowVisible(child)) InvalidateRect(child, nullptr, FALSE);
            return TRUE;
        }, GetCurrentThreadId());
        return TRUE;
    }, 0);
}

}  // namespace notch_chinese
