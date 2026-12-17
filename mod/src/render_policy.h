#pragma once
#include <cmath>
#include <cstdint>
#include <initializer_list>
namespace render_policy {
// Reuse only the immediately preceding, successfully released gameplay
// panel on an OFXR repeat. Layer placement still runs against the current view.
struct PairTally {
    uint64_t fresh=0,submissions=0, left=0,right=0;
    uint32_t epoch=0,generation=0,frame=0;
    void observe(uint32_t origin,uint32_t images,uint32_t gameFrame,uint64_t a,uint64_t b) {
        if(!a || !b)return;
        ++submissions;
        if(origin!=epoch || images!=generation || gameFrame!=frame || a!=left || b!=right)++fresh;
        epoch=origin;generation=images;frame=gameFrame;left=a;right=b;
    }
    void resetWindow(){ fresh=submissions=0; } // keep identity across windows
};
struct HudStamp {
    uint64_t fence=0;
    uint32_t generation=0,epoch=0,frame=0,tex=0,flags=0;
    bool hurt=false,cut=false;
    int wrist[4]{};
    bool matches(const HudStamp& old) const {
        if(!fence || fence!=old.fence || generation!=old.generation || epoch!=old.epoch ||
           frame!=old.frame || tex!=old.tex || flags!=old.flags || hurt!=old.hurt || cut!=old.cut)return false;
        if(cut)for(int i=0;i<4;++i)if(wrist[i]!=old.wrist[i])return false;
        return true;
    }
};
// Raster projection offsets -> depth-grid pixels (top-left origin). Keep the
// captured render tag distinct from the pair tag, which may be frame-1.
inline bool depthJitter(uint32_t observedFrame, uint32_t renderFrame,
                        float ndcX, float ndcY, uint32_t w, uint32_t h, float out[2]) {
    out[0]=out[1]=0;
    if (!renderFrame || observedFrame!=renderFrame || !w || !h ||
        !std::isfinite(ndcX) || !std::isfinite(ndcY)) return false;
    const float x=ndcX*float(w)*0.5f, y=-ndcY*float(h)*0.5f;
    if (std::fabs(x)>2.0f || std::fabs(y)>2.0f) return false;
    out[0]=x;out[1]=y;return true;
}
// An identity-rect temporal-camera pass is unjittered even if a frozen AER
// right tick kept the preceding raster projection in the camera cache.
// AFW retains the earlier paired-jitter policy.
inline bool clearProjectionJitter(bool unjittered,bool enabled,bool afw,int pairing,int pairedState) {
    return unjittered && enabled && (!afw || (pairing && pairing != 3 && pairedState == 1));
}
// GoTVR modes: 0 off, 1 image-only optical flow, 2 DLSS-G, 3 full
// FidelityFX interpolation. Guided modes share the native pair/fence contract.
inline bool guidedFrameGen(int mode) { return mode == 2 || mode == 3; }
inline int bridgeGenerator(int mode) { return mode == 2 ? 2 : mode == 3 ? 1 : 0; }
// A slow 2x interval is not a request for 3x. Keep the producer's target at
// half the real display rate, including while the consumer temporarily stalls.
// 3x retains its separate compatibility policy until publication is proven.
inline int opticalPairCap(int multiplier,float displayHz,int maximum) {
    if(multiplier!=2||!std::isfinite(displayHz)||displayHz<50.f||displayHz>160.f||maximum<=0)return 0;
    const int target=int(displayHz*.5f+.5f)+1;
    return target<maximum?target:maximum;
}
// One bounded wait for a native pair, shared by queue-space and pose-ticket
// waits. Callers supply monotonic microseconds (QPC), not coarse uptime ticks.
struct NativeWaitBudget {
    uint64_t startUs;
    uint64_t durationUs;
    NativeWaitBudget(uint64_t start, unsigned milliseconds)
        : startUs(start), durationUs(uint64_t(milliseconds) * 1000) {}
    bool expired(uint64_t nowUs) const { return nowUs - startUs >= durationUs; }
};
// The bridge's fallback/priming path may issue 1x requests while a 2x
// generator recovers. Those requests must not double the native producer rate.
// Mode 1 retains ticket-only pacing; mode 2 additionally declares known 2x.
inline int guidedPaceMode(bool active, bool guided, bool triple) {
    return active && guided ? (triple ? 1 : 2) : 0;
}
struct NativePairClock {
    uint64_t lastStartUs=0;
    uint32_t refreshMilliHz=0;
    bool valid=false;
    void reset() { valid=false;refreshMilliHz=0; }
    bool early(uint64_t now, int mode, uint32_t hz) {
        if(mode!=2 || hz<50000 || hz>160000) { reset();return false; }
        if(hz!=refreshMilliHz) { valid=false;refreshMilliHz=hz; }
        return valid && now-lastStartUs < (2000000000ull+hz-1)/hz;
    }
    // Preserve the deadline only across at most one Sleep(1) wake's rounding.
    // Restarting from every rounded wake slowly starves the consumer even when
    // native work fits its period. A real overrun, early budget release, mode
    // change or first frame starts a fresh cadence: no accumulated catch-up.
    void started(uint64_t now) {
        const uint64_t period=refreshMilliHz ? (2000000000ull+refreshMilliHz-1)/refreshMilliHz : 0;
        const uint64_t deadline=lastStartUs+period;
        lastStartUs=valid && now>=deadline && now-deadline<=1000 ? deadline : now;
        valid=refreshMilliHz!=0;
    }
};
inline bool nativeBacklogFull(uint64_t produced,uint64_t accepted) {
    return uint32_t(accepted)!=0 && uint32_t(produced>>32)==uint32_t(accepted>>32) &&
        int32_t(uint32_t(produced)-uint32_t(accepted))>=4;
}
// The producer's receipt describes the last fully submitted source pair. A
// temporarily unacquired output cannot undo that receipt, and a partial new
// history, scene epoch or expired guide cannot inherit a receipt.
inline uint64_t nativePairAcknowledged(bool current,uint32_t epoch,uint32_t left,uint32_t right,
                                       bool selected,uint64_t previous) {
    if(!current || !left || left!=right)return 0;
    const uint64_t pair=(uint64_t(epoch)<<32)|left;
    return selected || previous==pair ? pair : 0;
}
// Preserve the earliest available continuation even if one pair was lost. A
// genuine gap still resets history, but must not discard additional good pairs.
inline bool preferGuidedPair(uint32_t candidate,uint32_t selected,uint32_t previous,uint32_t shown) {
    const int32_t gap=int32_t(candidate-previous),selectedGap=int32_t(selected-previous);
    return gap>0 && int32_t(candidate-shown)>=0 && (selectedGap<=0 || gap<selectedGap);
}
// An unchanged native pair is a repeated display, not a new game capture.
// Retain the last released XR images in optical mode too: OFXR identifies a
// capture by its release, not its pixels. Recapturing unchanged pixels would
// manufacture a temporal endpoint and rerun flow estimation. Fresh guided
// frames additionally require matching publication. Once guides expire, retain
// unchanged COLOR identity while the caller retires the motion streams; no new
// guides or motion are invented. The live context and both identities must match.
inline bool repeatNativeFg(int mode, bool context, bool guides, bool fresh,
                           bool leftReleased, bool rightReleased,
                           bool leftUnchanged, bool rightUnchanged,
                           bool guidesPublished) {
    return (mode == 1 || guidedFrameGen(mode)) && context &&
        leftReleased && rightReleased && leftUnchanged && rightUnchanged &&
        (!guidedFrameGen(mode) || !fresh || (guides && guidesPublished));
}
inline bool nativePace(bool hostFg, bool fresh, bool native, bool afw, bool flat) {
    return hostFg && fresh && native && !afw && !flat;
}
// The camera may consume a newer host packet than the tick-start wait saw.
// That packet is already spent; allowing it to start the next tick overruns
// the consumer. Never move backwards for an older reused tracking sample.
inline uint32_t nativeConsumedTicket(uint32_t waited,uint32_t rendered,bool eligible) {
    return eligible && !(rendered&1u) && int32_t(rendered-waited)>0 ? rendered : waited;
}
inline bool nativeFg(bool requested, bool native, bool afw, bool flat, bool fresh) {
    return requested && native && !afw && !flat && fresh;
}
// No acquired eye means no replacement color was submitted. Keep the last
// complete guide history through that transient; a partial/new unguided image
// must still retire it so a recycled output cannot pick stale guides.
inline bool retireGuides(bool context, bool fresh, bool guides, bool left, bool right) {
    return !context || !fresh || ((left || right) && (!left || !right || !guides));
}
inline bool flatFallback(bool packetMatches, bool packetValid, bool packetFlat, bool referenceValid, bool flatContext) {
    return (!packetMatches || (!packetValid && !packetFlat)) && (!referenceValid || flatContext);
}
inline void coverageTangents(float &horizontal, float &vertical, const float *a, const float *b, float marginDeg) {
    for (const float *f : {a, b}) for (int k = 0; k < 4; ++k) {
        if (!std::isfinite(f[k]) || std::fabs(f[k]) > 1.55f) return;
    }
    for (const float *f : {a, b}) for (int k = 0; k < 4; ++k) {
        float &extent = k < 2 ? horizontal : vertical;
        extent = std::fmax(extent, std::tan(std::fmin(1.45f, std::fabs(f[k]) + marginDeg * 0.01745329252f)));
    }
}
// Re-entering a camera pass can leave GoTVR's widened half-tangents in the
// camera. Their ratio is the union of two headset frusta, not the aspect
// the engine uses to reconstruct horizontal coverage from its scalar FOV.
// Match cacheIn's ownership rule without changing the projection cache here.
inline float coverageAspect(const float *live, const float *last, const float *authored, bool frozen) {
    const bool ours=authored && last && (frozen || (live[0]==last[0] && live[1]==last[1]));
    const float *lens=ours ? authored : live;
    return lens[1]>.001f ? lens[0]/lens[1] : 1.f;
}
inline float coverageFov(float original, const float *a, const float *b, float aspect, float marginDeg) {
    if (!a || !b || !std::isfinite(aspect) || aspect < 0.2f || aspect > 5.0f) return original;
    float horizontal = 0, vertical = 0;
    const float margin = marginDeg * 0.01745329252f;
    for (const float *f : {a, b}) for (int k = 0; k < 4; ++k) {
        if (!std::isfinite(f[k]) || std::fabs(f[k]) > 1.55f) return original;
        float angle = std::fmin(1.45f, std::fabs(f[k]) + margin);
        float &extent = k < 2 ? horizontal : vertical;
        extent = std::fmax(extent, std::tan(angle));
    }
    return std::fmax(original, 2.0f * std::atan(std::fmax(vertical, horizontal / aspect)));
}
// 22 Nov: exactly ONE missed pair (an eye's frame id up by 4 instead of 2) in the same shot keeps OFXR's history
// (render_bridge.h has the evidence). The first frame, a camera cut and two or more missed pairs still reset.
// 22 Nov (owner, the crash run: "LOOK AT THAT MASSIVE OFXR LAG AGAIN ... are we getting stuck in a loop of our own OFXR laws"). His logs, 21:18 run:
// the host asked the generator OFF and ON again around every flat picture, however short - a cutscene's edge is 47 - 80 ms of flat frames - and at every
// ON the bridge builds its generator again for both eyes (its log: one configuration change, two context builds, about 0.3 s with no generated frame;
// 9 times in 11 minutes, 5 of them for a break under one second). Virtual Desktop answered three of those gaps with its own spacewarp, which holds the
// application to half rate for as long as it stays on (12 s the worst time: 18 real frames a second, 36 out of the bridge). Frame generators are not
// meant to be switched like that: FSR's and DLSS-G's own guides keep the context and skip / reset single frames (a missing input, a camera cut); DLSS-G
// has a flag for keeping its resources through an off because "re-enabling may result in small stutter".
// So: a verdict of "not allowed" has to last holdMs before the generator is asked off. Shorter breaks keep it; the host itself still treats those frames
// as not generated (no guides published, no pair pacing) exactly as before. since: 0 or when the break began.
// Keep an initialized provider warm across short, quad-only native transitions.
// No projection goes into synthesis during this grace period. Stale producers,
// background projections and other rendering modes retain the old policy.
inline uint32_t nativeHoldMs(int configured,bool quadOnly) {
    if(configured==-1)return quadOnly?10000u:1500u;
    return configured<0?0u:configured>10000?10000u:uint32_t(configured);
}
inline bool fgKeepOn(uint64_t &since, bool allow, bool mayHold, bool enabledNow, uint64_t now, uint32_t holdMs) {
    if (allow) { since = 0; return true; }
    if (!mayHold || !enabledNow || !holdMs) { since = 0; return false; }
    if (!since) since = now ? now : 1;
    return now - since < holdMs;
}
inline bool guideHistoryReset(uint32_t previousFrame, uint32_t frame, bool sameShot) {
    // Native motion describes the preceding same-eye render, not the previous
    // image that happened to reach the host. Missing even one pair breaks that
    // endpoint contract unless motion is explicitly composed across the gap.
    return !previousFrame || frame - previousFrame != 2 || !sameShot;
}
inline bool guidesMatch(uint32_t frame, uint32_t depth, uint32_t motion, uint32_t w, uint32_t h, float ms) {
    return frame && frame == depth && frame == motion && w && h && std::isfinite(ms) && ms > 0 && ms < 250;
}
}
