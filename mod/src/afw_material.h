#pragma once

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
} // namespace afw_surface
