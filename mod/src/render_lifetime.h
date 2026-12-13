#pragma once
#include <cstdint>
#include <cstring>

namespace render_lifetime {
// Native light workers submit up to 512 local lights plus three lists of
// references. The finalizer needs one record for its end marker. The native
// append clamps memcpy but still increments the counter by the full request
// and rebases *every* reference, even those pointing past the GPU buffers.
inline int room(int used,int capacity) {
    return used>=0 && used<capacity ? capacity-used : 0;
}
inline int clip(int n,int capacity) {
    return n<=0 ? 0 : n<capacity ? n : capacity;
}
template<class Index,int Stride>
inline int retain(unsigned char* records,int requested,int localCapacity,
                  int available,int accepted) {
    if (!records || available<=0 || accepted<=0) return 0;
    const int n=clip(requested,localCapacity);
    int count=0;
    for (int i=0;i<n && count<available;++i) {
        Index index;
        std::memcpy(&index,records+i*Stride,sizeof index);
        if (index>=static_cast<unsigned>(accepted)) continue;
        if (count!=i) std::memcpy(records+count*Stride,records+i*Stride,Stride);
        ++count;
    }
    return count;
}
struct LightCounts { int lights, small, large, inlineCount; };
inline LightCounts fitBatch(LightCounts used,LightCounts ask,int capacity,int local,
                            unsigned char* small,unsigned char* large,unsigned char* inl) {
    const int n=clip(clip(ask.lights,local),room(used.lights,capacity-1));
    return {n,retain<std::uint16_t,16>(small,ask.small,local,room(used.small,1024),n),
              retain<std::uint32_t,24>(large,ask.large,local,room(used.large,1024),n),
              retain<std::uint32_t,64>(inl,ask.inlineCount,3,room(used.inlineCount,3),n)};
}
// slGetNativeInterface returns an owned reference, including its identity
// fallback. Callers borrow only while the game holds the original interface.
template<class Unknown, class Unwrap>
inline void* borrow(Unwrap unwrap, void* proxy) {
    void* result=nullptr;
    if (!unwrap || !proxy || unwrap(proxy,&result)!=0 || !result) return proxy;
    static_cast<Unknown*>(result)->Release();
    return result;
}

struct CopySite { unsigned after, destination, stride; };
// Return offsets within the light upload, including the two mirror copies.
inline constexpr CopySite sites[]={{0x11b,0x638,116},{0x15e,0x678,80},
                                   {0x22b,0x658,116},{0x260,0x698,80}};
inline unsigned strideFor(std::uintptr_t relative, std::uintptr_t destination) {
    for (auto s:sites) if (relative==s.after && destination==s.destination) return s.stride;
    return 0;
}
using Size=std::uint64_t;
inline Size bounded(Size bytes, unsigned stride, Size dstWidth, Size dstOffset,
                    Size srcWidth, Size srcOffset) {
    if (!stride) return bytes;
    if (dstOffset>=dstWidth || srcOffset>=srcWidth) return 0;
    // The allocation includes the terminal record. Do not change the atomic
    // producer count, or any valid copy's length, while render jobs run.
    Size maxBytes=Size(1024)*stride;
    if (maxBytes>dstWidth-dstOffset) maxBytes=dstWidth-dstOffset;
    if (maxBytes>srcWidth-srcOffset) maxBytes=srcWidth-srcOffset;
    return bytes<=maxBytes ? bytes : maxBytes-maxBytes%stride;
}
}
