#include "scabbard_haptics.h"
#include <cassert>
#include <cstdio>

using namespace scabbard_haptics;
int main() {
    const float dt = 1.0f / 90.0f; uint64_t t = 1000;
    {   // seated and still: nothing; the recognised flick: one click, no thump for "home"
        State s; for (int i = 0; i < 30; ++i, t += 11) { const Out o = s.step(t, 0, dt, false, 80, 0.35f); assert(!o.click.ms && !o.rasp.ms); }
        const Out f = s.step(t, 0, dt, true, 80, 0.35f); t += 11; assert(f.click.ms == 40 && f.click.amp > 0.79f && !f.rasp.ms);
        // the blade comes out at 1.15 m/s (the presentation): the rasp at its top, about every 40 ms, never a click
        float x = 0; int rasps = 0; float peak = 0;
        for (int i = 0; i < 9; ++i, t += 11) { x += 1.15f * dt; const Out o = s.step(t, x, dt, false, 80, 0.35f); assert(!o.click.ms); if (o.rasp.ms) { ++rasps; if (o.rasp.amp > peak) peak = o.rasp.amp; assert(o.rasp.ms == 45); } }
        assert(rasps >= 2 && rasps <= 3 && peak > 0.349f && peak < 0.351f);
        // held out, still: silent
        for (int i = 0; i < 30; ++i, t += 11) { const Out o = s.step(t, x, dt, false, 80, 0.35f); assert(!o.click.ms && !o.rasp.ms); }
        // it goes back at 0.34 m/s: a weaker rasp, then ONE thump as it seats, lighter than a slam
        int thumps = 0; rasps = 0; float thump = 0;
        for (int i = 0; i < 60; ++i, t += 11) { x -= 0.34f * dt; if (x < 0) x = 0; const Out o = s.step(t, x, dt, false, 80, 0.35f);
            if (o.rasp.ms) { ++rasps; assert(o.rasp.amp > 0.18f && o.rasp.amp < 0.30f); } if (o.click.ms) { ++thumps; thump = o.click.amp; assert(o.click.ms >= 70 && o.click.ms <= 100); } }
        assert(thumps == 1 && rasps >= 3 && thump > 0.55f && thump < 0.70f);
    }
    {   // a slam home at 1.5 m/s: the full thump (0.85 / 100 ms), never more
        State s; float x = 0.30f; t += 5000; Out last{};
        s.step(t, x, dt, false, 80, 0.35f); t += 11;
        for (int i = 0; i < 40 && x > 0; ++i, t += 11) { x -= 1.5f * dt; if (x < 0) x = 0; last = s.step(t, x, dt, false, 80, 0.35f); }
        assert(last.click.ms == 100 && last.click.amp > 0.849f && last.click.amp < 0.851f);
    }
    {   // a gap (the slide paused, the right hand took over, a seed): no cue from the jump, and no thump for a blade that was put home meanwhile
        State s; t += 5000; s.step(t, 0.20f, dt, false, 80, 0.35f); t += 11; s.step(t, 0.21f, dt, false, 80, 0.35f);
        t += 400; Out o = s.step(t, 0, dt, false, 80, 0.35f); assert(!o.click.ms && !o.rasp.ms);
        t += 11; o = s.step(t, 0.50f, dt, false, 80, 0.35f); assert(!o.click.ms && !o.rasp.ms);   // a 50 cm jump in one sample is not a slide
        t += 11; o = s.step(t, 0.50f, 0.2f, false, 80, 0.35f); assert(!o.click.ms && !o.rasp.ms);   // a stalled tick
        t += 11; o = s.step(t, std::nanf(""), dt, false, 80, 0.35f); assert(!o.click.ms && !o.rasp.ms);
    }
    {   // a crawl under 0.5 cm/s is silent; bad settings fall back to the defaults
        State s; t += 5000; float x = 0.05f; s.step(t, x, dt, false, 0, 0); t += 11;
        for (int i = 0; i < 30; ++i, t += 11) { x += 0.004f * dt; const Out o = s.step(t, x, dt, false, 0, 0); assert(!o.rasp.ms && !o.click.ms); }
        bool got = false; for (int i = 0; i < 10; ++i, t += 11) { x += 0.80f * dt; const Out o = s.step(t, x, dt, false, 0, 0); if (o.rasp.ms) { got = true; assert(o.rasp.amp > 0.349f && o.rasp.amp < 0.351f); } }
        assert(got);
    }
    {   // A gap must also disarm the next sample in the seating deadband.
        State s;
        s.step(1000, .03f, dt, false, 80, .35f);
        s.step(1200, .008f, dt, false, 80, .35f);
        assert(!s.step(1210, .004f, dt, false, 80, .35f).click.ms);
    }
    std::puts("scabbard_haptics_test: ok");
    return 0;
}
