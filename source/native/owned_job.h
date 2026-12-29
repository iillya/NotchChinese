#pragma once
#include <windows.h>
#include <filesystem>
#include <set>
#include <utility>
#include <vector>

namespace notch_chinese::owned_job {
inline bool ClosedBeforeReady(bool launcherObserved, bool editorObserved, HANDLE gateway) noexcept {
    DWORD status{};
    return launcherObserved && !editorObserved && GetExitCodeProcess(gateway, &status) && status == 0;
}

inline HANDLE ClaimLaunchMarker(const wchar_t* name, DWORD& error) noexcept {
    SetLastError(ERROR_SUCCESS);
    const HANDLE marker = CreateMutexW(nullptr, FALSE, name);
    error = GetLastError();
    if (marker && error == ERROR_ALREADY_EXISTS) {
        CloseHandle(marker);
        return nullptr;
    }
    return marker;
}

enum class ImageRole { unrecognized, launcher, editor };
inline ImageRole ClassifyImage(const std::filesystem::path& image,
                               const std::filesystem::path& host) {
    if (CompareStringOrdinal(image.parent_path().c_str(), -1, host.c_str(), -1, TRUE) != CSTR_EQUAL)
        return ImageRole::unrecognized;
    const auto name = image.filename();
    if (CompareStringOrdinal(name.c_str(), -1, L"NotchLauncher.exe", -1, TRUE) == CSTR_EQUAL)
        return ImageRole::launcher;
    for (const auto* editor : {L"NotchIndie.exe", L"NotchEDU.exe", L"NotchVFX.exe", L"NotchRFX.exe"})
        if (CompareStringOrdinal(name.c_str(), -1, editor, -1, TRUE) == CSTR_EQUAL) return ImageRole::editor;
    return ImageRole::unrecognized;
}

struct Process final {
    DWORD id{};
    HANDLE handle{};
    Process(DWORD processId, HANDLE value) : id(processId), handle(value) {}
    ~Process() { if (handle) CloseHandle(handle); }
    Process(const Process&) = delete;
    Process& operator=(const Process&) = delete;
    Process(Process&& other) noexcept : id(other.id), handle(std::exchange(other.handle, nullptr)) {}
};
struct Snapshot final {
    std::vector<Process> processes;
    std::set<DWORD> ids;
};
// Holding process handles pins identities while thread hooks are attached.
// A recycled PID or an unrelated same-name process cannot enter this set.
inline bool Collect(HANDLE job, Snapshot& output) {
    output.ids.clear(); output.processes.clear();
    for (std::size_t capacity = 64; capacity <= 65536; capacity *= 2) {
        std::vector<ULONG_PTR> storage(capacity + 2);
        auto* list = reinterpret_cast<JOBOBJECT_BASIC_PROCESS_ID_LIST*>(storage.data());
        if (!QueryInformationJobObject(job, JobObjectBasicProcessIdList, list,
                static_cast<DWORD>(storage.size() * sizeof(ULONG_PTR)), nullptr)) {
            if (GetLastError() == ERROR_MORE_DATA) continue;
            return false;
        }
        if (list->NumberOfProcessIdsInList > capacity) return false;
        for (DWORD i = 0; i < list->NumberOfProcessIdsInList; ++i) {
            if (list->ProcessIdList[i] > MAXDWORD) return false;
            const DWORD pid = static_cast<DWORD>(list->ProcessIdList[i]);
            HANDLE handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid);
            if (!handle) {
                if (GetLastError() == ERROR_INVALID_PARAMETER) continue;
                return false;
            }
            Process process(pid, handle);
            BOOL member = FALSE;
            if (!IsProcessInJob(handle, job, &member)) return false;
            if (member && WaitForSingleObject(handle, 0) == WAIT_TIMEOUT) {
                output.ids.insert(pid); output.processes.push_back(std::move(process));
            }
        }
        return true;
    }
    return false;
}
} // namespace notch_chinese::owned_job
