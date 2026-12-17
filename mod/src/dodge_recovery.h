#pragma once
#include <cstdint>

// Only Jin's native sidestep and roll launches identify a dodge. Mode 16
// alone is also used for a draw, ordinary block and perfect parry.
namespace dodge_recovery {
using Time = std::uint64_t;
constexpr Time sidestepId = 0x913D73B9FD1EB335ull;
constexpr Time rollId = 0xF64E1DFD6C32C8D1ull;
constexpr Time maxLaunchDelay = 400;
constexpr Time counterMs = 1000;
constexpr Time actionTimeout = 2000;
struct Cycle {
    const void *hero = nullptr;
    Time scene = 0, press = 0, start = 0, exit = 0;
    bool recovered = false;
    void launch(const void *who, Time epoch, Time id, Time button, Time now) {
        if (!who || !button || now < button || now-button > maxLaunchDelay ||
            (id != sidestepId && id != rollId)) return;
        if (hero==who && scene==epoch && press==button) return;
        *this={who,epoch,button,now,0,false};
    }
    void mode(const void *who, Time epoch, int from, int to, Time now) {
        if (!press || who!=hero || epoch!=scene || from==to || now<start) return;
        if (!exit && to==16 && from==1 && now-start<=maxLaunchDelay) return;
        if (exit) { recovered=false; return; }
        exit=now;
        recovered=from==16 && to==1 && exit>start && exit-start<actionTimeout;
    }
    bool owns(const void *who, Time epoch) const {
        return press && hero==who && scene==epoch;
    }
    bool protectedAt(Time at, Time cooldown) const {
        // Bound a missing stop so losing the action stream cannot lock combat.
        return press && at>=press && (at-press<cooldown ||
            (at>=start && (exit ? at<exit : at-start<actionTimeout)));
    }
    bool opening(Time button, Time touched, Time began, Time hurt, Time down,
                 Time cooldown, Time flank) const {
        return recovered && exit && press==button && began>=exit && began<=touched &&
            touched-exit<counterMs && touched-press<flank && hurt<press && down<press &&
            !protectedAt(touched,cooldown);
    }
};
// A blade pass uses the tracker clock. Only its *age* can be subtracted
// from the tick clock. A queue must not borrow a later swing's timestamp.
inline Time beganAt(Time pass, Time sample, Time tick) {
    if (!pass || pass>sample || sample-pass>=tick) return 0;
    return tick-(sample-pass);
}
} // namespace dodge_recovery
