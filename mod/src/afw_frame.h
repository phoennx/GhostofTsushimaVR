#pragma once
#include "gotvr_shared.h"
#include <cmath>

namespace afw_frame {
// Shared frame, depth, motion and secondary-layer IDs remain the pair tag.
// AFW alone advances simulation on phase 1. Recover the real render timestamp
// for history age even if the physical eye order was swapped.
inline uint32_t actual(uint32_t tag,uint32_t flags) {
    return tag + ((flags & GV_SLOT_AFW_SECOND) ? 1u : 0u);
}
inline uint32_t metadata(bool spatial,int phase,bool cutValid) {
    if (!spatial || (phase!=0 && phase!=1)) return 0;
    return (phase==1 ? GV_SLOT_AFW_SECOND : 0u) | (cutValid ? GV_SLOT_CUT_VALID : 0u);
}

// Top and bottom margins in the original depth grid. Reserve bits 16..28
// in GvSlot::flags without changing the shared layout. Zero is also the
// old-host/old-game encoding for unknown or unmasked. Neither the desktop
// crop nor the user letterbox multiplier should be applied to them again.
constexpr uint32_t rowMask=0x1fff0000u;
inline uint64_t barTag(uint32_t seq,uint32_t h,uint32_t guardedRows) {
    // The velocity pass guards one additional row on each edge.
    if(guardedRows<=1u || guardedRows>8192u || h>16384u || guardedRows*2u>=h)return 0;
    return (uint64_t(seq)<<32)|(h<<16)|(guardedRows-1u);
}
inline uint32_t barFlags(uint64_t tag,uint32_t seq,uint32_t height) {
    if((tag>>32)!=seq || ((tag>>16)&65535u)!=height)return 0;
    return (uint32_t(tag)<<16)&rowMask;
}
inline uint32_t barRows(uint32_t flags,uint32_t height) {
    const auto rows=(flags&rowMask)>>16;
    return (rows+1u)*2u<height ? rows : 0u;
}

// Keep previously submitted images in the last anchor of their own
// shot. The next camera's pose can arrive before its GPU fence. Rebasing
// retained pixels across that cut would incorrectly move the old picture,
// even when the host correctly rejected all cross-cut history.
inline bool sameShot(uint32_t flags,uint64_t before,bool valid,uint64_t now) {
    return valid && (flags&GV_SLOT_CUT_VALID) && before==now;
}

// Stamp the rendered camera, never the later Present or headset selection.
// Split seconds from the remainder to avoid a QPC multiply overflow on
// machines left running for days. Reserve zero for absent timing metadata.
inline uint32_t renderStamp(uint64_t counter,uint64_t frequency) {
    if(!frequency || frequency>UINT64_MAX/1000000u)return 0;
    const uint32_t seconds=uint32_t(counter/frequency);
    const uint32_t us=seconds*1000000u+uint32_t((counter%frequency)*1000000u/frequency);
    return us ? us : 1u;
}
inline uint32_t renderClockUs() {
    static const auto frequency=[] { LARGE_INTEGER f{}; QueryPerformanceFrequency(&f); return f.QuadPart; }();
    LARGE_INTEGER q{};
    return frequency>0 && QueryPerformanceCounter(&q) ? renderStamp(q.QuadPart,frequency) : 0u;
}
// The two input images belong to one render epoch. Unsigned differences
// include normal 32-bit rollover. Repeated or reversed stamps are unusable.
inline float elapsedMs(uint32_t fresh,uint32_t held) {
    if(!fresh || !held)return 0.0f;
    const uint32_t us=fresh-held;
    return us && us<=500000u ? float(us)/1000.0f : 1000.0f;
}

// Cam_TemporalUpdate observes the engine cut even with DLSS off. The present
// thread can trail it by several renders, so never substitute the latest global
// counter, another eye's jitter record, or a stale sample after a mode switch.
struct Cuts {
    struct Stamp {
        uint32_t frame{},epoch{}; int phase=-1; uint32_t renderUs{}; uint64_t serial{};
        float ndc[2]{}; int raster=0;
    };
    struct Entry { volatile LONG seq{}; Stamp stamp{}; } ring[32]{};
    void note(uint32_t frame,uint32_t epoch,int phase,uint64_t serial,uint32_t renderUs=0) {
        auto &slot=ring[frame&31];
        gvWriteBegin(&slot.seq);
        slot.stamp={frame,epoch,phase,renderUs,serial};
        gvWriteEnd(&slot.seq);
    }
    // Same tick-thread writer as note(). Raster is the subpixel offset of
    // the actual depth draw, before per-eye asymmetric projection offsets.
    // An ambiguous second pass must not poison the valid camera-cut stamp.
    void raster(uint32_t frame,uint32_t epoch,int phase,float px,float py,float sw) {
        auto &slot=ring[frame&31]; auto &s=slot.stamp;
        if (!frame || phase<0 || phase>1 || s.frame!=frame || s.phase!=phase || s.epoch!=epoch || s.raster<0) return;
        gvWriteBegin(&slot.seq);
        if (!(std::fabs(std::fabs(sw)-1.0f)<1e-3f) || !std::isfinite(px) || !std::isfinite(py)) s.raster=-1;
        else {
            const float x=px/sw, y=py/sw;
            if(s.raster && (s.ndc[0]!=x || s.ndc[1]!=y)) s.raster=-1;
            else { s.ndc[0]=x; s.ndc[1]=y; s.raster=1; }
        }
        gvWriteEnd(&slot.seq);
    }
    bool read(uint32_t frame,uint32_t epoch,int phase,uint64_t& serial,float *ndc=nullptr,
              bool *rasterKnown=nullptr,uint32_t *renderUs=nullptr) {
        if(renderUs)*renderUs=0;
        if(rasterKnown)*rasterKnown=false;
        auto &slot=ring[frame&31]; Stamp stamp;
        if ((phase!=0 && phase!=1) || !gvRead(&slot.seq,[&]{stamp=slot.stamp;}) ||
            stamp.frame!=frame || stamp.epoch!=epoch || stamp.phase!=phase) return false;
        if (ndc) {
            ndc[0]=stamp.raster==1 ? stamp.ndc[0] : 0.0f;
            ndc[1]=stamp.raster==1 ? stamp.ndc[1] : 0.0f;
        }
        if(rasterKnown)*rasterKnown=stamp.raster==1;
        if(renderUs)*renderUs=stamp.renderUs;
        serial=stamp.serial;
        return true;
    }
};
}
