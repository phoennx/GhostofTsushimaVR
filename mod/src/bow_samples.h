#pragma once
#include <cmath>
#include <cstdint>

namespace bow {
// XInput can query one OpenXR hand sample many times. Only a new pose
// contributes travel, draw time, release easing or a quiver dwell. Native
// button phases still use the monotonic poll clock, including through hitches.
struct SampleClock {
    std::int64_t poseNs=0;
    std::uint64_t pollMs=0;
    bool ready=false, interrupted=false;
    float step(bool active,bool fresh,std::int64_t ns,std::uint64_t now) {
        interrupted=false;
        if(!active){*this={};return 0;}
        if(!fresh)return 0;
        const auto old=poseNs;
        const auto wall=pollMs;
        poseNs=ns;pollMs=now;
        if(!ready){ready=true;interrupted=true;return 0;}
        const bool timed=ns>0 && old>0;
        // A paused or reset runtime must not charge the string or complete
        // a shoulder/unnock gesture from an unobserved interval.
        if(now<wall || now-wall>=250 || (timed && (ns<old || ns-old>100000000)) ||
           (!timed && now-wall>100)) {interrupted=true;return 0;}
        // Some hosts provide no XR timestamp. Use wall time only between
        // new packets in that case. Equal valid timestamps never add time.
        return timed ? float(ns-old)*1.e-9f : float(now-wall)*.001f;
    }
};
inline bool trackedGrip(unsigned poseValid,const float *p,float squeeze,bool sameHead) {
    // Position valid + tracked + a live squeeze action. A lost action reports
    // zero pressure, which must go through HandKeep rather than firing.
    return sameHead && (poseValid & 21u)==21u && std::isfinite(squeeze)
        && std::isfinite(p[0]) && std::isfinite(p[1]) && std::isfinite(p[2]);
}
} // namespace bow
