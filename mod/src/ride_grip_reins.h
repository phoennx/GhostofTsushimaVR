#pragma once
#include <cmath>
#include <cstdint>
#include <initializer_list>
// Either or both hands can take the reins with a fresh grip near the saddle.
// Two rhythmic pumps of a held rein start a charge. Gripping is independent of steering.
// Portable decision core, no game access. The pad thread owns Reins (vrinput.h build). The pose jobs only read what it publishes (gotvr.cpp reinPlan).
namespace ride_reins {

enum { ModeWalk = 1, ModeScene = 6, ModeDead = 8, ModeSwim = 10, ModeOpeningRide = 11, ModeRide = 15 };   // Jin's controller modes (horse_mount.h)
enum { JumpMs = 2500, HeldFreshMs = 500, ReachFreshMs = 250, SeenFreshMs = 2000, ChargeMs = 900 };
enum GripMask { LeftGrip = 1, RightGrip = 2, PairTracked = 4 };
enum { RightHolds = 16 };           // the plan's bit for the right hand (gotvr.cpp reinPlanFor has 1, 2, 4 and 8)
constexpr float ReachCm = 22.0f;    // a wrist this close to where a hand holding the resting reins would be, or to the hand that holds them now
constexpr float FarCm = 1e6f;

// A time stamp written by another thread. One newer than this thread's clock reading is fresh, not an unsigned underflow.
inline bool fresh(uint64_t at, uint64_t now, uint64_t ms) { return at && (now <= at || now - at < ms); }
// One pad poll publishes both hands together. A handoff must never look like
// a two-hand hold (or a drop) to a concurrent pose job.
inline uint64_t heldSample(uint64_t at, int held) { return (at << 2) | (held & 3); }
inline int heldMask(uint64_t sample, uint64_t now) { return fresh(sample >> 2, now, HeldFreshMs) ? int(sample & 3) : 0; }
// How far a hand is from the reins, in cm: from their resting place, or from the other hand while that one holds them. FarCm for a bad number.
inline float reinsCm(const float hand[3], const float rest[3], const float *holder, float unitsPerCm) {
    float best = FarCm; if (!(unitsPerCm > 0.0f)) return best;
    for (const float *to : {rest, holder}) if (to) {
        const float x = hand[0] - to[0], y = hand[1] - to[1], z = hand[2] - to[2], cm = std::sqrt(x * x + y * y + z * z) / unitsPerCm;
        if (cm < best) best = cm; }
    return best; }
inline bool inReach(const float hand[3], const float rest[3], float unitsPerCm, float reachCm = ReachCm) { return reachCm > 0.0f && reinsCm(hand, rest, nullptr, unitsPerCm) <= reachCm; }
// The drawn wrists are in Jin's model space (+Y left). Keep the original
// center and hand-to-hand targets. With two tracked, unbound hands either
// wrist can reach its own side of the saddle when the pair straddles it.
// A raised fist also offers the other end one hand span to the free side.
// This changes only the reach test. Each hand still needs its own fresh press.
constexpr float HalfSpanCm = 14.f;
inline void pickupCm(const float wrist[2][3], const float rest[3], int held, float u, bool pair, float cm[2]) {
    float side[2];
    for (int h = 0; h < 2; ++h) {
        const float *other = held & (2 >> h) ? wrist[1-h] : nullptr;
        cm[h] = reinsCm(wrist[h], rest, other, u);
        if (!pair) continue;
        const float offset = (h ? -HalfSpanCm : HalfSpanCm) * u;
        const float saddle[3] = {rest[0], rest[1] + offset, rest[2]};
        side[h] = reinsCm(wrist[h], saddle, nullptr, u);
        if (other) {
            const float beside[3] = {other[0], other[1] + 2.f * offset, other[2]};
            cm[h] = std::fmin(cm[h], reinsCm(wrist[h], beside, nullptr, u));
        }
    }
    if (pair && side[0] <= ReachCm && side[1] <= ReachCm)
        for (int h = 0; h < 2; ++h) cm[h] = std::fmin(cm[h], side[h]);
}
// At the saddle, the expanding travel/combat radius is never evidence of
// sword intent. Keep the close centre of the hilt and a clearly closer
// direct reach. Favour the reins when two edge contacts are ambiguous.
// This only narrows a NEW competing grab, never a held grip or a pull.
inline bool reachable(float cm) { return cm >= 0.f && cm <= ReachCm; }
inline float hiltLimitCm(float reinCm, float directCm) {
    if (!reachable(reinCm)) return 1e9f;
    const float direct = std::fmin(8.f, directCm);
    return std::fmin(direct, std::fmax(4.f, reinCm - 2.f));
}
inline bool reinsFirst(float reinCm, float toHiltCm, float directCm) {
    return reachable(reinCm) && !(toHiltCm < hiltLimitCm(reinCm, directCm));
}

// One pose job publishes the wrist distance AND age together. A more recent
// out-of-range sample cancels the previous reach immediately.
inline uint64_t wristSample(uint64_t now, float cm) {
    return (now << 16) | (reachable(cm) ? uint64_t(cm*100.f + .5f) : 65535u);
}
inline float wristCm(uint64_t sample, uint64_t now) {
    return fresh(sample >> 16, now, ReachFreshMs) && (sample & 65535u) != 65535u
         ? float(sample & 65535u) * .01f : FarCm;
}

// A right press can reach the pad poll before OR after the sword tick.
// Pair the two edges of that squeeze only. A later hover can never take
// the reins, and an opening, interrupted input or stale offer cancels it.
struct RightPress {
    int64_t opened = 0, consumed = 0;
    uint64_t armedAt = 0;
    bool down = true;
    void observe(bool valid, float grip, int64_t pose, uint64_t now) {
        if (!valid || !std::isfinite(grip) || pose <= 0 || pose < opened) {
            opened = 0; down = true; armedAt = 0; return;
        }
        if (grip < .3f) { opened = pose; down = false; armedAt = 0; }
        else if (!down && grip > .5f) { down = true; armedAt = now; }
    }
    bool take(int64_t offer, int64_t pose, uint64_t now) {
        if (!opened || !fresh(armedAt,now,ReachFreshMs) || offer <= opened ||
            offer == consumed || offer > pose || pose - offer >= 250000000) return false;
        consumed = offer; armedAt = 0;
        return true;
    }
};

// owner: the existing plan (gotvr.cpp reinPlanFor). 1 and 3 mean the left hand is free to hold the reins; rightFree says the same of the right one. With the
// option on a hand holds them only once it has taken them. held: bit 0 the left hand, bit 1 the right. 0 leaves both hands alone and rests both ends. Not 4:
// that also moves the hands' sockets, and a drawn katana hangs on the right hand's. 3 with the right hand holding is 1: its sockets are its own then.
inline int plan(int owner, bool on, int held, bool rightFree) {
    if (!on || owner == 4 || owner == 8) return owner;
    const bool left = (owner == 1 || owner == 3) && (held & 1), right = rightFree && (held & 2);
    return (left ? right ? 1 : owner : 0) | (right ? RightHolds : 0); }

// In the saddle, or in the short gap a horse's jump makes (15 -> 2 -> 3 -> 15). On foot, in a scene, dead or in water ends the ride at once.
struct Seat {
    uint64_t last = 0;
    static bool riding(int mode) { return mode == ModeRide || mode == ModeOpeningRide; }
    bool step(uint64_t now, int mode) {
        if (riding(mode)) { last = now; return true; }
        if (mode == ModeWalk || mode == ModeScene || mode == ModeDead || mode == ModeSwim) last = 0;
        return last && now - last < JumpMs; }
};

// One hand. take is one fresh press that nothing else wanted. A press that began elsewhere never becomes a hold, however the hand moves afterwards.
struct Grip {
    enum Event { None, Took, LetGo, Lost };
    bool held = false, used = false;   // used: this squeeze took the reins. It is no button press, on the horse or off it, until the grip has opened
    Event step(bool seated, bool take, bool otherOwner, float squeeze, float off) {
        const bool closed = squeeze > off;   // false for a bad number
        if (!closed) used = false;
        if (held) {
            if (!seated || otherOwner) { held = false; return Lost; }
            if (!closed) { held = false; return LetGo; }
            return None; }
        if (seated && take && !otherOwner && closed) { held = used = true; return Took; }
        return None; }
};

// One hand's part in the gallop motion: the reins pumped out and back again and again, up and down or to and fro. Two whole pumps (four strokes, each
// turning back on the one before) start it, so one jolt, a slap or an ordinary reach does not; every further stroke keeps it going. Only the hand's own
// movement in the room counts, so stick turns and the horse's motion cannot make one. It is timed by the poses' own clock: the same pose polled again
// changes nothing, and polls too close together add up until there is a speed to measure.
struct Pump {
    static constexpr float StrokeM = 0.10f, QuickMps = 0.7f, SlowMps = 0.35f, BackM = 0.03f, RestMps = 0.2f, Opposite = -0.5f, SideShare = 0.7f, BelowHeadM = 0.25f, JumpMps = 12.0f;
    static constexpr int64_t MinStepNs = 4000000, GapNs = 100000000, PumpNs = 900000000;   // PumpNs: the longest one pump (out and back) may take
    static constexpr int StartStrokes = 4, MostStrokes = 1000;
    bool have = false, wasQuick = false; int strokes = 0, forward = 0;   // strokes in this rhythm; how many of the last ones could start a charge
    float at[3] = {0, 0, 0}, from[3] = {0, 0, 0}, tip[3] = {0, 0, 0}, was[3] = {0, 0, 0}, reach = 0, fastest = 0; int64_t atNs = 0, tipNs = 0, ends[2] = {0, 0}; uint32_t room = 0;
    static float apart(const float a[3], const float b[3]) { const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2]; return std::sqrt(x * x + y * y + z * z); }
    void reset() { *this = Pump{}; }
    void turn(const float p[3], const float start[3], int64_t t, float speed) { for (int k = 0; k < 3; k++) { from[k] = start[k]; tip[k] = p[k]; } reach = apart(p, from); tipNs = t; fastest = speed; }
    bool ready() const { return forward >= StartStrokes; }
    // p: the hand (metres, y up). t: the time that pose was located for (ns). roomNow: changes when the headset is recentred. side: the head's level right.
    // True as a stroke ends that carries the rhythm on.
    bool step(const float p[3], int64_t t, uint32_t roomNow, float headY, const float side[3]) {
        if (!std::isfinite(p[0] + p[1] + p[2]) || t <= 0) { reset(); return false; }
        const float s = have ? (float)(t - atNs) * 1e-9f : 0.0f;
        if (have && roomNow == room && t >= atNs && t - atNs <= GapNs) {
            if (t - atNs < MinStepNs || (p[0] == at[0] && p[1] == at[1] && p[2] == at[2] && t - atNs < 2 * MinStepNs)) return false;
        } else have = false;
        const float speed = have ? apart(p, at) / s : 0.0f;
        if (!have || !(speed < JumpMps)) { reset(); have = true; room = roomNow; for (int k = 0; k < 3; k++) at[k] = p[k]; atNs = t; turn(p, p, t, 0); return false; }   // a new start, or tracking found the hand somewhere else
        for (int k = 0; k < 3; k++) at[k] = p[k]; atNs = t;
        const float gone = apart(p, from); if (gone > reach) { reach = gone; tipNs = t; fastest = std::fmax(fastest, speed); for (int k = 0; k < 3; k++) tip[k] = p[k]; }
        // The stroke is over once the hand has come back a little, or stands still at its far end.
        if (reach - gone < BackM && !(reach >= StrokeM && speed < RestMps)) return false;
        const bool on = stroke(headY, side); const float start[3] = {tip[0], tip[1], tip[2]}; turn(p, start, t, speed); return on; }
private:
    bool stroke(float headY, const float side[3]) {
        if (reach < StrokeM || fastest < SlowMps) { strokes = forward = 0; return false; }   // an ordinary movement: the rhythm begins again
        float d[3], back = 0, across = 0; for (int k = 0; k < 3; k++) { d[k] = (tip[k] - from[k]) / reach; back += d[k] * was[k]; across += d[k] * side[k]; }
        const bool quick = fastest >= QuickMps, on = strokes > 0 && back <= Opposite && (quick || wasQuick) && tipNs - ends[strokes > 1 ? 1 : 0] <= PumpNs;
        // To start a charge the motion must be up and down or to and fro as you look, not sideways and not in front of the face (never without a head).
        const bool ahead = std::fabs(across) <= SideShare && std::fmin(tip[1], from[1]) < headY - BelowHeadM;
        strokes = !on ? 1 : strokes < MostStrokes ? strokes + 1 : MostStrokes; forward = !ahead ? 0 : on && forward < MostStrokes ? forward + 1 : 1;
        for (int k = 0; k < 3; k++) was[k] = d[k]; ends[1] = ends[0]; ends[0] = tipNs; wasQuick = quick; return on; }
};

struct HandIn {
    bool allowed = true;                   // its grip is not bound to something else
    bool tracked = false;                  // really tracked in this sample
    bool press = false;                    // its grip closed on this poll (grab_zone::Pad, the edge every pickup uses)
    bool reach = false;                    // the drawn hand is at the resting reins, or at the hand that holds them
    bool itemReach = false;                // a press here belongs to the bow / the sheath (left) or the hilt (right)
    bool otherOwner = false;               // the bow is up, or that hand has a throwable, the sheath, the hilt or the drawn katana
    float squeeze = 0, pos[3] = {0, 0, 0}; int64_t ns = 0;
    bool fromHiltCheck = false; // Match the right hand release to the pickup edge.
};
struct In {
    uint64_t tick = 0; int mode = 0;       // GetTickCount64, Jin's controller mode
    HandIn hand[2];                        // 0 left, 1 right
    bool bowReach = false;                 // the left hand is at the bow: a charge there would be taken from it
    bool gesture = false, seen = false;    // VR motion input and the physical reins are available, respectively
    float off = 0.35f, headY = NAN, side[3] = {0, 0, 0}; uint32_t room = 0;   // side: the head's level right
};
struct Out {
    Grip::Event event[2] = {Grip::None, Grip::None};
    bool started = false;    // the gallop motion asked for the charge, on that one poll
    bool charge = false;     // ask the game for the charge now
    bool ownsGrip = false;   // the plain left grip must not ask for it
};
struct Reins {
    Seat seat; Grip grip[2]; Pump pump[2]; uint64_t until = 0, last = 0;
    int held() const { return (grip[0].held ? 1 : 0) | (grip[1].held ? 2 : 0); }
    void drop() { for (int h = 0; h < 2; h++) { grip[h].held = false; pump[h].reset(); } until = 0; }   // a menu, a scene, lost focus: only a new press takes them again
    Out step(const In &in) {
        // Not asked for this long (the pad was not polled, or its poll ended early): the drawn reins are already back over the saddle, so this follows them.
        if (last && in.tick > last && in.tick - last >= HeldFreshMs) drop();
        last = in.tick;
        Out o; const bool seated = seat.step(in.tick, in.mode);
        for (int h = 0; h < 2; h++) { const HandIn &i = in.hand[h];
            o.event[h] = grip[h].step(seated, Seat::riding(in.mode) && i.allowed && i.press && i.tracked && i.reach && !i.itemReach, i.otherOwner, i.squeeze, h && i.fromHiltCheck ? .3f : in.off); }
        // The request ends with the last hand on the reins, a jump, the bow, or when no hand that holds them is tracked. It never comes back by itself.
        const bool can = in.gesture && in.mode == ModeRide && !in.bowReach && ((grip[0].held && in.hand[0].tracked) || (grip[1].held && in.hand[1].tracked));
        if (!can) until = 0;
        for (int h = 0; h < 2; h++) { const HandIn &i = in.hand[h];
            // Only a hand that holds the reins pumps them, and taking them is no part of it. Both hands together are one motion: either one's strokes carry it.
            if (!can || !grip[h].held || !i.tracked || o.event[h] != Grip::None) { pump[h].reset(); continue; }
            if (!pump[h].step(i.pos, i.ns, in.room, in.headY, in.side)) continue;
            if (in.tick < until) until = in.tick + ChargeMs;
            else if (pump[h].ready()) { until = in.tick + ChargeMs; o.started = true; } }
        o.charge = in.tick < until;
        o.ownsGrip = grip[0].held || (in.gesture && in.seen);   // no reins to be found: the grip keeps its charge, so it is never out of reach
        return o; }
};

inline bool selfTest() {
    bool ok = true;
    {   // the plan: off = untouched; on = only a hand that took them holds them; the bow, a busy hand and fp_ride_rein_left_only 0 as before
        for (int p : {0, 1, 3, 4, 8}) for (int held = 0; held < 4; held++) for (int r = 0; r < 2; r++) ok &= plan(p, false, held, r != 0) == p;
        for (int p : {4, 8}) for (int held = 0; held < 4; held++) ok &= plan(p, true, held, true) == p;
        ok &= plan(1, true, 0, true) == 0 && plan(3, true, 0, true) == 0 && plan(0, true, 1, true) == 0;            // loose, or the left hand busy
        ok &= plan(1, true, 1, false) == 1 && plan(3, true, 1, true) == 3;                                           // the left hand alone: the plan as it was
        ok &= plan(3, true, 2, true) == RightHolds && plan(0, true, 2, true) == RightHolds && plan(3, true, 3, true) == (1 | RightHolds);
        ok &= plan(3, true, 2, false) == 0 && plan(1, true, 3, false) == 1; }                                        // the right hand is at the katana
    {   // stamps and reach
        ok &= !fresh(0, 5, 100) && fresh(1000, 1099, 100) && !fresh(1000, 1100, 100) && fresh(1001, 1000, 100);
        for (int m = 0; m < 4; ++m) {
            const uint64_t sample = heldSample(1000, m);
            ok &= heldMask(sample, 999) == m && heldMask(sample, 1499) == m && heldMask(sample, 1500) == 0;
        }
        const float r[3] = {35, 0, 5}, a[3] = {50, 10, 5}, b[3] = {35, 23, 5}, n[3] = {NAN, 0, 5}, away[3] = {35, 90, 5}, by[3] = {35, 80, 5};
        ok &= inReach(r, r, 1.0f) && inReach(a, r, 1.0f) && !inReach(b, r, 1.0f) && !inReach(n, r, 1.0f) && !inReach(r, r, 0.0f);
        ok &= reinsCm(away, r, nullptr, 1.0f) == 90.0f && reinsCm(away, r, by, 1.0f) == 10.0f && reinsCm(away, r, n, 1.0f) == 90.0f && reinsCm(n, r, by, 1.0f) == FarCm;
        ok &= reinsFirst(10,25,10) && reinsFirst(10,9,10) && reinsFirst(15,12,10) && !reinsFirst(23,60,10);
        ok &= !reinsFirst(16,7,10) && !reinsFirst(2,1,10) && reinsFirst(17.6f,12,10);
        ok &= reinsFirst(7,7,10) && reinsFirst(4,5,10) && !reinsFirst(NAN,12,10);
        ok &= !reinsFirst(17.6f,6,10) && !reinsFirst(22,1,2) && reinsFirst(22,3,2);
        ok &= reachable(wristCm(wristSample(1000,22),1249)) && !reachable(wristCm(wristSample(1000,22),1250));
        ok &= !reachable(wristCm(wristSample(1000,22.001f),1001)) && !reachable(wristCm(0,1001)); }
    {   // the seat: a jump is part of the ride, a long absence and standing on foot are not
        Seat s; ok &= !s.step(1000, 1) && !s.step(1010, 2) && s.step(1020, 15) && s.step(1030, 2) && s.step(1900, 3) && s.step(1910, 15);
        ok &= s.step(4400, 2) && !s.step(4410, 2) && s.step(4420, 15) && !s.step(4430, 1) && !s.step(4440, 2) && s.step(4450, 11) && !s.step(4460, 6); }
    In in; uint64_t t = 1000; auto fill = [&]() { in = In{}; in.mode = ModeRide; in.seen = true; in.headY = 1.7f; for (HandIn &h : in.hand) h.tracked = true; };
    auto poll = [&](Reins &r, int h, float squeeze, bool press = false) { in.tick = t += 11; for (HandIn &i : in.hand) { i.ns = (int64_t)t * 1000000; i.press = false; }
        in.hand[h].squeeze = squeeze; in.hand[h].press = press; return r.step(in); };
    for (int h = 0; h < 2; h++) {   // taking and putting back, the same for either hand
        fill(); HandIn &i = in.hand[h]; Reins r; i.reach = true; Grip &g = r.grip[h]; const int mine = 1 << h;
        ok &= poll(r, h, 1.0f).event[h] == Grip::None && !r.held();                    // mounted with the grip already closed: no press, no reins
        ok &= poll(r, h, 0.0f).event[h] == Grip::None && poll(r, h, 0.7f, true).event[h] == Grip::Took && r.held() == mine;
        i.reach = i.tracked = false; ok &= poll(r, h, 0.4f).event[h] == Grip::None && r.held() == mine;   // away from the saddle, tracking lost: still held
        ok &= poll(r, h, 0.2f).event[h] == Grip::LetGo && !r.held();
        i.reach = true; ok &= poll(r, h, 1.0f, true).event[h] == Grip::None;           // an untracked hand takes nothing
        i.tracked = true; ok &= poll(r, h, 1.0f).event[h] == Grip::None;               // and that press does not count later
        i.reach = false; poll(r, h, 0.0f); ok &= poll(r, h, 1.0f, true).event[h] == Grip::None && !poll(r, h, 1.0f).ownsGrip;   // away from the saddle: the grip is the charge's
        i.reach = true; ok &= poll(r, h, 1.0f).event[h] == Grip::None;                 // carried to the reins: still not a take
        i.itemReach = true; ok &= poll(r, h, 1.0f, true).event[h] == Grip::None; i.itemReach = false;
        i.allowed = false; ok &= poll(r, h, 1.0f, true).event[h] == Grip::None; i.allowed = true;
        i.otherOwner = true; ok &= poll(r, h, 1.0f, true).event[h] == Grip::None; i.otherOwner = false;
        ok &= poll(r, h, 1.0f, true).event[h] == Grip::Took && poll(r, h, 1.0f).ownsGrip == (h == 0); i.otherOwner = true; ok &= poll(r, h, 1.0f).event[h] == Grip::Lost;
        i.otherOwner = false; ok &= poll(r, h, 1.0f).event[h] == Grip::None;           // another item had the hand: a new press is needed
        ok &= poll(r, h, 1.0f, true).event[h] == Grip::Took; r.drop(); ok &= poll(r, h, 1.0f).event[h] == Grip::None && !r.held();
        ok &= poll(r, h, 1.0f, true).event[h] == Grip::Took; in.mode = 2; ok &= poll(r, h, 1.0f).event[h] == Grip::None && r.held();   // the horse jumps
        in.mode = 3; ok &= poll(r, h, 1.0f).event[h] == Grip::None; in.mode = ModeRide; ok &= poll(r, h, 1.0f).event[h] == Grip::None && r.held();
        in.mode = ModeWalk; ok &= poll(r, h, 1.0f).event[h] == Grip::Lost && poll(r, h, 1.0f, true).event[h] == Grip::None; in.mode = ModeRide;
        ok &= poll(r, h, 1.0f, true).event[h] == Grip::Took && poll(r, h, NAN).event[h] == Grip::LetGo;
        // the squeeze that took the reins is used up until the grip opens, also after a dismount or a menu; a pause in the polls lets go of them
        ok &= !g.used && poll(r, h, 1.0f, true).event[h] == Grip::Took && g.used;
        in.mode = ModeWalk; ok &= poll(r, h, 1.0f).event[h] == Grip::Lost && g.used; poll(r, h, 0.5f); ok &= g.used; poll(r, h, 0.2f); ok &= !g.used;
        in.mode = ModeRide; ok &= poll(r, h, 1.0f, true).event[h] == Grip::Took; r.drop(); ok &= g.used; poll(r, h, 0.0f); ok &= !g.used;
        ok &= poll(r, h, 1.0f, true).event[h] == Grip::Took; t += 400; ok &= poll(r, h, 1.0f).event[h] == Grip::None && r.held();
        t += HeldFreshMs; ok &= poll(r, h, 1.0f).event[h] == Grip::None && !r.held() && g.used; }
    {   // both hands: either first, each lets go on its own, from hand to hand, and losing one hand to an item leaves the other
        for (int a = 0; a < 2; a++) for (int gone = 0; gone < 2; gone++) { fill(); Reins r; const int b = 1 - a; in.hand[0].reach = in.hand[1].reach = true;
            poll(r, a, 1.0f, true); ok &= r.held() == 1 << a; poll(r, b, 1.0f, true); ok &= r.held() == 3;
            ok &= poll(r, gone, 0.0f).event[gone] == Grip::LetGo && r.held() == 1 << (1 - gone);
            poll(r, gone, 1.0f, true); ok &= r.held() == 3; in.hand[gone].otherOwner = true; ok &= poll(r, gone, 1.0f).event[gone] == Grip::Lost && r.held() == 1 << (1 - gone);
            ok &= poll(r, 1 - gone, 0.0f).event[1 - gone] == Grip::LetGo && !r.held(); }
        fill(); Reins r; in.hand[0].reach = in.hand[1].reach = true; in.hand[0].press = in.hand[1].press = true; in.hand[0].squeeze = in.hand[1].squeeze = 1.0f;
        in.tick = t += 11; r.step(in); ok &= r.held() == 3; }                          // both on one poll
    // the gallop motion: a hand that rests at `from`, then pumps `cm` out and back `hz` times a second for `pumps` pumps along `way`, then rests again
    const int64_t frame = 11111111; const float head = 1.7f, right[3] = {1, 0, 0};
    struct Hand { float cm = 18, hz = 2; int pumps = 4; float way[3] = {0, -1, 0}, from[3] = {0, 1.2f, -0.3f};
        void at(int64_t ns, float p[3]) const { const float s = (float)ns * 1e-9f - 0.1f, end = (float)pumps / hz, out = s <= 0 || s >= end ? 0.0f : 0.005f * cm * (1.0f - std::cos(6.2831853f * hz * s)); for (int k = 0; k < 3; k++) p[k] = from[k] + way[k] * out; }
        int64_t ends() const { return (int64_t)((0.1f + (float)pumps / hz) * 1e9f); } };
    // the strokes that carried the rhythm on, and when it was first ready to start a charge (0 = never)
    struct Seen { int strokes = 0; int64_t ready = 0; };
    auto watch = [&](const Hand &h, int64_t step, int64_t phase = 0, int same = 1, float headAt = 1.7f) { Pump m; Seen n; float p[3];
        for (int64_t ns = phase; ns < h.ends() + 400000000; ns += step) { h.at(ns, p); for (int k = 0; k < same; k++) { n.strokes += m.step(p, 1 + ns, 7, headAt, right); if (!n.ready && m.ready()) n.ready = ns; } }
        return n; };
    for (int64_t step : {6944444, 8333333, 11111111, 13888889, 16666667}) for (int off = 0; off < 5; off++) for (float hz : {1.3f, 2.0f, 3.0f}) for (float cm : {18.0f, 30.0f}) for (int way = 0; way < 4; way++) {
        Hand h; h.hz = hz; h.cm = cm; const float ways[4][3] = {{0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, -0.6f, 0.8f}}; for (int k = 0; k < 3; k++) h.way[k] = ways[way][k];   // 144 - 60 Hz, whatever the phase; down, up, forward, back and down
        const Seen n = watch(h, step, off * step / 5); const int64_t pump = (int64_t)(1e9f / hz);
        ok &= n.strokes >= 6 && n.strokes <= 7 && n.ready > 100000000 + pump && n.ready <= 100000000 + 2 * pump + 60000000;   // not after one pump; with the second one at the latest
        h.pumps = 1; const Seen one = watch(h, step, off * step / 5); ok &= one.strokes <= 1 && !one.ready; }
    for (int same = 1; same <= 10; same++) { Hand h; const Seen a = watch(h, frame), b = watch(h, frame, 0, same), c = watch(h, 900000 / same); ok &= a.strokes == b.strokes && a.ready == b.ready && c.strokes >= 6 && c.strokes <= 7 && c.ready; }   // however often each pose is polled, and with polls well under 1 ms apart
    {   // a round motion, as a rider's hands go at a gallop
        Pump m; int n = 0; for (int i = 0; i < 200; i++) { const float w = 12.566f * (float)i * 0.0111111f, p[3] = {0, 1.1f + 0.09f * std::cos(w), -0.3f + 0.09f * std::sin(w)}; n += m.step(p, 1 + i * frame, 7, head, right); } ok &= n >= 6 && m.ready(); }
    {   // not a gallop: slow swings of a walking arm, small quick shakes, sideways, in front of the face, no head to compare with, a slow drift up and down
        Hand h; h.hz = 0.9f; h.cm = 40; h.way[1] = 0; h.way[2] = -1; ok &= !watch(h, frame).ready; h = Hand{}; h.cm = 7; h.hz = 5; h.pumps = 20; ok &= !watch(h, frame).ready && !watch(h, frame).strokes;
        h = Hand{}; h.way[0] = 1; h.way[1] = 0; ok &= !watch(h, frame).ready && watch(h, frame).strokes > 4; h = Hand{}; h.from[1] = 1.75f; ok &= !watch(h, frame).ready; h = Hand{}; ok &= !watch(h, frame, 0, 1, NAN).ready;
        h.hz = 0.3f; h.cm = 30; ok &= !watch(h, frame).ready;
        h.hz = 1.2f; h.cm = 13; h.pumps = 12; ok &= !watch(h, frame).ready && !watch(h, frame).strokes; }          // often enough, but unhurried
    {   // broken off: a recentre, a stall, a tracking jump or a bad number half way starts the count again
        for (int what = 0; what < 4; what++) { Hand h; h.pumps = 3; Pump m; bool early = false; float p[3]; const int cut = 75;   // after about a pump and a half
            for (int i = 0; i < 160; i++) { h.at(i * frame, p); if (i >= cut && what == 2) p[0] += 0.5f; const float bad[3] = {0, NAN, 0};
                m.step(i == cut && what == 3 ? bad : p, 1 + i * frame + (i >= cut && what == 1 ? 500000000 : 0), what == 0 && i >= cut ? 8u : 7u, head, right); if (i < cut + 45) early |= m.ready(); }
            ok &= !early; } }
    for (int holds = 1; holds < 4; holds++) for (int by = 1; by < 4; by++) {   // the request: held in one hand or both, pumped with the left, the right or both
        Reins r; fill(); in.gesture = true; in.side[0] = 1; int64_t ns = 1; uint64_t ms = 100000; const bool counts = (holds & by) != 0; const float s0 = holds & 1 ? 1.0f : 0.0f, s1 = holds & 2 ? 1.0f : 0.0f;
        auto run = [&](float y, float squeeze0, float squeeze1) { ns += frame; ms += 11; in.tick = ms; const float sq[2] = {squeeze0, squeeze1};
            for (int h = 0; h < 2; h++) { HandIn &i = in.hand[h]; i.press = sq[h] > 0.5f && i.squeeze <= 0.5f; i.squeeze = sq[h]; i.ns = ns; i.pos[1] = by & (1 << h) ? y : 1.2f; } return r.step(in); };
        auto still = [&]() { return run(1.2f, s0, s1); };
        // pumps at 2 a second; how often a charge started, and the polls it was asked for on
        struct Asked { int started = 0, on = 0, gaps = 0; bool now = false; };
        auto pumps = [&](int count, float q0, float q1) { Hand h; h.pumps = count; Asked a; float p[3]; for (int64_t at = 0; at < h.ends(); at += frame) { h.at(at, p); const Out o = run(p[1], q0, q1); a.started += o.started; a.on += o.charge; a.gaps += a.now && !o.charge; a.now = o.charge; } return a; };
        auto take = [&]() { in.hand[0].reach = in.hand[1].reach = true; run(1.2f, 0, 0); run(1.2f, s0, s1); in.hand[0].reach = in.hand[1].reach = false; return r.held() == holds; };
        ok &= !pumps(4, 0, 0).on;                                                       // nobody holds them
        ok &= take(); for (int i = 0; i < 100; i++) ok &= !still().charge;              // holding them, however long: no charge
        ok &= !pumps(1, s0, s1).on; for (int i = 0; i < 100; i++) ok &= !still().charge;   // one pump: none
        Asked a = pumps(12, s0, s1); ok &= a.started == (counts ? 1 : 0) && !a.gaps && a.now == counts && (a.on > 400) == counts;   // six seconds: one start, held without a gap
        int left = 0; for (int i = 0; i < 120; i++) left += still().charge; ok &= counts ? left > 55 && left < 85 : !left; ok &= !still().charge && r.held() == holds;   // stopped: over within a second
        if (!counts) continue;
        auto start = [&]() { for (int i = 0; i < 100; i++) still(); return pumps(3, s0, s1).now; };
        ok &= start() && !run(1.2f, 0, 0).charge && !still().charge && !r.held();       // all let go: over at once, and it does not resume
        ok &= take() && start(); in.mode = 2; ok &= !still().charge && r.held() == holds; in.mode = ModeRide; ok &= !still().charge;
        ok &= start(); in.bowReach = true; ok &= !still().charge; in.bowReach = false; ok &= !still().charge;
        ok &= start(); in.hand[0].tracked = in.hand[1].tracked = false; ok &= !still().charge && r.held() == holds; in.hand[0].tracked = in.hand[1].tracked = true; ok &= !still().charge;
        ok &= start(); r.drop(); ok &= !still().charge && !r.held();
        in.gesture = false; ok &= take() && !start();                                   // the gesture off
        run(1.2f, 0, 0); ok &= !still().ownsGrip || (holds & 1); r.drop(); ok &= !still().ownsGrip; in.gesture = true; ok &= still().ownsGrip; in.seen = false; ok &= !still().ownsGrip; }
    return ok; }
}
