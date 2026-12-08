#pragma once
#include <cstdint>
#include <cstring>

namespace render_lifetime {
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
