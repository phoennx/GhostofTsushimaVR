#pragma once
#include <cmath>
#include <cstdint>

// OBS Mirror can replace the OpenXR lens FOV with a wider capture FOV.
// GoTVR allocates a fixed eye texture and already adds a turn margin. Budgeting
// those same pixels for a second, recording-only border costs headset density.
// This does not change the layer, registry, runtime, pose, IPD, or capture API.
namespace obs_view_guard {
enum class Result { Unchanged, AllEdges, InnerEdges };
struct Config {
    bool loaded=false, enabled=false, knownProfile=false, keepWide=false;
    unsigned width=100,height=100;
    bool eligible() const {
        return loaded && enabled && knownProfile && !keepWide &&
               width>=100 && width<=200 && height>=100 && height<=200 &&
               (width>100 || height>100);
    }
};
// Reference measured before the game's guard band across independent
// VDXR Quest 3 runs. Only used for verification. Never substitute constants
// for live eye angles. Unknown profiles or transforms retain their input.
struct Pair {
    float edge[2][4]{};
    bool nearLens() const {
        constexpr float rad=0.017453292519943295f;
        constexpr float lens[2][4]={{-54,40,44,-55},{-40,54,44,-55}};
        for (unsigned e=0;e<2;++e) for (unsigned i=0;i<4;++i)
            if (!(std::fabs(edge[e][i]-lens[e][i]*rad)<=0.10f*rad)) return false;
        return true;
    }
};
inline Result restore(const Config& cfg, Pair& pair) {
    if (!cfg.eligible()) return Result::Unchanged;
    Pair all{},inside{};
    const float sx=100.f/float(cfg.width),sy=100.f/float(cfg.height);
    for (int e=0;e<2;++e) {
        const auto& a=pair.edge[e];
        for (int i=0;i<4;++i) if (!(std::fabs(a[i])<1.5707963f)) return Result::Unchanged;
        if (!(a[0]<0 && a[1]>0 && a[2]>0 && a[3]<0)) return Result::Unchanged;
        // beta.14 scales each horizontal tangent. beta.15 leaves the
        // outer edge in place and adds the entire extra span at the nose.
        const float l=std::tan(a[0]),r=std::tan(a[1]),span=(r-l)*sx;
        all.edge[e][0]=std::atan(l*sx);
        all.edge[e][1]=std::atan(r*sx);
        inside.edge[e][e]=a[e];
        inside.edge[e][1-e]=std::atan(e==0?l+span:r-span);
        for (int i=2;i<4;++i) inside.edge[e][i]=all.edge[e][i]=
            cfg.height==100 ? a[i] : std::atan(std::tan(a[i])*sy);
    }
    const bool old=all.nearLens(), newer=inside.nearLens();
    if (!old && !newer) return Result::Unchanged;
    if (old && newer && cfg.width!=100) return Result::Unchanged;
    pair=old?all:inside;
    return old?Result::AllEdges:Result::InnerEdges;
}
// Correct both eyes together, at each valid locate, including turbo and the
// display-time sample. Cache only exact repeated input; never freeze dynamic FOV.
template<class View> Result apply(const Config& cfg, View* views) {
    if (!cfg.eligible()) return Result::Unchanged;
    Pair input{};
    for(int e=0;e<2;++e) {
        const auto& x=views[e].fov;
        input.edge[e][0]=x.angleLeft;input.edge[e][1]=x.angleRight;
        input.edge[e][2]=x.angleUp;input.edge[e][3]=x.angleDown;
    }
    struct Cache { Config cfg{}; Pair raw{},out{}; Result result=Result::Unchanged; };
    static thread_local Cache last;
    bool same=last.cfg.width==cfg.width && last.cfg.height==cfg.height;
    for(int e=0;e<2;++e) for(int i=0;i<4;++i)
        same=same && last.raw.edge[e][i]==input.edge[e][i];
    if(!same){
        last.cfg=cfg;last.raw=last.out=input;
        last.result=restore(cfg,last.out);
    }
    if(last.result!=Result::Unchanged)for(int e=0;e<2;++e){
        auto& x=views[e].fov;const auto& a=last.out.edge[e];
        x.angleLeft=a[0];x.angleRight=a[1];x.angleUp=a[2];x.angleDown=a[3];
    }
    return last.result;
}
} // namespace obs_view_guard
