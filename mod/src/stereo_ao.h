#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>

namespace stereo_ao {
// Intel XeGTAO constants, followed in these two retail callers by their
// scratch projection. Never consult a later camera or a shared eye index.
inline bool correct(void* frame, std::uint64_t viewport) {
    unsigned char* b=static_cast<unsigned char*>(frame);
    std::uint64_t size; float c[12],p[16];
    std::memcpy(&size,b,8);
    if (size!=viewport || unsigned(size)<16 || unsigned(size)>32768 ||
        unsigned(size>>32)<16 || unsigned(size>>32)>32768) return false;
    std::memcpy(c,b,sizeof c); std::memcpy(p,b+0x60,sizeof p);
    for(float v:p) if(!std::isfinite(v))return false;
    if (p[0]<0.05f || p[5]<0.05f || p[0]>100 || p[5]>100 ||
        std::abs(std::abs(p[11])-1.f)>0.0001f || p[15]!=0.f ||
        std::abs(p[8])>1.5f || std::abs(p[9])>1.5f) return false;
    const float tx=1.f/p[0],ty=1.f/p[5];
    // Confirm the native centered reconstruction and its surrounding layout.
    const float want[]={tx,ty,2*tx,-2*ty,-tx,ty};
    for(int i=0;i<6;i++) if(!(std::abs(c[i+6]-want[i])<0.00001f))return false;
    if(p[8]==0.f && p[9]==0.f)return false;
    // Clip W = P11 * view Z. Solve for xy at unit positive depth.
    const float add[]={(-1.f-p[8]/p[11])*tx,(1.f-p[9]/p[11])*ty};
    std::memcpy(b+0x28,add,sizeof add);
    return true;
}
}
