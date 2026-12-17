#pragma once
#include <cmath>
#include <cstdint>
#include <emmintrin.h>

// The native projector supplies inclusive, clamped texel coordinates and a
// nearest depth. Reject an unfamiliar layout, not an object. Only used on
// the mod's own immutable, four-floats-per-block occlusion snapshot.
namespace occ_rect {
struct Image {
    const float *pixels=nullptr;
    int lastX=0,lastY=0,stride4=0;
};
struct Bounds { int x0=0,x1=0,y0=0,y1=0; float nearest=0; };
inline bool valid(const Image &im,const Bounds &r) {
    return im.pixels && im.stride4>0 && im.stride4<=4096 &&
        im.lastX>=0 && im.lastX<4*im.stride4 && im.lastY>=0 && im.lastY<=4096 &&
        unsigned(r.x0)<=unsigned(im.lastX) && unsigned(r.x1)<=unsigned(im.lastX) &&
        unsigned(r.y0)<=unsigned(im.lastY) && unsigned(r.y1)<=unsigned(im.lastY) &&
        r.x0<=r.x1 && r.y0<=r.y1 && std::isfinite(r.nearest);
}
// Positive linear depth. A sample at exactly the near face is NOT behind
// it. Clip both ends explicitly, including the single-vector case. Never
// read a block spanning rows, and never let row padding contribute.
inline bool visible(const Image &im,const Bounds &r) {
    if(!(r.nearest>0))return true;
    const int left=r.x0>>2,right=r.x1>>2;
    const unsigned first=15u<<(r.x0&3),last=15u>>(3-(r.x1&3));
    const __m128 z=_mm_set1_ps(r.nearest);
    const float *row=im.pixels+4*im.stride4*r.y0;
    const auto mask=[&](int b){return unsigned(_mm_movemask_ps(_mm_cmplt_ps(z,_mm_loadu_ps(row+4*b))));};
    if(left==right) {
        const unsigned use=first&last;
        for(int y=r.y0;y<=r.y1;++y,row+=4*im.stride4)if(mask(left)&use)return true;
    } else {
        for(int y=r.y0;y<=r.y1;++y,row+=4*im.stride4){
            if(mask(left)&first)return true;
            for(int b=left+1;b<right;++b)if(mask(b))return true;
            if(mask(right)&last)return true;
        }
    }
    return false;
}
}
