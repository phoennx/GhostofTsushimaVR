#pragma once
#include <cstdint>

namespace afw_shader {
// Only the AFW R3 resolve uses the SM6 cache. Keep a working SM5 path
// when an older runtime, driver or locally edited source cannot use it.
inline bool eligible(bool verified, bool requested, uint64_t primary, uint64_t fast) {
    return verified && requested && primary == fast;
}

// A single graphics PSO must never mix DXBC and DXIL. Retry the same
// variant with both original stages if the driver refuses the new pair.
template<class Create>
bool create(bool& useSm6, Create&& make) {
    if (useSm6) {
        if (make(true)) return true;
        useSm6 = false;
    }
    return make(false);
}
// Only select constant-folded R3 shaders on exact packed input matches.
// No-grips still reads the ownership flags because some scenes use bit 8.
enum class Mode : unsigned { General, Upright, Free, UprightStill };
inline Mode variant(bool common,float mask,float owners,float state,float down){
    if(!common)return Mode::General;
    if(mask==3.f && owners==12.f) {
        if(down<.42f) {
            if(state==0.f)return Mode::Upright;
            if(state==-1.f)return Mode::UprightStill;
        }
    }
    if(mask==0.f && state==0.f)return Mode::Free;
    return Mode::General;
}
// Skin values are valid only on the matching ownership route.
inline bool noBlade(bool common,float mask,float owners,float state,float nativePose,float blade){
    return common && mask==3.f && owners==12.f && (state==0.f || state==-1.f) &&
           nativePose==0.f && blade==0.f;
}
// Both independent proofs must hold. No blade by itself also allows
// a downward view, where the nearby chest and hip passes are essential.
// Keep the ordinary pipeline choice when either optional PSO is absent.
template<class Pso>
inline Pso uprightNoBlade(bool common, Mode mode, bool noSteel, Pso moving, Pso still) {
    if (common && noSteel) {
        if (mode == Mode::Upright) return moving;
        if (mode == Mode::UprightStill) return still;
    }
    return Pso{};
}
// The downward programs are optional. Only the first can assume
// motion state 0. The second handles both tracked motion and rest.
template<class Pso>
inline Pso downBlade(bool common,float mask,float owners,float state,float down,
                     float nativePose,float blade,float freshMotion,float heldMotion,
                     Pso moving,Pso both) {
    if (!common || mask!=3.f || owners!=12.f || !(down>.42f && down<=1.001f) ||
        nativePose!=0.f || blade!=1.f || !(freshMotion>.5f && heldMotion>.5f)) return Pso{};
    if (state==0.f && moving) return moving;
    return (state==0.f || state==-1.f) ? both : Pso{};
}
// Match the packed no-blade route before using either optional
// downward program. A refused PSO falls back to the ordinary route.
template<class Pso>
inline Pso downNoBlade(bool common,float mask,float owners,float state,float down,
                       float nativePose,float blade,float freshMotion,float heldMotion,
                       Pso moving,Pso still) {
    if(!noBlade(common,mask,owners,state,nativePose,blade) ||
       !(down>.42f && down<=1.001f && freshMotion>.5f && heldMotion>.5f))return Pso{};
    return state==0.f ? moving : still;
}
} // namespace afw_shader
