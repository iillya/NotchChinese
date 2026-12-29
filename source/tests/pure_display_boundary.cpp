#include "../native/gdi_display_hooks.h"
#include "../native/menu_display_controls.h"
#include "../native/translation_dictionary.h"

#include <windows.h>

#include <cassert>
#include <filesystem>
#include <iostream>
#include <vector>

namespace {

unsigned resizeMessages{}, eraseMessages{}, framePaints{};
unsigned dockLayouts{};
LRESULT CALLBACK DockWindow(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == 0x0361) { // MFC WM_SIZEPARENT
        ++dockLayouts;
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

LRESULT CALLBACK RefreshWindow(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_SIZE) ++resizeMessages;
    if (message == WM_ERASEBKGND) ++eraseMessages;
    if (message == WM_NCPAINT) ++framePaints;
    return DefWindowProcW(window, message, wparam, lparam);
}

void RefreshWithoutResize() {
    WNDCLASSW type{};
    type.lpfnWndProc = RefreshWindow;
    type.hInstance = GetModuleHandleW(nullptr);
    type.lpszClassName = L"NotchChineseRefreshBoundary";
    assert(RegisterClassW(&type));
    HWND window = CreateWindowW(type.lpszClassName, L"Display refresh boundary",
        WS_OVERLAPPEDWINDOW, 0, 0, 300, 200, nullptr, nullptr, type.hInstance, nullptr);
    assert(window);
    ShowWindow(window, SW_SHOWNOACTIVATE);
    UpdateWindow(window);
    resizeMessages = eraseMessages = framePaints = 0;
    for (unsigned i = 0; i < 1000; ++i) {
        notch_chinese::SetDisplayTranslationEnabled((i & 1) != 0);
        notch_chinese::InvalidateDisplayThreadWindows();
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    assert(resizeMessages == 0 && eraseMessages == 0 && framePaints == 0);
    HMENU menu = CreateMenu();
    assert(menu && AppendMenuW(menu, MF_STRING, 1, L"File"));
    assert(SetMenu(window, menu));
    // Model the UI waiting on a renderer while that renderer requests a
    // language repaint. No UI messages are pumped during the wait.
    HANDLE worker = CreateThread(nullptr, 0, [](void*) -> DWORD {
        for (unsigned i = 0; i < 1000; ++i) {
            notch_chinese::SetDisplayTranslationEnabled((i & 1) != 0);
            notch_chinese::InvalidateDisplayThreadWindows();
        }
        return 0;
    }, nullptr, 0, nullptr);
    assert(worker);
    if (WaitForSingleObject(worker, 5000) != WAIT_OBJECT_0) {
        std::cerr << "FAIL: cross-thread language redraw blocked the renderer\n";
        ExitProcess(4);
    }
    CloseHandle(worker);
    std::cout << "PASS: 1000 cross-thread language redraws with UI waiting\n";
    DestroyWindow(window);
    assert(UnregisterClassW(type.lpszClassName, type.hInstance));
}

using DrawTextWFn = int(WINAPI*)(HDC, LPCWSTR, int, LPRECT, UINT);
using ExtentFn = BOOL(WINAPI*)(HDC, LPCWSTR, int, LPSIZE);

std::vector<unsigned char> Pixels(HDC dc, HBITMAP bitmap, int width, int height) {
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    std::vector<unsigned char> pixels(static_cast<std::size_t>(width * height * 4));
    assert(GetDIBits(dc, bitmap, 0, height, pixels.data(), &info, DIB_RGB_COLORS));
    return pixels;
}

void Clear(HDC dc, int width, int height) {
    RECT rectangle{0, 0, width, height};
    FillRect(dc, &rectangle, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    assert(argc == 2);
    RefreshWithoutResize();
    notch_chinese::SetDisplayTranslationEnabled(true);
    notch_chinese::TranslationDictionary dictionary;
    std::wstring error;
    assert(dictionary.Load(std::filesystem::path(argv[1]), error));

    HMODULE user = GetModuleHandleW(L"USER32.dll");
    HMODULE gdi = GetModuleHandleW(L"GDI32.dll");
    const auto originalDraw = reinterpret_cast<DrawTextWFn>(GetProcAddress(user, "DrawTextW"));
    const auto originalDrawAnsi = reinterpret_cast<decltype(&DrawTextA)>(GetProcAddress(user, "DrawTextA"));
    const auto originalDrawEx = reinterpret_cast<decltype(&DrawTextExW)>(GetProcAddress(user, "DrawTextExW"));
    const auto originalExtent = reinterpret_cast<ExtentFn>(GetProcAddress(gdi, "GetTextExtentPoint32W"));
    const auto originalAnsiExtent = reinterpret_cast<decltype(&GetTextExtentPoint32A)>(GetProcAddress(gdi, "GetTextExtentPoint32A"));
    assert(originalDraw && originalDrawAnsi && originalDrawEx && originalExtent && originalAnsiExtent);

    constexpr int width = 240;
    constexpr int height = 80;
    HDC screen = GetDC(nullptr);
    HDC dc = CreateCompatibleDC(screen);
    HBITMAP bitmap = CreateCompatibleBitmap(screen, width, height);
    ReleaseDC(nullptr, screen);
    assert(dc && bitmap);
    const HGDIOBJ previousBitmap = SelectObject(dc, bitmap);
    HFONT sourceFont = CreateFontW(-24, 8, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                   OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                   DEFAULT_PITCH, L"Arial");
    HFONT displayFont = CreateFontW(-24, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                    OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                    DEFAULT_PITCH, L"Microsoft YaHei UI");
    assert(sourceFont && displayFont);
    const HGDIOBJ previousFont = SelectObject(dc, displayFont);
    SetTextColor(dc, RGB(0, 0, 0));
    SetBkMode(dc, TRANSPARENT);

    Clear(dc, width, height);
    RECT expectedRect{0, 0, width, height};
    originalDraw(dc, L"文件", 2, &expectedRect, DT_LEFT | DT_TOP | DT_SINGLELINE);
    const auto expected = Pixels(dc, bitmap, width, height);
    SIZE expectedSize{};
    assert(originalExtent(dc, L"文件", 2, &expectedSize));
    SelectObject(dc, sourceFont);
    SIZE workerExpected{};
    assert(originalExtent(dc, L"File", 4, &workerExpected));

    std::cerr << "stage=install\n";
    assert(notch_chinese::InstallDisplayHooks(&dictionary, error));
    std::cerr << "stage=installed slots=" << notch_chinese::DisplayHookSlotCount() << "\n";
    assert(notch_chinese::DisplayHookSlotCount() > 0);
    struct WorkerMeasure { HFONT font; SIZE expected; } workerMeasure{sourceFont, workerExpected};
    HANDLE measurementThread = CreateThread(nullptr, 0, [](void* parameter) -> DWORD {
        const auto& fixture = *static_cast<const WorkerMeasure*>(parameter);
        const HDC workerDc = CreateCompatibleDC(nullptr);
        assert(workerDc);
        const HGDIOBJ previous = SelectObject(workerDc, fixture.font);
        assert(previous && previous != HGDI_ERROR);
        SIZE measured{};
        const bool unchanged = GetTextExtentPoint32W(workerDc, L"File", 4, &measured) &&
            measured.cx == fixture.expected.cx && measured.cy == fixture.expected.cy;
        SelectObject(workerDc, previous);
        DeleteDC(workerDc);
        return unchanged ? 0 : 1;
    }, &workerMeasure, 0, nullptr);
    assert(measurementThread && WaitForSingleObject(measurementThread, 5000) == WAIT_OBJECT_0);
    DWORD measurementExit{};
    assert(GetExitCodeThread(measurementThread, &measurementExit) && measurementExit == 0);
    CloseHandle(measurementThread);
    std::cout << "PASS: a background thread calling the same GDI import retains its original metrics\n";
    wchar_t source[] = L"File";
    Clear(dc, width, height);
    RECT actualRect{0, 0, width, height};
    std::cerr << "stage=translated-draw\n";
    DrawTextW(dc, source, 4, &actualRect, DT_LEFT | DT_TOP | DT_SINGLELINE);
    std::cerr << "stage=translated-pixels\n";
    const auto translated = Pixels(dc, bitmap, width, height);
    assert(translated == expected);
    assert(wcscmp(source, L"File") == 0);
    assert(GetCurrentObject(dc, OBJ_FONT) == sourceFont);

    RECT contractOriginal{0, 0, width, height}, contractHooked = contractOriginal;
    DRAWTEXTPARAMS originalParams{sizeof(originalParams), 4, 2, 5, 0};
    DRAWTEXTPARAMS hookedParams = originalParams;
    constexpr UINT contractFlags = DT_CALCRECT | DT_SINGLELINE;
    assert(originalDrawEx(dc, source, -1, &contractOriginal, contractFlags, &originalParams) ==
        DrawTextExW(dc, source, -1, &contractHooked, contractFlags, &hookedParams));
    assert(EqualRect(&contractOriginal, &contractHooked) &&
        hookedParams.uiLengthDrawn == originalParams.uiLengthDrawn && wcscmp(source, L"File") == 0);

    // MENU layout commonly uses DT_CALCRECT before its later paint. Verify
    // both routes use natural CJK widths even when the source font is narrow.
    RECT expectedMenu{0, 0, 0, 0};
    SelectObject(dc, displayFont);
    originalDraw(dc, L"文件", 2, &expectedMenu, DT_CALCRECT | DT_SINGLELINE);
    SelectObject(dc, sourceFont);
    RECT actualMenu{0, 0, 0, 0};
    DrawTextW(dc, source, 4, &actualMenu, DT_CALCRECT | DT_SINGLELINE);
    assert(actualMenu.right == expectedMenu.right && actualMenu.bottom == expectedMenu.bottom);
    assert(dictionary.Find(L"&Cut") == nullptr);
    Clear(dc, width, height);
    SelectObject(dc, displayFont);
    RECT expectedMnemonic{0, 0, width, height};
    originalDraw(dc, L"剪切", 2, &expectedMnemonic, DT_SINGLELINE);
    const auto mnemonicPixels = Pixels(dc, bitmap, width, height);
    RECT expectedMnemonicMeasure{};
    originalDraw(dc, L"剪切", 2, &expectedMnemonicMeasure, DT_CALCRECT | DT_SINGLELINE);
    SelectObject(dc, sourceFont);
    wchar_t mnemonic[] = L"&Cut";
    RECT mnemonicMeasure{};
    DrawTextW(dc, mnemonic, -1, &mnemonicMeasure, DT_CALCRECT | DT_SINGLELINE);
    assert(mnemonicMeasure.right == expectedMnemonicMeasure.right &&
           mnemonicMeasure.bottom == expectedMnemonicMeasure.bottom);
    Clear(dc, width, height);
    RECT mnemonicRect{0, 0, width, height};
    DrawTextW(dc, mnemonic, -1, &mnemonicRect, DT_SINGLELINE);
    assert(Pixels(dc, bitmap, width, height) == mnemonicPixels);
    assert(wcscmp(mnemonic, L"&Cut") == 0);
    for (const wchar_t* literal : {L"&Cut", L"&&Cut"}) {
        Clear(dc, width, height);
        RECT literalRect{0, 0, width, height};
        const UINT format = DT_SINGLELINE | (literal[1] == L'&' ? 0 : DT_NOPREFIX);
        originalDraw(dc, literal, -1, &literalRect, format);
        const auto literalPixels = Pixels(dc, bitmap, width, height);
        Clear(dc, width, height);
        DrawTextW(dc, literal, -1, &literalRect, format);
        assert(Pixels(dc, bitmap, width, height) == literalPixels);
    }
    const auto checkEllipsis = [&](auto original, auto hooked, const auto* caption) {
        using Character = std::remove_cvref_t<decltype(*caption)>;
        Character originalBuffer[24]{};
        Character hookedBuffer[24]{};
        const auto length = std::char_traits<Character>::length(caption);
        std::char_traits<Character>::copy(originalBuffer, caption, length);
        std::char_traits<Character>::copy(hookedBuffer, caption, length);
        RECT originalRect{0, 0, 41, height}, hookedRect = originalRect;
        constexpr UINT format = DT_MODIFYSTRING | DT_END_ELLIPSIS | DT_SINGLELINE;
        Clear(dc, width, height);
        const int originalHeight = original(dc, originalBuffer, -1, &originalRect, format);
        const auto originalPixels = Pixels(dc, bitmap, width, height);
        Clear(dc, width, height);
        assert(hooked(dc, hookedBuffer, -1, &hookedRect, format) == originalHeight);
        assert(std::basic_string_view<Character>(originalBuffer) != caption);
        assert(std::basic_string_view<Character>(hookedBuffer) == originalBuffer);
        assert(EqualRect(&originalRect, &hookedRect));
        assert(Pixels(dc, bitmap, width, height) == originalPixels);
    };
    checkEllipsis(originalDraw, DrawTextW, L"Devices");
    checkEllipsis(originalDrawAnsi, DrawTextA, "Devices");
    checkEllipsis([&](HDC target, LPWSTR text, int count, LPRECT rect, UINT format) {
        return originalDrawEx(target, text, count, rect, format, nullptr);
    }, [](HDC target, LPWSTR text, int count, LPRECT rect, UINT format) {
        return DrawTextExW(target, text, count, rect, format, nullptr);
    }, L"Devices");
    assert(GetCurrentObject(dc, OBJ_FONT) == sourceFont);

    SIZE actualSize{};
    std::cerr << "stage=translated-measure\n";
    assert(GetTextExtentPoint32W(dc, source, 4, &actualSize));
    assert(actualSize.cx == expectedSize.cx && actualSize.cy == expectedSize.cy);
    SIZE cachedSize{};
    assert(originalExtent(dc, source, 4, &cachedSize));
    assert(cachedSize.cx == expectedSize.cx && cachedSize.cy == expectedSize.cy);
    SIZE ansiSize{};
    assert(GetTextExtentPoint32A(dc, "File", 4, &ansiSize));
    assert(ansiSize.cx == expectedSize.cx && ansiSize.cy == expectedSize.cy);
    SIZE cachedAnsiSize{};
    assert(originalAnsiExtent(dc, "File", 4, &cachedAnsiSize));
    assert(cachedAnsiSize.cx == expectedSize.cx && cachedAnsiSize.cy == expectedSize.cy);
    Clear(dc, width, height);
    RECT ansiRect{0, 0, width, height};
    DrawTextA(dc, "File", 4, &ansiRect, DT_SINGLELINE);
    assert(Pixels(dc, bitmap, width, height) == expected);
    assert(wcscmp(source, L"File") == 0);
    assert(GetCurrentObject(dc, OBJ_FONT) == sourceFont);

    const wchar_t mixedCaption[] = L"Duplicate Composition: <中文名称>";
    const wchar_t expectedCaption[] = L"复制合成：<中文名称>";
    SIZE expectedMixed{}, actualMixed{};
    SelectObject(dc, displayFont);
    assert(originalExtent(dc, expectedCaption, static_cast<int>(std::size(expectedCaption)-1), &expectedMixed));
    SelectObject(dc, sourceFont);
    assert(GetTextExtentPoint32W(dc, mixedCaption, static_cast<int>(std::size(mixedCaption)-1), &actualMixed));
    assert(actualMixed.cx == expectedMixed.cx && actualMixed.cy == expectedMixed.cy);
    assert(wcscmp(mixedCaption, L"Duplicate Composition: <中文名称>") == 0);
    assert(GetCurrentObject(dc, OBJ_FONT) == sourceFont);

    notch_chinese::SetDisplayTranslationEnabled(false);
    std::cerr << "stage=disabled-draw\n";
    Clear(dc, width, height);
    RECT englishRect{0, 0, width, height};
    DrawTextW(dc, source, 4, &englishRect, DT_LEFT | DT_TOP | DT_SINGLELINE);
    assert(Pixels(dc, bitmap, width, height) != expected);
    assert(wcscmp(source, L"File") == 0);
    assert(GetCurrentObject(dc, OBJ_FONT) == sourceFont);

    WNDCLASSW menuClass{};
    menuClass.lpfnWndProc = DefWindowProcW;
    menuClass.hInstance = GetModuleHandleW(nullptr);
    menuClass.lpszClassName = L"Afx:NotchChineseStableMenuBoundary";
    assert(RegisterClassW(&menuClass));
    HWND menuFrame = CreateWindowW(menuClass.lpszClassName, L"Menu metric fixture",
        WS_OVERLAPPEDWINDOW, 0, 0, 300, 200, nullptr, nullptr, menuClass.hInstance, nullptr);
    assert(menuFrame);
    for (const int fontHeight : {12, 18, 24, 36}) {
        HFONT menuFont = CreateFontW(-fontHeight, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, 0, 0, 0, 0, L"Segoe UI");
        assert(menuFont);
        const auto old = SelectObject(dc, menuFont);
        SIZE widths[2][6]{};
        for (unsigned index = 0; index < 100; ++index) {
            notch_chinese::SetDisplayTranslationEnabled((index & 1) != 0);
            auto& baselines = widths[index & 1];
            unsigned headingIndex{};
            for (const auto label : {L"File", L"Edit", L"Project", L"Devices", L"View", L"Help"}) {
                SIZE measured{}, classic{}, extended{};
                const auto length = static_cast<int>(wcslen(label));
                assert(GetTextExtentPoint32W(dc, label, length, &measured));
                assert(GetTextExtentPointW(dc, label, length, &classic));
                assert(GetTextExtentExPointW(dc, label, length, 0, nullptr, nullptr, &extended));
                assert(classic.cx == measured.cx && extended.cx == measured.cx);
                auto& baseline = baselines[headingIndex++];
                if (!baseline.cx) baseline = measured;
                assert(measured.cx == baseline.cx && measured.cy == baseline.cy);
                RECT calcW{7, 11, 1000, 1000}, calcEx = calcW, calcA = calcW;
                char narrow[9]{};
                wchar_t writable[9]{};
                for (int pos = 0; pos < length; ++pos) {
                    narrow[pos] = static_cast<char>(label[pos]);
                    writable[pos] = label[pos];
                }
                constexpr UINT flags = DT_CALCRECT | DT_SINGLELINE;
                assert(DrawTextW(dc, label, -1, &calcW, flags) == baseline.cy);
                assert(DrawTextExW(dc, writable, length, &calcEx, flags, nullptr) == baseline.cy);
                assert(DrawTextA(dc, narrow, -1, &calcA, flags) == baseline.cy);
                assert(EqualRect(&calcW, &calcEx) && EqualRect(&calcW, &calcA));
                assert(calcW.right - calcW.left == measured.cx && calcW.bottom - calcW.top == measured.cy);
            }
            SIZE ansi{};
            assert(GetTextExtentPoint32A(dc, "Devices", 7, &ansi));
            assert(ansi.cx == baselines[3].cx && ansi.cy == baselines[3].cy);
            assert(baselines[5].cx > baselines[3].cx);
        }
        assert(widths[0][3].cx != widths[1][3].cx);
        HDC windowDc = GetDC(menuFrame);
        assert(windowDc);
        const auto before = SelectObject(windowDc, menuFont);
        auto helpBand = [&](unsigned language) {
            LONG left{};
            for (unsigned n = 0; n < 5; ++n) left += widths[language][n].cx;
            return RECT{left, 0, left + widths[language][5].cx, widths[language][5].cy};
        };
        RECT drawBand = helpBand(0);
        notch_chinese::SetDisplayTranslationEnabled(false);
        assert(DrawTextW(windowDc, L"&Help", -1, &drawBand, DT_SINGLELINE) > 0);
        const auto english = notch_chinese::menu_controls::GeometrySnapshot();
        drawBand = helpBand(1);
        notch_chinese::SetDisplayTranslationEnabled(true);
        assert(DrawTextW(windowDc, L"&Help", -1, &drawBand, DT_SINGLELINE) > 0);
        const auto chinese = notch_chinese::menu_controls::GeometrySnapshot();
        assert(english.owner == menuFrame && chinese.owner == menuFrame);
        assert(english.author.right == helpBand(0).right && chinese.author.right == helpBand(1).right);
        assert(EqualRect(&english.language, &chinese.language) && EqualRect(&english.author, &chinese.author));
        assert(english.language.right == english.author.left && chinese.language.right == chinese.author.left);
        assert(GetCurrentObject(windowDc, OBJ_FONT) == menuFont);
        SelectObject(windowDc, before);
        ReleaseDC(menuFrame, windowDc);
        SelectObject(dc, old);
        DeleteObject(menuFont);
    }
    WNDCLASSW dockClass = menuClass;
    dockClass.lpfnWndProc = DockWindow;
    dockClass.lpszClassName = L"XTPDockBar";
    assert(RegisterClassW(&dockClass));
    WNDCLASSW toolbarClass = menuClass;
    toolbarClass.lpszClassName = L"XTPToolBar";
    assert(RegisterClassW(&toolbarClass));
    const HWND dock = CreateWindowW(dockClass.lpszClassName, nullptr, WS_CHILD | WS_VISIBLE,
        0, 0, 250, 24, menuFrame, reinterpret_cast<HMENU>(static_cast<INT_PTR>(0xe81b)),
        dockClass.hInstance, nullptr);
    assert(dock);
    ShowWindow(menuFrame, SW_SHOWNOACTIVATE);
    const HWND toolbar = CreateWindowW(toolbarClass.lpszClassName, nullptr, WS_CHILD | WS_VISIBLE,
        0, 0, 250, 24, dock, nullptr, toolbarClass.hInstance, nullptr);
    assert(toolbar);
    for (const bool chinese : {true, false}) {
        notch_chinese::SetDisplayTranslationEnabled(chinese);
        assert(ValidateRect(menuFrame, nullptr) && ValidateRect(dock, nullptr) && ValidateRect(toolbar, nullptr));
        notch_chinese::InvalidateDisplayThreadWindows();
        assert(GetUpdateRect(menuFrame, nullptr, FALSE));
        assert(GetUpdateRect(dock, nullptr, FALSE) && GetUpdateRect(toolbar, nullptr, FALSE));
        assert(dockLayouts == 0);
        MSG layout{};
        assert(!PeekMessageW(&layout, menuFrame, WM_SIZE, WM_SIZE, PM_REMOVE));
        notch_chinese::InvalidateDisplayThreadWindows(true);
        assert(PeekMessageW(&layout, menuFrame, WM_SIZE, WM_SIZE, PM_REMOVE));
        RECT client{};
        assert(GetClientRect(menuFrame, &client));
        assert(layout.hwnd == menuFrame && layout.wParam == SIZE_RESTORED &&
               layout.lParam == MAKELPARAM(client.right, client.bottom));
        assert(!PeekMessageW(&layout, menuFrame, WM_SIZE, WM_SIZE, PM_REMOVE) && dockLayouts == 0);
    }
    DestroyWindow(menuFrame);
    UnregisterClassW(toolbarClass.lpszClassName, toolbarClass.hInstance);
    UnregisterClassW(dockClass.lpszClassName, dockClass.hInstance);
    UnregisterClassW(menuClass.lpszClassName, menuClass.hInstance);
    std::cout << "PASS: CalcRect A/W/Ex, extent and control bounds follow the active language at four font scales\n";
    std::cout << "PASS: XTP dock and toolbar are invalidated without a private layout transaction\n";

    SelectObject(dc, previousFont);
    SelectObject(dc, previousBitmap);
    DeleteObject(sourceFont);
    DeleteObject(displayFont);
    DeleteObject(bitmap);
    DeleteDC(dc);
    std::cout << "PASS: display-only draw/measure/font substitution, toggle and source preservation\n";
    return 0;
}


