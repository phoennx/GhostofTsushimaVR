// bow_vr_audio (gotvr.ini, read only, 0 when absent): the bow's own sounds follow your hands.
//  - the nock: once, as your hand seats the arrow on the string
//  - the string's tension: while you pull; silent while you hold still; stopped as you let the string back or loose
//  - the creak: once as the draw comes near full, again only after the string was let back
//  - a fire / explosive arrow's burning: while that arrow is in your hand or on the string
// The first three are the game's own Wwise events played on ONE object of the mod's. The game's copy of such an event on Jin himself is left out only
// while the mod's copy is known to be accepted (covers()), so a refused sound leaves the game's own in place. The burning is the game's own voice: it is
// paused and resumed by its playing ID, never by volume, object or bus, and every way out of the bow gives it back.
// Pure (no Windows, no game access): tools/review_audio.cpp. The glue is ksnd::bowSoundTick / hPostBow (gotvr.cpp).
#pragma once
#include <atomic>
#include <cstdint>
namespace bow_vr_audio {
enum Cue : int { Nock = 0, Tension = 1, Creak = 2, CueCount = 3 };
inline constexpr std::uint32_t nockEvent = 0x607f5e32u;
inline constexpr std::uint32_t tensionHalf = 0xad3bbd4fu, tensionLong = 0x7b482fdau;
inline constexpr std::uint32_t creakHalf = 0x9140c4c7u, creakLong = 0xa635986cu;
inline constexpr std::uint32_t fireLoop = 0x829ff961u, explosiveLoop = 0xdad35c39u;
// Which of the mod's sounds stands in for this game event (-1: none, the game's event is never touched).
inline constexpr int cueOf(std::uint32_t event) {
    switch (event) {
    case nockEvent: return Nock;
    case tensionHalf: case tensionLong: return Tension;
    case creakHalf: case creakLong: return Creak;
    default: return -1;
    }
}
inline constexpr bool arrowLoop(std::uint32_t event) { return event == fireLoop || event == explosiveLoop; }

// A burning-arrow voice the game started: its playing ID, the sound object it was posted on, when.
struct Loop { std::uint32_t id = 0; std::uint64_t object = 0, at = 0; bool jins = false, paused = false; };

// From the sound hook (any thread) to the game thread. The hook never waits: a voice posted in the very moment another thread writes here is dropped, and
// one that is lost here was never paused, so it just sounds as the game plays it.
struct Inbox {
    static constexpr unsigned capacity = 16;
    struct Slot { std::atomic<std::uint64_t> serial{0}, object{0}, at{0}; std::atomic<std::uint32_t> id{0}; };
    Slot slots[capacity]{};
    std::atomic<bool> writing{false};       // one writer at a time: two can never mix their voices in one slot
    std::atomic<std::uint64_t> written{0};
    std::uint64_t taken = 0;   // the reader's
    bool publish(std::uint32_t id, std::uint64_t object, std::uint64_t at) {
        if (writing.exchange(true)) return false;
        const std::uint64_t serial = written.load() + 1;
        Slot &q = slots[serial % capacity];
        q.serial = 0; q.id = id; q.object = object; q.at = at; q.serial = serial;
        written = serial; writing = false;
        return true;
    }
    bool take(Loop &out) {
        const std::uint64_t end = written.load();
        if (end - taken > capacity) taken = end - capacity;
        while (taken != end) {
            const std::uint64_t want = ++taken;
            const Slot &q = slots[want % capacity];
            if (q.serial.load() != want) continue;           // overwritten by a newer one
            Loop value; value.id = q.id.load(); value.object = q.object.load(); value.at = q.at.load();
            if (q.serial.load() != want) continue;           // ... while it was read
            out = value;
            return true;
        }
        return false;
    }
};

struct In {
    std::uint64_t now = 0, scene = 0;
    bool live = false;             // first person in VR, play (no menu, scene or load), your bow up and not the blowgun
    bool nocked = false, inHand = false;   // the arrow on the string; in your hand or on the string
    bool longbow = false;
    float draw = 0;                // 0..1, as the bow is drawn
    std::uint64_t shotAt = 0;      // the last arrow that left the string (0: none)
};

// Game thread only. Engine: uint32_t play(int cue, uint32_t event) (0 = refused); bool alive(int cue) - the newest play of that cue has not ended;
// void stop / pause / resume(uint32_t id, int fadeMs); bool owned(uint64_t object) - it is one of Jin's own sound objects.
struct Player {
    static constexpr float pullStep = .006f;       // the string really moved back (3 mm of a full draw): slow pulls add up, whatever the tick rate
    static constexpr float relaxStep = .025f;      // ... and forward: more, so a hand that trembles at full draw is still a steady hold
    static constexpr float tensionFrom = .04f;     // under the draw the game's own draw starts at (bow_fire_min_draw 0.10)
    static constexpr float creakOn = .80f, creakOff = .73f;
    static constexpr std::uint64_t stillMs = 140;       // no pull for this long: held still
    static constexpr std::uint64_t againMs = 250;       // a tension sound that ended or was refused is not started again sooner
    static constexpr std::uint64_t ownerMs = 1000;      // a voice whose object does not turn out to be Jin's by then is somebody else's
    static constexpr std::uint64_t loosedMs = 250;      // a voice started up to this long after a shot is still the arrow that left
    static constexpr unsigned maxLoops = 8;

    struct Voice { std::uint32_t id = 0; bool paused = false; };
    Voice voice[CueCount]{};
    bool accepted[CueCount]{};                     // the sound engine took this cue the last time it was asked
    Loop loops[maxLoops]{};
    unsigned nextLoop = 0;
    bool live = false, nocked = false, creakArmed = true;
    float anchor = 0;
    std::uint64_t movedAt = 0, tensionAt = 0, scene = 0;
    struct Totals { std::uint64_t played[CueCount]{}, refused[CueCount]{}, held = 0, returned = 0; } totals;

    // Bit per cue: the game's own copy on Jin may be left out now.
    unsigned covers() const {
        unsigned mask = 0;
        if (live) for (int c = 0; c < CueCount; ++c) if (accepted[c]) mask |= 1u << c;
        return mask;
    }
    bool sounding() const { for (const Voice &v : voice) if (v.id) return true; return false; }

    // A burning voice from the inbox. Nothing is done to it until its object is known to be Jin's.
    template <class Engine> void track(const Loop &fresh, Engine &engine) {
        if (!fresh.id) return;
        Loop *slot = nullptr;
        for (Loop &l : loops) if (l.id == fresh.id) return; else if (!l.id && !slot) slot = &l;
        if (!slot) { slot = &loops[nextLoop++ % maxLoops]; give(*slot, engine); }
        *slot = Loop{fresh.id, fresh.object, fresh.at, false, false};
    }

    template <class Engine> void step(const In &in, Engine &engine) {
        for (int c = 0; c < CueCount; ++c) if (voice[c].id && !engine.alive(c)) voice[c] = Voice{};
        const bool newScene = in.scene != scene;
        scene = in.scene;
        live = in.live && !newScene;
        if (newScene) for (Loop &l : loops) { give(l, engine); l = Loop{}; }
        stepLoops(in, engine);
        const float draw = in.draw > 0 ? (in.draw < 1 ? in.draw : 1.f) : 0.f;   // a NaN is no draw
        if (!live) {
            for (int c = 0; c < CueCount; ++c) stop(c, 60, engine);
            nocked = in.nocked; anchor = draw; creakArmed = draw < creakOff;   // an arrow already on the string when play resumes was heard
            return;
        }
        if (in.nocked && !nocked) { start(Nock, nockEvent, engine); anchor = draw; creakArmed = true; }
        nocked = in.nocked;
        if (!nocked) { stop(Tension, 55, engine); stop(Creak, 60, engine); anchor = 0; creakArmed = true; return; }

        Voice &pull = voice[Tension];
        const float moved = draw - anchor;
        if (moved >= pullStep) {
            anchor = draw; movedAt = in.now;
            if (pull.id) { if (pull.paused) { engine.resume(pull.id, 20); pull.paused = false; } }
            else if (draw >= tensionFrom && (!tensionAt || in.now - tensionAt >= againMs)) {
                tensionAt = in.now; start(Tension, in.longbow ? tensionLong : tensionHalf, engine); }
        } else if (moved <= -relaxStep) { anchor = draw; stop(Tension, 70, engine); }
        else if (pull.id && !pull.paused && in.now - movedAt >= stillMs) { engine.pause(pull.id, 40); pull.paused = true; }

        if (draw >= creakOn) { if (creakArmed) { creakArmed = false; start(Creak, in.longbow ? creakLong : creakHalf, engine); } }
        else if (draw < creakOff) { stop(Creak, 180, engine); creakArmed = true; }
    }

private:
    template <class Engine> void start(int cue, std::uint32_t event, Engine &engine) {
        stop(cue, 40, engine);   // one voice per cue: an older one still ringing would be out of reach of every way out
        const std::uint32_t id = engine.play(cue, event);
        voice[cue].id = id; voice[cue].paused = false;
        accepted[cue] = id != 0;
        if (id) ++totals.played[cue]; else ++totals.refused[cue];
    }
    template <class Engine> void stop(int cue, int fadeMs, Engine &engine) {
        Voice &v = voice[cue];
        if (v.id) engine.stop(v.id, v.paused ? 0 : fadeMs);   // nothing of a paused voice is left to fade
        v = Voice{};
    }
    template <class Engine> void give(Loop &l, Engine &engine) {
        if (l.id && l.paused) { engine.resume(l.id, 30); l.paused = false; ++totals.returned; }
    }
    template <class Engine> void stepLoops(const In &in, Engine &engine) {
        const bool quiet = live && !in.inHand;
        for (Loop &l : loops) {
            if (!l.id) continue;
            // The arrow that was shot keeps its sound in flight: its voice is not the bow's any more.
            if (in.shotAt && l.at <= in.shotAt + loosedMs) { give(l, engine); l = Loop{}; continue; }
            if (!l.jins) {
                l.jins = engine.owned(l.object);
                if (!l.jins) { if (in.now > l.at && in.now - l.at > ownerMs) l = Loop{}; continue; }
            }
            if (!quiet) give(l, engine);
            else if (!l.paused) { engine.pause(l.id, 30); l.paused = true; ++totals.held; }
        }
    }
};
} // namespace bow_vr_audio
