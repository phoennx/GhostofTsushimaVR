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
// While one of these runs the game owns Jin's body and arms (no body follow, no VR arms), and once at its start - when Jin's facing has settled - the
// view is turned by the shortest way onto Jin's facing (the wall, the swing, the hole) if your head looks more than faceDeg away from it. Your head
// stays free afterwards; nothing is re-aimed; leaving the mode cancels a turn under way.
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
    // one game tick. Returns the degrees to add to the view's turn this tick (0 = nothing).
    float step(uint64_t now, Kind k, float jinYawDeg, bool headOk, float headYawDeg, float dt, float faceDeg, bool scouting=false) {
        if (!(dt > 0.0f) || !std::isfinite(dt)) dt = 0.0f; if (dt > 0.05f) dt = 0.05f;
        if (k != kind) { kind = k; turning = false; pending = k != None; settle = 0; lastYaw = jinYawDeg; since = now; turned = 0; if (k != None) entries++; }
        // Mode 7 can reveal its investigation marker after the first frame.
        // Cancel even an in-progress crawl turn while retaining the native pose.
        if (kind == None || (kind == Crawl && scouting)) { pending = false; turning = false; return 0.0f; }
        if (pending) {
            const float rate = dt > 0.0f ? std::fabs(wrap180(jinYawDeg - lastYaw)) / dt : 0.0f; lastYaw = jinYawDeg;
            settle = rate < 40.0f ? settle + dt : 0.0f;
            // 23 Nov (owner: "Turning for ladders still takes too long"; his run: 178 deg began 0.2 s after the grab and ran 0.74 s - of a 1.5 s climb):
            // on a ladder the turn begins once Jin's facing has been still for 0.05 s (0.25 s after the grab at the latest) and runs 0.25 s per 180 deg
            // (0.12 s at least). Climbing, grappling and crawlspaces as before.
            if (kind == Ladder ? (settle >= ladderSettle || now - since >= 250) : (settle >= 0.12f || now - since >= 600)) { pending = false;
                const float d = headOk ? wrap180(jinYawDeg - headYawDeg) : 0.0f;
                // Ladders need a prompt single entry turn (the old 163-degree
                // entry took 2.03 s). Retain the eased curve and settling check;
                // climbing, grappling and crawlspace timing remain unchanged.
                if (headOk && std::fabs(d) >= faceDeg) { remaining = d; duration = kind == Ladder ? std::fmax(0.12f, std::fabs(d) * ladderSecPer180 / 180.0f) : std::fmax(0.65f, std::fabs(d) * 1.5f / 120.0f); elapsed = 0; lastK = 0; turning = true; turns++; } } }
        if (!turning) return 0.0f;
        elapsed = std::fmin(duration, elapsed + dt); const float t = elapsed / duration, s = t * t * (3.0f - 2.0f * t);
        const float delta = remaining * (s - lastK); lastK = s; if (t >= 1.0f) turning = false; turned += delta; return delta; }
};
inline bool selfTest() {
    bool ok = true;
    ok &= classify(1, true, None) == None && classify(2, true, None) == None && classify(3, false, None) == None;
    ok &= classify(4, false, None) == None && classify(4, true, None) == Climb && classify(4, false, Climb) == Climb;   // a beam walk is no climb; a climb stays one when the hands come down
    ok &= classify(20, false, None) == Climb && classify(18, false, None) == Grapple && classify(12, false, Grapple) == Grapple && classify(7, false, None) == Crawl;
    {   // a climb: Jin's facing still turning at the grab, then fixed; the head 70 deg off -> one eased turn of 70 deg, monotonic, then nothing more
        State s; uint64_t t = 1000; float sum = 0, last = 0; bool mono = true; float yaw = 40.0f;
        for (int i = 0; i < 200; i++) { t += 11; if (i < 5) yaw -= 10.0f; const float d = s.step(t, Climb, yaw, true, -80.0f, 0.011f, 20.0f); if (d < -1e-4f) mono = false; sum += d; last = d; }
        ok &= mono && std::fabs(sum - 70.0f) < 0.05f && last == 0.0f && s.turns == 1 && !s.turning && !s.pending;
        for (int i = 0; i < 50; i++) { t += 11; ok &= s.step(t, Climb, yaw, true, 60.0f, 0.011f, 20.0f) == 0.0f; }   // your head looks elsewhere later: never re-aimed
        ok &= s.step(t + 11, None, yaw, true, 60.0f, 0.011f, 20.0f) == 0.0f && s.kind == None; }
    {   // the head within the limit: no turn; the short way across +/-180; leaving mid-turn cancels it; no head yaw: no turn
        State a; uint64_t t = 0; float sum = 0; for (int i = 0; i < 100; i++) { t += 11; sum += a.step(t, Crawl, 10.0f, true, 25.0f, 0.011f, 20.0f); } ok &= sum == 0.0f && a.turns == 0;
        State b; t = 0; sum = 0; for (int i = 0; i < 300; i++) { t += 11; sum += b.step(t, Grapple, 170.0f, true, -170.0f, 0.011f, 20.0f); } ok &= std::fabs(sum + 20.0f) < 0.05f;
        State c; t = 0; sum = 0; for (int i = 0; i < 30; i++) { t += 11; sum += c.step(t, Climb, 90.0f, true, 0.0f, 0.011f, 20.0f); } const float part = sum; for (int i = 0; i < 100; i++) { t += 11; sum += c.step(t, None, 90.0f, true, 0.0f, 0.011f, 20.0f); }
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
