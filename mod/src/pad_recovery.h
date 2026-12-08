#pragma once
#include <cstdint>

namespace pad_recovery {
enum class Event { none, connected, rescan };

// A successful xrSyncActions can precede both controllers, and a runtime
// can publish either profile names or usable hands first. Record both
// milestones without requiring any particular controller family.
template<class Shared> inline unsigned readiness(const Shared &xr) {
    unsigned mask = 0;
    for (unsigned i = 0; i < 2; ++i) {
        const auto &h = xr.hand[i];
        if (xr.inProfile[i][0]) mask |= 4u << i;
        if (h.poseValid || h.buttons || h.stick[0] || h.stick[1] || h.trigger || h.squeeze)
            mask |= 1u << i;
    }
    return mask;
}

// The game can drop user 0 after an early disconnected probe. Only ask it to
// rescan while OpenXR is actually delivering focused samples. One probe in
// response to a rescan is not a recovered polling loop.
struct Watch {
    uint64_t lastSample = 0, lastUpdate = 0, missingSince = 0, stableSince = 0;
    unsigned attempts = 0, seen = 0;
    bool connected = false;

    Event step(uint64_t now, bool focused, uint64_t sample, uint64_t poll, bool hasWindow, unsigned ready) {
        if (!focused) { *this = {}; return Event::none; }
        if (sample != lastSample) { lastSample = sample; lastUpdate = now; }
        if (!lastUpdate || now - lastUpdate >= 250) {
            missingSince = stableSince = 0;
            return Event::none;
        }
        const unsigned arrived = ready & ~seen;
        seen |= ready;
        if (poll && poll <= now && now - poll < 250) {
            if (!stableSince) stableSince = now;
            if (now - stableSince >= 400) {
                attempts = 0;
                missingSince = 0;
                if (!connected) { connected = true; return Event::connected; }
            }
            return Event::none;
        }
        stableSince = 0;
        // Don't spend the two discovery requests on an empty action set.
        // After exhaustion allow one more probe on genuinely new evidence.
        // Intermittent tracking never erases seen, and arrivals never move
        // the original deadline or bypass the three-second retry interval.
        if (!ready) { missingSince = 0; return Event::none; }
        if (arrived && attempts >= 2) attempts = 1;
        if (!missingSince) missingSince = now;
        if (!hasWindow || attempts >= 2 || now - missingSince < (attempts ? 3000u : 1000u))
            return Event::none;
        connected = false;
        missingSince = now;
        ++attempts;
        return Event::rescan;
    }
};
}
