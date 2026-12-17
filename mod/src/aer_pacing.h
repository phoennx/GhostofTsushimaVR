#pragma once
#include <algorithm>
#include <cstdint>

// The game thread times complete alternate-eye pairs between pacing points,
// excluding the limiter wait. Do not mix this with theatre frames, native
// stereo's even-pacing history, dynamic resolution, or the five-second HUD.
namespace aer_pacing {
struct Work {
    uint64_t us = 0;
    unsigned pairs = 0;
    void add(uint64_t duration) { us += duration; ++pairs; }
    double meanMs() const { return pairs ? double(us) / pairs / 1000.0 : 0.0; }
};

struct State { unsigned ready = 0; };

// The host counts submissions, while AER produces two eye images per pair.
// A 90 Hz runtime sometimes returns 45 submissions/s for tens of seconds,
// even after the game has slept 8-13 ms per pair. Treating every such
// second as producer pressure pinned AER to the old 72 Hz minimum of 36.
// Retain normal reductions above one eye/display interval, and below it
// for real overload. Never impose half-rate on a faster healthy session.
inline int recover(State& state, int current, int proposed, int maximum,
                   double displayHz, double hostFps, double pairFps,
                   double copiesPerSec, double workMs) {
    if (!(displayHz >= 50 && displayHz <= 160) || current <= 0 ||
        maximum < current || proposed <= 0 || proposed > maximum) {
        state = {};
        return proposed;
    }
    const int target = int(displayHz * 0.5 + 0.5);
    // Require fresh work, a responsive host consuming most produced images,
    // and enough room for the NEXT cadence. Leave room for compositor work.
    const bool feeding = hostFps >= 0.46 * displayHz &&
        pairFps >= 0.90 * std::min(current, target) &&
        copiesPerSec >= 0.80 * (2.0 * pairFps);
    const double budgetMs = 2000.0 / displayHz;
    if (maximum < target || !feeding || !(workMs > 0.0 && workMs <= 0.95 * budgetMs)) {
        state = {};
        return proposed;
    }
    if (current >= target) {
        state = {};
        return std::max(proposed, target);
    }
    // A single inexpensive sample can hold a reduction, but not raise the
    // cap. Recover two pairs per second after consecutive healthy samples.
    if (workMs <= 0.90 * budgetMs) {
        if (state.ready < 2) ++state.ready;
    } else state = {};
    const int floor = state.ready >= 2 ? std::min(current + 2, target) : current;
    return std::max(proposed, floor);
}
}
