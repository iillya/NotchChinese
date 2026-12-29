#include "../native/menu_display_controls.h"
#include <cassert>
#include <iostream>
#include <thread>

int main() {
    using namespace notch_chinese::menu_controls;
    HDC dc=CreateCompatibleDC(nullptr);
    HDC screen=GetDC(nullptr);
    HBITMAP bitmap=CreateCompatibleBitmap(screen,600,40);
    ReleaseDC(nullptr,screen);
    const auto old=SelectObject(dc,bitmap);
    HWND owner=CreateWindowExW(0,L"STATIC",L"",WS_POPUP,0,0,600,40,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    assert(owner);
    RECT rect{0,0,500,40};int result{};
    HDC ineligible=GetDC(owner);
    assert(ineligible);
    assert(!HelpOwner(ineligible));
    ReleaseDC(owner,ineligible);
    const HelpMetrics metrics{60,70,370,40,4};
    Geometry geometry;
    assert(PlaceHelp(owner,rect,metrics,geometry));
    RECT narrow{0,0,499,40};
    Geometry rejected;
    assert(!PlaceHelp(owner,narrow,metrics,rejected));
    for(int state=0;state<=2;++state) {
        hover=state;
        assert(PaintControls(dc,geometry,metrics,true,&DrawTextW,result));
        assert(GetPixel(dc,61,1)==(state==1?hoverColor:barColor));
        assert(GetPixel(dc,131,1)==(state==2?hoverColor:barColor));
        bool blue{};
        for(int y=0;y<40;++y) for(int x=64;x<496;++x) blue|=GetPixel(dc,x,y)==RGB(102,170,255);
        assert(blue);
    }
    assert(At(geometry,{59,20})==0 && At(geometry,{60,20})==1 && At(geometry,{129,20})==1);
    assert(At(geometry,{130,20})==2 && At(geometry,{499,20})==2 && At(geometry,{500,20})==0);
    assert(At(geometry,{100,40})==0 && At(geometry,{100,-1})==0);
    ShowWindow(owner, SW_SHOWNOACTIVATE);
    {
        std::lock_guard lock(geometryMutex);
        hitGeometry = geometry;
    }
    MSG click{};
    click.hwnd = owner;
    click.lParam = MAKELPARAM(100, 20);
    std::thread inputThread([&] {
        assert(Hit(click) == 1 && Owner() == click.hwnd);
    });
    inputThread.join();
    DestroyWindow(owner);
    SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);
    std::cout<<"PASS: Touch blue text, independent tinted hover, leave state, exclusive hit edges, measure preservation\n";
}
