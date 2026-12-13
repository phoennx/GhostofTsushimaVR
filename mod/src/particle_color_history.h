#pragma once
#include <cstdint>

namespace particle_color {
// A simulated alternate eye has independent history, just like the frozen
// alternate renderer. Never carry writer identities between the two modes.
inline int route(bool vr,bool sameFrame,bool afw,bool fixedEye) {
    if (!vr) return 0;
    if (afw) return fixedEye || sameFrame ? 0 : 3;
    return sameFrame ? 1 : 2;
}
struct Stamp {
    int eye = -1;
    uint32_t frame = 0;
    uint64_t time = 0;
};

struct History {
    struct Backing {
        uint64_t identity = 0;
        Stamp writer;
    };
    // The engine can rotate among eight GPU textures for the same world-color
    // target. The two private eye copies survive a change of backing texture.
    Backing sources[8];
    int current = -1;
    unsigned next = 0;
    int mode = 0;
    uint32_t scene = 0;
    Stamp bank[2];

    void observe(uint64_t id, int renderMode, bool cut, uint32_t epoch) {
        if (renderMode != mode || epoch != scene || cut || !id || !renderMode) {
            *this = {};
            mode = renderMode;
            scene = epoch;
        }
        if (!id || !renderMode || cut) return;
        if (current >= 0 && sources[current].identity == id) return;
        for (int i = 0; i < 8; ++i) {
            if (sources[i].identity == id) { current = i; return; }
        }
        current = static_cast<int>(next);
        next = (next + 1) % 8;
        sources[current] = {id, {}};
    }
    Stamp nativeWriter() const {
        return current >= 0 ? sources[current].writer : Stamp{};
    }
    void written(int eye, uint32_t frame, uint64_t time) {
        if (current >= 0) sources[current].writer = (eye == 0 || eye == 1) ? Stamp{eye, frame, time} : Stamp{};
    }
    void saved(int slot) { bank[slot] = nativeWriter(); }
    void restored(int slot) { if (current >= 0) sources[current].writer = bank[slot]; }
    static bool recent(const Stamp &s, uint32_t frame, uint64_t time) {
        return s.eye >= 0 && frame - s.frame <= 4 && time >= s.time && time - s.time <= 200;
    }
    int forEye(int eye, uint32_t frame, uint64_t time) const {
        // Replace only a positively identified other-eye input. Preserve native on an
        // unknown writer, a correct-eye source, a pause, a cut or a mode transition.
        const Stamp native = nativeWriter();
        if ((eye != 0 && eye != 1) || !recent(native,frame,time) || native.eye==eye) return -1;
        int best=-1;
        for (int slot=0;slot<2;++slot) {
            const auto& s=bank[slot];
            if (s.eye==eye && recent(s,frame,time) && (best<0 || s.time>bank[best].time ||
                (s.time==bank[best].time && frame-s.frame<frame-bank[best].frame))) best=slot;
        }
        return best;
    }
};
} // namespace particle_color
