#pragma once
#include "afwmotion.h"

// One quiet grip while the other is moving. Use the tracking time and the
// stabilized poses that actually drove solved arms. This does not change the
// guide's both-hands-still detector or the global input snapshot.
namespace afw_quiet {
inline unsigned single(unsigned mask) {
    return mask==1u || mask==2u ? mask:0u;
}
// A controller still in LOCAL may have moved between the two images'
// world anchors. Validate that motion in the same basis as r3grip too.
template<class Grips> inline unsigned paired(unsigned fresh,unsigned held,const Grips& g) {
    if(g.mask!=3u || g.still || fresh!=held || !single(fresh))return 0;
    const int h=fresh==1u?0:1;
    double d2=0;
    for(int c=0;c<3;c++) {
        const double delta=double(g.a[h][c])-g.b[h][c];
        d2+=delta*delta;
    }
    constexpr float identity[4]={0,0,0,1};
    return d2<.0005*.0005 && afwm::qAngDeg(g.q[h],identity)<.1f ? fresh:0u;
}
template<class Pose> struct History {
    struct Sample { int64_t time=0; Pose grip[2]{}; } samples[32];
    unsigned count=0,next=0,epoch=0,origin=0,recenter=0,mask=0;
    int64_t last=0;
    void reset() {count=next=mask=0;last=0;}
    unsigned update(int64_t t,const Pose* g,unsigned valid,unsigned scene,unsigned local,unsigned rc) {
        if(valid!=3u || t<=0) {reset();return 0;}
        if(scene!=epoch || origin!=local || recenter!=rc || t<last || t-last>50000000)reset();
        epoch=scene;origin=local;recenter=rc;
        if(last==t) {
            // A duplicate cannot warm the window or carry an old verdict
            // over a corrected pose with the same timestamp.
            const auto& prior=samples[(next+31)&31];
            for(int h=0;h<2;++h)for(int j=0;j<4;++j)
                if(g[h].q[j]!=prior.grip[h].q[j] || (j<3 && g[h].p[j]!=prior.grip[h].p[j])) {
                    reset();return 0;
                }
            return mask;
        }
        // Also reject a pass out and back during the window. The previous
        // and present frame may happen to have almost identical poses.
        unsigned quiet=3u;
        bool warm=false;
        for(unsigned i=0;i<count && quiet;++i) {
            const Sample &s=samples[(next+31-i)&31];
            const auto age=t-s.time;
            const double dt=age*1e-9;
            for(unsigned h=0;h<2;++h)if(quiet&(1u<<h)) {
                double d2=0;
                for(int j=0;j<3;++j) {
                    const double d=double(g[h].p[j])-s.grip[h].p[j];
                    d2+=d*d;
                }
                if(!(d2<.06*.06*dt*dt) || !(afwm::qAngDeg(g[h].q,s.grip[h].q)<12*dt))
                    quiet&=~(1u<<h);
            }
            if(age>=50000000) {warm=i>=1;break;}
        }
        auto& dst=samples[next]; dst.time=t;dst.grip[0]=g[0];dst.grip[1]=g[1];
        last=t;next=(next+1)&31;if(count<32)++count;
        mask=warm?quiet:0u;
        return mask;
    }
};
}
