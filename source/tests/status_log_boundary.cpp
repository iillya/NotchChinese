#include "../native/status_log.h"
#include <array>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>

namespace {
constexpr unsigned records = 500;
std::string Record(DWORD process, unsigned index) {
    return "{\"pid\":" + std::to_string(process) + ",\"record\":" + std::to_string(index) +
        ",\"message\":\"并发诊断记录\"}";
}
}

int wmain(int argc, wchar_t** argv) {
    assert(argc == 2);
    if (std::wstring_view(argv[1]) == L"--writer") {
        for (unsigned index = 0; index < records; ++index) {
            SetLastError(ERROR_ACCESS_DENIED);
            notch_chinese::AppendStatusLine(Record(GetCurrentProcessId(), index) + "\n");
            assert(GetLastError() == ERROR_ACCESS_DENIED);
        }
        return 0;
    }
    SetEnvironmentVariableW(L"NOTCH_CHINESE_STATUS_LOG", nullptr);
    SetLastError(ERROR_INVALID_DATA);
    assert(!notch_chinese::StatusLoggingEnabled());
    notch_chinese::AppendStatusLine("disabled\n");
    assert(GetLastError() == ERROR_INVALID_DATA);
    const std::filesystem::path directory(argv[1]);
    std::filesystem::create_directories(directory);
    const auto path = directory / (L"status-" + std::to_wstring(GetCurrentProcessId()) + L".jsonl");
    assert(!std::filesystem::exists(path));
    assert(SetEnvironmentVariableW(L"NOTCH_CHINESE_STATUS_LOG", path.c_str()));
    std::wstring image(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, image.data(), static_cast<DWORD>(image.size()));
    assert(length && length < image.size());
    image.resize(length);
    std::array<PROCESS_INFORMATION, 4> processes{};
    std::set<std::string> expected;
    for (auto& process : processes) {
        std::wstring command = L"\"" + image + L"\" --writer";
        STARTUPINFOW startup{sizeof(startup)};
        assert(CreateProcessW(image.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
            nullptr, nullptr, &startup, &process));
        for (unsigned index = 0; index < records; ++index) expected.insert(Record(process.dwProcessId, index));
    }
    for (auto& process : processes) {
        assert(WaitForSingleObject(process.hProcess, 15000) == WAIT_OBJECT_0);
        DWORD code{};
        assert(GetExitCodeProcess(process.hProcess, &code) && code == 0);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
    std::ifstream input(path, std::ios::binary);
    std::string line;
    while (std::getline(input, line)) assert(expected.erase(line) == 1);
    assert(expected.empty());
    input.close();
    std::filesystem::remove(path);
    SetEnvironmentVariableW(L"NOTCH_CHINESE_STATUS_LOG", nullptr);
    std::cout << "PASS: 2000 complete concurrent process records, disabled logging and last-error preservation\n";
}
