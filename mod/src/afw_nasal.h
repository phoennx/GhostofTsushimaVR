#pragma once
#include "afwmath.h"

namespace afw {
// Combine signed boundaries in the direction of greater retained area.
// Zero disables either side. A sign mismatch likewise means full resolve.
static int nasalUnion(int displayEdge,int leadEdge) {
    if(!displayEdge || !leadEdge || ((displayEdge<0)!=(leadEdge<0)))return 0;
    return displayEdge>leadEdge ? displayEdge:leadEdge;
}
// Zero is a full-quality draw. Only reuse an otherwise identical frame
// if its costly region covered everything the latest predictions require.
static bool nasalCovers(int cached,int requested) {
    return nasalUnion(cached,requested)==cached;
}
// Limit only the second-eye resolver, never the rendered or declared FOV.
// Return a signed pixel edge. Positive gives the first column beyond the
// left eye's inner edge, negative mirrors that convention on the right.
static int nasalEdge(int eye,unsigned width,const float *grid,const float *runtime,
                     const GvPose &display,const GvPose &lens,float nearM) {
    if(!width || width>32768 || unsigned(eye)>1 || !(nearM>.01f && nearM<=1.f))return 0;
    const float rad=.01745329252f, dir=eye?-1.f:1.f;
    const int side=eye?0:1;
    for(int i=0;i<4;i++){
        const float sign=(i==0||i==3)?-1.f:1.f;
        if(!(sign*grid[i]>=sign*runtime[i] && sign*runtime[i]>0 && sign*grid[i]<1.5f))return 0;
    }
    float inner=dir*runtime[side]+8*rad;
    // Leave narrow and symmetric views alone.
    if(!(dir*grid[side]>inner+rad))return 0;
    auto valid=[](const GvPose &p){
        float a=0;for(float x:p.q)a+=x*x;
        return std::fabs(a-1.f)<.001f;
    };
    if(!valid(display)||!valid(lens))return 0;
    float a[20],b[20];putCam(a,display,grid,nearM);putCam(b,lens,runtime,nearM);
    const float delta[3]={b[0]-a[0],b[1]-a[1],b[2]-a[2]};
    float o[3];rotT(a,delta,o);
    if(!(std::fabs(o[2])<nearM*.95f))return 0;
    // Project the lens frustum into the displayed image. Extremes of a
    // fractional-linear projection are at its corners at near and infinity.
    for(int j=0;j<4;j++){
        const float r[3]={b[16+(j&1)],b[18+(j>>1)],-1.f};
        float world[3],local[3];rotR(b,r,world);rotT(a,world,local);
        if(!(local[2]<-.05f))return 0;
        float farX=dir*local[0]/-local[2];
        float nearX=farX+(o[0]*dir+farX*o[2])/nearM;
        if(!(std::fabs(nearX)<20 && std::fabs(farX)<20))return 0;
        inner=fmaxf(inner,atanf(fmaxf(farX,nearX))+3*rad);
    }
    if(!(dir*grid[side]>inner))return 0;
    // Round outwards. A little angle noise should not force a fresh
    // resolve on every repeated display.
    float pixels=width*(dir*a[16+side]-tanf(inner))/(a[17]-a[16]);
    int skip=(int(pixels)-8)&~31;
    if(skip<64 || skip>int(width)/4)return 0;
    return eye? -skip:int(width)-skip;
}
}
