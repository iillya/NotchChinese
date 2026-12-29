#include "../native/owned_job.h"
#include <cassert>
#include <iostream>
#include <string>

int wmain(int argc, wchar_t**) {
    if (argc > 1) { Sleep(30000); return 0; }
    using namespace notch_chinese::owned_job;
    const std::wstring markerName = L"Local\\NotchChineseJobFixture_" +
        std::to_wstring(GetCurrentProcessId()) + L"_" + std::to_wstring(GetTickCount64());
    DWORD markerError{};
    HANDLE starting = ClaimLaunchMarker(markerName.c_str(), markerError);
    assert(starting && markerError == ERROR_SUCCESS);
    assert(!ClaimLaunchMarker(markerName.c_str(), markerError) && markerError == ERROR_ALREADY_EXISTS);
    assert(CloseHandle(starting));
    starting = ClaimLaunchMarker(markerName.c_str(), markerError);
    assert(starting && markerError == ERROR_SUCCESS);
    assert(CloseHandle(starting));
    const std::filesystem::path root = LR"(C:\Programs\Notch)";
    assert(ClassifyImage(LR"(c:\PROGRAMS\nOTCH\NotchIndie.exe)", root) == ImageRole::editor);
    assert(ClassifyImage(LR"(C:\Programs\Notch\NotchLauncher.exe)", root) == ImageRole::launcher);
    assert(ClassifyImage(LR"(C:\Programs\Notch\Notch.exe)", root) == ImageRole::unrecognized);
    assert(ClassifyImage(LR"(C:\Programs\Notch\Extra\NotchIndie.exe)", root) == ImageRole::unrecognized);
    assert(ClassifyImage(LR"(C:\Programs\Notch2\NotchIndie.exe)", root) == ImageRole::unrecognized);
    wchar_t path[32768]{};
    assert(GetModuleFileNameW(nullptr, path, 32768));
    const auto launch = [&]() {
        auto command = std::wstring(L"\"") + path + L"\" --child";
        STARTUPINFOW startup{sizeof(startup)};
        PROCESS_INFORMATION process{};
        assert(CreateProcessW(path, command.data(), nullptr, nullptr, FALSE, CREATE_SUSPENDED,
                              nullptr, nullptr, &startup, &process));
        return process;
    };
    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    assert(job);
    HANDLE scope = CreateJobObjectW(nullptr, nullptr);
    assert(scope);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    assert(SetInformationJobObject(scope, JobObjectExtendedLimitInformation, &limits, sizeof(limits)));
    auto owned = launch(), unrelated = launch();
    assert(AssignProcessToJobObject(scope, owned.hProcess));
    assert(AssignProcessToJobObject(scope, unrelated.hProcess));
    assert(AssignProcessToJobObject(job, owned.hProcess));
    assert(ResumeThread(owned.hThread) != static_cast<DWORD>(-1));
    assert(ResumeThread(unrelated.hThread) != static_cast<DWORD>(-1));
    assert(!ClosedBeforeReady(true, false, owned.hProcess));
    {
        notch_chinese::owned_job::Snapshot snapshot;
        assert(notch_chinese::owned_job::Collect(job, snapshot));
        assert(snapshot.ids.size() == 1 && snapshot.ids.contains(owned.dwProcessId));
        assert(!snapshot.ids.contains(unrelated.dwProcessId) && snapshot.processes.size() == 1);
        assert(snapshot.processes.front().id == owned.dwProcessId &&
               GetProcessId(snapshot.processes.front().handle) == owned.dwProcessId);
    }
    // The product launcher must leave its host alive when its Job closes.
    CloseHandle(job);
    assert(WaitForSingleObject(owned.hProcess, 0) == WAIT_TIMEOUT);
    assert(TerminateProcess(owned.hProcess, 0));
    assert(TerminateProcess(unrelated.hProcess, 17));
    for (auto* process : {&owned, &unrelated})
        assert(WaitForSingleObject(process->hProcess, 5000) == WAIT_OBJECT_0);
    assert(!ClosedBeforeReady(false, false, owned.hProcess));
    assert(ClosedBeforeReady(true, false, owned.hProcess));
    assert(!ClosedBeforeReady(true, true, owned.hProcess));
    assert(!ClosedBeforeReady(true, false, unrelated.hProcess));
    for (auto* process : {&owned, &unrelated}) {
        CloseHandle(process->hThread); CloseHandle(process->hProcess);
    }
    CloseHandle(scope);
    std::cout << "PASS: owned Job excludes unrelated processes, pins identities and leaves host alive on close\n";
    std::cout << "PASS: rejected launch never pins startup marker; only exact host root owns editor images\n";
    std::cout << "PASS: premature gateway or editor exit cannot masquerade as a clean Launcher close\n";
    return 0;
}
