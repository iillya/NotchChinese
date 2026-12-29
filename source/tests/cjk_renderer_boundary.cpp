#include "../native/cjk_display_renderer.h"
#include "../native/cjk_text_raster.h"
#include "../native/slug_display_resolver.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <map>
#include <string>
extern "C" {void* NotchSlugDrawOriginal{};void* NotchSlugWidthOriginal{};void* NotchSlugHeightOriginal{};}
namespace {
bool enabled=true;
std::string translated="三维图元：圆环体";
unsigned uploads{},draws{},fallbacks{};
int token{};
float anchor[]{20,30};
float expectedTint[]{1,1,1,1};
struct UploadedRaster {const void* pixels;int width,height;};
std::map<std::wstring,UploadedRaster> names;
void* Upload(void*,int tag,const wchar_t* name,const void* pixels,int width,int height,int bits,int stride) {
    assert(tag==0 && pixels && width>4 && height>4 && bits==32 && stride==width*4);
    const auto [entry,inserted]=names.emplace(name,UploadedRaster{pixels,width,height});
    if(!inserted) {
        assert(entry->second.pixels==pixels);
        assert(entry->second.width==width && entry->second.height==height);
    }
    ++uploads;return &token;
}
void Bitmap(void*,void* texture,const float* a,const float* b,const float* u,const float* v,const float* color,int mode) {
    notch_chinese::CjkTextRaster expected;
    assert(notch_chinese::RasterizeCjkText(L"三维图元：圆环体",16,expected));
    assert(texture==&token && a[0]==18 && a[1]==28-expected.ascent && b[0]>a[0] && b[1]>a[1]);
    assert(u[0]==0 && u[1]==0 && v[0]>4 && v[1]>4 && mode==0);
    for(int i=0;i<4;++i) assert(std::abs(color[i]-expectedTint[i])<0.00001f);
    ++draws;
}
void Original(void*,const char* text,float size,unsigned,const float* position,int limit,unsigned flags,int font) {
    assert(std::string(text)=="3D Primitive: Torus" && size==16 && position==anchor && limit==2000 && flags==0 && font==0);
    ++fallbacks;
}
float Width(void*,const char*,float,int,int) {return 99;}
}
extern "C" const char* NotchSlugObserve(unsigned,const char* source,const void*,const void*,const void*) noexcept {
    return enabled?translated.c_str():source;
}
int main() {
    void* table[34]{};table[32]=reinterpret_cast<void*>(&Upload);table[33]=reinterpret_cast<void*>(&Bitmap);
    void** instance=table;
    notch_chinese::slug::displayBinding.methods[static_cast<size_t>(notch_chinese::slug::DisplayMethod::upload)]=reinterpret_cast<void*>(&Upload);
    notch_chinese::slug::displayBinding.methods[static_cast<size_t>(notch_chinese::slug::DisplayMethod::bitmap)]=reinterpret_cast<void*>(&Bitmap);
    NotchSlugDrawOriginal=reinterpret_cast<void*>(&Original);
    NotchSlugWidthOriginal=reinterpret_cast<void*>(&Width);NotchSlugHeightOriginal=NotchSlugWidthOriginal;
    const char source[]="3D Primitive: Torus";
    NotchCjkDraw(&instance,source,16,0xffffffff,anchor,2000,0,0);
    assert(uploads==1 && draws==1 && fallbacks==0);
    // Real Slug captions commonly omit alpha; the native flag controls whether
    // that byte is meaningful. Also cover its low-byte-red channel order.
    NotchCjkDraw(&instance,source,16,0x00ffffff,anchor,2000,0,0);
    expectedTint[0]=0x33/255.0f;expectedTint[1]=0x22/255.0f;expectedTint[2]=0x11/255.0f;
    expectedTint[3]=0x80/255.0f;
    NotchCjkDraw(&instance,source,16,0x80112233,anchor,2000,0x40,0);
    for(float& channel:expectedTint) channel=1;
    notch_chinese::CjkTextRaster expected;
    assert(notch_chinese::RasterizeCjkText(L"三维图元：圆环体",16,expected));
    assert(NotchCjkWidth(&instance,source,16,2000,0)==expected.advance);
    assert(NotchCjkHeight(&instance,source,16,2000,0)==expected.lineHeight);
    for(unsigned i=0;i<400;++i) {
        translated="三维图元：圆环体"+std::to_string(i);
        NotchCjkDraw(&instance,source,16,0xffffffff,anchor,2000,0,0);
    }
    assert(fallbacks>0 && names.size()<=256 && uploads==draws);
    const unsigned budgetFallbacks=fallbacks;
    translated="三维图元：缓存空间不足";
    assert(NotchCjkWidth(&instance,source,16,2000,0)==99);
    assert(NotchCjkHeight(&instance,source,16,2000,0)==99);
    translated="三维图元：圆环体";
    assert(NotchCjkWidth(&instance,source,16,2000,0)==expected.advance);
    enabled=false;
    NotchCjkDraw(&instance,source,16,0xffffffff,anchor,2000,0,0);
    assert(fallbacks==budgetFallbacks+1 && NotchCjkWidth(&instance,source,16,2000,0)==99);
    enabled=true;translated="\xc0\xaf";
    NotchCjkDraw(&instance,source,16,0xffffffff,anchor,2000,0,0);
    assert(fallbacks==budgetFallbacks+2 && std::string(source)=="3D Primitive: Torus");
    std::cout<<"PASS: full Chinese bitmap display transport, paired metrics, bounded native names, toggle and original preservation\n";
}
