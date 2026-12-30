#include "move_trace.h"
#include <cstdio>
#include <initializer_list>
static int fails = 0; static void check(bool ok, const char *what) { if (!ok) { fails++; std::printf("FAIL: %s\n", what); } }
int main() {
    using namespace move_trace;
    {   // a sheathe, the stick pushed from +300 ms, Jin stands until +1000 ms then runs: held 500 ms (from 200 ms after the push)
        Win w; w.begin(100000, "sheathe"); check(w.on && !w.due(100000), "open");
        for (uint32_t t = 0; t < 3000; t += 33) { Sample s; s.stick = t >= 300 ? 1.0f : 0.0f; s.speed = t >= 1000 ? 3.0f : 0.0f; s.mode = t < 1000 ? 16 : 1; check(w.add(100000 + t, s), "added inside the window"); }
        check(w.due(103000) && !w.add(103000, Sample{}) && !w.on, "3 s: closed"); const Summary r = w.sum();
        check(r.samples == 91, "one sample a tick"); check(r.pushedMs > 2600 && r.pushedMs < 2760, "the stick's time");
        check(r.longestMs >= 420 && r.longestMs <= 500 && r.heldMs == r.longestMs, "held from 200 ms after the push to the moment he moves");
        check(r.from >= 528 && r.from <= 570 && r.to >= 990 && r.to <= 1030, "where in the window (the push is first seen at +330 ms)"); check(r.i0 >= 0 && w.s[r.i0].mode == 16 && w.s[r.i1].mode == 16, "the samples of the stretch are handed back");
    }
    {   // an ordinary start from rest (moving 150 ms after the push), and a stick never pushed: not held
        Win w; w.begin(5000, "draw"); for (uint32_t t = 0; t < 3000; t += 33) { Sample s; s.stick = t >= 600 ? 0.9f : 0.0f; s.speed = t >= 750 ? 2.0f : 0.0f; w.add(5000 + t, s); }
        check(w.sum().heldMs == 0 && w.sum().longestMs == 0 && w.sum().i0 < 0, "a start that takes 150 ms is not a hold");
        Win q; q.begin(5000, "draw"); for (uint32_t t = 0; t < 3000; t += 33) q.add(5000 + t, Sample{}); check(q.sum().pushedMs == 0 && q.sum().heldMs == 0, "no stick: nothing");
    }
    {   // two holds: the longer one is reported, both are counted; a let-go stick restarts the 200 ms
        Win w; w.begin(0, "draw");
        for (uint32_t t = 0; t < 3000; t += 20) { Sample s; s.stick = (t >= 100 && t < 700) || t >= 1000 ? 1.0f : 0.0f; s.speed = t >= 2200 ? 4.0f : 0.0f; w.add(t, s); }
        const Summary r = w.sum(); check(r.longestMs >= 980 && r.longestMs <= 1020 && r.from >= 1190 && r.from <= 1220, "the second (1.0 s) is the longest");
        check(r.heldMs >= 1370 && r.heldMs <= 1420, "both are in the total (0.4 s + 1.0 s)");
    }
    {   // more ticks than the buffer holds: kept to the buffer, never past it; a new event restarts; a clock that went back closes
        Win w; w.begin(0, "draw"); for (uint32_t t = 0; t < 2990; t += 5) w.add(t, Sample{}); check(w.n == Win::N, "full, not overrun");
        w.begin(9000, "sheathe"); check(w.n == 0 && w.on && w.t0 == 9000, "a new event starts a new window"); check(w.due(8000) && !w.add(8000, Sample{}), "the clock went back: closed");
        Win c; check(!c.add(10, Sample{}) && !c.due(10) && c.sum().samples == 0, "never opened: nothing");
    }
    {   // A held stick started after fighting stationary. A fresh parry
        // about two seconds into a draw would outlast the old trace window.
        Win w;w.begin(1000,"draw");
        check(w.coversRecovery(2450)&&!w.coversRecovery(3000),"parry window overlap");
        w.begin(3000,"accepted melee parry");
        for(unsigned frame=0;frame<495;++frame){
            const unsigned t=1000*frame/165;
            Sample s;s.stick=t<810?0.f:1.f;s.speed=t<1422?0.f:1.2f;
            w.add(3000+t,s);
        }
        const auto r=w.sum();
        check(r.samples==495 && r.from>=1010 && r.to>=1422 && r.longestMs>=400,
              "start from still, late recovery captured at 165 Hz");
    }
    {
        Win w;w.begin(0,"parry");
        for(unsigned t:{0u,250u,1531u,1547u,1578u,1734u,2234u,2250u,2281u}){
            Sample s;s.stick=1;s.speed=t>=1547 && t<2250?.1f:1.2f;w.add(t,s);
        }
        auto r=w.sum();check(r.longestMs==703 && r.largestGap==500,"separate missing samples from blocked movement");
    }
    for (unsigned hz : {60u, 72u, 80u, 90u, 120u, 144u}) {   // the bow let go, the stick at rest from +100 ms
        auto run = [&](uint32_t stopsAt, float pad, int mode, bool block) {
            Win w; w.begin(1000, "bow let go");
            for (unsigned k = 0; k * 1000 / hz < 3000; ++k) { const uint32_t t = k * 1000 / hz; Sample s; s.stick = t < 100 ? 0.9f : 0.0f; s.pad = t < 100 ? 0.9f : pad; s.speed = t < stopsAt ? 3.0f : 0.0f; s.mode = mode; s.block = block; w.add(1000 + t, s); }
            return w.drift(); };
        const Drift d = run(2000, 0, 16, false);
        check(d.longestMs > 1200 && d.longestMs <= 1300 && d.from >= 700 && d.from < 740 && d.speed == 3.0f && d.i0 >= 0, "still walking with the stick at rest is reported");
        check(!run(600, 0, 1, false).longestMs, "an ordinary stop is not a drift");
        check(!run(3000, 0.7f, 1, false).longestMs, "an assisted step or room-scale walk is not a drift");
        check(!run(3000, 0, 15, false).longestMs && !run(3000, 0, 1, true).longestMs, "a horse or a scene moves him itself");
    }
    std::printf("move_trace_test: %d failure(s)\n", fails); return fails ? 1 : 0;
}
