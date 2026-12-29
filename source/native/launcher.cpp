#include "owned_job.h"
#include "status_log.h"

#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>

#include <algorithm>
#include <filesystem>
#include <set>
#include <string>
#include <vector>
#include <utility>

namespace {

void LaunchDiagnostic(const char* stage, DWORD id, DWORD error) noexcept {
    const DWORD saved = GetLastError();
    try {
        static unsigned records{};
        if (records < 512 && notch_chinese::StatusLoggingEnabled()) {
            notch_chinese::AppendStatusLine("{\"stage\":\"" + std::string(stage) +
                "\",\"launcherPid\":" + std::to_string(GetCurrentProcessId()) +
                ",\"id\":" + std::to_string(id) + ",\"error\":" + std::to_string(error) + "}\n");
            ++records;
        }
    } catch (...) {}
    SetLastError(saved);
}

struct Handle final {
    HANDLE value{};
    Handle() = default;
    explicit Handle(HANDLE handle) : value(handle) {}
    ~Handle() { Close(); }
    void Close() noexcept {
        const auto handle = std::exchange(value, nullptr);
        if (handle && handle != INVALID_HANDLE_VALUE) CloseHandle(handle);
    }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    Handle(Handle&& other) noexcept : value(std::exchange(other.value, nullptr)) {}
};

struct Hook final {
    HHOOK value{};
    HHOOK early{};
    DWORD thread{};
    HANDLE identity{};
    Hook(HHOOK message, HHOOK cbt, DWORD id, HANDLE handle) : value(message), early(cbt), thread(id), identity(handle) {}
    Hook(const Hook&) = delete;
    Hook& operator=(const Hook&) = delete;
    Hook(Hook&& other) noexcept : value(std::exchange(other.value, nullptr)),
        early(std::exchange(other.early, nullptr)), thread(other.thread),
        identity(std::exchange(other.identity, nullptr)) {}
    ~Hook() {
        if (value) UnhookWindowsHookEx(value);
        if (early) UnhookWindowsHookEx(early);
        if (identity) CloseHandle(identity);
    }
};

std::wstring Quote(std::wstring_view value) {
    if (value.find_first_of(L" \t\"") == std::wstring_view::npos) return std::wstring(value);
    std::wstring result = L"\"";
    unsigned slashes{};
    for (const wchar_t item : value) {
        if (item == L'\\') { ++slashes; continue; }
        if (item == L'\"') {
            result.append(slashes * 2u + 1u, L'\\');
            result.push_back(L'\"');
            slashes = 0;
            continue;
        }
        result.append(slashes, L'\\');
        slashes = 0;
        result.push_back(item);
    }
    result.append(slashes * 2u, L'\\');
    result.push_back(L'\"');
    return result;
}

std::filesystem::path ExecutableDirectory() {
    std::vector<wchar_t> path(32768);
    const DWORD count = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (!count || count >= path.size()) return {};
    return std::filesystem::path(std::wstring(path.data(), count)).parent_path();
}

std::wstring Lower(std::wstring value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](wchar_t item) { return static_cast<wchar_t>(towlower(item)); });
    return value;
}

notch_chinese::owned_job::ImageRole BuilderImage(HANDLE process, const std::filesystem::path& host) {
    using notch_chinese::owned_job::ImageRole;
    std::vector<wchar_t> path(32768);
    DWORD count = static_cast<DWORD>(path.size());
    if (!QueryFullProcessImageNameW(process, 0, path.data(), &count)) return ImageRole::unrecognized;
    std::error_code error;
    const auto actual = std::filesystem::weakly_canonical(
        std::filesystem::path(std::wstring(path.data(), count)), error);
    if (error) return ImageRole::unrecognized;
    return notch_chinese::owned_job::ClassifyImage(actual, host);
}

std::vector<DWORD> BuilderThreads(
    const notch_chinese::owned_job::Snapshot& owned, const std::filesystem::path& host, bool& launcherSeen,
    std::set<DWORD>& editors, std::set<DWORD>& builders) {
    using notch_chinese::owned_job::ImageRole;
    for (const auto& process : owned.processes) {
        const auto role = BuilderImage(process.handle, host);
        if (role != ImageRole::unrecognized) {
            builders.insert(process.id);
            if (role == ImageRole::launcher) launcherSeen = true;
            else editors.insert(process.id);
        }
    }
    std::vector<DWORD> result;
    if (builders.empty()) return result;
    Handle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0));
    if (!snapshot.value || snapshot.value == INVALID_HANDLE_VALUE) return result;
    THREADENTRY32 entry{sizeof(entry)};
    if (!Thread32First(snapshot.value, &entry)) return result;
    do {
        if (builders.contains(entry.th32OwnerProcessID))
            result.push_back(entry.th32ThreadID);
    } while (Thread32Next(snapshot.value, &entry));
    return result;
}

bool AlreadyHooked(const std::vector<Hook>& hooks, DWORD thread) {
    return std::any_of(hooks.begin(), hooks.end(),
                       [thread](const Hook& hook) { return hook.thread == thread; });
}

void WakeHookThread(DWORD thread) noexcept {
    PostThreadMessageW(thread, WM_NULL, 0, 0);
    // A host may pump only messages addressed to its window. A thread-only
    // wake does not reach that filtered queue, especially on a private desktop.
    EnumThreadWindows(thread, [](HWND window, LPARAM) -> BOOL {
        PostMessageW(window, WM_NULL, 0, 0);
        return TRUE;
    }, 0);
}

DWORD DesktopIdentity(DWORD thread) noexcept {
    wchar_t name[512]{};
    DWORD bytes{};
    if (!GetUserObjectInformationW(GetThreadDesktop(thread), UOI_NAME, name, sizeof(name), &bytes)) return 0;
    DWORD hash = 2166136261u;
    for (const wchar_t* value = name; *value; ++value) hash = (hash ^ static_cast<DWORD>(*value)) * 16777619u;
    return hash;
}

void PumpMessages(DWORD milliseconds) {
    MsgWaitForMultipleObjects(0, nullptr, FALSE, milliseconds, QS_ALLINPUT);
    MSG pending{};
    while (PeekMessageW(&pending, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&pending);
        DispatchMessageW(&pending);
    }
}

std::wstring UniqueEventName(std::wstring_view kind) {
    wchar_t buffer[256]{};
    swprintf_s(buffer, L"Local\\NotchChinese_%.*s_%lu_%llu", static_cast<int>(kind.size()),
               kind.data(), GetCurrentProcessId(), GetTickCount64());
    return buffer;
}

void SetChildVariable(const wchar_t* key, const std::wstring& value) {
    SetEnvironmentVariableW(key, value.c_str());
}

int Launch() {
    int argumentCount{};
    wchar_t** arguments = CommandLineToArgvW(GetCommandLineW(), &argumentCount);
    if (!arguments) return 2;
    std::filesystem::path host = L"C:\\Program Files\\Notch 1.0";
    bool probe = false;
    bool noDialog = false;
    std::wstring edition;
    std::vector<std::wstring> hostArguments;
    bool trailing = false;
    for (int index = 1; index < argumentCount; ++index) {
        const std::wstring value = arguments[index];
        if (trailing) hostArguments.push_back(value);
        else if (value == L"--") trailing = true;
        else if (value == L"--probe") probe = true;
        else if (value == L"--no-dialog") noDialog = true;
        else if (value == L"--host" && index + 1 < argumentCount) host = arguments[++index];
        else if (value == L"--edition" && index + 1 < argumentCount) {
            edition = Lower(arguments[++index]);
            if (edition != L"indie" && edition != L"edu" &&
                edition != L"vfx" && edition != L"rfx" && edition != L"launcher") {
                LocalFree(arguments);
                return 2;
            }
        }
        else {
            LocalFree(arguments);
            return 2;
        }
    }
    LocalFree(arguments);
    std::error_code error;
    host = std::filesystem::weakly_canonical(host, error);
    if (host.has_relative_path() && !host.has_filename()) host = host.parent_path();
    // Auto mode uses the vendor gateway. The installer can pin a detected
    // official license edition so an already-running NotchLauncher cannot
    // absorb the request and escape the owned descendant chain.
    std::filesystem::path original = host / L"Notch.exe";
    if (edition == L"indie") original = host / L"NotchIndie.exe";
    else if (edition == L"edu") original = host / L"NotchEDU.exe";
    else if (edition == L"vfx") original = host / L"NotchVFX.exe";
    else if (edition == L"rfx") original = host / L"NotchRFX.exe";
    else if (edition == L"launcher") original = host / L"NotchLauncher.exe";
    const std::filesystem::path package = ExecutableDirectory();
    const std::filesystem::path runtime = package /
        (probe ? L"NotchChineseProbe.dll" : L"NotchChineseRuntime.dll");
    if (error || !std::filesystem::is_regular_file(original) ||
        !std::filesystem::is_regular_file(runtime)) {
        if (!noDialog) MessageBoxW(nullptr, L"Notch 或中文显示运行时不存在。", L"Notch 中文",
                                   MB_OK | MB_ICONERROR);
        return 3;
    }
    const std::wstring readyName = UniqueEventName(L"Ready");
    const std::wstring editorReadyName = UniqueEventName(L"EditorReady");
    const std::wstring failureName = UniqueEventName(L"Error");
    Handle ready(CreateEventW(nullptr, TRUE, FALSE, readyName.c_str()));
    Handle editorReady(CreateEventW(nullptr, TRUE, FALSE, editorReadyName.c_str()));
    Handle failure(CreateEventW(nullptr, TRUE, FALSE, failureName.c_str()));
    if (!ready.value || !editorReady.value || !failure.value) return 3;
    SetChildVariable(L"NOTCH_CHINESE_READY_EVENT", readyName);
    SetChildVariable(L"NOTCH_CHINESE_EDITOR_READY_EVENT", editorReadyName);
    SetChildVariable(L"NOTCH_CHINESE_ERROR_EVENT", failureName);

    std::wstring command = Quote(original.wstring());
    for (const auto& item : hostArguments) command += L" " + Quote(item);
    Handle job(CreateJobObjectW(nullptr, nullptr));
    if (!job.value) return 3;
    DWORD guardError{};
    Handle launchGuard(notch_chinese::owned_job::ClaimLaunchMarker(L"Local\\NotchChinese_LaunchInProgress", guardError));
    if (!launchGuard.value) {
        const bool alreadyStarting = guardError == ERROR_ALREADY_EXISTS;
        if (!noDialog) MessageBoxW(nullptr,
            alreadyStarting ? L"Notch 中文启动流程正在进行，请勿重复启动。" : L"无法创建 Notch 中文启动互斥标记。",
            L"Notch 中文", MB_OK | (alreadyStarting ? MB_ICONINFORMATION : MB_ICONWARNING));
        return alreadyStarting ? 6 : 5;
    }
    STARTUPINFOW startup{sizeof(startup)};
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(original.c_str(), command.data(), nullptr, nullptr, FALSE,
                        CREATE_UNICODE_ENVIRONMENT | CREATE_SUSPENDED, nullptr, host.c_str(), &startup, &process)) {
        launchGuard.Close();
        if (!noDialog) MessageBoxW(nullptr, L"无法启动原版 Notch。", L"Notch 中文",
                                   MB_OK | MB_ICONERROR);
        return 4;
    }
    Handle rootProcess(process.hProcess);
    Handle rootThread(process.hThread);
    const bool assigned = AssignProcessToJobObject(job.value, rootProcess.value) != FALSE;
    const bool resumed = ResumeThread(rootThread.value) != static_cast<DWORD>(-1);
    if (!assigned || !resumed) {
        launchGuard.Close();
        if (!noDialog) MessageBoxW(nullptr, L"无法确认本次启动进程的归属，未接入中文显示层。", L"Notch 中文", MB_OK | MB_ICONWARNING);
        return 5;
    }
    HMODULE library = LoadLibraryExW(runtime.c_str(), nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    const auto callback = library ? reinterpret_cast<HOOKPROC>(
        GetProcAddress(library, "NotchChinese_LaunchHook")) : nullptr;
    const auto earlyCallback = library ? reinterpret_cast<HOOKPROC>(
        GetProcAddress(library, "NotchChinese_EarlyHook")) : nullptr;
    LaunchDiagnostic("runtime-library", GetCurrentProcessId(), library ? 0 : GetLastError());
    LaunchDiagnostic("installer-desktop", DesktopIdentity(GetCurrentThreadId()), 0);
    if (!callback) {
        if (library) FreeLibrary(library);
        launchGuard.Close();
        if (!noDialog) MessageBoxW(nullptr, L"中文显示运行时入口无效，Notch 将保留英文。",
                                   L"Notch 中文", MB_OK | MB_ICONERROR);
        return 5;
    }
    std::vector<Hook> hooks;
    bool initialized = false;
    bool userClosedLauncher = false;
    const ULONGLONG started = GetTickCount64();
    ULONGLONG startupStarted = started;
    ULONGLONG lastNewHook = started;
    ULONGLONG builderSeenAt{};
    bool reportedOwnership = false;
    bool awaitingEditor = false;
    bool launcherObserved = false;
    bool editorObserved = false;
    std::set<DWORD> knownEditors;
    notch_chinese::owned_job::Snapshot watched;
    for (;;) {
        notch_chinese::owned_job::Snapshot owned;
        if (!notch_chinese::owned_job::Collect(job.value, owned)) break;
        // Retained process handles prevent PID reuse while waiting. Once the
        // Launcher is ready, enumerate threads only when its owned Job changes.
        if (awaitingEditor && owned.ids == watched.ids) {
            PumpMessages(250);
            continue;
        }
        awaitingEditor = false;
        bool launcherSeen{};
        std::set<DWORD> editors;
        std::set<DWORD> builders;
        const auto builderThreads = BuilderThreads(owned, host, launcherSeen, editors, builders);
        launcherObserved = launcherObserved || launcherSeen;
        const bool newEditor = std::any_of(editors.begin(), editors.end(),
            [&](DWORD pid) { return !knownEditors.contains(pid); });
        knownEditors = std::move(editors);
        if (newEditor) {
            editorObserved = true;
            // Launcher readiness cannot prove its later Builder initialized.
            ResetEvent(ready.value);
            ResetEvent(editorReady.value);
            ResetEvent(failure.value);
            initialized = false;
            startupStarted = GetTickCount64();
            builderSeenAt = startupStarted;
        }
        // Release dead thread hooks between editor sessions. The Launcher can
        // create another owned editor after the first one has closed.
        {
            std::vector<Hook> live;
            for (auto& hook : hooks)
                if (WaitForSingleObject(hook.identity, 0) == WAIT_TIMEOUT)
                    live.push_back(std::move(hook));
            hooks.swap(live);
        }
        if (!reportedOwnership) {
            LaunchDiagnostic("owned-processes", static_cast<DWORD>(owned.ids.size()), 0);
            LaunchDiagnostic("recognized-threads", static_cast<DWORD>(builderThreads.size()), 0);
            reportedOwnership = true;
        }
        if (!builderThreads.empty() && !builderSeenAt) builderSeenAt = GetTickCount64();
        for (const DWORD thread : builderThreads) {
            if (AlreadyHooked(hooks, thread)) { WakeHookThread(thread); continue; }
            Handle identity(OpenThread(THREAD_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, thread));
            if (!identity.value || WaitForSingleObject(identity.value, 0) != WAIT_TIMEOUT ||
                !builders.contains(GetProcessIdOfThread(identity.value))) continue;
            HHOOK early = earlyCallback ? SetWindowsHookExW(WH_CBT, earlyCallback, library, thread) : nullptr;
            LaunchDiagnostic("early-hook", thread, early ? 0 : GetLastError());
            LaunchDiagnostic("target-desktop", DesktopIdentity(thread), 0);
            HHOOK hook = SetWindowsHookExW(WH_GETMESSAGE, callback, library, thread);
            LaunchDiagnostic("message-hook", thread, hook ? 0 : GetLastError());
            if (!hook && !early) continue;
            Hook attached(hook, early, thread, std::exchange(identity.value, nullptr));
            hooks.push_back(std::move(attached));
            lastNewHook = GetTickCount64();
            const BOOL posted = PostThreadMessageW(thread, WM_NULL, 0, 0);
            LaunchDiagnostic("wake-hook", thread, posted ? 0 : GetLastError());
            WakeHookThread(thread);
        }
        if (WaitForSingleObject(editorObserved ? editorReady.value : ready.value, 0) == WAIT_OBJECT_0) {
            initialized = true;
            launchGuard.Close();
        }
        if (WaitForSingleObject(failure.value, 0) == WAIT_OBJECT_0 && !initialized) break;
        // The runtime pins itself and signals after installing its own hooks.
        // A short quiet period covers startup thread churn without repeatedly
        // waking every host thread for another five seconds.
        if (initialized && GetTickCount64() - lastNewHook >= 500) {
            if (!launcherSeen) break;
            awaitingEditor = true;
            watched = std::move(owned);
        }
        if (!initialized && builderSeenAt && GetTickCount64() - builderSeenAt >= 60000) break;
        if (!awaitingEditor && owned.ids.empty()) {
            userClosedLauncher = notch_chinese::owned_job::ClosedBeforeReady(
                launcherObserved, editorObserved, rootProcess.value);
            break;
        }
        if (!initialized && GetTickCount64() - startupStarted >= 120000) break;
        // Windows can dispatch cross-process hook work back to the installing
        // thread. Keep its queue responsive while waiting for initialization.
        PumpMessages(awaitingEditor ? 250 : 50);
    }
    hooks.clear();
    FreeLibrary(library);
    launchGuard.Close();
    if (!initialized) {
        if (!noDialog && !userClosedLauncher) MessageBoxW(nullptr,
            L"未能接入本次启动的 Notch，程序已保留英文界面。", L"Notch 中文",
            MB_OK | MB_ICONWARNING);
        return userClosedLauncher ? 0 : 5;
    }
    return 0;
}

}  // namespace

int WINAPI wWinMain(_In_ HINSTANCE, _In_opt_ HINSTANCE, _In_ LPWSTR, _In_ int) {
    try { return Launch(); }
    catch (...) {
        MessageBoxW(nullptr, L"启动器遇到未处理错误，未修改 Notch。", L"Notch 中文",
                    MB_OK | MB_ICONERROR);
        return 2;
    }
}

