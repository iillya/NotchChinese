#pragma once
#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <string_view>
#include <vector>

namespace notch_chinese {
struct CjkTextRaster {
    int width{},height{},advance{},lineHeight{},ascent{};
    static constexpr int pixelScale=4;
    std::vector<std::uint32_t> pixels; // Premultiplied white RGBA, transparent background.
};

// The UI's JP/KR Slug assets lack simplified glyphs. Rasterize with an installed
// Windows CJK face for upload through the existing presentation texture path.
// Nothing is registered globally and no font or host file is modified.
inline bool RasterizeCjkText(std::wstring_view text,int size,CjkTextRaster& output) noexcept {
    output={};
    if(text.empty() || text.size()>2048 || size<4 || size>128) return false;
    struct Context {
        HDC dc=CreateCompatibleDC(nullptr);
        HFONT font{};
        HBITMAP bitmap{};
        HGDIOBJ oldFont{},oldBitmap{};
        ~Context() {
            if(dc && oldBitmap) SelectObject(dc,oldBitmap);
            if(dc && oldFont) SelectObject(dc,oldFont);
            if(bitmap) DeleteObject(bitmap);
            if(font) DeleteObject(font);
            if(dc) DeleteDC(dc);
        }
    } context;
    if(!context.dc) return false;
    try {
        std::vector<WORD> glyphs(text.size());
        for(const wchar_t* family:{L"Microsoft YaHei UI",L"Microsoft YaHei",L"SimSun"}) {
            HFONT font=CreateFontW(-size* CjkTextRaster::pixelScale,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                                  OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,family);
            if(!font) continue;
            const HGDIOBJ old=SelectObject(context.dc,font);
            const DWORD count=GetGlyphIndicesW(context.dc,text.data(),static_cast<int>(text.size()),glyphs.data(),GGI_MARK_NONEXISTING_GLYPHS);
            if(count!=GDI_ERROR && std::none_of(glyphs.begin(),glyphs.end(),[](WORD glyph){return glyph==0xffff;})) {
                context.font=font;context.oldFont=old;break;
            }
            SelectObject(context.dc,old);DeleteObject(font);
        }
        if(!context.font) return false; // Never silently render replacement boxes.
        SIZE extent{};
        TEXTMETRICW metrics{};
        if(!GetTextExtentPoint32W(context.dc,text.data(),static_cast<int>(text.size()),&extent) ||
           !GetTextMetricsW(context.dc,&metrics) || extent.cx<1 || extent.cx>8192) return false;
        CjkTextRaster raster;
        constexpr int scale=CjkTextRaster::pixelScale;
        raster.advance=(extent.cx+scale-1)/scale;
        raster.lineHeight=(metrics.tmHeight-metrics.tmInternalLeading+scale-1)/scale;
        raster.ascent=(metrics.tmAscent-metrics.tmInternalLeading+scale-1)/scale;
        raster.width=raster.advance*scale+4*scale;raster.height=metrics.tmHeight+4*scale;
        BITMAPINFO info{};
        info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth=raster.width;info.bmiHeader.biHeight=-raster.height;
        info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
        void* bits{};
        context.bitmap=CreateDIBSection(context.dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
        if(!context.bitmap || !bits) return false;
        context.oldBitmap=SelectObject(context.dc,context.bitmap);
        const size_t count=static_cast<size_t>(raster.width)*raster.height;
        std::fill_n(static_cast<std::uint32_t*>(bits),count,0u);
        SetBkMode(context.dc,TRANSPARENT);SetTextColor(context.dc,RGB(255,255,255));
        if(!TextOutW(context.dc,2*scale,2*scale-metrics.tmInternalLeading,text.data(),static_cast<int>(text.size()))) return false;
        GdiFlush();
        raster.pixels.resize(count);
        const auto* source=static_cast<const std::uint32_t*>(bits);
        for(size_t i=0;i<count;++i) {
            const auto alpha=(source[i]>>16)&255u;
            raster.pixels[i]=alpha*0x01010101u;
        }
        output=std::move(raster);
        return true;
    } catch(...) {return false;}
}
}
