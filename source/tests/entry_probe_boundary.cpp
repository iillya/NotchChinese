#include "../native/gdi_display_hooks.h"
#include <windows.h>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>

int wmain(int argc, wchar_t** argv) {
    assert(argc == 2);
    assert(SetEnvironmentVariableW(L"NOTCH_CHINESE_PROBE_LOG", argv[1]));
    using Measure = BOOL(WINAPI*)(HDC, LPCWSTR, int, LPSIZE);
    const auto cached = reinterpret_cast<Measure>(GetProcAddress(GetModuleHandleW(L"gdi32.dll"), "GetTextExtentPoint32W"));
    HDC screen = GetDC(nullptr);
    HDC memory = CreateCompatibleDC(screen);
    ReleaseDC(nullptr, screen);
    assert(memory && cached);
    SIZE before{}, after{};
    assert(cached(memory, L"File", 4, &before));
    std::wstring error;
    assert(notch_chinese::InstallDisplayHooks(nullptr, error));
    assert(cached(memory, L"File", 4, &after));
    assert(before.cx == after.cx && before.cy == after.cy);
    RECT rectangle{0, 0, 100, 30};
    DrawTextW(memory, L"File", 4, &rectangle, DT_CALCRECT);
    std::ifstream file{std::filesystem::path(argv[1])};
    const std::string log{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    assert(log.find("GetTextExtentPoint32WEntered") != std::string::npos);
    assert(log.find("File") != std::string::npos);
    DeleteDC(memory);
    std::cout << "PASS: cached API function pointer observed, original measurement preserved\n";
}
