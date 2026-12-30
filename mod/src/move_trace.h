// 29 Nov (owner: "I kept drawing and undrawing my blade, and noticed - my movement was still locked sometimes"; then: "ADD A TRACE FOR THREE").
// His 19:57 log has one MOVE/s line a second: the stick pushed with Jin at 0.0 m/s 0.4 - 0.6 s after two sheathes, and once in Jin's mode 2. One
// line a second cannot say what held him. This records every game tick for 3 s after each draw, each sheathe and each sword request the mod sends
// the game, and says in ONE line whether he was held (the stick pushed, Jin not moving) and what was active while he was. The ticks themselves
// are written only when he was held. It reads; it changes nothing.
// Pure bookkeeping, self-tested (tools/move_trace_test.cpp). Fed from the sword tick in gotvr.cpp.
#pragma once
#include <cstdint>
#include <cmath>
namespace move_trace {
struct Sample {
    // Additional correlation only, appended below to preserve aggregate callers.
    uint32_t t = 0;            // ms since the event
    float stick = 0;           // your left stick, 0..1
    float pad = 0;             // the left stick the mod passed on to the game, 0..1 (after its rules; 0 when an activity owns the body)
    float speed = 0;           // Jin, m/s
    float req = -1;            // the movement the game's own code asked for, 0..1 (-1 = it did not ask in the last 100 ms)
    int mode = 0;              // Jin's mode (1 walking, 16 the game's draw / sheathe, 2 / 3 a move of the game's, 15 riding)
    uint64_t action = 0;       // Jin's last launched action
    uint32_t actionAge = 0;    // ms since it was launched
    uint32_t force = 0;        // buttons the mod presses for him
    uint32_t retained = 0;     // ms since the walking state was kept through the game's draw (0 = not kept)
    uint8_t state = 0, gameDrawn = 0, kick = 0, chord = 0, look = 0, block = 0;   // katana state; the game's sword out; turn kick; sword request; look-at; an activity owns the body
    uint32_t parryAge=0;float gapCm=0;bool supportGap=false,bladePlaced=false,recoveryStep=false;
    uint32_t recoveryFlags=0;bool actionStopped=false;
    const char *recoveryReason="no fresh packet";
    float recoveryProposed=-1,recoveryDt=0,recoveryHeading=-2;
    int recoveryEntry=0;float command=0,forward=-100;
};
struct Summary { uint32_t pushedMs = 0, heldMs = 0, longestMs = 0, from = 0, to = 0; int i0 = -1, i1 = -1; int samples = 0; uint32_t largestGap=0; };
// .290 (owner: "stuck directional movement when I let go of the bow itself"): the opposite of a hold. Neither your stick nor the mod asks for a
// step, long enough for Jin to have stopped, and he still travels.
struct Drift { uint32_t longestMs = 0, from = 0; float speed = 0; int i0 = -1; };
struct Win {
    // Store a complete three-second window even at 165 Hz. The previous
    // 192-sample cap lost the end of a recovery after 1.16 s at that rate.
    static const int N = 512; static const uint32_t LEN = 3000;
    Sample s[N]; int n = 0; uint64_t t0 = 0; const char *what = ""; bool on = false;
    void begin(uint64_t now, const char *w) { n = 0; t0 = now; what = w; on = true; }
    // true while the window is still open
    bool add(uint64_t now, Sample v) { if (!on) return false; if (now < t0 || now - t0 >= LEN) { on = false; return false; } v.t = (uint32_t)(now - t0); if (n < N) s[n++] = v; return true; }
    bool due(uint64_t now) const { return on && (now < t0 || now - t0 >= LEN); }
    bool coversRecovery(uint64_t now) const { return on && now>=t0 && now-t0<=LEN-1500; }
    void close() { on = false; }
    // held: the stick at stickMin or more for pushedFor ms already, and Jin slower than speedMax
    Summary sum(float stickMin = 0.5f, float speedMax = 0.3f, uint32_t pushedFor = 200) const {
        Summary r; r.samples = n; int runFrom = -1, pushFrom = -1;
        for (int i = 0; i < n; i++) {
            const uint32_t dt = i + 1 < n ? s[i + 1].t - s[i].t : 0;
            const bool pushed = std::isfinite(s[i].stick) && s[i].stick >= stickMin;
            if (pushed) { if (pushFrom < 0) pushFrom = i; r.pushedMs += dt; } else pushFrom = -1;
            const bool held = pushed && s[i].t - s[pushFrom].t >= pushedFor && std::isfinite(s[i].speed) && s[i].speed < speedMax;
            if (held) { if (runFrom < 0) runFrom = i; r.heldMs += dt; const uint32_t len = s[i].t + dt - s[runFrom].t; if (len > r.longestMs) { r.longestMs = len; r.from = s[runFrom].t; r.to = s[i].t + dt; r.i0 = runFrom; r.i1 = i; } }
            else runFrom = -1;
        }
        // A frozen game tick holds the previous pose, but is not proof of
        // hundreds of milliseconds of rejected controller requests.
        for(int i=r.i0; i>=0 && i<=r.i1 && i+1<n; ++i){
            const uint32_t gap=s[i+1].t-s[i].t;
            if(gap>r.largestGap)r.largestGap=gap;
        }
        return r;
    }
    Drift drift(float speedMin = 0.6f, uint32_t restFor = 600) const {
        Drift d; int rest = -1, run = -1;
        for (int i = 0; i < n; i++) {
            const Sample& v = s[i];
            const bool still = std::isfinite(v.stick) && v.stick <= 0.05f && v.pad <= 0.05f && !v.block && v.mode != 15;   // riding and scenes move him themselves
            if (!still) { rest = run = -1; continue; }
            if (rest < 0) rest = i;
            if (v.t - s[rest].t < restFor || !std::isfinite(v.speed) || v.speed < speedMin) { run = -1; continue; }
            if (run < 0) run = i;
            const uint32_t len = v.t - s[run].t;
            if (len > d.longestMs) { d.longestMs = len; d.from = s[run].t; d.i0 = run; }
            if (d.i0 == run && v.speed > d.speed) d.speed = v.speed;
        }
        return d;
    }
};
} // namespace move_trace
