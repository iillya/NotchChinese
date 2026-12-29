#include "../native/slug_display_hooks.h"
#include "../native/translation_dictionary.h"
#include "../native/slug_display_slots.h"
#include <atomic>
#include <cassert>
#include <cstring>
#include <iostream>
#include <thread>
#include <vector>

extern "C" const char* NotchSlugObserve(unsigned,const char*,const void*,const void*,const void*) noexcept;
extern "C" {
extern void* NotchSlugDrawOriginal;
extern void* NotchSlugWidthOriginal;
extern void* NotchSlugHeightOriginal;
double NotchSlugDrawHook(void*,const char*,float,int,const void*,int,unsigned,int);
float NotchSlugWidthHook(void*,const char*,float,int,int);
float NotchSlugHeightHook(void*,const char*,float,int,int);
}
namespace {
std::atomic<bool> enabled{true};
bool allowThunkCaller{};
int contextToken{};
double DrawReceiver(void* context,const char* text,float size,int x,const void* rect,int limit,unsigned flags,int font) {
    assert(context==&contextToken && std::strcmp(text,"三维图元：盒体")==0);
    assert(size==16.25f && x==-31 && rect==&contextToken && limit==8192 && flags==0x85 && font==3);
    return 14.25;
}
float MeasureReceiver(void* context,const char* text,float size,int limit,int font) {
    assert(context==&contextToken && std::strcmp(text,"三维图元：盒体")==0);
    assert(size==16.25f && limit==8192 && font==3);
    return 91.5f;
}
}
extern "C" bool NotchSlugTestCallerApproved(const void* caller) noexcept {
    return caller==reinterpret_cast<const void*>(1) || (allowThunkCaller && caller);
}
namespace notch_chinese {
bool DisplayTranslationEnabled() noexcept { return enabled.load(); }
}
int wmain(int argc,wchar_t** argv) {
    assert(argc==2);
    notch_chinese::TranslationDictionary dictionary;
    std::wstring error;
    assert(dictionary.Load(argv[1],error));
    notch_chinese::ConfigureSlugDisplay(&dictionary,GetCurrentThreadId());
    alignas(16) unsigned char stack[128]{};
    const void* caller=reinterpret_cast<const void*>(1);
    const char source[]="3D Primitive: Box";
    const int font=0;
    std::memcpy(stack+0x40,&font,sizeof(font));
    SetLastError(0x7182);
    const char* translated=NotchSlugObserve(0,source,caller,nullptr,stack);
    assert(translated!=source && std::strcmp(translated,"三维图元：盒体")==0);
    assert(GetLastError()==0x7182 && std::strcmp(source,"3D Primitive: Box")==0);
    const char channelSource[]="Specular Colour R";
    const char* channelText=NotchSlugObserve(0,channelSource,caller,nullptr,stack);
    assert(channelText!=channelSource && std::strcmp(channelText,"镜面反射颜色 R")==0);
    for(unsigned kind:{1u,2u}) assert(NotchSlugObserve(kind,channelSource,caller,nullptr,stack)==channelText);
    assert(std::strcmp(channelSource,"Specular Colour R")==0);
    const char tooltip[]="Creates a highly accurate, world scale point cloud from MOVIN\nsystems data.";
    const char* tooltipText=NotchSlugObserve(0,tooltip,caller,nullptr,stack);
    assert(tooltipText!=tooltip && std::strcmp(tooltipText,"根据 MOVIN 系统数据创建高精度、实际尺寸的点云。")==0);
    for(unsigned kind:{1u,2u}) assert(NotchSlugObserve(kind,tooltip,caller,nullptr,stack)==tooltipText);
    assert(std::strchr(tooltip,'\n')!=nullptr);
    const char wrappedCaption[]="Float Array\nTo Points";
    assert(NotchSlugObserve(0,wrappedCaption,caller,nullptr,stack)==wrappedCaption);
    const char customChannel[]="My custom colour R";
    assert(NotchSlugObserve(0,customChannel,caller,nullptr,stack)==customChannel);
    int actualFont{};
    std::memcpy(&actualFont,stack+0x40,sizeof(actualFont));
    assert(actualFont==3);
    for (unsigned kind:{1u,2u}) {
        std::memcpy(stack+0x28,&font,sizeof(font));
        assert(NotchSlugObserve(kind,source,caller,nullptr,stack)==translated);
        std::memcpy(&actualFont,stack+0x28,sizeof(actualFont));
        assert(actualFont==3);
    }
    const char custom[]="3D Primitive: My Custom Name";
    const char fuzzy[]="3D Primitiv: Box";
    const char invalid[]={static_cast<char>(0xc0),static_cast<char>(0xaf),0};
    for (const char* original:{custom,fuzzy,invalid}) {
        std::memcpy(stack+0x40,&font,sizeof(font));
        assert(NotchSlugObserve(0,original,caller,nullptr,stack)==original);
        std::memcpy(&actualFont,stack+0x40,sizeof(actualFont));
        assert(actualFont==font);
    }
    enabled=false;
    assert(NotchSlugObserve(0,source,caller,nullptr,stack)==source);
    enabled=true;
    assert(NotchSlugObserve(0,source,nullptr,nullptr,stack)==source);
    assert(NotchSlugObserve(3,source,caller,nullptr,stack)==source);
    assert(NotchSlugObserve(0,nullptr,caller,nullptr,stack)==nullptr);
    assert(NotchSlugObserve(0,source,caller,nullptr,nullptr)==source);
    assert(NotchSlugObserve(0,reinterpret_cast<const char*>(1),caller,nullptr,stack)==reinterpret_cast<const char*>(1));
    std::thread worker([&] {
        assert(NotchSlugObserve(0,source,caller,nullptr,stack)==source);
    });
    worker.join();
    // Source addresses may be reused by the host with different contents.
    // Entries must key text bytes, and old display pointers must stay valid.
    char reused[32]="Null";
    const char* nullText=NotchSlugObserve(0,reused,caller,nullptr,stack);
    assert(nullText!=reused);
    strcpy_s(reused,"Hybrid Renderer");
    const char* renderer=NotchSlugObserve(0,reused,caller,nullptr,stack);
    assert(renderer!=reused && std::strcmp(nullText,renderer)!=0);
    for (unsigned i=0;i<17000;++i) {
        const std::string unique="custom user name "+std::to_string(i);
        assert(NotchSlugObserve(0,unique.c_str(),caller,nullptr,stack)==unique.c_str());
    }
    assert(std::strcmp(translated,"三维图元：盒体")==0);
    assert(NotchSlugObserve(0,source,caller,nullptr,stack)==translated);
    // Exercise the real observer and assembly together: the final receiver
    // must get the Chinese pointer AND outgoing font, with other ABI intact.
    NotchSlugDrawOriginal=reinterpret_cast<void*>(&DrawReceiver);
    NotchSlugWidthOriginal=reinterpret_cast<void*>(&MeasureReceiver);
    NotchSlugHeightOriginal=reinterpret_cast<void*>(&MeasureReceiver);
    allowThunkCaller=true;
    assert(NotchSlugDrawHook(&contextToken,source,16.25f,-31,&contextToken,8192,0x85,0)==14.25);
    assert(NotchSlugWidthHook(&contextToken,source,16.25f,8192,0)==91.5f);
    assert(NotchSlugHeightHook(&contextToken,source,16.25f,8192,0)==91.5f);
    auto** table=static_cast<void**>(VirtualAlloc(nullptr,4096,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
    assert(table);
    void* expected[]{reinterpret_cast<void*>(&DrawReceiver),reinterpret_cast<void*>(&MeasureReceiver),reinterpret_cast<void*>(&MeasureReceiver)};
    void* hooks[]{reinterpret_cast<void*>(&NotchSlugDrawHook),reinterpret_cast<void*>(&NotchSlugWidthHook),reinterpret_cast<void*>(&NotchSlugHeightHook)};
    void** slots[]{table+13,table+18,table+19};
    for(size_t i=0;i<3;++i) *slots[i]=expected[i];
    DWORD protection{};
    assert(VirtualProtect(table,4096,PAGE_READONLY,&protection));
    DWORD slotError{};
    void* wrong[]{nullptr,expected[1],expected[2]};
    assert(!notch_chinese::slug::SwapDisplaySlots(slots,wrong,hooks,slotError) && slotError==ERROR_INVALID_DATA);
    assert(table[13]==expected[0]);
    assert(notch_chinese::slug::SwapDisplaySlots(slots,expected,hooks,slotError));
    MEMORY_BASIC_INFORMATION memory{};
    assert(VirtualQuery(table,&memory,sizeof(memory)) && memory.Protect==PAGE_READONLY);
    using DrawFn=decltype(&NotchSlugDrawHook);
    using MeasureFn=decltype(&NotchSlugWidthHook);
    assert(reinterpret_cast<DrawFn>(table[13])(&contextToken,source,16.25f,-31,&contextToken,8192,0x85,0)==14.25);
    assert(reinterpret_cast<MeasureFn>(table[18])(&contextToken,source,16.25f,8192,0)==91.5f);
    assert(reinterpret_cast<MeasureFn>(table[19])(&contextToken,source,16.25f,8192,0)==91.5f);
    assert(notch_chinese::slug::SwapDisplaySlots(slots,hooks,expected,slotError));
    assert(VirtualQuery(table,&memory,sizeof(memory)) && memory.Protect==PAGE_READONLY);
    assert(VirtualFree(table,0,MEM_RELEASE));
    SYSTEM_INFO system{};
    GetSystemInfo(&system);
    const size_t pageSize=system.dwPageSize;
    auto* pages=static_cast<unsigned char*>(VirtualAlloc(nullptr,pageSize*2,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
    assert(pages);
    auto** boundary=reinterpret_cast<void**>(pages+pageSize);
    void** splitSlots[]{boundary-1,boundary,boundary+1};
    for(size_t index=0;index<3;++index) *splitSlots[index]=expected[index];
    assert(VirtualProtect(pages,pageSize,PAGE_READONLY,&protection));
    assert(!notch_chinese::slug::SwapDisplaySlots(splitSlots,expected,hooks,slotError));
    assert(slotError==ERROR_INVALID_ADDRESS);
    for(size_t index=0;index<3;++index) assert(*splitSlots[index]==expected[index]);
    assert(VirtualQuery(pages,&memory,sizeof(memory)) && memory.Protect==PAGE_READONLY);
    assert(VirtualQuery(boundary,&memory,sizeof(memory)) && memory.Protect==PAGE_READWRITE);
    assert(VirtualProtect(boundary,pageSize,PAGE_READONLY,&protection));
    assert(notch_chinese::slug::SwapDisplaySlots(splitSlots,expected,hooks,slotError));
    for(size_t index=0;index<3;++index) assert(*splitSlots[index]==hooks[index]);
    assert(VirtualQuery(boundary,&memory,sizeof(memory)) && memory.Protect==PAGE_READONLY);
    assert(VirtualFree(pages,0,MEM_RELEASE));
    allowThunkCaller=false;
    assert(std::strcmp(source,"3D Primitive: Box")==0);
    // Negative-cache churn must still allow a newly encountered real caption.
    const char sphere[]="3D Primitive: Sphere";
    assert(NotchSlugObserve(0,sphere,caller,nullptr,stack)!=sphere);
    std::cout<<"PASS: Slug display UTF8, paired CJK font, toggle, caller/thread scope, immutable stable bounded copies and custom names\n";
}
