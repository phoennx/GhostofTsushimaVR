#pragma once
#include <cmath>
#include <cstdint>

// 7 Dec (owner: "add proper haptics for the sword flick when holding the sheathe, and it sliding in and
// out of the held sheathe when that happens"). The sheath is in the LEFT hand and the right hand is not
// on the hilt, so sword::Sys::step - which makes the rasp and the "home" pulse of a hand-pulled draw -
// sees nothing: the blade is moved by scabbard_slide::State::railStep (the flick, gravity). This is the
// same feel for that case, for the hand that holds the sheath:
//   - the flick that is recognised: one short sharp click;
//   - while the blade slides, either way: the rasp of 0.22.199 (0.18 at a crawl up to rumbleMax at
//     rumbleFullCmS), every 40 ms;
//   - the blade seating home: a thump, harder the faster it arrives (0.85 / 100 ms at most - what the
//     left hand gets when the blade is pushed home by hand).
// No game state is read or written. A gap in the samples (the slide paused, the right hand took over,
// the sword left the sheath) starts again without a cue.
namespace scabbard_haptics {
struct Cue { float amp = 0; unsigned ms = 0; };
struct Out { Cue click, rasp; };   // click: a held pulse (a later weaker one must not cut it short); rasp: a plain one
struct State {
    float last = 0, since = 0.04f; uint64_t lastAt = 0; bool out = false;
    void clear() { last = 0; since = 0.04f; lastAt = 0; out = false; }
    // extension: metres of blade outside the mouth. fullCmS / rumbleMax: sword::Cfg's rasp settings.
    Out step(uint64_t now, float extension, float dt, bool flick, float fullCmS, float rumbleMax) {
        Out o;
        if (flick) { o.click.amp = 0.8f; o.click.ms = 40; }
        if (!std::isfinite(extension) || extension < 0 || !(dt > 0) || dt > 0.1f) { clear(); return o; }
        const bool fresh = !lastAt || now < lastAt || now - lastAt > 100 || std::fabs(extension - last) > 0.25f;
        const float speed = fresh ? 0 : std::fabs(extension - last) * 100.0f / dt;   // cm/s
        if (fresh) { out = false; since = 0.04f; }
        const bool wasOut = out;
        last = extension; lastAt = now;
        if (extension > 0.01f) out = true;
        const float full = fullCmS > 1.0f ? fullCmS : 80.0f, top = rumbleMax > 0.18f ? rumbleMax : 0.35f;
        const float r = speed >= full ? 1.0f : speed / full;
        if (extension <= 0.005f) {
            if (wasOut && !flick) { o.click.amp = 0.45f + 0.40f * r; o.click.ms = 70u + (unsigned)(30.0f * r); }
            out = false; since = 0.04f; return o;
        }
        since += dt; if (since > 1.0f) since = 1.0f;
        if (speed > 0.5f && since >= 0.04f) { since = 0; o.rasp.amp = 0.18f + (top - 0.18f) * r; o.rasp.ms = 45; }
        return o;
    }
};
}
