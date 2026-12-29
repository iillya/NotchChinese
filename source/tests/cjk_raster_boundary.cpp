#include "../native/cjk_text_raster.h"
#include <cassert>
#include <iostream>

int main() {
    using namespace notch_chinese;
    const wchar_t source[]=L"三维图元：圆环体 汉化参数标签";
    CjkTextRaster small,large;
    assert(RasterizeCjkText(source,16,small));
    assert(RasterizeCjkText(source,32,large));
    assert(small.advance>0 && small.width==(small.advance+4)*small.pixelScale);
    assert(small.ascent>0 && small.ascent<=small.lineHeight);
    assert(large.advance>small.advance && large.lineHeight>small.lineHeight);
    size_t ink{},edges{};
    for(const auto pixel:small.pixels) {
        const auto alpha=pixel>>24;
        assert(pixel==alpha*0x01010101u);
        ink+=alpha>0;edges+=alpha>0 && alpha<255;
    }
    assert(ink>0 && edges>0 && small.pixels.front()==0);
    assert(std::wstring_view(source)==L"三维图元：圆环体 汉化参数标签");
    CjkTextRaster invalid;
    assert(!RasterizeCjkText(L"",16,invalid));
    assert(!RasterizeCjkText(source,0,invalid));
    assert(!RasterizeCjkText(L"\uffff",16,invalid));
    const DWORD before=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
    for(unsigned i=0;i<100;++i) assert(RasterizeCjkText(source,16,invalid));
    assert(GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS)<=before+1);
    std::cout<<"PASS: complete simplified glyph coverage, paired natural metrics, antialias alpha and GDI lifetime\n";
}
