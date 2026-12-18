#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

// NVIDIA DLSS SDK releases 310.1, 310.2, 310.5 and Streamline 2.4 sl_dlss.h.
// Never replace the player's DLL, select a new preset for "default", or
// use an unrecognized options layout. A driver override still wins over hints.
namespace dlss_model {
constexpr bool supported(int requested, unsigned major, unsigned minor) {
    if(requested<1 || requested>13)return false;
    if(requested<10)return true;
    const unsigned minMinor=requested==10 ? 1u : requested==11 ? 2u : 5u;
    return major>310 || (major==310 && minor>=minMinor);
}
struct OptionsV3 {
    const void *next;
    unsigned char id[16];
    std::uint64_t version;
    std::uint32_t mode,width,height;
    float sharpness,preExposure,exposureScale;
    unsigned char hdr,invertX,invertY,pad;
    std::uint32_t preset[6];
    unsigned char autoExposure,alpha;
};
static_assert(offsetof(OptionsV3,preset)==60 && sizeof(OptionsV3)==88,"SL x64 options v3");
inline int activePreset(const OptionsV3 &v) {
    constexpr unsigned index[]={0,3,2,1,4,5,0};
    return v.mode && v.mode<=6 ? int(v.preset[index[v.mode]]) : -1;
}
// K is the default Quality/Balanced/DLAA model in modern runtime families.
// This informs cropped-motion handling ONLY, never forces a model. Older
// DLLs, Performance/Ultra Performance and unknown hints cannot imply K.
inline bool centerK(int hint, unsigned mode, unsigned major,unsigned minor) {
    if(hint==11)return supported(11,major,minor);
    return hint==0 && (major>310 || (major==310 && minor>=3)) && (mode==2 || mode==3 || mode==6);
}
// Direct NGX uses 0..5. Streamline reserves 0 for Off, and the game's
// creation-key array stores hints in a third order (DLAA first).
inline int ngxHintIndex(int quality) {
    constexpr int key[]={11,10,9,12,13,8};
    return quality>=0 && quality<6 ? key[quality] : -1;
}
inline bool ngxCenterK(int quality,unsigned flags,unsigned hint,unsigned major,unsigned minor) {
    return ngxHintIndex(quality)>=0 && (flags&2u) && hint<=13u &&
        centerK(int(hint),unsigned(quality+1),major,minor);
}
inline bool prepare(OptionsV3 &out,const void *src,int requested,unsigned major,unsigned minor) {
    if(!src || !supported(requested,major,minor))return false;
    std::memcpy(&out,src,sizeof out);
    if(out.version!=3 || !out.mode || out.mode>6)return false;
    for(auto &p:out.preset)p=std::uint32_t(requested);
    return true;
}
}
