#pragma once
#include <cmath>
#include <cstdint>
// 0.22.234 (owner, 15 Nov: "make sure grappling, climbing (as I described it earlier) and going in and out of crawlspaces works properly in VR"; his flat
// capture of that day, Jin's controller modes around his marks):
//   wall climb      1 -> 2 (jump) -> 3 -> 4, Jin's facing snaps to the wall at the grab and stays (yaw -12.8 for the whole hang); 4 -> 2 -> 3 -> 1 off it
//   short climb up  4 -> 20 (1.2 s straight up, facing fixed) -> 2
//   grapple         2 -> 18 (the swing, facing fixed within 0.3 s), then 12 (on the rope) -> 2 -> 3 -> 1
//   crawlspace      1 -> 7 for 1.3 - 1.4 s going in AND coming out (facing fixed), 1 inside
// Mode 4 is also the beam / log / rope walk (0.19.21), where the body must keep facing the headset - a climb is mode 4 with a hand above the head.
// While one of these runs the game owns Jin's body and arms. Normally the view
// turns once onto his settled facing. A verified airborne wall entry follows
// his changing heading during the jump and through the settling wall grab.
namespace traversal {
enum Kind { None = 0, Climb = 1, Grapple = 2, Crawl = 3, Ladder = 4 };
inline const char *name(Kind k) { return k == Climb ? "climb" : k == Grapple ? "grapple" : k == Crawl ? "crawlspace" : k == Ladder ? "ladder" : "none"; }
inline Kind classify(int mode, bool handAboveHead, Kind before) {
    if (mode == 18 || mode == 12) return Grapple;
    if (mode == 7) return Crawl;
    if (mode == 20) return Climb;
    if (mode == 4) return (handAboveHead || before == Climb) ? Climb : None;
    return None; }
inline float wrap180(float a) { if (!std::isfinite(a)) return 0.0f; a = std::fmod(a, 360.0f); if (a > 180.0f) a -= 360.0f; if (a < -180.0f) a += 360.0f; return a; }
struct State {
    float ladderSecPer180 = 0.25f, ladderSettle = 0.05f;   /* 23 Nov ladder_turn_ms_per_180 (250) */
    Kind kind = None; bool pending = false, turning = false; float settle = 0, lastYaw = 0, remaining = 0, elapsed = 0, lastK = 0, duration = 0.65f, turned = 0; uint64_t since = 0; uint32_t entries = 0, turns = 0;
    uintptr_t ledgeOwner = 0;
    uint64_t ledgeAt = 0, lastLive = 0;
    bool approaching = false, ledgeLive = false, settlingWall = false, ledgeTurn = false, haveHead = false;
    float entryHead = 0;

    // Only a fresh, live launch on this hero can begin an approach. Its action
    // can stop before mode 2 -> 3 -> 4. Bridge the brief landing tail without
    // accepting new yaw from another animation or rearming at the wall.
    bool ledgeEntry(uint64_t now, int mode, uint64_t launch, uintptr_t actor) {
        if (!actor || (mode != 2 && mode != 3)) return false;
        if (mode == 2 && launch && launch != ledgeAt && now >= launch && now - launch <= 250) {
            if (actor != ledgeOwner) approaching = false;
            ledgeAt = launch;
            ledgeOwner = actor;
            lastLive = now;
        }
        if (actor != ledgeOwner || now < lastLive || now - ledgeAt > 2000) return false;
        ledgeLive = mode == 2 && launch == ledgeAt;
        if (ledgeLive) lastLive = now;
        return now - lastLive <= 600;
    }
    void begin(float d, bool climbing) {
        remaining = d;
        duration = climbing ? std::fmax(0.12f, std::fabs(d) * ladderSecPer180 / 180.0f)
                            : std::fmax(0.65f, std::fabs(d) * 1.5f / 120.0f);
        elapsed = 0; lastK = 0; turning = true; turns++;
    }
    // one game tick. Returns the degrees to add to the view's turn this tick (0 = nothing).
    float step(uint64_t now, Kind k, float jinYawDeg, bool headOk, float headYawDeg, float dt, float faceDeg, bool scouting=false, bool ledge=false) {
        if (!(dt > 0.0f) || !std::isfinite(dt)) dt = 0.0f; if (dt > 0.05f) dt = 0.05f;
        const bool wasApproaching = approaching;
        approaching = ledge && k == Climb;
        if (!approaching) ledgeOwner = 0;
        if (k != kind || (approaching && !wasApproaching)) {
            kind = k; turning = false; pending = k != None; settle = 0; lastYaw = jinYawDeg;
            since = now; turned = 0; ledgeTurn = false; settlingWall = false; haveHead = false;
            if (k != None) entries++;
        }
        // Mode 7 can reveal its investigation marker after the first frame.
        // Cancel even an in-progress crawl turn while retaining the native pose.
        if (kind == None || (kind == Crawl && scouting)) { pending = false; turning = false; return 0.0f; }
        if (kind == Climb && wasApproaching && !approaching) {
            // The first mode-4 sample can still face away from the wall. Count
            // stable intervals from contact, never from the airborne launch.
            settlingWall = true; settle = 0; since = now;
        }
        if (approaching || settlingWall) {
            // Freeze just the entry head reference. Subsequent HMD movement
            // and already-applied camera increments must never feed back.
            if (!headOk || !std::isfinite(headYawDeg) || !std::isfinite(jinYawDeg)) {
                if (turning || !approaching) pending = turning = settlingWall = false;
                return 0.0f;
            }
            if (approaching && !ledgeLive) return 0.0f;
            if (!haveHead) { entryHead = headYawDeg; haveHead = true; }
            const float nativeDelta = wrap180(jinYawDeg - lastYaw);
            lastYaw = jinYawDeg;
            if (settlingWall && !wasApproaching) {
                if (dt > 0.f) settle = std::fabs(nativeDelta) < 40.f * dt ? settle + dt : 0.f;
                if (settle >= ladderSettle || now - since >= 250) settlingWall = false;
            }
            if (pending) {
                const float d = wrap180(jinYawDeg - entryHead);
                if (std::fabs(d) >= faceDeg && d != 0.0f) {
                    pending = false; ledgeTurn = true; begin(d, true);
                } else {
                    // Jin can start aligned and turn late in the jump or grab.
                    pending = approaching || settlingWall;
                    return 0.0f;
                }
            } else if (turning) {
                remaining += nativeDelta;
            }
        }
        if (pending) {
            const float rate = dt > 0.0f ? std::fabs(wrap180(jinYawDeg - lastYaw)) / dt : 0.0f; lastYaw = jinYawDeg;
            settle = rate < 40.0f ? settle + dt : 0.0f;
            // Wall grabs and mantles use the ladder's entry timing in either direction.
            // Keep the kinds distinct so ladder movement input stays native.
            const bool climbing = kind == Ladder || kind == Climb;
            if (climbing ? (settle >= ladderSettle || now - since >= 250) : (settle >= 0.12f || now - since >= 600)) { pending = false;
                const float d = headOk ? wrap180(jinYawDeg - headYawDeg) : 0.0f;
                if (headOk && std::fabs(d) >= faceDeg) begin(d, climbing);
            }
        }
        if (!turning) return 0.0f;
        elapsed = std::fmin(duration, elapsed + dt); const float t = elapsed / duration, s = t * t * (3.0f - 2.0f * t);
        if (ledgeTurn) {
            // Follow the native turn after the initial ease. A late heading
            // snap must still obey the configured half-turn's peak velocity.
            const float limit = dt * 270.0f / std::fmax(0.12f, ladderSecPer180);
            const float debt = remaining * s - turned;
            const float delta = std::fmax(-limit, std::fmin(limit, debt));
            turned += delta;
            if (!approaching && !settlingWall && t >= 1.0f && std::fabs(debt) <= limit) turning = false;
            return delta;
        }
        const float delta = remaining * (s - lastK); lastK = s; if (t >= 1.0f) turning = false; turned += delta; return delta; }
};
inline bool selfTest() {
    bool ok = true;
    ok &= classify(1, true, None) == None && classify(2, true, None) == None && classify(3, false, None) == None;
    ok &= classify(4, false, None) == None && classify(4, true, None) == Climb && classify(4, false, Climb) == Climb;   // a beam walk is no climb; a climb stays one when the hands come down
    ok &= classify(20, false, None) == Climb && classify(18, false, None) == Grapple && classify(12, false, Grapple) == Grapple && classify(7, false, None) == Crawl;
    {   // Ledge jump initially aligned, Jin turns in midair, then reaches the wall.
        State s;
        for (int i=0; i<100; ++i) {
            const uint64_t now = 1000 + i*10;
            const int mode = i < 80 ? 2 : 4;
            const bool ledge = s.ledgeEntry(now, mode, i < 70 ? 1000 : 0, 1);
            const float d = s.step(now, ledge ? Climb : classify(mode, false, s.kind),
                i < 30 ? 0.f : 172.f, true, s.turned, .01f, 20.f, false, ledge);
            if (i == 30) ok &= d > 0.f;
            if (i == 65) ok &= std::fabs(s.turned - 172.f) < .001f;
        }
        ok &= s.entries == 1 && s.turns == 1 && !s.turning;
    }
    {   // a climb: Jin's facing still turning at the grab, then fixed; the head 70 deg off -> one eased turn of 70 deg, monotonic, then nothing more
        State s; uint64_t t = 1000; float sum = 0, last = 0; bool mono = true; float yaw = 40.0f;
        for (int i = 0; i < 200; i++) { t += 11; if (i < 5) yaw -= 10.0f; const float d = s.step(t, Climb, yaw, true, -80.0f, 0.011f, 20.0f); if (d < -1e-4f) mono = false; sum += d; last = d; }
        ok &= mono && std::fabs(sum - 70.0f) < 0.05f && last == 0.0f && s.turns == 1 && !s.turning && !s.pending;
        for (int i = 0; i < 50; i++) { t += 11; ok &= s.step(t, Climb, yaw, true, 60.0f, 0.011f, 20.0f) == 0.0f; }   // your head looks elsewhere later: never re-aimed
        ok &= s.step(t + 11, None, yaw, true, 60.0f, 0.011f, 20.0f) == 0.0f && s.kind == None; }
    {   // the head within the limit: no turn; the short way across +/-180; leaving mid-turn cancels it; no head yaw: no turn
        State a; uint64_t t = 0; float sum = 0; for (int i = 0; i < 100; i++) { t += 11; sum += a.step(t, Crawl, 10.0f, true, 25.0f, 0.011f, 20.0f); } ok &= sum == 0.0f && a.turns == 0;
        State b; t = 0; sum = 0; for (int i = 0; i < 300; i++) { t += 11; sum += b.step(t, Grapple, 170.0f, true, -170.0f, 0.011f, 20.0f); } ok &= std::fabs(sum + 20.0f) < 0.05f;
        State c; t = 0; sum = 0; for (int i = 0; i < 10; i++) { t += 11; sum += c.step(t, Climb, 90.0f, true, 0.0f, 0.011f, 20.0f); }
        ok &= c.turning && std::fabs(c.duration - 0.125f) < 0.0001f;
        const float part = sum; for (int i = 0; i < 100; i++) { t += 11; sum += c.step(t, None, 90.0f, true, 0.0f, 0.011f, 20.0f); }
        ok &= part > 0.5f && part < 89.0f && sum == part;
        State d; t = 0; sum = 0; for (int i = 0; i < 100; i++) { t += 11; sum += d.step(t, Climb, 90.0f, false, 0.0f, 0.011f, 20.0f); } ok &= sum == 0.0f; }
    {
        State s;
        for(int i=0;i<20;++i)s.step(1000+11*i,Crawl,80.f,true,5.f,.011f,20.f);
        ok &= s.turning && s.turned>0;
        const float first=s.turned;
        for(int i=20;i<200;++i)ok &= s.step(1000+11*i,Crawl,80.f,true,5.f,.011f,20.f,true)==0;
        ok &= s.kind==Crawl && !s.pending && !s.turning && first==s.turned;
        s.step(3200,None,0,true,0,.011f,20.f);
        for(int i=0;i<200;++i)s.step(3211+11*i,Crawl,80.f,true,5.f,.011f,20.f);
        ok &= std::fabs(s.turned-75.f)<.001f;
    }
    return ok; }
}
