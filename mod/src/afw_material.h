#pragma once
#define AFW_FIXED_ACTOR 1

// Shared constant layout for the AFW lighting pass, CPU mirror and optional
// GVAFWS01 capture suffix. The first three components use the source cameras'
// common tracking space. Joint order is hands, chest, attachment, elbows.
namespace afw_surface {
struct Joint { float q[4], f[4], h[4]; };
struct Pair { Joint j[6]; float tip[4]; };
static_assert(sizeof(Pair)==19*16, "AFW material constants");

// The producer stamps tip.w only after validating a common joint. The time
// lane is independent of the left hand's availability. Never reconstruct an
// elapsed time from frame counts when the render clocks are missing.
// Spare w on the second history joint is 1 only for the final, fully
// animated pose. Its transform can describe a visible surface, not a grip.
inline bool source(const Pair& p,unsigned grips) {
    return p.j[1].h[3]==1.f ? grips==0 : grips==3 && p.j[1].h[3]==0.f;
}
inline bool ready(const Pair& p) {
    return p.tip[3]>=1.f && p.tip[3]<=3.f && p.j[0].h[3]>0.f && p.j[0].h[3]<=50.f;
}
// Only use an untracked actor's stationary shading on a substantially
// fixed camera. B and D are the previous and destination eye respectively.
// Test the unjittered matrices, projection and position. Ignore row W lanes.
inline bool fixedView(const float* k, float ageMs) {
    if(!(ageMs>0 && ageMs<=34.f))return false;
    for(int i=0;i<20;i++){
        if(i<16 && i%4==3)continue;
        const float delta=k[20+i]-k[40+i];
        if(!(delta*delta<=1.e-10f))return false;
    }
    return true;
}
// A raw XR pose can look unchanged even as the scene camera pans.
// Require the host's current same-anchor solve, measured motion flags
// and a consistent coverage policy before examining the projection.
template<class Policy,class G,class Src>
inline bool fixedActor(const float* k,bool lean,const Policy& policy,bool transparency,
                       bool skipMoving,const G& g,const Src& a,const Src& b) {
    return lean && g.anchored && !g.mask && !g.material.tip[3] &&
           a.cam.heroBit && b.cam.heroBit && a.cam.moveBit && b.cam.moveBit &&
           skipMoving && k[78]>.5f && k[75]>0 &&
           policy.surfaceEnabled(transparency,a.coverBit,b.coverBit) &&
           fixedView(k,g.material.j[0].h[3]);
}
} // namespace afw_surface
