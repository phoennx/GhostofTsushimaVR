// CPU regression for AFW camera cuts with opening and closing matte bars.
// clang++ -O2 -std=c++17 -Imod/src tools/afw_letterbox_test.cpp
#include "afwseed.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {
using namespace afwref;

struct Size {
    int w, h, dw, dh;
};

struct Scene {
    std::vector<float> rgb;
    std::vector<u32> depth;
    Src src;

    Scene(Size s, int matteRows, int colorLag) : rgb(s.w*s.h*3), depth(s.dw*s.dh) {
        for (int y=0; y<s.dh; ++y) {
            const bool bar=std::min(y,s.dh-1-y)<matteRows;
            const u32 z=bar ? asU(1.f) : (asU(.02f)&~63u);
            std::fill_n(depth.data()+y*s.dw,s.dw,z);
        }
        for (int y=0; y<s.h; ++y) {
            const bool bar=(std::min(y,s.h-1-y)+.5f)*s.dh < s.h*(matteRows+colorLag);
            std::fill_n(rgb.data()+3*y*s.w,3*s.w,bar ? 0.f : .6f);
        }
        src.c={s.w,s.h,rgb.data()};
        src.d={s.dw,s.dh,depth.data()};
    }
};

enum Path { NoHistory, Self, Synthesized };
size_t pixels=0, defects=0;
int cases=0, failed=0;

void test(Size s, int freshRows, int heldRows, Path path, float dy) {
    // As a bar recedes the history color can still be black for two rows
    // beyond the depth tag. A current stereo sample must replace it.
    Scene a(s,freshRows,0), b(s,heldRows,heldRows>freshRows ? 2 : 0);
    float k[128]{};
    for (int i=0; i<3; ++i) {
        float* c=k+20*i;
        c[3]=.1f; c[4]=c[9]=c[14]=1;
        c[16]=-1; c[17]=1; c[18]=1; c[19]=-1;
    }
    k[0]=path==Synthesized ? .064f : .003f;
    k[20]=.002f; k[1]=dy; k[21]=-dy;
    k[47]=float(freshRows); k[51]=path==NoHistory ? 0.f : float(heldRows);
    k[60]=k[62]=s.w; k[61]=k[63]=s.h;
    k[64]=k[66]=s.dw; k[65]=k[67]=s.dh;
    k[68]=.03f; k[70]=path==NoHistory ? 0.f : 1.f;
    k[71]=10; k[74]=-1.15f; k[79]=7;

    Out out;
    if (path==Synthesized) {
        afwseed::SCfg cfg;
        cfg.grid=3; cfg.disabled=0x083c0000; cfg.worldColorFootprint=true;
        afwseed::SStats stats;
        afwseed::warpS(k,a.src,b.src,true,true,cfg,out,stats);
    } else {
        warp(k,a.src,path==NoHistory ? nullptr : &b.src,out);
    }
    int bad=0;
    for (int i=0; i<s.w*s.h; ++i) {
        const float expected=a.rgb[3*i];
        bool valid=std::isfinite(out.d[i]) && (expected!=0.f || out.d[i]<=.01f);
        for (int c=0; c<3; ++c)
            valid &= std::fabs(out.c[3*i+c]-expected)<=.002f;
        bad += !valid;
    }
    ++cases;
    pixels+=s.w*s.h;
    defects+=bad;
    if (bad && ++failed<=8)
        std::printf("FAIL %dx%d depth %dx%d path %d A%d B%d y=%.3f wrong %d\n",
                    s.w,s.h,s.dw,s.dh,int(path),freshRows,heldRows,dy,bad);
}
} // namespace

int main() {
    const Size sizes[]={{64,48,64,48},{160,90,106,60},{112,80,67,47},
                        {144,95,113,55},{114,122,76,81}};
    for (Size s:sizes) for (Path p:{NoHistory,Self,Synthesized}) {
        for (float dy:{-.018f,-.005f,0.f,.005f,.018f}) {
            int prev=0;
            for (int rows:{0,1,2,s.dh/8,s.dh/5,s.dh/4,s.dh/4,s.dh/5,s.dh/8,2,1,0,0}) {
                test(s,rows,prev,p,dy);
                prev=rows;
            }
        }
    }
    std::printf("%d cases, %d failed, %zu pixels, %zu wrong\n",cases,failed,pixels,defects);
    return failed>0;
}
