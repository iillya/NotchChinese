// Read-only accessibility geometry for the test runner's own private frame.
#include <windows.h>
#include <oleacc.h>
#include <algorithm>
#include <iostream>
#include <fstream>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

namespace {
std::set<std::wstring> wanted{L"File",L"Edit",L"Project",L"Devices",L"View",L"Help"};
unsigned visited{};
std::wostream* report=&std::wcout;
IAccessible* rootObject{};
std::wstring HitName(IAccessible* object,LONG x,LONG y,unsigned depth=0) {
    if (!object || depth>12) return {};
    VARIANT hit{};
    if (FAILED(object->accHitTest(x,y,&hit))) return {};
    IDispatch* dispatch{};
    std::wstring name;
    if (hit.vt==VT_I4) {
        BSTR label{};
        if (SUCCEEDED(object->get_accName(hit,&label)) && label) {
            name.assign(label,SysStringLen(label)); SysFreeString(label);
        }
        if (hit.lVal!=CHILDID_SELF) object->get_accChild(hit,&dispatch);
    } else if (hit.vt==VT_DISPATCH && hit.pdispVal) {
        dispatch=hit.pdispVal; dispatch->AddRef();
    }
    if (dispatch) {
        IAccessible* accessible{};
        if (SUCCEEDED(dispatch->QueryInterface(IID_IAccessible,reinterpret_cast<void**>(&accessible)))) {
            name=HitName(accessible,x,y,depth+1); accessible->Release();
        }
        dispatch->Release();
    }
    VariantClear(&hit);
    const std::set<std::wstring> headings{L"File",L"Edit",L"Project",L"Devices",L"View",L"Help"};
    return headings.contains(name) ? name : std::wstring{};
}
void WriteItem(IAccessible* owner,const std::wstring& label,LONG x,LONG y,LONG width,LONG height) {
    const auto hit=HitName(owner,x+width/2,y+height/2);
    *report << L"{\"name\":\"" << label << L"\",\"x\":" << x << L",\"y\":" << y
            << L",\"width\":" << width << L",\"height\":" << height
            << L",\"centerHit\":\"" << hit << L"\",\"hitMatches\":" << (hit==label?L"true":L"false") << L"}\n";
}
bool CaptureHeader(HWND window,const std::filesystem::path& path,bool full=false) {
    if (std::filesystem::exists(path)) return false;
    RECT rectangle{};
    if (!GetWindowRect(window,&rectangle)) return false;
    const int width=rectangle.right-rectangle.left;
    const int height=full ? rectangle.bottom-rectangle.top : 110;
    if (width<=0 || width>16384 || height<=0 || height>16384 || static_cast<long long>(width)*height>32000000) return false;
    HDC screen=GetDC(window);
    HDC memory=CreateCompatibleDC(screen);
    HBITMAP bitmap=CreateCompatibleBitmap(screen,width,height);
    ReleaseDC(window,screen);
    if (!memory || !bitmap) { if(memory) DeleteDC(memory); if(bitmap) DeleteObject(bitmap); return false; }
    const HGDIOBJ previous=SelectObject(memory,bitmap);
    const BOOL painted=PrintWindow(window,memory,2);
    SelectObject(memory,previous);
    BITMAPINFO info{};
    info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth=width; info.bmiHeader.biHeight=-height;
    info.bmiHeader.biPlanes=1; info.bmiHeader.biBitCount=32; info.bmiHeader.biCompression=BI_RGB;
    std::vector<unsigned char> pixels(static_cast<std::size_t>(width)*height*4);
    const bool read=painted && GetDIBits(memory,bitmap,0,height,pixels.data(),&info,DIB_RGB_COLORS)==height;
    DeleteObject(bitmap); DeleteDC(memory);
    if (!read) return false;
    BITMAPFILEHEADER header{};
    header.bfType=0x4d42; header.bfOffBits=sizeof(header)+sizeof(info.bmiHeader);
    header.bfSize=header.bfOffBits+static_cast<DWORD>(pixels.size());
    std::ofstream output(path,std::ios::binary);
    output.write(reinterpret_cast<const char*>(&header),sizeof(header));
    output.write(reinterpret_cast<const char*>(&info.bmiHeader),sizeof(info.bmiHeader));
    output.write(reinterpret_cast<const char*>(pixels.data()),static_cast<std::streamsize>(pixels.size()));
    return static_cast<bool>(output);
}
void Walk(IAccessible* object, unsigned depth, IAccessible* parent=nullptr) {
    if (!object || depth > 12 || visited > 2048 || wanted.empty()) return;
    VARIANT self{}; self.vt = VT_I4; self.lVal = CHILDID_SELF;
    BSTR name{};
    if (SUCCEEDED(object->get_accName(self, &name)) && name) {
        const std::wstring label(name, SysStringLen(name));
        if (wanted.contains(label)) {
            LONG x{},y{},width{},height{};
            if (SUCCEEDED(object->accLocation(&x,&y,&width,&height,self))) {
                WriteItem(parent ? parent : object,label,x,y,width,height);
                wanted.erase(label);
            }
        }
        SysFreeString(name);
    }
    LONG count{};
    if (FAILED(object->get_accChildCount(&count)) || count <= 0) return;
    count = (std::min)(count, 1024L);
    std::vector<VARIANT> children(static_cast<std::size_t>(count));
    LONG obtained{};
    if (FAILED(AccessibleChildren(object,0,count,children.data(),&obtained))) return;
    for (LONG index=0; index<obtained && !wanted.empty(); ++index) {
        ++visited;
        VARIANT& child = children[static_cast<std::size_t>(index)];
        IDispatch* dispatch{};
        if (child.vt == VT_DISPATCH && child.pdispVal) { dispatch=child.pdispVal; dispatch->AddRef(); }
        else if (child.vt == VT_I4) {
            BSTR label{};
            if (SUCCEEDED(object->get_accName(child,&label)) && label) {
                const std::wstring text(label,SysStringLen(label));
                if (wanted.contains(text)) {
                    LONG x{},y{},width{},height{};
                    if (SUCCEEDED(object->accLocation(&x,&y,&width,&height,child))) {
                        WriteItem(object,text,x,y,width,height);
                        wanted.erase(text);
                    }
                }
                SysFreeString(label);
            }
            object->get_accChild(child,&dispatch);
        }
        if (dispatch) {
            IAccessible* accessible{};
            if (SUCCEEDED(dispatch->QueryInterface(IID_IAccessible,reinterpret_cast<void**>(&accessible)))) {
                Walk(accessible,depth+1,object);
                accessible->Release();
            }
            dispatch->Release();
        }
    }
    for (auto& child : children) VariantClear(&child);
}
}
int wmain(int argc,wchar_t** argv) {
    SetProcessDPIAware(); // keep accLocation/accHitTest coordinates physical
    if (argc < 3 || argc > 6) return 2;
    std::wofstream output;
    if (argc>=4) {
        if (std::filesystem::exists(argv[3])) return 6;
        output.open(std::filesystem::path(argv[3]));
        if (!output) return 6;
        report=&output;
    }
    const HWND window=reinterpret_cast<HWND>(_wcstoui64(argv[1],nullptr,10));
    const DWORD expected=wcstoul(argv[2],nullptr,10);
    DWORD actual{}; GetWindowThreadProcessId(window,&actual);
    if (!expected || actual != expected) return 3;
    const HRESULT initialized=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    if (FAILED(initialized)) return 4;
    IAccessible* object{};
    const HRESULT result=AccessibleObjectFromWindow(window,static_cast<DWORD>(OBJID_CLIENT),IID_IAccessible,reinterpret_cast<void**>(&object));
    if (SUCCEEDED(result) && object) { rootObject=object; Walk(object,0); object->Release(); rootObject=nullptr; }
    if (argc>=5) CaptureHeader(window,std::filesystem::path(argv[4]),argc==6 && std::wstring(argv[5])==L"full");
    CoUninitialize();
    return wanted.empty() ? 0 : 5;
}
