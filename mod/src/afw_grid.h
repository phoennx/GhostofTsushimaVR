#pragma once
#include <cmath>

// AFW only. Keep the outer and vertical render margins. A parallel
// pair can recover angular resolution by leaving some far-peripheral rays
// to the destination eye's own depth. Both cameras keep the same focal
// length. This is a source grid, not a change to either lens's FOV.
namespace afw_grid {
constexpr float rad=0.01745329252f;
constexpr float trim=6.25f*rad;
constexpr float maxBias=.121f;
inline bool parallel(const float *l,const float *r) {
    float plus=0,minus=0,ll=0,rr=0;
    for(int i=0;i<4;i++) {
        plus+=(l[i]+r[i])*(l[i]+r[i]);minus+=(l[i]-r[i])*(l[i]-r[i]);
        ll+=l[i]*l[i];rr+=r[i]*r[i];
    }
    return std::fabs(ll-1)<.001f && std::fabs(rr-1)<.001f &&
        (plus<=1e-8f || minus<=1e-8f);
}
inline bool usable(const float *f) {
    return f[0]<0 && f[0]>-1.45f && f[1]>0 && f[1]<1.45f &&
           f[2]>0 && f[2]<1.45f && f[3]<0 && f[3]>-1.45f;
}
// The input lenses are the original, unpadded XR angles. The render pair
// already includes any requested margin and is untouched on rejection.
inline bool pack(const float (&lens)[2][4], float (&grid)[2][4], unsigned width) {
    if(width<1024 || width>8192 || !usable(lens[0]) || !usable(lens[1]) ||
       !usable(grid[0]) || !usable(grid[1]))return false;
    if(std::fabs(lens[0][0]+lens[1][1])>1e-4f || std::fabs(lens[0][1]+lens[1][0])>1e-4f ||
       std::fabs(lens[0][2]-lens[1][2])>1e-4f || std::fabs(lens[0][3]-lens[1][3])>1e-4f)
        return false;
    const float inner=std::fmax(lens[0][1],-lens[1][0]);
    const float outer=std::fmax(-grid[0][0],grid[1][1]);
    const float extent=std::fmax(-lens[0][0],lens[1][1]);
    if(!(inner>=27*rad && extent>=42*rad && extent<=66*rad && outer>=extent &&
         outer<=70*rad && extent-inner>=10*rad))return false;
    // Preserve a generous nasal guard outside both lens predictions.
    // At smaller widths retain enough columns for the 8px reserve and a
    // complete pair of aligned 32px tiles in the visibility pass.
    const float edge=std::tan(outer),s=73.f/float(width);
    float nasal=std::fmax(std::fmax(grid[0][1],-grid[1][0]),outer-trim);
    nasal=std::fmax(nasal,inner+10.75f*rad);
    nasal=std::fmax(nasal,extent-3.25f*rad);
    nasal=std::fmax(nasal,std::atan((std::tan(inner+8.f*rad)+s*edge)/(1-s)));
    nasal=std::fmax(nasal,std::atan(edge*(1-maxBias)/(1+maxBias)));
    if(!(nasal<outer-.5f*rad))return false;
    const float up=std::fmax(grid[0][2],grid[1][2]);
    const float down=std::fmin(grid[0][3],grid[1][3]);
    grid[0][0]=-outer;grid[0][1]=nasal;
    grid[1][0]=-nasal;grid[1][1]=outer;
    grid[0][2]=grid[1][2]=up;grid[0][3]=grid[1][3]=down;
    return true;
}
// A and B must be the same generation of the mirrored grid. Every source
// must cover its own current runtime view. The caller has already checked
// cut, origin, texture leases, image age, mode and destination resolution.
inline bool match(const float *a,const float *b,int dst,const float *left,const float *right) {
    if(unsigned(dst)>1 || !usable(left) || !usable(right) || !usable(a) || !usable(b) ||
       a[0]!=-b[1] || a[1]!=-b[0] || a[2]!=b[2] || a[3]!=b[3]) return false;
    const auto *l=dst?a:b, *r=dst?b:a;
    const float outer=-l[0],inner=l[1];
    if(!(outer>inner && outer-inner<=trim+1e-5f && inner>=left[1]+9*rad &&
         inner>=-right[0]+9*rad && inner>=right[1]-3.25f*rad-1e-5f &&
         inner>=-left[0]-3.25f*rad-1e-5f))return false;
    return l[0]<=left[0] && r[1]>=right[1] && l[2]>=left[2] && r[2]>=right[2] &&
           l[3]<=left[3] && r[3]<=right[3];
}
}
