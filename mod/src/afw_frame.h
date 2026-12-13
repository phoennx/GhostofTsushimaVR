#pragma once
#include "gotvr_shared.h"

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

// Cam_TemporalUpdate observes the engine cut even with DLSS off. The present
// thread can trail it by several renders, so never substitute the latest global
// counter, another eye's jitter record, or a stale sample after a mode switch.
struct Cuts {
    struct Stamp { uint32_t frame{},epoch{}; int phase=-1; uint64_t serial{}; };
    struct Entry { volatile LONG seq{}; Stamp stamp{}; } ring[32]{};
    void note(uint32_t frame,uint32_t epoch,int phase,uint64_t serial) {
        auto &slot=ring[frame&31];
        gvWriteBegin(&slot.seq);
        slot.stamp={frame,epoch,phase,serial};
        gvWriteEnd(&slot.seq);
    }
    bool read(uint32_t frame,uint32_t epoch,int phase,uint64_t& serial) {
        auto &slot=ring[frame&31]; Stamp stamp;
        if ((phase!=0 && phase!=1) || !gvRead(&slot.seq,[&]{stamp=slot.stamp;}) ||
            stamp.frame!=frame || stamp.epoch!=epoch || stamp.phase!=phase) return false;
        serial=stamp.serial;
        return true;
    }
};
}
