#pragma once
#include "afw_frame.h"
#include "afw_anchor_point.h"

namespace afw_input {
// The same source policy applies to the reconstructed eye and to optional
// hole filling on the late-warped native eye. Texture leases are checked by
// the host before passing either source here.
template<class R> bool spatial(const R& r,uint32_t epoch) {
    return r.valid && r.epoch==epoch && !(r.imgFlags&(GV_SLOT_FLAT|GV_SLOT_THEATER));
}
template<class R> int source(const R (&p)[2],uint32_t epoch,bool fixed) {
    const bool left=spatial(p[0],epoch),right=!fixed && spatial(p[1],epoch);
    if (!left && !right) return -1;
    const int a=right && (!left || p[1].fence>p[0].fence) ? 1 : 0;
    const R& other=p[1-a];
    // A newer flat/theatre publication ends the previous world immediately.
    if (!fixed && other.valid && other.epoch==epoch && other.fence>=p[a].fence &&
        (other.imgFlags&(GV_SLOT_FLAT|GV_SLOT_THEATER))) return -1;
    return a;
}
template<class R> int age(const R& a,const R& b) {
    return int32_t(afw_frame::actual(a.imgFrame,a.imgFlags)-afw_frame::actual(b.imgFrame,b.imgFlags));
}
template<class R> bool history(const R& a,const R& b,bool fixed,bool* jumped=nullptr) {
    if (jumped) *jumped=false;
    if (fixed || !a.valid || !spatial(b,a.epoch) || a.localOrigin!=b.localOrigin ||
        ((a.imgFlags^b.imgFlags)&GV_SLOT_AFW_VIEW_GRID)!=0 ||
        !b.fence || b.fence>=a.fence || a.tex==b.tex || !b.dW || !b.dH || b.dFrame!=b.imgFrame ||
        !(a.imgFlags & b.imgFlags & GV_SLOT_CUT_VALID) || a.guideCutSerial!=b.guideCutSerial) return false;
    const int ticks=age(a,b);
    if (ticks<1 || ticks>4) return false;
    // Reject B itself on a discontinuity. Falling back to an XR-only motion
    // estimate would still copy the previous shot into the new one.
    if (a.ancOk && b.ancOk &&
        afw_anchor_point::cameraJump(b.ancO,b.ancL,a.ancO,a.ancL,b.raw.p)) {
        if (jumped) *jumped=true;
        return false;
    }
    return true;
}
}
