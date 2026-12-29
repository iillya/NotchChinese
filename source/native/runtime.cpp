#include "gdi_display_hooks.h"
#include "translation_dictionary.h"
#include "ui_package_overlay.h"
#include "display_bridge.h"
#include "menu_display_controls.h"
#include "hotkey_dialog.h"
#include "display_host_window.h"
#include "ui_file_bridge.h"
#include "status_log.h"
#if defined(NOTCH_CHINESE_MEASURE_ENTRY) && !defined(NOTCH_CHINESE_CAPTURE)
#include "../third_party/minhook/include/MinHook.h"
#endif
#include "../version.h"
#if defined(NOTCH_CHINESE_MEASURE_ENTRY) && !defined(NOTCH_CHINESE_CAPTURE)
#include "slug_display_hooks.h"
#include "slug_display_resolver.h"
#endif

#include <windows.h>

#include <atomic>
#include <filesystem>
#include <string>
#include <vector>

namespace {

HMODULE runtimeModule{};
HHOOK controlHook{};
HHOOK activationHook{};
bool editorHost{};
bool traceControls{};
std::atomic<unsigned long long> controlMessages{}, configuredKeyMessages{};
std::atomic<WPARAM> controlRemoval{};
std::atomic<UINT> lastPointerMessage{};
std::atomic<int> lastPointerHit{}, lastPointerPress{};
notch_chinese_settings::HotkeyDialogThread settingsDialog;
bool SaveHotkey(UINT key,std::wstring& error) {
    if(notch_chinese::bridge::SaveKey(key)) return true;
    error=L"保存失败，原快捷键保持不变。";return false;
}
std::atomic<LONG> initializationState{};  // 0=pending, 1=starting, 2=ready, -1=failed
notch_chinese::TranslationDictionary dictionary;

std::filesystem::path ModuleDirectory() {
    std::vector<wchar_t> path(32768);
    const DWORD count = GetModuleFileNameW(runtimeModule, path.data(), static_cast<DWORD>(path.size()));
    if (!count || count >= path.size()) return {};
    return std::filesystem::path(std::wstring(path.data(), count)).parent_path();
}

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

std::string Escape(std::wstring_view value) {
    const std::string input = Utf8(value);
    std::string output;
    output.reserve(input.size() + 8);
    for (const unsigned char item : input) {
        if (item == '\\') output += "\\\\";
        else if (item == '"') output += "\\\"";
        else if (item == '\r') output += "\\r";
        else if (item == '\n') output += "\\n";
        else if (item == '\t') output += "\\t";
        else if (item >= 0x20) output.push_back(static_cast<char>(item));
    }
    return output;
}

void AppendStatus(bool success, std::wstring_view message) noexcept {
    try {
        if (!notch_chinese::StatusLoggingEnabled()) return;
        std::vector<wchar_t> imagePath(32768);
        const DWORD imageLength = GetModuleFileNameW(nullptr, imagePath.data(),
                                                     static_cast<DWORD>(imagePath.size()));
        std::string line = "{\"pid\":" + std::to_string(GetCurrentProcessId()) +
            ",\"tid\":" + std::to_string(GetCurrentThreadId()) +
            ",\"success\":" + (success ? "true" : "false") +
            ",\"capture\":";
#if defined(NOTCH_CHINESE_CAPTURE)
        line += "true";
#else
        line += "false";
#endif
#if defined(NOTCH_CHINESE_MEASURE_ENTRY) && !defined(NOTCH_CHINESE_CAPTURE)
        const std::string displayDiagnostics=notch_chinese::SlugDisplayDiagnostics();
        if (!displayDiagnostics.empty()) line+=",\"slug\":"+displayDiagnostics;
#endif
        line += ",\"version\":\"" + Escape(NOTCH_CHINESE_VERSION) + "\",\"slots\":" +
            std::to_string(notch_chinese::DisplayHookSlotCount()) +
            ",\"dictionaryEntries\":" + std::to_string(dictionary.Size()) +
            ",\"displayContexts\":" + std::to_string(notch_chinese::bridge::boundContexts.load()) +
            ",\"displayQueries\":" + std::to_string(notch_chinese::bridge::nativeQueries.load()) +
            ",\"webDisplayUpdates\":" + std::to_string(notch_chinese::bridge::webDisplayUpdates.load()) +
            ",\"numberContextCalls\":" + std::to_string(notch_chinese::bridge::numberCalls.load()) +
            ",\"contextConversionCalls\":" + std::to_string(notch_chinese::bridge::contextCalls.load()) +
            ",\"scriptEvaluationCalls\":" + std::to_string(notch_chinese::bridge::evaluationCalls.load()) +
            ",\"jsonContextCalls\":" + std::to_string(notch_chinese::bridge::jsonCalls.load()) +
            ",\"embeddedRequests\":" + std::to_string(notch_chinese::bridge::embeddedRequests.load()) +
            ",\"menuGeometry\":" + notch_chinese::menu_controls::Diagnostics() +
            ",\"controlMessages\":" + std::to_string(controlMessages.load()) +
            ",\"configuredKeyMessages\":" + std::to_string(configuredKeyMessages.load()) +
            ",\"controlRemoval\":" + std::to_string(controlRemoval.load()) +
            ",\"pointerMessage\":" + std::to_string(lastPointerMessage.load()) +
            ",\"pointerHit\":" + std::to_string(lastPointerHit.load()) +
            ",\"pointerPress\":" + std::to_string(lastPointerPress.load()) +
            ",\"pointerOwner\":" + std::to_string(reinterpret_cast<UINT_PTR>(notch_chinese::menu_controls::Owner())) +
            ",\"displayHotkey\":" + std::to_string(notch_chinese::bridge::hotkey.load()) +
            ",\"webEditing\":" + (notch_chinese::bridge::WebEditing()?"true":"false") +
            ",\"numberContextBridge\":" + (notch_chinese::bridge::numberImportInstalled?"true":"false") +
            ",\"image\":\"" + Escape(std::wstring_view(imagePath.data(), imageLength)) + "\"" +
            ",\"message\":\"" + Escape(message) + "\"}\r\n";
        notch_chinese::AppendStatusLine(line);
    } catch (...) {
    }
}

void TraceInitialization(const char* stage) noexcept {
    try {
        if (!notch_chinese::StatusLoggingEnabled()) return;
        notch_chinese::AppendStatusLine("{\"pid\":" + std::to_string(GetCurrentProcessId()) +
            ",\"runtimeStage\":\"" + stage + "\"}\n");
    } catch (...) {}
}

void Signal(const wchar_t* variable) noexcept {
    wchar_t name[512]{};
    const DWORD count = GetEnvironmentVariableW(variable, name, static_cast<DWORD>(std::size(name)));
    if (!count || count >= std::size(name)) return;
    HANDLE event = OpenEventW(EVENT_MODIFY_STATE, FALSE, name);
    if (event) {
        SetEvent(event);
        CloseHandle(event);
    }
}

DWORD WINAPI RefreshWorker(void* webOnlyMode) {
    const ULONGLONG start = GetTickCount64();
    ULONGLONG nextDiagnostics=start+5000;
    while (GetTickCount64() - start < 120000) {
        Sleep(GetTickCount64() - start < 10000 ? 250 : 1000);
        if (!webOnlyMode) notch_chinese::RefreshDisplayHooks();
#if defined(NOTCH_CHINESE_MEASURE_ENTRY) && !defined(NOTCH_CHINESE_CAPTURE)
        if (GetTickCount64()>=nextDiagnostics) {
            nextDiagnostics+=5000;
            wchar_t diagnosticFlag[2]{};
            if (GetEnvironmentVariableW(L"NOTCH_CHINESE_DISPLAY_DIAGNOSTICS",diagnosticFlag,2)==1 && diagnosticFlag[0]==L'1')
                AppendStatus(true,L"显示层计数诊断");
        }
#else
        (void)nextDiagnostics;
#endif
    }
    return 0;
}

LRESULT CALLBACK DisplayActivationHook(int code, WPARAM wparam, LPARAM lparam) {
    if (code == HCBT_ACTIVATE) {
        const auto activated = reinterpret_cast<HWND>(wparam);
        if (activated != notch_chinese::menu_controls::Owner())
            notch_chinese::menu_controls::CancelPress();
        if (notch_chinese::IsDisplayHostWindow(activated))
            notch_chinese::bridge::webEditing.store(false, std::memory_order_release);
    }
    return CallNextHookEx(activationHook, code, wparam, lparam);
}

thread_local UINT_PTR pendingHotkey{};
thread_local bool pendingHotkeyParity{};
thread_local unsigned pendingHotkeyKey{};
bool NativeTextEditing() noexcept {
    wchar_t focusClass[128]{};
    if (const HWND focused = GetFocus()) GetClassNameW(focused, focusClass, 128);
    return _wcsicmp(focusClass, L"Edit") == 0 ||
        _wcsnicmp(focusClass, L"RichEdit", 8) == 0 ||
        _wcsicmp(focusClass, L"Scintilla") == 0;
}

void CALLBACK ApplyHotkey(HWND, UINT, UINT_PTR timer, DWORD) {
    if (!pendingHotkey || timer != pendingHotkey) return;
    KillTimer(nullptr, timer);
    pendingHotkey = 0;
    const bool toggle = pendingHotkeyParity;
    pendingHotkeyParity = false;
    const auto key = pendingHotkeyKey;
    pendingHotkeyKey = 0;
    if (toggle && key == notch_chinese::bridge::hotkey.load() && !settingsDialog.active() &&
        !NativeTextEditing() && !notch_chinese::bridge::WebEditing())
        notch_chinese::bridge::Toggle();
}

LRESULT CALLBACK ControlHook(int code, WPARAM wparam, LPARAM lparam) {
    if (traceControls && code >= 0) {
        ++controlMessages;
        controlRemoval.store(wparam);
        const auto* message = reinterpret_cast<const MSG*>(lparam);
        if (message && (message->message == WM_KEYDOWN || message->message == WM_KEYUP) &&
            message->wParam == notch_chinese::bridge::hotkey.load()) ++configuredKeyMessages;
    }
    if (code >= 0 && wparam == PM_REMOVE && lparam) {
        auto* message = reinterpret_cast<MSG*>(lparam);
        // A real pointer action changes the active web control. Closed cached
        // documents cannot keep keyboard protection alive after that action.
        if (message->message == WM_LBUTTONDOWN ||
            (message->message == WM_KEYUP && (message->wParam == VK_ESCAPE || message->wParam == VK_RETURN)))
            notch_chinese::bridge::webEditing.store(false, std::memory_order_release);
        // Only consume a release if we consumed the matching press. In
        // particular, XTP must finish its own menu tracking and capture.
        if (message->message == WM_CANCELMODE || message->message == WM_CAPTURECHANGED ||
            (message->message >= WM_MOUSEFIRST && message->message <= WM_MOUSELAST && GetCapture()))
            notch_chinese::menu_controls::CancelPress();
        if (message->message == WM_RBUTTONDOWN || message->message == WM_RBUTTONDBLCLK) {
            notch_chinese::menu_controls::settingsPressed = notch_chinese::menu_controls::Hit(*message) == 1;
            if (notch_chinese::menu_controls::settingsPressed) message->message = WM_NULL;
        } else if (message->message == WM_RBUTTONUP && notch_chinese::menu_controls::settingsPressed) {
            notch_chinese::menu_controls::settingsPressed = false;
            if (notch_chinese::menu_controls::Hit(*message) == 1)
                settingsDialog.open(runtimeModule, notch_chinese::menu_controls::Owner(),
                    notch_chinese::bridge::hotkey.load(), SaveHotkey);
            message->message = WM_NULL;
        }
        if(message->message==WM_MOUSEMOVE) {
            const int hover=notch_chinese::menu_controls::Hit(*message);
            notch_chinese::menu_controls::UpdateHover(hover);
            if(hover) {SetCursor(LoadCursorW(nullptr,IDC_HAND));message->message=WM_NULL;}
        }
        if(message->message==WM_LBUTTONDOWN || message->message==WM_LBUTTONDBLCLK || message->message==WM_LBUTTONUP) {
            const int action=notch_chinese::menu_controls::Hit(*message);
            const int pressed=notch_chinese::menu_controls::pressed.load();
            if (traceControls) {
                lastPointerMessage.store(message->message);
                lastPointerHit.store(action);
                lastPointerPress.store(pressed);
            }
            if (message->message != WM_LBUTTONUP) {
                notch_chinese::menu_controls::pressed = action;
                if (action) message->message = WM_NULL;
            } else if (pressed) {
                notch_chinese::menu_controls::pressed = 0;
                if (pressed == action) {
                    if(action==1) {++notch_chinese::menu_controls::toggles;notch_chinese::bridge::Toggle();}
                    else ShellExecuteW(notch_chinese::menu_controls::Owner(),L"open",
                        L"https://space.bilibili.com/281243426?spm_id_from=333.1007.0.0",nullptr,nullptr,SW_SHOWNORMAL);
                }
                message->message=WM_NULL;
            }
        }
        // A settings dialog owns its key capture. Ordinary typing/navigation
        // keys must not toggle while an editable native control has focus.
        if ((message->message == WM_KEYDOWN || message->message == WM_KEYUP) &&
            message->wParam == notch_chinese::bridge::hotkey.load() &&
            !settingsDialog.active() && !NativeTextEditing() && !notch_chinese::bridge::WebEditing() &&
            !(GetKeyState(VK_CONTROL) & 0x8000) && !(GetKeyState(VK_MENU) & 0x8000) &&
            !(GetKeyState(VK_SHIFT) & 0x8000) && !(GetKeyState(VK_LWIN) & 0x8000) &&
            !(GetKeyState(VK_RWIN) & 0x8000)) {
            // Embedded input events are dispatched during the host's next web
            // update. Let their editing lease arrive before applying key-up.
            if (message->message == WM_KEYUP) {
                if (pendingHotkey && pendingHotkeyKey != message->wParam) {
                    KillTimer(nullptr, pendingHotkey);
                    pendingHotkey = 0;
                    pendingHotkeyParity = false;
                }
                if (!pendingHotkey) {
                    const bool functionKey = message->wParam >= VK_F1 && message->wParam <= VK_F24;
                    // Text/navigation shortcuts retain the editing-lease wait.
                    pendingHotkey = SetTimer(nullptr, 0, functionKey ? 30 : 150, ApplyHotkey);
                    pendingHotkeyKey = pendingHotkey ? static_cast<unsigned>(message->wParam) : 0;
                }
                if (pendingHotkey) pendingHotkeyParity = !pendingHotkeyParity;
            }
            // The configured display shortcut must not also reach the host's
            // accelerator table (F12 opens Project Settings in this Builder).
            message->message = WM_NULL;
        }
    }
    return CallNextHookEx(controlHook, code, wparam, lparam);
}

#if defined(NOTCH_CHINESE_MEASURE_ENTRY) && !defined(NOTCH_CHINESE_CAPTURE)
bool InstallNumberBridge(std::wstring& error) {
    static std::mutex mutex;
    static bool installed{};
    std::lock_guard lock(mutex);
    if (installed) return true;
    if (!notch_chinese::bridge::Install()) { error = L"无法安装显示状态桥接"; return false; }
    const auto initialized = MH_Initialize();
    if (initialized != MH_OK && initialized != MH_ERROR_ALREADY_INITIALIZED) {
        error = L"无法初始化显示桥接入口"; return false;
    }
    void* entry = reinterpret_cast<void*>(notch_chinese::bridge::makeNumber);
    if (MH_CreateHook(entry, reinterpret_cast<void*>(&notch_chinese::bridge::NumberHook),
            reinterpret_cast<void**>(&notch_chinese::bridge::originalNumber)) != MH_OK || MH_EnableHook(entry) != MH_OK) {
        error = L"无法连接菜单与节点显示切换"; return false;
    }
    installed = true;
    return true;
}
#endif

#if !defined(NOTCH_CHINESE_CAPTURE)
int FileDisplayCommand(unsigned command, unsigned key) {
    return notch_chinese::bridge::DisplayCommand(command, key);
}
bool InstallUiFileBridge(std::wstring& error) {
    static std::mutex mutex;
    static bool installed{};
    std::lock_guard lock(mutex);
    if (installed) return true;
    notch_chinese::ui_file::displayCommand = FileDisplayCommand;
    installed = notch_chinese::bridge::PatchImport(GetModuleHandleW(nullptr), "UltralightCore.dll",
        "?CreateFromCopy@Buffer@ultralight@@SA?AV?$RefPtr@VBuffer@ultralight@@@2@PEBX_K@Z",
        &notch_chinese::ui_file::CopyHook, notch_chinese::ui_file::originalCopy);
    if (!installed) error = L"无法连接静态界面的显示状态资源";
    return installed;
}
#endif

bool Initialize(std::wstring& error) {
    HMODULE pinned{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                            reinterpret_cast<LPCWSTR>(&Initialize), &pinned)) {
        error = L"运行时模块无法固定到宿主进程生命周期";
        return false;
    }
    std::vector<wchar_t> hostPath(32768);
    const DWORD hostLength = GetModuleFileNameW(nullptr, hostPath.data(), static_cast<DWORD>(hostPath.size()));
    if (!hostLength || hostLength >= hostPath.size()) { error = L"无法识别宿主界面入口"; return false; }
    editorHost = _wcsicmp(std::filesystem::path(hostPath.data()).filename().c_str(), L"NotchLauncher.exe") != 0;
#if !defined(NOTCH_CHINESE_CAPTURE)
    const bool launcherDocument = !editorHost;
    if (!launcherDocument && !InstallUiFileBridge(error)) return false;
    TraceInitialization("dictionary");
    const std::filesystem::path path = ModuleDirectory() / L"translations" / L"dictionary_zh.json";
    if (!dictionary.Load(path, error)) return false;
    std::vector<wchar_t> localPath(32768);
    const DWORD localLength = GetEnvironmentVariableW(L"LOCALAPPDATA", localPath.data(), static_cast<DWORD>(localPath.size()));
    if (!localLength || localLength >= localPath.size()) { error = L"无法定位汉化设置目录"; return false; }
    const auto settingsDirectory = std::filesystem::path(std::wstring(localPath.data(), localLength)) / L"NotchChineseSettings";
    std::error_code settingsError;
    std::filesystem::create_directories(settingsDirectory, settingsError);
    if (settingsError) { error = L"无法创建汉化设置目录"; return false; }
    notch_chinese::bridge::LoadSettings(settingsDirectory);
    TraceInitialization("embedded-scripts");
    if (!notch_chinese::bridge::LoadEmbeddedSettings(ModuleDirectory() / L"ui-packages", error)) return false;
    if (!notch_chinese::bridge::LoadEmbeddedLauncher(ModuleDirectory() / L"ui-packages", error)) return false;
    TraceInitialization("bridge");
    if (!notch_chinese::bridge::Install()) {
        error = L"无法安装原生/UI 显示状态桥接";
        return false;
    }
    if (!launcherDocument &&
        !notch_chinese::InstallUiPackageOverlays(ModuleDirectory() / L"ui-packages", error)) return false;
#else
    if (!notch_chinese::bridge::Install()) {
        error = L"无法安装只读UI文档观察器";
        return false;
    }
#endif
#if !defined(NOTCH_CHINESE_CAPTURE)
    TraceInitialization("display-hooks");
    if (!launcherDocument && !notch_chinese::InstallDisplayHooks(&dictionary, error)) return false;
#else
    if (!notch_chinese::InstallDisplayHooks(&dictionary, error)) return false;
#endif
#if defined(NOTCH_CHINESE_MEASURE_ENTRY) && !defined(NOTCH_CHINESE_CAPTURE)
    // Ultralight caches this public factory before imports are replaced.
    // Observe its actual entry; NumberHook registers only our display document
    // API and forwards the exact context/value through the trampoline.
    TraceInitialization("number-entry");
    if (!InstallNumberBridge(error)) return false;
#endif
    wchar_t diagnostics[2]{};
    traceControls = GetEnvironmentVariableW(L"NOTCH_CHINESE_DISPLAY_DIAGNOSTICS", diagnostics, 2) == 1 && diagnostics[0] == L'1';
    if (!notch_chinese::display_redraw::Initialize(runtimeModule)) {
        error = L"无法创建汉化界面通知窗口";
        return false;
    }
    controlHook = SetWindowsHookExW(WH_GETMESSAGE, ControlHook, runtimeModule, GetCurrentThreadId());
    activationHook = SetWindowsHookExW(WH_CBT, DisplayActivationHook, runtimeModule, GetCurrentThreadId());
    TraceInitialization("message-hook");
    if (!controlHook || !activationHook) {
        error = L"无法安装显示切换消息钩子";
        return false;
    }
#if !defined(NOTCH_CHINESE_CAPTURE)
    if (!launcherDocument) {
#endif
    SetTimer(nullptr,0,50,notch_chinese::menu_controls::Poll);
    // The first frame can be cached before the thread hook is attached.
    // Invalidating owned windows requests a normal repaint without changing
    // any control, model or project value.
    notch_chinese::display_redraw::Request();
#if !defined(NOTCH_CHINESE_CAPTURE)
    }
#endif
    void* refreshMode = nullptr;
#if !defined(NOTCH_CHINESE_CAPTURE)
    if (launcherDocument) {
        wchar_t diagnosticFlag[2]{};
        if (GetEnvironmentVariableW(L"NOTCH_CHINESE_DISPLAY_DIAGNOSTICS", diagnosticFlag, 2) != 1 || diagnosticFlag[0] != L'1') return true;
        refreshMode = runtimeModule;  // Non-null mode tag, never dereferenced.
    }
#endif
    HANDLE worker = CreateThread(nullptr, 0, RefreshWorker, refreshMode, 0, nullptr);
    if (worker) CloseHandle(worker);
    return true;
}

void InitializeOnce() noexcept {
    LONG expected = 0;
    if (initializationState.compare_exchange_strong(expected, 1, std::memory_order_acq_rel)) {
        notch_chinese::bridge::translationReady.store(false, std::memory_order_release);
        try {
            std::wstring error;
            if (Initialize(error)) {
                notch_chinese::bridge::translationReady.store(true, std::memory_order_release);
                initializationState.store(2, std::memory_order_release);
                AppendStatus(true, L"纯显示钩子已初始化");
                Signal(L"NOTCH_CHINESE_READY_EVENT");
                if (editorHost) Signal(L"NOTCH_CHINESE_EDITOR_READY_EVENT");
            } else {
                notch_chinese::display_redraw::DisableTranslation();
                initializationState.store(-1, std::memory_order_release);
                AppendStatus(false, error);
                Signal(L"NOTCH_CHINESE_ERROR_EVENT");
            }
        } catch (...) {
            notch_chinese::display_redraw::DisableTranslation();
            initializationState.store(-1, std::memory_order_release);
            AppendStatus(false, L"显示层初始化出现异常，已保留英文");
            Signal(L"NOTCH_CHINESE_ERROR_EVENT");
        }
    }
}

void InitializeOnDisplayThread(HWND frame = nullptr, const CREATESTRUCTW* creation = nullptr) noexcept {
    if (initializationState.load(std::memory_order_acquire) != 0) return;
    const bool builder = GetModuleHandleW(L"NotchIndie.exe") || GetModuleHandleW(L"NotchEDU.exe") ||
        GetModuleHandleW(L"NotchVFX.exe") || GetModuleHandleW(L"NotchRFX.exe");
    if (builder) {
        // Startup hooks see notifications from the entire process. All imports,
        // render hooks and the mailbox must be installed by the same UI owner.
        if (!notch_chinese::CurrentThreadIsOldestProcessThread()) return;
#if defined(NOTCH_CHINESE_MEASURE_ENTRY) && !defined(NOTCH_CHINESE_CAPTURE)
        if (GetModuleHandleW(L"Notch-UI.dll")) InitializeOnce();
        return;
#endif
    }
    if (frame ? notch_chinese::IsDisplayHostWindow(frame, creation) : notch_chinese::CurrentThreadOwnsDisplayHost())
        InitializeOnce();
}

}  // namespace

extern "C" __declspec(dllexport) LRESULT CALLBACK NotchChinese_EarlyHook(
    int code, WPARAM wparam, LPARAM lparam) {
    const auto* creation = code == HCBT_CREATEWND ? reinterpret_cast<const CBT_CREATEWNDW*>(lparam) : nullptr;
    if (creation) InitializeOnDisplayThread(reinterpret_cast<HWND>(wparam), creation->lpcs);
    return CallNextHookEx(nullptr, code, wparam, lparam);
}

extern "C" __declspec(dllexport) LRESULT CALLBACK NotchChinese_LaunchHook(
    int code, WPARAM wparam, LPARAM lparam) {
    if (code >= 0 && wparam == PM_REMOVE) InitializeOnDisplayThread();
    return CallNextHookEx(nullptr, code, wparam, lparam);
}

extern "C" __declspec(dllexport) void NotchChinese_SetEnabled(int value) {
    notch_chinese::bridge::SetEnabled(value != 0);
}

extern "C" __declspec(dllexport) int NotchChinese_Enabled() {
    return notch_chinese::DisplayTranslationEnabled() ? 1 : 0;
}
#if defined(NOTCH_CHINESE_MEASURE_ENTRY) && !defined(NOTCH_CHINESE_CAPTURE)
extern "C" __declspec(dllexport) unsigned long long NotchChinese_TranslatedDisplayCount() {
    return notch_chinese::SlugTranslatedDisplayCount();
}
#endif

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        runtimeModule = instance;
        DisableThreadLibraryCalls(instance);
    } else if (reason == DLL_PROCESS_DETACH) {
        // Disable lookups before CRT-owned dictionary/font state is destroyed.
        // Do not suspend threads or remove entry hooks under the loader lock.
        notch_chinese::SetDisplayTranslationEnabled(false);
    }
    return TRUE;
}

