#pragma once
#include <cstdint>
// Hold A through a cutscene to skip it. The game offers its own skip only in New Game+,
// as a "hold A" prompt raised by a first press. So A is held back while the hold fills;
// a full hold sends one tap (the prompt) and then holds A for the game's own timer.
// A quick tap is still delivered on release, for the few prompts inside a scene.
namespace cutscene_skip {
enum : uint32_t { TapMs = 100, GapMs = 120, SendMs = 3000, QuickMs = 300 };
struct Hold {
    uint64_t from = 0, firedAt = 0, tapUntil = 0;
    bool held = false, needRelease = false;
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
            if (t >= holdMs) { held = false; firedAt = now; progress = 1000; return true; }
            progress = (uint32_t)(t * 1000 / holdMs); if (!progress) progress = 1;
        }
        return now < tapUntil;
    }
};
}
