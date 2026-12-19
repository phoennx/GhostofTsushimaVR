#pragma once
#include <cstdint>
// Hold A through a cutscene to skip it. A is held back while the hold fills; a full hold
// fast-forwards the rest of the scene (forward stays set until the scene ends) and also sends
// the game's own skip input, which New Game+ honours: a tap that raises its "hold A" prompt,
// then A held for the game's timer. A quick tap still reaches the game on release.
namespace cutscene_skip {
enum : uint32_t { TapMs = 100, GapMs = 120, SendMs = 3000, QuickMs = 300 };
struct Hold {
    uint64_t from = 0, firedAt = 0, tapUntil = 0;
    bool held = false, needRelease = false, forward = false;
    // Returns A for the game; progress is the hold in 1/1000 (0 = no icon).
    // Outside a scene the caller keeps the pad as it is; an A already down must be released first.
    bool step(bool active, bool down, uint64_t now, uint32_t holdMs, uint32_t &progress) {
        progress = 0;
        if (!active || !holdMs) { *this = {}; needRelease = down; return false; }
        if (firedAt) {
            const uint64_t t = now - firedAt;
            if (t < TapMs + GapMs + SendMs) { progress = 1000; return t < TapMs || t >= TapMs + GapMs; }
            firedAt = 0; needRelease = down;
        }
        if (!down) {
            if (held && now - from < QuickMs) tapUntil = now + TapMs;
            held = needRelease = false;
        } else if (!needRelease) {
            if (!held) { held = true; from = now; }
            const uint64_t t = now - from;
            if (t >= holdMs) { held = false; firedAt = now; forward = true; progress = 1000; return true; }
            progress = (uint32_t)(t * 1000 / holdMs); if (!progress) progress = 1;
        }
        return now < tapUntil;
    }
};
// A scene's playback time read while fast-forwarding: its own steps (the audio position) are
// multiplied; a backward step or a jump (a new clip, a seek) takes the game's time again.
struct Playback {
    float raw = 0.0f, out = 0.0f;
    float step(float now, float speed) {
        const float d = now - raw; raw = now;
        out = d >= 0.0f && d < 0.5f ? out + d * speed : now;
        return out;
    }
};
}
