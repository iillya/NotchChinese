#pragma once
#include <windows.h>
#include <cstddef>
#include <algorithm>
#include <array>
#include <cstdint>

namespace notch_chinese::slug {
// Only the three paired presentation dispatch pointers change. Original
// methods stay executable and callable without nearby trampoline allocations.
inline bool SwapDisplaySlots(void** const* slots,void* const* expected,void* const* replacement,DWORD& error) noexcept {
    error=ERROR_SUCCESS;
    std::array<std::uintptr_t,3> addresses{};
    for(size_t i=0;i<3;++i) {
        addresses[i]=reinterpret_cast<std::uintptr_t>(slots[i]);
        if(!addresses[i] || addresses[i]%alignof(void*)) {error=ERROR_INVALID_PARAMETER;return false;}
    }
    std::sort(addresses.begin(),addresses.end());
    if(addresses[0]==addresses[1] || addresses[1]==addresses[2] ||
       addresses[2]-addresses[0]>255*sizeof(void*)) {error=ERROR_INVALID_PARAMETER;return false;}
    auto* first=reinterpret_cast<void*>(addresses[0]);
    const size_t length=addresses[2]-addresses[0]+sizeof(void*);
    MEMORY_BASIC_INFORMATION region{};
    if(!VirtualQuery(first,&region,sizeof(region))) {error=GetLastError();return false;}
    const auto offset=addresses[0]-reinterpret_cast<std::uintptr_t>(region.BaseAddress);
    if(region.State!=MEM_COMMIT || region.Protect!=PAGE_READONLY ||
       offset>region.RegionSize || length>region.RegionSize-offset) {
        error=ERROR_INVALID_ADDRESS;return false;
    }
    for(size_t i=0;i<3;++i) {
        if(*slots[i]!=expected[i]) {error=ERROR_INVALID_DATA;return false;}
    }
    DWORD protection{};
    if(!VirtualProtect(first,length,PAGE_READWRITE,&protection)) {error=GetLastError();return false;}
    size_t changed{};
    for(size_t i=0;i<3;++i) {
        if(InterlockedCompareExchangePointer(slots[i],replacement[i],expected[i])!=expected[i]) {
            error=ERROR_INVALID_DATA;
            break;
        }
        ++changed;
    }
    DWORD ignored{};
    if(changed==3 && VirtualProtect(first,length,protection,&ignored)) return true;
    if(error==ERROR_SUCCESS) error=GetLastError();
    for(size_t i=0;i<changed;++i)
        InterlockedCompareExchangePointer(slots[i],expected[i],replacement[i]);
    VirtualProtect(first,length,protection,&ignored);
    return false;
}
}
