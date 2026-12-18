#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

namespace aer_jitter {
inline int historyStride(bool mono, int sameFramePhase, bool fixedAfw=false) {
    // Fixed-eye AFW renders the same source every game tick.
    return mono || sameFramePhase >= 0 || fixedAfw ? 1 : 2;
}

// Only the live 3D background of a theatre menu benefits from a smaller
// reconstruction footprint. Never learn a pattern from a movie or load screen.
inline bool menuRaster(bool title, bool paused, bool movie, bool loading, bool worldOff) {
    return (title || paused) && !movie && !loading && !worldOff;
}

struct ViewSample {
    uintptr_t camera=0;uint32_t frame=0,epoch=0;uint64_t cut=0;int eye=-1;
    bool matches(const ViewSample& other) const {
        return camera && eye>=0 && eye<2 && camera==other.camera && frame==other.frame &&
            epoch==other.epoch && cut==other.cut && eye==other.eye;
    }
};
// In alternate-eye stereo the engine advances its eight-row jitter counter twice
// per simulated pair. The frozen raster may retain the left camera. Walk the
// original eight offsets once per pair, through the engine's own table so its
// projection, motion de-jitter and upscaler agree. Untouched main-camera
// projections must confirm the engine row and its NGX pixel convention.
struct NativePairs {
    using Rows = float[8][4];

    static inline float halton(unsigned i, unsigned base) {
        float f = 1.f, r = 0.f;
        while (i > 0u) { f /= float(base); r += f * float(i % base); i /= base; }
        return r;
    }

    void begin(Rows& rows, uint32_t before, unsigned eye, uint32_t epoch, bool compact=false, unsigned haltonPhases=0) {
        if (eye > 1) return;
        const unsigned targetPhases = haltonPhases > 8u ? (haltonPhases > 72u ? 72u : haltonPhases) : 0u;
        if (!entered || epoch != epochId || (haveTick && before != lastTick + 1u)) {
            if (entered) leave(rows);
            epochId = epoch;
            entered = true;
        }
        haveTick = true;
        lastTick = before;
        if (rowOffset < 0) return;
        if (eye == 0) {
            if (!saved) {
                std::memcpy(original,rows,sizeof original);
                saved=true;
                phaseCount=targetPhases;
                phase=phaseCount ? 0u : ((before+1u+unsigned(rowOffset))&7u);
            } else if (phaseCount != targetPhases) {
                phaseCount=targetPhases;
                phase=phaseCount ? 0u : ((before+1u+unsigned(rowOffset))&7u);
            } else {
                phase = phaseCount ? ((phase + 1u) % phaseCount) : ((phase + 1u) & 7u);
            }
            // Latch at pair start. Affect the raster AND NGX lookup together.
            // Both read the same row even if the runtime changes between eyes.
            amplitude=compact?.85f:1.f;
            leftTick=before;
        } else if (!saved || before != leftTick+1u) return;
        const unsigned evalRow=(before+1u)&7u;
        set(rows,(evalRow+unsigned(rowOffset))&7u);
        set(rows,evalRow);
    }

    void observe(const Rows& rows,uint32_t counter,float projectionX,float projectionY) {
        if (!entered || rowOffset >= 0 || refused || (!std::isfinite(projectionX) || !std::isfinite(projectionY)) ||
            (observed && lastObserved==counter) || counter!=lastTick+1u ||
            std::fabs(projectionX)+std::fabs(projectionY)<.02f) return;
        observed=true;lastObserved=counter;
        uint32_t match=0;
        // The native table stores projection-space offsets. The game's upscaler
        // pass negates Y when it builds its pixel-space request, after this read.
        for(unsigned i=0;i<8;++i){
            const float* r=rows[(counter+i)&7u];
            if(std::fabs(projectionX-r[0])+std::fabs(projectionY-r[1])<.005f)match|=1u<<i;
        }
        // A shot transition can temporarily leave the camera unjittered or
        // reset its table. Require twelve consecutive agreeing projections.
        if(!(candidates&match)) { candidates=~uint32_t(0); compared=0; }
        candidates&=match;
        if(++seen>=240 && !candidates)refused=true;
        if(!candidates || ++compared<12)return;
        int found=-1;
        for(unsigned i=0;i<8;++i) if(candidates & (1u<<i)) {
            if(found>=0)return;
            found=int(i);
        }
        rowOffset=found;
    }

    void leave(Rows& rows) {
        if(saved)for(unsigned i=0;i<8;++i)if(changed[i] &&
            rows[i][0]==lastValue[i][0] && rows[i][1]==lastValue[i][1]){
            rows[i][0]=original[i][0];rows[i][1]=original[i][1];
        }
        *this=NativePairs{};
    }
    bool measuring() const { return entered && rowOffset<0 && !refused; }
    bool active() const { return saved; }
    bool started() const { return entered; }
    unsigned activePhases() const { return saved ? (phaseCount ? phaseCount : 8u) : 0u; }

private:
    float amplitude=1.f;
    void set(Rows& rows,unsigned i) {
        const float ox = phaseCount ? (halton(phase + 1u, 2u) - .5f) : original[phase][0];
        const float oy = phaseCount ? (halton(phase + 1u, 3u) - .5f) : original[phase][1];
        rows[i][0]=lastValue[i][0]=amplitude*ox;
        rows[i][1]=lastValue[i][1]=amplitude*oy;
        changed[i]=true;
    }
    bool entered=false,haveTick=false,observed=false,refused=false,saved=false;
    bool changed[8]{};
    int rowOffset=-1;
    unsigned phase=0,phaseCount=0,compared=0,seen=0;
    uint32_t epochId=0,lastTick=0,lastObserved=0,leftTick=0,candidates=~uint32_t(0);
    Rows original{};
    float lastValue[8][2]{};
};
}

