#pragma once
#include <cstdint>
#include <cstring>

// Resolve-3 experiment controls. Explicit masks also belong in the rendered
// image cache key: a live toggle must not reuse an image from the old policy.
namespace afw_live {
enum Bit : uint32_t {
    ThinWorld=1u<<17, ColumnFill=1u<<18, DiagonalFill=1u<<19,
    MovingOwn=1u<<20, ForegroundLastResort=1u<<21,
    EdgeRefine=1u<<22, WorldDetailSeeds=1u<<23, MovingWorld=1u<<24,
    TransparentFresh=1u<<25, FreshEarlyExit=1u<<26, RescueMissOnly=1u<<27,
    RowContinuation=1u<<28, StaleCenterEarlyExit=1u<<29,
    WorldColorFootprint=1u<<30,  // world shading excludes hand-marked bilinear colour taps
    FreshHandOwns=1u<<31         // a held "world" sample lying ON the fresh image's drawn hand is the old hand: rejected
};
struct Entry { const char* key; uint32_t bit; bool defaultOn; };
inline constexpr Entry entries[] = {
    {"afw_r3_thin_world",ThinWorld,true},
    {"afw_r3_column_fill",ColumnFill,false},
    {"afw_r3_diagonal_fill",DiagonalFill,false},
    {"afw_r3_moving_own",MovingOwn,false},
    {"afw_r3_foreground_last",ForegroundLastResort,false},
    {"afw_r3_edge_refine",EdgeRefine,true},
    {"afw_r3_world_detail",WorldDetailSeeds,true},
    {"afw_r3_moving_world",MovingWorld,true},
    {"afw_r3_transparent_fresh",TransparentFresh,true},
    {"afw_r3_fresh_early",FreshEarlyExit,true},
    {"afw_r3_rescue_miss_only",RescueMissOnly,false},
    {"afw_r3_row_continuation",RowContinuation,true},
    {"afw_r3_stale_center_early",StaleCenterEarlyExit,true},   // exact: the centre is part of the minimum, so 14 depth reads are skipped with the same result
    {"afw_r3_world_color_footprint",WorldColorFootprint,true},
    {"afw_r3_fresh_hand_owns",FreshHandOwns,true},
};
// Only ps3 is specialized. The seed draws always consume dynamic bits 13..16.
// Coupled to AFW_R3_DEFAULT in xrafw3.inc. Any mask or policy change retains ps3.
// depthLayer bit 1 is the persistent AFW request (gvDepthLayerBits).
// Menu and theater suppress afwOn. The format PSOs can be built there
// first and cached for the whole session. Never key preparation solely on
// the transient display mode. Draw eligibility is still checked per image.
constexpr bool prepareDefaultShader(bool active,long depthLayer) {
    return active || (depthLayer&2L)!=0;
}
constexpr uint32_t specializedFlags = 0x083c1800u;
constexpr bool useDefaultShader(uint32_t disabled,bool maskA,bool maskB,bool layer) {
    return !layer && maskA && maskB && disabled==(specializedFlags & ~6144u);
}
// hprm2.w in layer-free resolve 3 only. Keep these switches separate
// from the fully allocated PS/seed bitfield and its specialization.
inline constexpr Entry ownershipEntries[] = {
    {"afw_r3_quiet_grip",3u,true},
    {"afw_r3_torso",4u,true},
    {"afw_r3_surface",8u,true}
};
struct Policy {
    // Zero enables every experiment. To reproduce the installed225/99
    // policy, additionally disable the later RowContinuation correction.
    uint32_t disabled=ColumnFill|DiagonalFill|MovingOwn|ForegroundLastResort|RescueMissOnly;
    uint32_t ownership=15u;
    uint32_t ownershipBits(uint32_t gripMask,bool still,uint32_t quiet) const {
        if(gripMask!=3u || !enabled(MovingWorld))return 0;
        return ownership & (4u | (!still && (quiet==1u || quiet==2u) ? quiet:0u));
    }
    // With transparency enabled a one-sided mask disables the pair's
    // coverage test. Keep known covered pixels out of surface transfers.
    bool surfaceEnabled(bool transparency,bool freshCover,bool heldCover) const {
        return (ownership&8u) && enabled(MovingWorld) && (!transparency || freshCover==heldCover);
    }
    bool enabled(uint32_t bit) const { return !(disabled&bit); }
    bool set(const char* key,int value) {
        if(!key || (value!=0 && value!=1))return false;
        for(const auto& e:ownershipEntries)if(!std::strcmp(key,e.key)) {
            if(value)ownership|=e.bit;else ownership&=~e.bit;return true;
        }
        for(const auto& e:entries)if(!std::strcmp(key,e.key)) {
            if(value)disabled&=~e.bit;else disabled|=e.bit;return true;
        }
        return false;
    }
};
}
