#include <cassert>
#include <cstring>
#include <iostream>

extern "C" {
void* NotchSlugDrawOriginal{};
void* NotchSlugWidthOriginal{};
void* NotchSlugHeightOriginal{};
double NotchSlugDrawHook(void*,const char*,float,int,const void*,int,unsigned,int);
float NotchSlugWidthHook(void*,const char*,float,int,int);
float NotchSlugHeightHook(void*,const char*,float,int,int);
}
namespace {
const char source[]="3D Primitive: Box";
const char replacement[]="translated display copy";
int calls{};
int token{};
void* instance=&token;
double Draw(void* self,const char* text,float size,int x,const void* rect,int limit,unsigned flags,int font) {
    assert(self==instance && std::strcmp(text,replacement)==0 && size==19.25f && x==-37);
    assert(rect==&token && limit==9999 && flags==0x71 && font==2);
    return 12.5;
}
float Width(void* self,const char* text,float size,int limit,int font) {
    assert(self==instance && std::strcmp(text,replacement)==0 && size==19.25f && limit==4999 && font==1);
    return 7.125f;
}
float Height(void* self,const char* text,float size,int limit,int font) {
    assert(self==instance && std::strcmp(text,replacement)==0 && size==19.25f && limit==3999 && font==0);
    return 9.75f;
}
}
extern "C" const char* NotchSlugObserve(unsigned kind,const char* text,const void* caller,
                                       const void* self,const void* stack) noexcept {
    assert(kind<3 && text==source && caller && self==instance && stack);
    int font{};
    float size{};
    std::memcpy(&font,static_cast<const char*>(stack)+(kind==0?0x40:0x28),sizeof(font));
    std::memcpy(&size,static_cast<const char*>(stack)-0x58,sizeof(size));
    assert(font==(kind==0?2:kind==1?1:0) && size==19.25f);
    ++calls;
    return replacement;
}
int main() {
    NotchSlugDrawOriginal=reinterpret_cast<void*>(&Draw);
    NotchSlugWidthOriginal=reinterpret_cast<void*>(&Width);
    NotchSlugHeightOriginal=reinterpret_cast<void*>(&Height);
    for (int i=0;i<1000;++i) {
        assert(NotchSlugDrawHook(instance,source,19.25f,-37,&token,9999,0x71,2)==12.5);
        assert(NotchSlugWidthHook(instance,source,19.25f,4999,1)==7.125f);
        assert(NotchSlugHeightHook(instance,source,19.25f,3999,0)==9.75f);
    }
    assert(calls==3000 && std::strcmp(source,"3D Primitive: Box")==0);
    std::cout<<"PASS: 3000 Slug ABI forwards, mixed register/stack args, float/double results and source preservation\n";
}
