#pragma once
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <string_view>
#include <atomic>
#include <array>
#include <string>
#include <mutex>
#include "display_host_window.h"

namespace notch_chinese::menu_controls {
inline bool OwnsMenuLayout() noexcept {
    return GetModuleHandleW(L"NotchIndie.exe") || GetModuleHandleW(L"NotchEDU.exe") ||
        GetModuleHandleW(L"NotchVFX.exe") || GetModuleHandleW(L"NotchRFX.exe") || CurrentThreadOwnsDisplayHost();
}
inline constexpr std::array<std::wstring_view, 5> headings{L"File", L"Edit", L"Project", L"Devices", L"View"};
inline bool Heading(std::wstring_view text) noexcept {
    if (text.starts_with(L"&")) text.remove_prefix(1);
    if (text == L"Help") return true;
    for (const auto heading : headings) if (text == heading) return true;
    return false;
}

inline std::atomic<int> hover{}, pressed{};
inline thread_local bool settingsPressed{};
inline void CancelPress() noexcept {
    pressed = 0;
    settingsPressed = false;
}
struct Geometry { HWND owner{}; RECT language{}, author{}, heading{}; LONG spacer{}; };
inline std::mutex geometryMutex;
inline Geometry hitGeometry;
inline Geometry GeometrySnapshot() {
    std::lock_guard lock(geometryMutex);
    return hitGeometry;
}
inline HWND Owner() { return GeometrySnapshot().owner; }
inline void RequestMenuLayout() noexcept {
    const HWND frame = Owner();
    if (!IsDisplayHostWindow(frame) || !IsWindowVisible(frame) || !IsWindowEnabled(frame) || IsIconic(frame))
        return;
    const DWORD thread = GetCurrentThreadId();
    for (HWND dock = FindWindowExW(frame, nullptr, L"XTPDockBar", nullptr); dock;
         dock = FindWindowExW(frame, dock, L"XTPDockBar", nullptr)) {
        if (GetWindowThreadProcessId(dock, nullptr) != thread || !IsWindowVisible(dock)) continue;
        const HWND bar = FindWindowExW(dock, nullptr, L"XTPToolBar", nullptr);
        if (!bar || GetWindowThreadProcessId(bar, nullptr) != thread || !IsWindowVisible(bar)) continue;
        RECT client{};
        if (!GetClientRect(frame, &client) || IsRectEmpty(&client) ||
            client.right > MAXWORD || client.bottom > MAXWORD) return;
        // XTP caches its command rectangles at frame layout. Queue the current
        // viewport once, outside the input callback. Never enter a CWnd here.
        PostMessageW(frame, WM_SIZE, IsZoomed(frame) ? SIZE_MAXIMIZED : SIZE_RESTORED,
                     MAKELPARAM(client.right, client.bottom));
        return;
    }
}
inline constexpr COLORREF linkColor=RGB(102,170,255);
inline constexpr COLORREF barColor=RGB(26,26,26);
inline constexpr COLORREF hoverColor=RGB((26*3+102)/4,(26*3+170)/4,(26*3+255)/4);
inline thread_local unsigned long long toggles{};
inline std::atomic<int> sampled[13]{};
inline std::string Diagnostics() {
    std::string result="[";
    for (const auto& value : sampled) {
        if (result.size() > 1) result += ",";
        result += std::to_string(value.load());
    }
    return result+"]";
}
inline void Repaint() noexcept {
    const auto geometry = GeometrySnapshot();
    if (geometry.owner) {
        RECT area{geometry.heading.left, geometry.heading.top, geometry.author.right, geometry.author.bottom};
        RedrawWindow(geometry.owner, &area, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_NOERASE | RDW_NOFRAME);
    }
}
inline int At(const Geometry& geometry, POINT point) noexcept {
    return PtInRect(&geometry.language,point)?1:PtInRect(&geometry.author,point)?2:0;
}
inline void UpdateHover(int value) noexcept {
    if(hover!=value){hover=value;Repaint();}
}
inline void CALLBACK Poll(HWND,UINT,UINT_PTR,DWORD) {
    POINT point{}; int value{};
    const auto geometry = GeometrySnapshot();
    const HWND target = geometry.owner;
    if (target && !GetCapture() && IsWindowVisible(target) && GetForegroundWindow() == target && GetCursorPos(&point) &&
        ScreenToClient(target, &point))
        value = PtInRect(&geometry.language, point) ? 1 : PtInRect(&geometry.author, point) ? 2 : 0;
    UpdateHover(value);
    sampled[0]=geometry.language.left;sampled[1]=geometry.language.top;sampled[2]=geometry.language.right;sampled[3]=geometry.language.bottom;
    sampled[4]=geometry.author.left;sampled[5]=geometry.author.top;sampled[6]=geometry.author.right;sampled[7]=geometry.author.bottom;
    sampled[8]=point.x;sampled[9]=point.y;sampled[10]=value;sampled[11]=pressed.load();
    sampled[12]=geometry.spacer;
    if(value) SetCursor(LoadCursorW(nullptr,IDC_HAND));
}
inline constexpr wchar_t chineseHelp[]=L"帮助";
inline constexpr wchar_t englishHelp[]=L"Help";
inline constexpr wchar_t languageLabel[]=L"中/英";
inline constexpr wchar_t authorLabel[]=L"Bilibili 神说要凑数汉化";
struct HelpMetrics { LONG heading{}, language{}, author{}, height{}, inset{}, spacer{}; };
inline bool Help(std::wstring_view text) noexcept {return text==L"Help" || text==L"&Help";}
inline bool PlaceHelp(HWND owner, const RECT& rect, const HelpMetrics& metrics, Geometry& geometry) noexcept {
    const auto width = static_cast<LONGLONG>(metrics.heading) + metrics.language + metrics.author;
    if (rect.bottom<=rect.top || metrics.height<=0 || metrics.heading<=0 || metrics.language<=0 ||
        metrics.author<=0 || width>static_cast<LONGLONG>(rect.right)-rect.left) return false;
    const LONG buttonLeft = rect.left+metrics.heading;
    const LONG authorLeft = buttonLeft+metrics.language;
    geometry = {owner, {buttonLeft,rect.top,authorLeft,rect.bottom},
        {authorLeft,rect.top,authorLeft+metrics.author,rect.bottom}, rect, metrics.spacer};
    return true;
}
inline HWND HelpOwner(HDC dc) noexcept {
    if (const HWND drawing = WindowFromDC(dc)) {
        const HWND root = GetAncestor(drawing, GA_ROOT);
        return IsDisplayHostWindow(root) ? root : nullptr;
    }
    // XTP also paints into a memory DC while the Builder is inactive.
    if (const HWND owner = Owner()) {
        if (IsDisplayHostWindow(owner) && IsWindowVisible(owner)) return owner;
    }
    GUITHREADINFO info{sizeof(info)};
    if (!GetGUIThreadInfo(GetCurrentThreadId(), &info) || !info.hwndActive) return nullptr;
    const HWND root = GetAncestor(info.hwndActive, GA_ROOT);
    return IsDisplayHostWindow(root) ? root : nullptr;
}
inline void PublishGeometry(HDC dc, Geometry snapshot) noexcept {
    const HWND drawingWindow=WindowFromDC(dc);
    if (drawingWindow && drawingWindow != snapshot.owner) {
        for (RECT* area : {&snapshot.language, &snapshot.author, &snapshot.heading})
            MapWindowPoints(drawingWindow, snapshot.owner, reinterpret_cast<POINT*>(area), 2);
    }
    std::lock_guard lock(geometryMutex);
    hitGeometry = snapshot;
}
inline int Hit(const MSG& message) noexcept {
    if (message.message == WM_MOUSEMOVE && (message.wParam & (MK_LBUTTON | MK_RBUTTON | MK_MBUTTON)) &&
        !pressed.load() && !settingsPressed) return 0;
    const auto geometry = GeometrySnapshot();
    if (!geometry.owner || GetCapture() || !IsWindowVisible(geometry.owner) ||
        GetAncestor(message.hwnd, GA_ROOT) != geometry.owner) return 0;
    POINT point{GET_X_LPARAM(message.lParam), GET_Y_LPARAM(message.lParam)};
    if (message.hwnd != geometry.owner &&
        (!ClientToScreen(message.hwnd, &point) || !ScreenToClient(geometry.owner, &point))) return 0;
    return At(geometry,point);
}

template<class Draw> inline bool PaintControls(HDC dc,const Geometry& geometry,const HelpMetrics& metrics,
    bool chinese,Draw draw,int& result) {
    RECT help=geometry.heading;help.right=geometry.language.left;
    const RECT& rect=geometry.heading;
    const int saved=SaveDC(dc);
    if(!saved) return false;
    if(IntersectClipRect(dc,rect.left,rect.top,rect.right,rect.bottom)==ERROR) {
        RestoreDC(dc,saved);
        return false;
    }
    const wchar_t* caption=chinese?chineseHelp:englishHelp;
    const COLORREF helpColor=GetTextColor(dc);
    POINT pointer{};
    const bool helpHover=GetForegroundWindow()==geometry.owner && GetCursorPos(&pointer) &&
        ScreenToClient(geometry.owner,&pointer) && PtInRect(&help,pointer);
    SetTextColor(dc,helpHover?RGB(255,255,255):RGB(170,170,170));
    result=draw(dc,caption,-1,&help,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
    SetTextColor(dc,helpColor);
    RECT tail{geometry.language.left,rect.top,rect.right,rect.bottom};
    HBRUSH background=CreateSolidBrush(barColor);
    if(background){FillRect(dc,&tail,background);DeleteObject(background);}
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,linkColor);
    for(int action=1;action<=2;++action) {
        RECT button=action==1?geometry.language:geometry.author;
        if(hover==action) {
            HBRUSH highlight=CreateSolidBrush(hoverColor);
            if(highlight){FillRect(dc,&button,highlight);DeleteObject(highlight);}
        }
        button.left+=metrics.inset;button.right-=metrics.inset;
        draw(dc,action==1?languageLabel:authorLabel,-1,&button,
             DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
    }
    RestoreDC(dc,saved);
    return true;
}
}

