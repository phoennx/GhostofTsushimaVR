#pragma once
#include "cheeky_afw_api.h"
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>

// For fixed, automatic fovea placement Cheeky SR rounds the central region
// once in input pixels, then floors its origin in OUTPUT pixels. It rounds the
// scaled extents up independently. A half-pixel difference in that residual
// between the physical eyes produces a systematic false stereo disparity.
// Change only the companion's center-placement hint. Never touch projection,
// pose, scale, jitter, depth, history IDs or motion given to the renderer.
namespace afw_crop_grid {
inline std::atomic<float> proportion{0};
// Read the already scheduled status sample. A missing or unrecognized
// contract has no authority to change placement.
inline float parse(const char* s) {
    if (!cheeky_motion::perViewAfw(s) || !std::strstr(s,"\"Enabled\":true,") ||
        !std::strstr(s,"\"AutoStereoAlignment\":true,") ||
        !std::strstr(s,"\"CenterMode\":0,") || !std::strstr(s,"\"CenterSupersampling\":1,") ||
        !std::strstr(s,"\"AlignmentBorder\":false,") || !std::strstr(s,"\"ManualStereoMapping\":false,") ||
        !std::strstr(s,"\"IndependentOpenXRGaze\":false,")) return 0;
    constexpr char key[]="\"Width\":";
    auto* p=std::strstr(s,key);
    if (!p) return 0;
    char* end=nullptr;
    const float w=std::strtof(p+sizeof(key)-1,&end);
    return w>=0.10f && w<=0.95f && *end==',' ? w : 0;
}
struct Fit {int x[2]{};double before{},after{};};
inline bool align(CheekyHostAfwV1& view, unsigned input,float pct,Fit& fit) {
    fit={};
    const unsigned out=view.width;
    if (view.flags || view.eye>1 || !view.epoch || !view.height || !(pct>=.10f && pct<=.95f) ||
        input<480 || input>=out || out>8192 || out>3*input) return false;
    const int span=int(std::lround(input*double(pct)));
    const int end=int(input)-span;
    if (span<128 || end<8) return false;
    // Native crop center error is half the excess extent minus the
    // fractional origin. All products fit in 32 bits for this size range.
    const unsigned tail=(unsigned(span)*out)%input;
    const double half=tail?(input-tail)*.5/input:0.;
    int origin[2]{};
    double axis[2]{},res[2][3]{};
    for (int e=0;e<2;++e) {
        const auto* m=view.projection[e];
        if (!std::isfinite(m[8]) || std::abs(m[11])!=1.f ||
            !(m[0]>.2f && m[0]<8.f && m[5]>0.f && m[5]<8.f)) return false;
        if (e && (m[0]!=view.projection[0][0] || m[5]!=view.projection[0][5] ||
                  m[9]!=view.projection[0][9] || m[11]!=view.projection[0][11])) return false;
        axis[e]=.5*(1.+double(m[8])*m[11]);
        if (!(axis[e]>.25 && axis[e]<.75)) return false;
        const double requested=input*axis[e]-.5*span;
        origin[e]=int(std::lround(requested));
        // Stay clear of placement clamps and of a half-texel tie on
        // reconstructing the forward axis through the projection matrix.
        if (origin[e]<2 || origin[e]>end-2 || std::abs(origin[e]-requested)>.495) return false;
        for (int j=0;j<3;++j)
            res[e][j]=double((unsigned(origin[e]+j-1)*out)%input)/input-half;
    }
    if (std::abs(axis[0]+axis[1]-1.)>1e-6) return false;
    const double diff=std::abs(res[0][1]-res[1][1]);
    if (diff<.20) return false;
    fit.before=fit.after=diff;
    // Test the immediate neighbors only. Require at least a halving of
    // the eye mismatch without increasing net error or the worst eye.
    const double original=std::abs(res[0][1])+std::abs(res[1][1]);
    const double peak=std::fmax(std::abs(res[0][1]),std::abs(res[1][1]));
    double best=diff+.08*original;
    for (int a=0;a<3;++a) for (int b=0;b<3;++b) {
        const double d=std::abs(res[0][a]-res[1][b]);
        const double err=std::abs(res[0][a])+std::abs(res[1][b]);
        if (d>.5*diff || err>original || std::abs(res[0][a])>peak ||
            std::abs(res[1][b])>peak) continue;
        const double cost=d+.08*err+.025*((a!=1)+(b!=1));
        if (cost<best) { best=cost;fit.x[0]=a-1;fit.x[1]=b-1;fit.after=d; }
    }
    if (fit.after>=diff) return false;
    for(int e=0;e<2;++e) if(fit.x[e]) {
        auto* m=view.projection[e];
        m[8]+=m[11]*(2.f*fit.x[e]/input);
    }
    return true;
}
}
