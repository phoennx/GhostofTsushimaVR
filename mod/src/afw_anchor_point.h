#pragma once
#include <cmath>
// Anchor origins can be hundreds of thousands of game units from zero.
// Subtract them before adding room-scale offsets. Rounding the world point
// back to float first can jitter a near edge by an output pixel on a turn.
namespace afw_anchor_point {
// The four measured points defining each LOCAL basis are stored as world
// floats, sometimes hundreds of thousands of units from zero. Quantisation
// leaves columns a little non-orthogonal. For identical axes the change of
// basis is exactly identity, even when the origin moved. N^T * N would add
// a small spurious turn to copied and reconstructed views on repeats.
template<class Anchor>
inline bool sameAxes(const Anchor& a,const Anchor& b) {
    for(int i=0;i<9;++i)if(a.L[i]!=b.L[i])return false;
    return true;
}
// A camera teleport may precede its engine cut marker. Hold the same LOCAL eye
// point under both anchors so room motion and a snap about the head do not look
// like cuts. Measure world units per metre on the room's up axis. This is the
// motion model's 1.5 m safety limit, applied before using the older image.
inline bool cameraJump(const float oldO[3],const float oldL[9],
                       const float newO[3],const float newL[9],const float p[3]) {
    double d2=0,scale2=0;
    for(int i=0;i<3;++i) {
        const float* j=oldL+3*i;
        const float* n=newL+3*i;
        const double d=double(oldO[i])-newO[i]+(double(j[0])-n[0])*p[0]+
            (double(j[1])-n[1])*p[1]+(double(j[2])-n[2])*p[2];
        d2+=d*d;
        scale2+=double(n[1])*n[1];
    }
    return !(scale2>1.e-12 && std::isfinite(scale2) && d2<=1.5*1.5*scale2);
}
template<class Anchor>
inline void delta(const Anchor& from,const Anchor& to,const float p[3],float out[3]) {
    for (int i=0;i<3;i++) {
        const auto* r=from.L+3*i;
        out[i]=float((double(from.o[i])-to.o[i]) +
            (double(r[0])*p[0]+double(r[1])*p[1]+double(r[2])*p[2]));
    }
}
}
