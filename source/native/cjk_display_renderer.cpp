#include "cjk_display_renderer.h"
#include "cjk_text_raster.h"
#include "slug_display_resolver.h"
#include <intrin.h>
#include <cmath>
#include <map>
#include <string>
#include <string_view>
#include <array>

extern "C" {
extern void* NotchSlugDrawOriginal;
extern void* NotchSlugWidthOriginal;
extern void* NotchSlugHeightOriginal;
const char* NotchSlugObserve(unsigned,const char*,const void*,const void*,const void*) noexcept;
}
namespace {
using Draw=void (*)(void*,const char*,float,unsigned,const float*,int,unsigned,int);
using Measure=float (*)(void*,const char*,float,int,int);
using Upload=void* (*)(void*,int,const wchar_t*,const void*,int,int,int,int);
using Bitmap=void (*)(void*,void*,const float*,const float*,const float*,const float*,const float*,int);
struct Entry {notch_chinese::CjkTextRaster raster;std::wstring name;};
struct RasterKeyLess {
    using is_transparent=void;
    bool operator()(std::pair<std::string_view,int> left,std::pair<std::string_view,int> right) const noexcept {
        return left<right;
    }
};
std::map<std::pair<std::string,int>,Entry,RasterKeyLess> cache;
size_t bytes{};
const Entry* Raster(const char* text,float size) {
    if(!std::isfinite(size) || size<4 || size>128) return nullptr;
    const int height=static_cast<int>(std::lround(size));
    const auto key=std::make_pair(std::string_view(text),height);
    if(const auto found=cache.find(key);found!=cache.end()) return &found->second;
    constexpr size_t maximumBytes=8*1024*1024;
    if(cache.size()>=256 || bytes>=maximumBytes) return nullptr;
    const int length=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text,-1,nullptr,0);
    if(length<=1 || length>2049) return nullptr;
    std::wstring wide(static_cast<size_t>(length),L'\0');
    if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text,-1,wide.data(),length)!=length) return nullptr;
    wide.resize(static_cast<size_t>(length)-1);
    Entry prepared;
    if(!notch_chinese::RasterizeCjkText(wide,height,prepared.raster)) return nullptr;
    const size_t cost=prepared.raster.pixels.size()*sizeof(std::uint32_t);
    if(cost>maximumBytes-bytes) return nullptr;
    prepared.name=L"__NotchChineseDisplayGlyphs_"+std::to_wstring(cache.size()+1);
    const auto [entry,inserted]=cache.emplace(std::pair<std::string,int>(key),std::move(prepared));
    if(inserted) bytes+=cost;
    return &entry->second;
}
const char* Translate(unsigned kind,void* self,const char* text,const void* caller) {
    std::array<unsigned char,80> outgoing{};
    return NotchSlugObserve(kind,text,caller,self,outgoing.data());
}
}

extern "C" void NotchCjkDraw(void* self,const char* text,float size,unsigned color,const float* position,
                               int limit,unsigned flags,int font) {
    const char* translated=Translate(0,self,text,_ReturnAddress());
    if(translated!=text && position) {
        try {
            if(const auto* entry=Raster(translated,size)) {
                const auto& binding = notch_chinese::slug::displayBinding;
                const auto upload=reinterpret_cast<Upload>(binding.methods[static_cast<size_t>(notch_chinese::slug::DisplayMethod::upload)]);
                const auto draw=reinterpret_cast<Bitmap>(binding.methods[static_cast<size_t>(notch_chinese::slug::DisplayMethod::bitmap)]);
                const auto& raster=entry->raster;
                void* texture=upload(self,0,entry->name.c_str(),raster.pixels.data(),raster.width,raster.height,32,raster.width*4);
                if(texture) {
                    // Slug receives a baseline anchor; GDI's bitmap starts at
                    // the top of the line after internal-leading removal.
                    const float first[]{position[0]-2,position[1]-raster.ascent-2};
                    const float last[]{first[0]+static_cast<float>(raster.width)/raster.pixelScale,
                                       first[1]+static_cast<float>(raster.height)/raster.pixelScale};
                    const float uvFirst[]{0,0};
                    const float uvLast[]{static_cast<float>(raster.width),static_cast<float>(raster.height)};
                    // Slug treats the low byte as red and only reads the packed
                    // alpha when its explicit-alpha flag is set. Most captions
                    // pass 0x00ffffff; treating that as ARGB makes them invisible.
                    const float tint[]{static_cast<float>(color&255)/255.0f,static_cast<float>((color>>8)&255)/255.0f,
                                       static_cast<float>((color>>16)&255)/255.0f,
                                       (flags&0x40)?static_cast<float>(color>>24)/255.0f:1.0f};
                    draw(self,texture,first,last,uvFirst,uvLast,tint,0);
                    return;
                }
            }
        } catch(...) {}
    }
    reinterpret_cast<Draw>(NotchSlugDrawOriginal)(self,text,size,color,position,limit,flags,font);
}
extern "C" float NotchCjkWidth(void* self,const char* text,float size,int limit,int font) {
    const char* translated=Translate(1,self,text,_ReturnAddress());
    if(translated!=text) {
        try {if(const auto* entry=Raster(translated,size)) return static_cast<float>(entry->raster.advance);} catch(...) {}
    }
    return reinterpret_cast<Measure>(NotchSlugWidthOriginal)(self,text,size,limit,font);
}
extern "C" float NotchCjkHeight(void* self,const char* text,float size,int limit,int font) {
    const char* translated=Translate(2,self,text,_ReturnAddress());
    if(translated!=text) {
        try {if(const auto* entry=Raster(translated,size)) return static_cast<float>(entry->raster.lineHeight);} catch(...) {}
    }
    return reinterpret_cast<Measure>(NotchSlugHeightOriginal)(self,text,size,limit,font);
}
