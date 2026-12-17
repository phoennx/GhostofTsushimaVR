// GoTVR 0.22.57 throwables in VR (docs/THROWABLES_IMPLEMENTATION_BRIEF.md): a kunai from the right hip, the selected gadget from behind your
// lower back (owner, 2026-10-28: "for the smoke bomb / throwable, have the grab area be the back / behind the player, not to the left side
// where the sword is"); opening the hand throws it - or, without a swing, just drops it. 0.22.58 (owner: "make it so both hands can grab kunai /
// any throwable"): EITHER hand takes from EITHER place, when that hand is free (not holding the katana, the sheath or the hilt with the other) -
// so the left hand throws kunai while the right holds the katana. A hand inside both places takes from the nearer.
// Pure decision core, no game access (playbook HAND-004, the bow's architecture), self-tested. Units: metres, seconds. Positions in the
// headset's LOCAL (room) space: x right, y up, -z forward (OpenXR).
//  - holsters (sword.h's rules, HAND-013): a point on the BODY frame (your torso's facing, level - not the headset's), a radius, a hand;
//    the hover tick re-arms only once the hand has left by leaveMul x the radius; grip hysteresis gripOn / gripOff (the bow's)
//  - nothing in stock = no state, no rumble, no event (the bow's 0.22.27 rule); a count the game does not tell (-1) is left to the game
//  - release (Game Developer "Why throwing in VR sucks"; playbook ch02 / Quake VR UNLEASHED): on the analog grip EASING - releaseDrop
//    below its peak since the take - not on the boolean (that fires late, near full release); gripOff is the fallback
//  - velocity (0.22.80, docs/GHOST_WEAPONS_THROW_BRIEF.md §2): the fastest sample of the last peakWindowN up to the backdated release sample (the
//    sample where the easing began, i.e. the grip's last peak), the deadZoneN newest samples left out (the hand opening); a least-squares line
//    through the peak and its neighbours (time-weighted). Plus the lever arm: the held object's centre (objOff from the grip) swung by the
//    wrist (w over angWindowN samples), at most leverClamp of the hand's speed. Then x1.15 above 2.5 m/s (eased in; never below what you threw).
//    The throw starts from the hand AT the backdated sample, not where the follow-through carried it. Sample times are the poses' own (display)
//    times, never wall time
//  - a throw needs speed AND travel (INPUT-012's deadzone): under minMps, or under minTravelM of net travel over the last 0.1 s, it is a drop
//  - auto-aim ("a relatively okay throw goes to the intended enemy"): every enemy in range is scored by the angle off your throw, the
//    angle off where you look (Ancient Dungeon's assist: people look at what they throw at), distance and whether it is attacking; the
//    best one is accepted only inside BOTH cones, and the throw is turned toward it by at most maxAssistDeg (the game's homing does the
//    rest) - outside them it flies where you threw it, an honest miss (Budget Cuts)
#pragma once
#include "grab_zone.h"
#include <cstring>
#include <cmath>
#include <cstdint>
#include <initializer_list>
namespace thr {
enum Hand { LEFT = 0, RIGHT = 1 };
enum Kind { NONE = 0, KUNAI = 1, GADGET = 2 };
static const int QK_KUNAI = 100;   // 0.22.92 the kunai in the hip's quick list (gadget kinds are 1..5)
struct Cfg {
    float grabM = 0.22f, leaveMul = 1.75f, gripOn = 0.6f, gripOff = 0.35f;   // 0.22.60 (owner: "the kunai grab radius needs to be massively increased, I can never seem to grab it"): 0.12 -> 0.22, round the hip's upright line
    float releaseDrop = 0.25f;                   // release when the grip falls this fraction under its peak since the take
    float minMps = 1.5f, minTravelM = 0.15f;     // under either: a drop, not a throw
    float ringS = 0.150f; int regressN = 5;      // the hand's ring (s) and the regression's sample count
    float travelS = 0.100f;                      // the travel test's window (s)
    float assistConeDeg = 25.0f, gazeConeDeg = 45.0f, stickyConeDeg = 15.0f, maxAssistDeg = 20.0f, rangeM = 15.0f;
    float wThrow = 1.0f, wGaze = 0.5f, wDistPerM = 0.5f, attackBonusDeg = 5.0f;   // score in degrees (lower wins); distance counts wDistPerM deg per metre
    float hipSideM = 0.24f, hipDownM = 0.65f, hipBackM = 0.08f;   // the right hip: from the headset, along the body frame (0.22.60: 0.55 -> 0.65 down - a standing hip is 0.65-0.8 m under the eyes)
    // 0.22.139 (owner: "the kunai grab box is too far forward and not to the side of the body, so I keep grabbing that instead of the sword"): the
    // zone moved out to your right side and back (0.17 -> 0.24 m right, 0.05 -> 0.08 m behind), and never in front of your body (more than hipFwdMaxM
    // ahead of the headset) or toward the middle (less than hipInMinM right of it) - where the hilt is drawn (throw_hip_fwd_max_m / throw_hip_in_min_m)
    float hipFwdMaxM = 0.04f, hipInMinM = 0.10f;
    float hipSpanM = 0.25f;                      // 0.22.60 the hip zone is an upright capsule: hipDownM +- hipSpanM along the body's up, grabM round it (waist to thigh)
    float pouchBackM = 0.20f, pouchDownM = 0.55f, pouchGrabM = 0.15f;   // the gadget pouch: behind your lower back (owner)
    // 0.22.97 (owner, headset: "I couldn't seem to grab anything from my back"; the log: not one take - the zone was a 15 cm ball 20 cm behind and 55 cm
    // under the headset): the pouch is a box across the lower back - at least pouchBackMinM behind the headset, pouchDownM +- pouchHalfHM under it,
    // pouchHalfWM to either side (throw_pouch_box 1; 0 = the ball as before)
    // behind the back (more than pouchBackMinM behind the headset, past the hip zone's 5 cm) the pouch is taken rather than the hip
    int pouchBox = 1; float pouchBackMinM = 0.15f, pouchHalfHM = 0.25f, pouchHalfWM = 0.25f, pouchEdgeM = 0.03f;
    // 0.22.113 (owner: "we need haptic feedback when your hand is in the region for the back pouch"): entering the pouch with an empty hand, a firmer tick
    // (pouchEnterAmp for pouchEnterMs); kept there, a soft tick every pouchHoverS (0 = none) so you know you are still in it
    float pouchEnterAmp = 0.5f, pouchHoverAmp = 0.18f, pouchHoverS = 0.35f; int pouchEnterMs = 40;
    // 0.22.99 (owner, headset: "the back pouch is too big now, I keep grabbing it when trying to grab kunai"): the box starts 15 cm behind the headset
    // (was 10), 25 cm to either side (was 28), and on the hip's side of the back (more than pouchHipSideM right of the middle) the hip wins unless the hand
    // is deep behind you (pouchDeepM) - the pouch first only in the middle / on the left of the back or deep behind (throw_pouch_hip_side_m, throw_pouch_deep_m)
    float pouchHipSideM = 0.08f, pouchDeepM = 0.22f;
    float gravity = 9.81f, floorY = 0.0f;        // the gadget's landing point (room floor)
    // 0.22.80 the estimator (docs/GHOST_WEAPONS_THROW_BRIEF.md §2; research: Alyx "the frames before release, the ones around the peak", Meta ISDK
    // samplesDeadZone 2, TangentialVelocityInfluence, Valve's w over 11 samples, XRI / Valve throw scale)
    int peakWindowN = 10, deadZoneN = 2, angWindowN = 11;   // the peak is looked for in the last peakWindowN samples, the deadZoneN newest left out
    float leverClamp = 0.5f;                     // the lever arm's tangential speed (w x r) at most this fraction of the hand's
    float objOff[3] = {0.0f, 0.0f, -0.03f};      // the held object's centre from the grip pose (grip-local: -z = forward along the controller)
    float scaleAbove = 2.5f, scaleFull = 3.5f, scaleMax = 1.15f;   // the throw's speed x1 up to scaleAbove, eased in to scaleMax at scaleFull m/s
    float speedAssistMax = 1.25f, speedAssistLerp = 0.8f;   // a gadget at the enemy you meant: the speed raised (never lowered) toward the arc that reaches it
    // 0.22.80 the arc from the free hand (§3, the Contractors scheme)
    int arcMode = 1;                             // 0 off, 1 the free hand raised, 2 the free hand's trigger, 3 always (throw_arc_mode)
    // 0.22.101 (owner, headset 0.22.100: "lifting my free hand did not cause any aim line to appear"; the log: shown twice in a minute of trying): the
    // gesture was a hand within 15 cm of eye height, 35 deg of your forward and under 0.3 m/s between two samples (tracking noise alone breaks that).
    // Now: above the shoulder (30 cm under the eyes), within 60 deg, slower than 1 m/s (not a swing), kept 0.25 s after it ends
    float arcTiltDeg = 35.0f, arcRaiseM = 0.30f, arcConeDeg = 60.0f, arcStillMps = 1.0f, arcOnS = 0.120f, arcOffS = 0.250f;
    float arcGateDeg = 60.0f, snapM = 1.5f, arcSmoothHz = 10.0f, arcStepS = 0.025f, arcMaxS = 3.0f; int arcSnap = 1;
    grab_zone::Zone hipZone{},pouchZone{};
    int cycleMode = 1;                           // X / Y cycle the ghost weapons while one is held (throw_cycle_buttons: 1 xy, 0 off)
};
struct Enemy { float p[3]; bool attacking; int id; };   // p: where to aim (room), e.g. the chest
struct In {
    float head[3], headQ[4];                     // headset position, orientation (x y z w)
    float bodyFwd[3];                            // the torso's facing (room, level, unit); zero = the headset's
    float hand[2][3]; bool valid[2]; float grip[2];
    bool allowed;                                // gameplay, first person, not riding, not in a flat context
    bool handFree[2];                            // 0.22.58 this hand holds nothing else (right: the katana sheathed, not on its hilt; left: not on the sheath / the hilt)
    int kunai;                                   // kunai in stock (-1: the game does not tell - its own throw decides)
    int gadgetKind, gadgetCount;                 // the selected gadget (0 none) and its stock (-1 unknown)
    float t;                                     // the samples' display time (s)
    // 0.22.80
    float handQ[2][4];                           // the grip poses' orientation (x y z w; all zero = unknown: no lever arm, the arc not shown)
    float gadgetSpeed, gadgetGravity;            // the held gadget's launch speed (m/s) and gravity (m/s2) - the arc's and the landing's; 0 = the Cfg's
    bool btnX, btnY;                             // the left controller's X / Y (cycling while a gadget is held)
    float trig[2];                               // the triggers (arc mode 2)
    int gadgetList[8], gadgetN;                  // the ghost weapons you can throw now (unlocked, in stock), in cycling order; gadgetKind is one of them
    // 0.22.92 (owner: "for quick throwables ... grab them from the hip and cycle them using X and Y ... taken out of the cycle from the back pouch"): the hip
    // gives the quick selection - QK_KUNAI or a quick gadget's kind - cycled with X / Y while one from the hip is held. quickN 0 = off (the hip: the kunai only)
    int quickKind, quickCount;                   // the hip's selection (QK_KUNAI, a gadget kind, 0 none) and a gadget's stock (the kunai's is in.kunai)
    int quickList[4], quickN;                    // the quick throwables you can take now, in cycling order
    bool permitPress[2]={true,true};
    float quickSpeed;                            // a quick gadget's launch speed for the arc (0 = no arc)
};
struct Out {
    Kind took = NONE; int tookHand = -1;
    bool threw = false, dropped = false, cancelled = false; int hand = -1; Kind kind = NONE;
    float dir[3] = {0, 0, -1}, speed = 0, from[3] = {0, 0, 0}, rawDir[3] = {0, 0, -1};
    int targetId = -1; float assistDeg = 0; float landing[3] = {0, 0, 0};
    bool pulse[2] = {false, false}; float pulseAmp[2] = {0, 0}; int pulseMs[2] = {0, 0};
    const char *ev = nullptr;
    // 0.22.80
    float speedRaw = 0;                          // the estimator's speed before the scale / the assist
    bool usedArc = false;                        // thrown along the arc shown (its launch taken exactly)
    bool arcShown = false, arcSnapped = false; int arcHand = -1, arcTarget = -1, arcN = 0;
    float arcFrom[3] = {0, 0, 0}, arcDir[3] = {0, 0, -1}, arcSpeed = 0, arcEnd[3] = {0, 0, 0}, arcPts[24][3];
    int cycleTo = 0;                             // X / Y: the gadget to select now (0 none)
    int quickTo = 0;                             // 0.22.92 X / Y on a hip throwable: the quick selection now (the held kind switched with it; took / tookHand set, tookCycle)
    bool tookCycle = false;
};
static inline float len3(const float *a) { return sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); }
static inline float dist3(const float *a, const float *b) { const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; return len3(d); }
static inline float dot3(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static inline float angDeg(const float *a, const float *b) { const float la = len3(a), lb = len3(b); if (la < 1e-6f || lb < 1e-6f) return 180.0f; float c = dot3(a, b) / (la * lb); c = c > 1 ? 1 : c < -1 ? -1 : c; return acosf(c) * 57.2957795f; }
static inline void headFwd(const float q[4], float f[3]) { const float x = q[0], y = q[1], z = q[2], w = q[3]; f[0] = -(2 * (x * z + w * y)); f[1] = -(2 * (y * z - w * x)); f[2] = -(1 - 2 * (x * x + y * y)); }
// the body frame: the torso's facing when given, else the headset's, level
static inline void bodyBasis(const In &in, float right[3], float fwd[3]) {
    float f[3] = {in.bodyFwd[0], 0.0f, in.bodyFwd[2]}; float l = sqrtf(f[0] * f[0] + f[2] * f[2]);
    if (l < 1e-3f) { headFwd(in.headQ, f); f[1] = 0; l = sqrtf(f[0] * f[0] + f[2] * f[2]); if (l < 1e-4f) { f[0] = 0; f[2] = -1; l = 1; } }
    fwd[0] = f[0] / l; fwd[1] = 0; fwd[2] = f[2] / l; right[0] = -fwd[2]; right[1] = 0; right[2] = fwd[0]; }
static inline void hipPoint(const In &in, const Cfg &c, float o[3]) {
    float r[3], f[3]; bodyBasis(in,r,f);
    if (c.hipZone.enabled()) { c.hipZone.centerM(in.head,f,o); return; }
    for (int k = 0; k < 3; k++) o[k] = in.head[k] + r[k] * c.hipSideM - f[k] * c.hipBackM;
    o[1] -= c.hipDownM;
}
// 0.22.60 how far p is from the hip zone: from the upright segment hipDownM +- hipSpanM under the headset through the hip point (0 = on it)
static inline float hipDist(const In &in, const Cfg &c, const float *p, const float hip[3]) {
    if(c.hipZone.enabled())return dist3(p,hip);
    const float top = hip[1] + c.hipSpanM, bot = hip[1] - c.hipSpanM; const float y = p[1] > top ? top : p[1] < bot ? bot : p[1];
    { float r[3], f[3]; bodyBasis(in, r, f); const float q[3] = {p[0] - in.head[0], 0.0f, p[2] - in.head[2]};
      if (q[0] * f[0] + q[2] * f[2] > c.hipFwdMaxM || q[0] * r[0] + q[2] * r[2] < c.hipInMinM) return 1.0f; }   // 0.22.139 in front of the body / toward the middle: never the hip (1 m = out of the zone)
    const float d[3] = {p[0] - hip[0], p[1] - y, p[2] - hip[2]}; return len3(d); }
static inline void pouchPoint(const In &in, const Cfg &c, float o[3]) {
    float r[3], f[3]; bodyBasis(in,r,f);
    if (c.pouchZone.enabled()) { c.pouchZone.centerM(in.head,f,o); return; }
    for (int k = 0; k < 3; k++) o[k] = in.head[k] - f[k] * c.pouchBackM;
    o[1] -= c.pouchDownM;
}
// 0.22.97 how far p is from the pouch box (0 = inside): behind the headset at least pouchBackMinM (up to 0.6 m), pouchDownM +- pouchHalfHM under it,
// within pouchHalfWM to either side, in the body frame
static inline float pouchBoxDist(const In &in, const Cfg &c, const float *p) {
    float r[3], f[3]; bodyBasis(in, r, f); const float d[3] = {p[0] - in.head[0], p[1] - in.head[1], p[2] - in.head[2]};
    const float back = -(d[0] * f[0] + d[2] * f[2]), side = d[0] * r[0] + d[2] * r[2], down = -d[1];
    auto out = [](float v, float lo, float hi) { return v < lo ? lo - v : v > hi ? v - hi : 0.0f; };
    const float a = out(back, c.pouchBackMinM, 0.6f), b = out(down, c.pouchDownM - c.pouchHalfHM, c.pouchDownM + c.pouchHalfHM), e = out(side, -c.pouchHalfWM, c.pouchHalfWM);
    return sqrtf(a * a + b * b + e * e); }
// 0.22.99 a hand in the pouch box on the hip's side of the back, not deep behind you: the hip (its kunai / quick gadget) is taken there when the hand is in its zone too
static inline bool pouchYieldsToHip(const In &in, const Cfg &c, const float *p) {
    float r[3], f[3]; bodyBasis(in, r, f); const float d[3] = {p[0] - in.head[0], p[1] - in.head[1], p[2] - in.head[2]};
    const float back = -(d[0] * f[0] + d[2] * f[2]), side = d[0] * r[0] + d[2] * r[2]; return side > c.pouchHipSideM && back < c.pouchDeepM; }
// the release velocity: a least-squares line through n samples ending at index `end` (ring order oldest .. newest); false when degenerate
struct Smp { float t, p[3], g, q[4]; };
static inline bool regress(const Smp *s, int n, float v[3]) {
    if (n < 3) return false; double mt = 0; for (int i = 0; i < n; i++) mt += s[i].t; mt /= n; double stt = 0; for (int i = 0; i < n; i++) stt += (s[i].t - mt) * (s[i].t - mt);
    if (stt < 1e-8) return false;   // all at one time: no line
    for (int k = 0; k < 3; k++) { double mp = 0; for (int i = 0; i < n; i++) mp += s[i].p[k]; mp /= n; double stp = 0; for (int i = 0; i < n; i++) stp += (s[i].t - mt) * (s[i].p[k] - mp); v[k] = (float)(stp / stt); }
    return true; }
static inline bool peakStep(const Smp *s, int n, float v[3]) {   // the fastest single step (the windowed peak)
    float best = -1; for (int i = 1; i < n; i++) { const float dt = s[i].t - s[i - 1].t; if (dt <= 1e-5f) continue; float d[3]; for (int k = 0; k < 3; k++) d[k] = (s[i].p[k] - s[i - 1].p[k]) / dt;
        const float l = len3(d); if (l > best) { best = l; for (int k = 0; k < 3; k++) v[k] = d[k]; } }
    return best >= 0; }
// the enemy the throw meant: inside both cones, the lowest score; -1 none
static inline int pickEnemy(const Cfg &c, const float *from, const float *throwDir, const float *gaze, const Enemy *e, int n, float cone, float &offDeg) {
    int best = -1; float bs = 1e30f; offDeg = 0;
    for (int i = 0; i < n; i++) { float to[3] = {e[i].p[0] - from[0], e[i].p[1] - from[1], e[i].p[2] - from[2]}; const float d = len3(to); if (d < 0.3f || d > c.rangeM) continue;
        const float aT = angDeg(throwDir, to), aG = angDeg(gaze, to); if (aT > cone || aG > c.gazeConeDeg) continue;
        const float sc = c.wThrow * aT + c.wGaze * aG + c.wDistPerM * d - (e[i].attacking ? c.attackBonusDeg : 0.0f);
        if (sc < bs) { bs = sc; best = i; offDeg = aT; } }
    return best; }
// v turned toward t by at most maxDeg (both unit; out unit)
static inline void turnToward(const float *v, const float *t, float maxDeg, float *o) {
    const float a = angDeg(v, t); if (a <= maxDeg || a < 1e-3f) { const float l = len3(t); for (int k = 0; k < 3; k++) o[k] = t[k] / l; return; }
    const float f = maxDeg / a, th = a * 0.01745329f, s = sinf(th);   // slerp by f
    const float wa = sinf((1 - f) * th) / s, wb = sinf(f * th) / s; const float lv = len3(v), lt = len3(t);
    for (int k = 0; k < 3; k++) o[k] = wa * v[k] / lv + wb * t[k] / lt; const float l = len3(o); for (int k = 0; k < 3; k++) o[k] /= l; }
// The host uses LOCAL space. Its origin can be at the eyes, at the floor,
// or elsewhere after a recenter. Use the mapped actor root in *that* space.
// Until the first held-item tick, use a head-relative estimate rather than
// treating y=0 as ground. Reject a previous room's sample and stale poses.
struct RoomFloor {
    float y{};
    uint32_t origin{};
    uint64_t at{};
    bool usable(float headY, uint32_t room, uint64_t now) const {
        const float height=headY-y;
        return at && now>=at && now-at<500 && origin==room &&
               height>.15f && height<4.5f;
    }
    float resolve(float headY, uint32_t room, uint64_t now) const {
        return usable(headY,room,now) ? y : headY-1.69f;
    }
};
// where a lob from p at velocity v (m/s) meets the floor (room y = floorY); a drop (v ~ 0) lands below the hand
static inline void landingG(const Cfg &c, float gIn, const float *p, const float *v, float *o) {
    const float h = p[1] - c.floorY; const float g = gIn > 0.1f ? gIn : c.gravity > 0.1f ? c.gravity : 9.81f; const float vy = v[1];
    float tt = (vy + sqrtf(vy * vy + 2 * g * (h > 0 ? h : 0))) / g; if (!(tt >= 0)) tt = 0;
    o[0] = p[0] + v[0] * tt; o[1] = c.floorY; o[2] = p[2] + v[2] * tt; }
static inline void landing(const Cfg &c, const float *p, const float *v, float *o) { landingG(c, 0.0f, p, v, o); }
// Manual pouch releases only. The last part of a forward toss often dips
// a few degrees as the fingers open. Give a near-level release a small
// lift, tapering it away for an intentional downward drop or a high lob.
// Keep speed and horizontal bearing, including vertical/short tosses.
static inline void pouchLift(float *dir) {
    const float up=dir[1];
    if (!(up>-.42f && up<.60f)) return;
    float w=up<-.10f ? (up+.42f)/.32f : up>0.f ? 1.f-up/.60f : 1.f;
    w=w*w*(3.f-2.f*w);
    const float a=.255f*w; // at most 14.6 degrees
    const float side=hypotf(dir[0],dir[2]);
    if (!(side>1e-5f)) return;
    const float cs=cosf(a),sn=sinf(a);
    const float ratio=cs-sn*up/side;
    dir[0]*=ratio; dir[1]=up*cs+side*sn; dir[2]*=ratio;
}

// Solve in world coordinates at the verified hand (Z up). The game's
// point solver uses straight-line distance / speed as flight time unless
// given an explicit time. Recovering that time from the landing alone
// loses the high arc, and the template speed makes short throws dive.
struct PouchFlight {
    float point[3]{}, seconds{};
};
static inline bool pouchFlight(const float *hand,float groundZ,const float *dir,
                               float speed,float gravityZ,PouchFlight &flight) {
    const float h=hand[2]-groundZ,g=-gravityZ;
    if (!(h>0 && speed>0 && g>0) || !std::isfinite(h+speed+g)) return false;
    const float n=len3(dir);
    if (!(n>.99f && n<1.01f)) return false;
    const float along=speed/n,up=dir[2]*along;
    const float root=sqrtf(up*up+2.f*g*h);
    // Conjugate form avoids cancellation for a low downward release.
    const float t=up>=0.f ? (up+root)/g : 2.f*h/(root-up);
    if (!(t>.001f && t<30.f)) return false;
    PouchFlight next{{hand[0]+dir[0]*along*t,hand[1]+dir[1]*along*t,groundZ},t};
    if (!std::isfinite(next.point[0]+next.point[1]+next.point[2])) return false;
    flight=next;
    return true;
}

// ---- 0.22.80 the estimator's parts, the arc, cycling (pure)
static inline bool qOk(const float *q) { const float l = q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]; return l > 0.5f && l < 1.5f; }
static inline void qRotV(const float *q, const float *v, float *o) { const float x = q[0], y = q[1], z = q[2], w = q[3]; const float t[3] = {2 * (y * v[2] - z * v[1]), 2 * (z * v[0] - x * v[2]), 2 * (x * v[1] - y * v[0])};
    o[0] = v[0] + w * t[0] + (y * t[2] - z * t[1]); o[1] = v[1] + w * t[1] + (z * t[0] - x * t[2]); o[2] = v[2] + w * t[2] + (x * t[1] - y * t[0]); }
// the angular velocity (rad/s, world) taking orientation a (at ta) to b (at tb): the rotation b * a^-1 as axis x angle over the time
static inline bool angVel(const float *a, float ta, const float *b, float tb, float *w) {
    const float dt = tb - ta; if (!(dt > 1e-4f) || !qOk(a) || !qOk(b)) return false;
    const float ia[4] = {-a[0], -a[1], -a[2], a[3]}; float d[4];   // d = b * conj(a)
    d[0] = b[3] * ia[0] + b[0] * ia[3] + b[1] * ia[2] - b[2] * ia[1]; d[1] = b[3] * ia[1] - b[0] * ia[2] + b[1] * ia[3] + b[2] * ia[0];
    d[2] = b[3] * ia[2] + b[0] * ia[1] - b[1] * ia[0] + b[2] * ia[3]; d[3] = b[3] * ia[3] - b[0] * ia[0] - b[1] * ia[1] - b[2] * ia[2];
    if (d[3] < 0) for (auto &x : d) x = -x;   // the short way round
    const float s = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); const float ang = 2.0f * atan2f(s, d[3]);
    if (s < 1e-7f) { w[0] = w[1] = w[2] = 0; return true; } for (int k = 0; k < 3; k++) w[k] = d[k] / s * ang / dt; return true; }
// the speed scale: x1 up to scaleAbove, eased in (smoothstep) to scaleMax at scaleFull - never below the measured speed
static inline float speedScale(const Cfg &c, float sp) {
    if (!(sp > c.scaleAbove) || c.scaleMax <= 1.0f) return 1.0f; const float span = c.scaleFull - c.scaleAbove; float u = span > 1e-4f ? (sp - c.scaleAbove) / span : 1.0f; u = u > 1 ? 1 : u;
    return 1.0f + (c.scaleMax - 1.0f) * u * u * (3.0f - 2.0f * u); }
// the fastest sample in [first, last]: by the time-weighted step into it (displacement over its own dt)
static inline int fastestIdx(const Smp *s, int first, int last) {
    int best = -1; float bv = -1.0f; for (int i = first + 1; i <= last; i++) { const float dt = s[i].t - s[i - 1].t; if (dt <= 1e-5f) continue; const float d[3] = {s[i].p[0] - s[i - 1].p[0], s[i].p[1] - s[i - 1].p[1], s[i].p[2] - s[i - 1].p[2]};
        const float v = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) / dt; if (v >= bv) { bv = v; best = i; } }   // ties: the latest
    return best; }
// the velocity at the release: the samples around the fastest one of the last peakWindowN (the deadZoneN newest left out), a least-squares line
// through the peak and its neighbours (the line through times is time-weighted); fewer than three: the fastest step
static inline bool peakVelocity(const Cfg &c, const Smp *s, int n, int end, float v[3], int *peakOut = nullptr) {
    int last = n - 1 - c.deadZoneN; if (end < last) last = end; if (last < 1) last = n - 1 < end ? n - 1 : end;   // too few samples for the dead-zone: what there is
    if (last < 1) return false; int first = last - (c.peakWindowN - 1); if (first < 0) first = 0;
    const int pk = fastestIdx(s, first, last); if (pk < 0) return false; if (peakOut) *peakOut = pk;
    int a = pk - 2, b = pk + 1; if (a < first) a = first; if (b > last) b = last;   // the step into the peak and the one out of it
    if (b - a + 1 >= 3 && regress(s + a, b - a + 1, v)) return true;
    return peakStep(s + first, last - first + 1, v); }
// the low ballistic launch direction from p reaching t at speed sp (gravity g); false when out of reach
static inline bool solveLow(const float *p, const float *t, float sp, float g, float *dir) {
    const float dx = t[0] - p[0], dz = t[2] - p[2], dy = t[1] - p[1]; const float x = sqrtf(dx * dx + dz * dz); if (x < 0.05f || !(sp > 0.1f) || !(g > 0.1f)) return false;
    const float v2 = sp * sp, disc = v2 * v2 - g * (g * x * x + 2.0f * dy * v2); if (disc < 0) return false;
    const float th = atanf((v2 - sqrtf(disc)) / (g * x)); const float ch = cosf(th);
    dir[0] = dx / x * ch; dir[1] = sinf(th); dir[2] = dz / x * ch; return true; }
// the speed a launch along the unit dir needs to reach t (gravity g); 0 when no speed does (pointing below the target's line)
static inline float speedFor(const float *p, const float *t, const float *dir, float g) {
    const float dx = t[0] - p[0], dz = t[2] - p[2], dy = t[1] - p[1]; const float x = sqrtf(dx * dx + dz * dz); const float h = sqrtf(dir[0] * dir[0] + dir[2] * dir[2]);
    if (x < 0.05f || h < 1e-3f) return 0.0f; const float tn = dir[1] / h, den = 2.0f * h * h * (x * tn - dy); if (!(den > 1e-4f)) return 0.0f; return sqrtf(g * x * x / den); }
// the arc: from p along dir at sp, gravity g, steps of dt until it falls to floorY (or maxS); the points (at most 24, evenly picked) and the end
static inline int arcTrace(const float *p, const float *dir, float sp, float g, float floorY, float dt, float maxS, float maxH, float pts[][3], int maxPts, float *end) {
    const int nSteps = (int)(maxS / dt); float last[3] = {p[0], p[1], p[2]}; int n = 0; bool hit = false; end[0] = p[0]; end[1] = p[1]; end[2] = p[2];
    float tmp[128][3]; int m = 0; tmp[m][0] = p[0]; tmp[m][1] = p[1]; tmp[m][2] = p[2]; m++;
    for (int i = 1; i <= nSteps; i++) { const float t = i * dt; float q[3] = {p[0] + dir[0] * sp * t, p[1] + dir[1] * sp * t - 0.5f * g * t * t, p[2] + dir[2] * sp * t};
        const float hx = q[0] - p[0], hz = q[2] - p[2]; const bool pastH = maxH > 0.0f && hx * hx + hz * hz >= maxH * maxH;
        if (pastH && !(q[1] <= floorY)) { const float lx = last[0] - p[0], lz = last[2] - p[2], h0 = sqrtf(lx * lx + lz * lz), h1 = sqrtf(hx * hx + hz * hz); const float f = h1 - h0 > 1e-6f ? (maxH - h0) / (h1 - h0) : 1.0f;
            for (int k = 0; k < 3; k++) end[k] = last[k] + (q[k] - last[k]) * f; hit = true; if (m < 128) { tmp[m][0] = end[0]; tmp[m][1] = end[1]; tmp[m][2] = end[2]; m++; } break; }
        if (q[1] <= floorY) { const float f = (last[1] - floorY) / (last[1] - q[1] > 1e-6f ? last[1] - q[1] : 1e-6f); for (int k = 0; k < 3; k++) end[k] = last[k] + (q[k] - last[k]) * f; end[1] = floorY; hit = true;
            if (m < 128) { tmp[m][0] = end[0]; tmp[m][1] = end[1]; tmp[m][2] = end[2]; m++; } break; }
        for (int k = 0; k < 3; k++) last[k] = q[k]; if (m < 128) { tmp[m][0] = q[0]; tmp[m][1] = q[1]; tmp[m][2] = q[2]; m++; } }
    if (!hit) for (int k = 0; k < 3; k++) end[k] = last[k];
    for (int i = 0; i < maxPts && m > 0; i++) { const int j = maxPts > 1 ? (int)((float)i * (m - 1) / (maxPts - 1) + 0.5f) : m - 1; for (int k = 0; k < 3; k++) pts[i][k] = tmp[j][k]; n++; }
    return n; }
// cycling: the next (dir +1) / previous (-1) of cur in the list, wrapping; cur not in it: the first; an empty list: 0
static inline int cycleNext(const int *list, int n, int cur, int dir) {
    if (n <= 0) return 0; int at = -1; for (int i = 0; i < n; i++) if (list[i] == cur) at = i; if (at < 0) return list[0];
    return list[((at + dir) % n + n) % n]; }
struct Sys {
    static const int R = 32;
    struct HandSt { Kind held = NONE; float peak = 0; int peakIdx = -1; Smp ring[R]; int n = 0; bool gripWas = false, inZone[2] = {false, false}, armed[2] = {true, true}; int src = -1; float hoverAt = -1e9f; };   // 0.22.92 src: 0 the hip, 1 the pouch (kept after the release)   // [0] the hip (kunai), [1] the pouch (gadget)
    HandSt h[2];
    // 0.22.80 the arc (one gadget held at a time: the first hand holding one) and the cycle buttons
    struct ArcSt { bool shown = false, dirOk = false; float onT = 0, offT = 0, lastT = 0, dir[3] = {0, 0, -1}; int hand = -1; Out snap; } arc;
    bool xWas = false, yWas = false;
    void reset() { for (auto &x : h) { x.held = NONE; x.peak = 0; x.peakIdx = -1; x.n = 0; } arc = ArcSt{}; }
    void push(HandSt &x, float t, const float *p, float g, const float *q) { if (x.n == R) { for (int i = 1; i < R; i++) x.ring[i - 1] = x.ring[i]; x.n--; if (x.peakIdx >= 0) x.peakIdx--; } Smp &s = x.ring[x.n++]; s.t = t; s.p[0] = p[0]; s.p[1] = p[1]; s.p[2] = p[2]; s.g = g; for (int k = 0; k < 4; k++) s.q[k] = q ? q[k] : 0.0f; }
    void step(const In &in, const Cfg &c, const Enemy *en, int nEn, Out &o) {
        o = Out{};
        auto pulse = [&](int hd, float a, int ms) { o.pulse[hd] = true; if (a > o.pulseAmp[hd]) { o.pulseAmp[hd] = a; o.pulseMs[hd] = ms; } };
        float hip[3], pouch[3]; hipPoint(in, c, hip); pouchPoint(in, c, pouch);
        for (int hd = 0; hd < 2; hd++) {
            HandSt &x = h[hd];
            const auto grip=grab_zone::sample(x.gripWas,in.valid[hd],in.grip[hd],c.gripOn,c.gripOff);
            const bool g=grip.down,press=grip.pressed && in.permitPress[hd];
            if (in.valid[hd]) push(x, in.t, in.hand[hd], in.grip[hd], in.handQ[hd]);
            if (!in.allowed && x.held != NONE) { x.held = NONE; o.cancelled = true; o.hand = hd; o.ev = "throwable put away (not allowed now)"; }
            if (!in.valid[hd] && x.held != NONE) { x.held = NONE; o.cancelled = true; o.hand = hd; o.ev = "throwable put away (the controller lost tracking)"; }
            // 0.22.58 either hand, either place: z = 0 the right hip (kunai), 1 the pouch behind your back (gadget)
            const float *zp[2] = {hip, pouch}; const float zr[2] = {
                c.hipZone.enabled()?c.hipZone.radiusM():c.grabM,
                c.pouchZone.enabled()?c.pouchZone.radiusM():c.pouchGrabM
            };
            const bool qOn = in.quickN > 0; const Kind hipK = !qOn || in.quickKind == QK_KUNAI ? KUNAI : in.quickKind > 0 ? GADGET : NONE;   // 0.22.92 the hip gives the quick selection
            const Kind zk[2] = {hipK, GADGET};
            const int stock[2] = {hipK == KUNAI ? in.kunai : hipK == GADGET ? in.quickCount : 0, in.gadgetKind > 0 ? in.gadgetCount : 0};
            const bool handOk = in.allowed && in.handFree[hd];   // this hand holds nothing else (the katana, the sheath, the hilt with the other)
            const bool otherG = h[1 - hd].held == GADGET;   // 0.22.96 (review 0.22.95): one ghost weapon at a time - the held model and kind are one for both hands
            if (x.held == NONE) {
                int zt = -1; float best = 1e9f;
                for (int z = 0; z < 2; z++) {
                    const bool box = z == 1 && c.pouchBox && !c.pouchZone.enabled();   // 0.22.97 the pouch: its box (d is how far outside it), the nearer of two by the distance to its centre
                    const float d = !in.valid[hd] ? 1e9f : z == 0 ? hipDist(in, c, in.hand[hd], hip) : box ? pouchBoxDist(in, c, in.hand[hd]) : dist3(in.hand[hd], zp[z]);
                    const float zrz = box ? c.pouchEdgeM : zr[z];
                    // Preserve the old box/capsule priority unless a target was explicitly moved.
                    // A custom sphere wins over the default shape. For two spheres, use the nearer.
                    float rank = d;
                    if (z == 1 && d < zrz) {
                        if (c.pouchZone.enabled() != c.hipZone.enabled()) rank = c.pouchZone.enabled() ? -1.f : 1e8f;
                        else if (box) rank = pouchYieldsToHip(in,c,in.hand[hd]) ? 1e8f : -1.f;
                    }
                    const bool usable = handOk && stock[z] != 0 && !(zk[z] == GADGET && otherG), inz = d < zrz;   // 0.22.60 the hip: its upright capsule
                    if (d > zrz * c.leaveMul + (box ? 0.06f : 0.0f)) x.armed[z] = true;
                    if (inz && usable && stock[z] > 0 && x.armed[z] && !g) { if (z == 1) { pulse(hd, c.pouchEnterAmp, c.pouchEnterMs); x.hoverAt = in.t; } else pulse(hd, 0.3f, 20); x.armed[z] = false; }   // Unknown stock may permit a grab attempt, but never advertises an available item.
                    else if (z == 1 && inz && usable && stock[z] > 0 && !g && c.pouchHoverS > 0.0f && in.t - x.hoverAt >= c.pouchHoverS) { pulse(hd, c.pouchHoverAmp, 20); x.hoverAt = in.t; }
                    x.inZone[z] = inz;
                    if (inz && usable && rank < best) { best = rank; zt = z; } }   // inside both: the nearer
                if (press && zt >= 0) { x.held = zk[zt]; x.src = zt; x.peak = in.grip[hd]; x.peakIdx = x.n - 1; o.took = zk[zt]; o.tookHand = hd; pulse(hd, 0.8f, 70);
                    o.ev = zt == 0 ? (zk[0] == GADGET ? (hd == RIGHT ? "quick gadget taken from the right hip (right hand)" : "quick gadget taken from the right hip (left hand)") : hd == RIGHT ? "kunai taken from the right hip (right hand)" : "kunai taken from the right hip (left hand)") : (hd == RIGHT ? "gadget taken from behind your back (right hand)" : "gadget taken from behind your back (left hand)"); }
            } else {
                if (in.valid[hd] && in.grip[hd] >= x.peak) { x.peak = in.grip[hd]; x.peakIdx = x.n - 1; }
                const bool eased = in.valid[hd] && in.grip[hd] < x.peak * (1.0f - c.releaseDrop);
                if ((eased || !g) && !(o.threw || o.dropped)) release(in, c, en, nEn, hd, o, pulse);   // 0.22.58 one release per step (Out holds one): the other hand's waits a step
            }
        }
        arcStep(in, c, en, nEn, o, pulse);
    }
    // 0.22.80 while a gadget is held: X / Y cycle the ghost weapons; the free hand raised (above the shoulder, near forward, still, 120 ms) shows the
    // arc - the holding hand's forward tilted arcTiltDeg up, at the gadget's own speed - hidden arcOffS after the gesture ends
    template <class P> void arcStep(const In &in, const Cfg &c, const Enemy *en, int nEn, Out &o, P &pulse) {
        int hg = h[0].held == GADGET ? 0 : h[1].held == GADGET ? 1 : -1;
        const float dt = arc.lastT > 0 && in.t > arc.lastT ? in.t - arc.lastT : 0.0f; arc.lastT = in.t;
        {   const bool xn = in.btnX, yn = in.btnY, edge = (xn && !xWas) || (yn && !yWas); const int dir = (yn && !yWas) ? 1 : -1;   // cycling (edges), only while a throwable is held
            const bool qOn = in.quickN > 0; int hq = -1; if (qOn) for (int i = 1; i >= 0 && hq < 0; i--) if (h[i].held != NONE && h[i].src == 0) hq = i;   // 0.22.92 a hip throwable held (the right first)
            const int hp = qOn ? (h[0].held == GADGET && h[0].src == 1 ? 0 : h[1].held == GADGET && h[1].src == 1 ? 1 : -1) : hg;   // a pouch gadget held
            if (edge && c.cycleMode == 1 && hq >= 0) { const int to = cycleNext(in.quickList, in.quickN, in.quickKind, dir);   // the hip's quick list: the held kind switches with it
                if (to && to != QK_KUNAI && h[1 - hq].held == GADGET) { o.ev = "X / Y at the hip - one ghost weapon at a time (the other hand holds one)"; pulse(hq, 0.1f, 10); }   // 0.22.96 not onto a second gadget
                else if (to && to != in.quickKind) { o.quickTo = to; const Kind nk = to == QK_KUNAI ? KUNAI : GADGET; h[hq].held = nk; h[hq].src = 0; o.took = nk; o.tookHand = hq; o.tookCycle = true; pulse(hq, 0.25f, 15);
                    o.ev = to == QK_KUNAI ? "X / Y at the hip - the kunai now" : "X / Y at the hip - a quick gadget now"; } }
            else if (edge && c.cycleMode == 1 && hp >= 0 && in.gadgetN > 0) { const int to = cycleNext(in.gadgetList, in.gadgetN, in.gadgetKind, dir);
                if (to && to != in.gadgetKind) { o.cycleTo = to; pulse(hp, 0.25f, 15); } }
            xWas = xn; yWas = yn; }
        hg = h[0].held == GADGET ? 0 : h[1].held == GADGET ? 1 : -1;   // 0.22.92 after a hip cycle
        const float selSp = hg >= 0 && in.quickN > 0 && h[hg].src == 0 ? in.quickSpeed : in.gadgetSpeed;   // 0.22.92 the hip's quick gadget: its own speed
        if (hg < 0 || c.arcMode == 0 || !(selSp > 0.1f)) { arc.shown = false;   /* no speed of its own (the quick-fire class): no arc */ arc.onT = arc.offT = 0; arc.dirOk = false; arc.hand = -1; return; }
        if (arc.hand != hg) { arc.shown = false; arc.onT = arc.offT = 0; arc.dirOk = false; arc.hand = hg; }
        const int fr = 1 - hg; bool want = false;
        if (c.arcMode == 3) want = true;
        else if (c.arcMode == 2) want = in.valid[fr] && in.trig[fr] > 0.5f;
        else if (in.valid[fr]) {   // the gesture: above the shoulder, within arcConeDeg of the head's level forward, still
            const HandSt &f = h[fr]; float sp = 1e9f; if (f.n >= 2) { const Smp &a = f.ring[f.n - 2], &b = f.ring[f.n - 1]; const float d = b.t - a.t; if (d > 1e-5f) sp = dist3(a.p, b.p) / d; }
            float hf[3]; headFwd(in.headQ, hf); hf[1] = 0; const float to[3] = {in.hand[fr][0] - in.head[0], 0.0f, in.hand[fr][2] - in.head[2]};
            want = in.hand[fr][1] > in.head[1] - c.arcRaiseM && angDeg(hf, to) <= c.arcConeDeg && sp < c.arcStillMps; }
        if (want) { arc.onT += dt; arc.offT = 0; if (!arc.shown && (c.arcMode != 1 || arc.onT >= c.arcOnS)) { arc.shown = true; arc.dirOk = false; pulse(fr, 0.15f, 10); } }
        else { arc.onT = 0; if (arc.shown) { arc.offT += dt; if (arc.offT >= c.arcOffS) { arc.shown = false; arc.dirOk = false; } } }
        if (!arc.shown || !qOk(in.handQ[hg])) { if (!qOk(in.handQ[hg])) arc.shown = false; return; }
        // the launch: the holding hand's forward (grip -z) tilted up about its right axis (toward grip +y), smoothed (direction only)
        const float zf[3] = {0, 0, -1}, yu[3] = {0, 1, 0}; float fw[3], up[3]; qRotV(in.handQ[hg], zf, fw); qRotV(in.handQ[hg], yu, up);
        const float ta = c.arcTiltDeg * 0.01745329f; float d[3]; for (int k = 0; k < 3; k++) d[k] = fw[k] * cosf(ta) + up[k] * sinf(ta); { const float l = len3(d); for (auto &x : d) x /= l; }
        if (!arc.dirOk) { memcpy(arc.dir, d, sizeof d); arc.dirOk = true; }
        else { const float a = 1.0f - expf(-6.2831853f * c.arcSmoothHz * dt); for (int k = 0; k < 3; k++) arc.dir[k] += (d[k] - arc.dir[k]) * a; const float l = len3(arc.dir); for (auto &x : arc.dir) x /= l; }
        float from[3], off[3]; qRotV(in.handQ[hg], c.objOff, off); for (int k = 0; k < 3; k++) from[k] = in.hand[hg][k] + off[k];
        const float sp = selSp, g = in.gadgetGravity > 0.1f ? in.gadgetGravity : c.gravity;
        o.arcShown = true; o.arcHand = hg; o.arcSpeed = sp; memcpy(o.arcFrom, from, sizeof from); memcpy(o.arcDir, arc.dir, sizeof arc.dir);
        o.arcN = arcTrace(from, o.arcDir, sp, g, c.floorY, c.arcStepS, c.arcMaxS, 0.0f, o.arcPts, 24, o.arcEnd);
        if (c.arcSnap && nEn > 0) {   // the enemy the end lands near (within snapM, in the gaze cone): the arc re-solved through its chest
            float gz[3]; headFwd(in.headQ, gz); int best = -1; float bd = c.snapM;
            for (int i = 0; i < nEn; i++) { const float to[3] = {en[i].p[0] - from[0], en[i].p[1] - from[1], en[i].p[2] - from[2]}; if (angDeg(gz, to) > c.gazeConeDeg || len3(to) > c.rangeM) continue;
                const float dx = en[i].p[0] - o.arcEnd[0], dz = en[i].p[2] - o.arcEnd[2]; const float dh = sqrtf(dx * dx + dz * dz); if (dh <= bd) { bd = dh; best = i; } }
            float sd[3]; if (best >= 0 && solveLow(from, en[best].p, sp, g, sd)) { const bool was = arc.snap.arcSnapped && arc.snap.arcTarget == en[best].id;
                memcpy(o.arcDir, sd, sizeof sd); o.arcSnapped = true; o.arcTarget = en[best].id;
                const float ex = en[best].p[0] - from[0], ez = en[best].p[2] - from[2]; o.arcN = arcTrace(from, o.arcDir, sp, g, c.floorY, c.arcStepS, c.arcMaxS, sqrtf(ex * ex + ez * ez), o.arcPts, 24, o.arcEnd);
                memcpy(o.arcEnd, en[best].p, sizeof o.arcEnd); if (!was) pulse(fr, 0.3f, 15); } }
        arc.snap = o; }
    template <class P> void release(const In &in, const Cfg &c, const Enemy *en, int nEn, int hd, Out &o, P &pulse) {
        HandSt &x = h[hd]; const Kind k = x.held; x.held = NONE; o.hand = hd; o.kind = k;
        const int end = x.peakIdx >= 0 && x.peakIdx < x.n ? x.peakIdx : x.n - 1;   // backdated: the sample where the easing began
        if (end < 0) { o.dropped = true; o.ev = "let go (no samples) - dropped"; return; }
        const Smp &rs = x.ring[end]; for (int q = 0; q < 3; q++) o.from[q] = rs.p[q];
        // 0.22.80 the velocity around the fastest of the last peakWindowN samples, the deadZoneN newest left out (the hand opening)
        float v[3] = {0, 0, 0}; int pk = -1; bool ok = peakVelocity(c, x.ring, x.n, end, v, &pk);
        if (ok && pk >= 0) {   // the lever arm: the held object's centre swung about the grip (w over angWindowN samples), at most leverClamp of the hand's speed
            int a0 = pk - (c.angWindowN - 1) / 2, b0 = a0 + c.angWindowN - 1; if (a0 < 0) a0 = 0; if (b0 > x.n - 1 - c.deadZoneN) b0 = x.n - 1 - c.deadZoneN; if (b0 < pk) b0 = pk; float w[3], r[3];   // the dead-zone kept out of it too
            if (b0 > a0 && qOk(x.ring[pk].q) && angVel(x.ring[a0].q, x.ring[a0].t, x.ring[b0].q, x.ring[b0].t, w)) { qRotV(x.ring[pk].q, c.objOff, r);
                float vt[3] = {w[1] * r[2] - w[2] * r[1], w[2] * r[0] - w[0] * r[2], w[0] * r[1] - w[1] * r[0]}; const float lv = len3(v), lt = len3(vt), mx = c.leverClamp * lv;
                if (lt > mx && lt > 1e-6f) for (auto &q : vt) q *= mx / lt; for (int q = 0; q < 3; q++) v[q] += vt[q]; } }
        int t0 = end; while (t0 > 0 && rs.t - x.ring[t0 - 1].t <= c.travelS) t0--; const float travel = dist3(rs.p, x.ring[t0].p);
        const float sp0 = ok ? len3(v) : 0.0f; o.speedRaw = sp0; o.speed = sp0;
        if (!ok || sp0 < c.minMps || travel < c.minTravelM) { o.dropped = true; float z[3] = {0, 0, 0}; landingG(c, in.gadgetGravity, o.from, z, o.landing); pulse(hd, 0.3f, 20); o.ev = k == KUNAI ? "kunai let go without a throw - dropped" : "gadget let go without a throw - back in the pouch"; return; }
        for (int q = 0; q < 3; q++) { o.rawDir[q] = v[q] / sp0; o.dir[q] = o.rawDir[q]; }
        // 0.22.80 the arc shown: a real throw within arcGateDeg of the arc's line takes the arc's launch exactly (what you saw is what you get)
        if (k == GADGET && arc.shown && arc.hand == hd && arc.snap.arcShown && angDeg(o.rawDir, arc.snap.arcDir) <= c.arcGateDeg) {
            o.usedArc = true; memcpy(o.from, arc.snap.arcFrom, sizeof o.from); memcpy(o.dir, arc.snap.arcDir, sizeof o.dir); o.speed = arc.snap.arcSpeed; memcpy(o.landing, arc.snap.arcEnd, sizeof o.landing);
            o.targetId = arc.snap.arcSnapped ? arc.snap.arcTarget : -1; o.assistDeg = angDeg(o.rawDir, o.dir); arc.shown = false;
            o.threw = true; pulse(hd, 0.9f, 60); o.ev = o.targetId >= 0 ? "gadget THROWN along the arc shown (onto the enemy it snapped to)" : "gadget THROWN along the arc shown"; return; }
        const float sp = sp0 * speedScale(c, sp0); o.speed = sp;   // 0.22.80 short throws: x1.15 above 2.5 m/s, eased in, never below what you threw
        float gz[3]; headFwd(in.headQ, gz); float off = 0;
        const int best = (k == KUNAI || k == GADGET) ? pickEnemy(c, o.from, o.rawDir, gz, en, nEn, k == KUNAI ? c.assistConeDeg : c.stickyConeDeg, off) : -1;
        if (best >= 0) { float to[3] = {en[best].p[0] - o.from[0], en[best].p[1] - o.from[1], en[best].p[2] - o.from[2]}; turnToward(o.rawDir, to, c.maxAssistDeg, o.dir); o.targetId = en[best].id; o.assistDeg = angDeg(o.rawDir, o.dir);
            if (k == GADGET) {   // 0.22.80 a gadget's speed raised (never lowered) toward the lob that reaches the enemy at YOUR elevation (its bearing taken), at most speedAssistMax
                const float g = in.gadgetGravity > 0.1f ? in.gadgetGravity : c.gravity; float hz[3] = {o.dir[0], 0.0f, o.dir[2]}; const float hl = len3(hz), el = asinf(o.rawDir[1] > 1 ? 1 : o.rawDir[1] < -1 ? -1 : o.rawDir[1]);
                if (hl > 1e-4f) { float dE[3] = {hz[0] / hl * cosf(el), sinf(el), hz[2] / hl * cosf(el)}; const float need = speedFor(o.from, en[best].p, dE, g);
                    if (need > o.speed) { float ns = o.speed + (need - o.speed) * c.speedAssistLerp; if (ns > o.speed * c.speedAssistMax) ns = o.speed * c.speedAssistMax; o.speed = ns; memcpy(o.dir, dE, sizeof dE); o.assistDeg = angDeg(o.rawDir, o.dir); } } } }
        float vel[3]; for (int q = 0; q < 3; q++) vel[q] = o.dir[q] * o.speed; landingG(c, k == GADGET ? in.gadgetGravity : 0.0f, o.from, vel, o.landing);
        o.threw = true; pulse(hd, 0.9f, 60); o.ev = k == KUNAI ? (best >= 0 ? "kunai THROWN at the enemy you meant" : "kunai THROWN (no enemy in the cones - where you threw it)") : (best >= 0 ? "gadget THROWN at the enemy you meant" : "gadget THROWN"); }
};
// 0.22.59 throw_kunai_mode = direct (owner: "find a way to implement proper kunai throwing like this (have a setting so i can try both)";
// 0.22.59: "build proper kunai functionality including multi throwing for the techniques and charm" / "come up with a way to never use the
// games windup and throw"). Research 0.22.59 (docs/research/throwables-r0-r1-r3.md R5): the game's quick-fire script, after its ~0.5 s wind-up
// (an animation tag, then a pause of its own), spawns Jin's stat [0x69] kunai (2, +1 Hidden Blade, +2 the Charm of Hidden Blades), gives each
// its attack (the native 0xCE57E0: the kunai's attack definition - a constant of the script, in the script pool - and damage = stat [0x6C]) and
// (5, 5) at +0x740 (0xCE57D0), launches them, and takes 1 from inventory item 15 (0xCF8000 -> 0x8E2250). A direct throw does all of that itself
// from your hand at the release - the game's quick-fire is never pressed. The attack definition is found in the script pool (gotvr.cpp
// thrk::findDef) and checked by its bytes (defLooksRight) before every throw. directPlan: 1 = the mod launches *n kunai; 0 = the definition is not
// found (direct mode cannot throw: the game's way, logged); -1 = nothing (none left).
static const uint32_t KDEF_ID = 0x07311A72; static const uint64_t KDEF_HASH = 0xAC840237A29E5968ull;
// the kunai's attack definition as the script pool holds it (seen identical in three sessions): its id, its name hash, two fields, and 0x18 bytes
// before it the script's own pointer to the native 0xCE57D0 (the next call of the script) - p points 0x18 bytes before the definition
static inline bool defLooksRight(const uint8_t *p, uint64_t nativeCE57D0) {
    const uint8_t *d = p + 0x18; uint32_t id, f0, f1; uint64_t h, nat; memcpy(&nat, p, 8); memcpy(&id, d, 4); memcpy(&h, d + 8, 8); memcpy(&f0, d + 0x10, 4); memcpy(&f1, d + 0x14, 4);
    return nat == nativeCE57D0 && id == KDEF_ID && h == KDEF_HASH && f0 == 0x12 && f1 == 0x14; }
static inline int directPlan(bool defFound, uint64_t hero, float multi, int stock, int *n) {
    if (stock == 0) return -1;
    if (!defFound || !hero || !std::isfinite(multi)) return 0;
    *n = (int)(std::fmax(1.0f, std::fmin(5.0f, multi)) + 0.5f);
    return 1; }
static inline bool selfTestDirect() {
    bool ok = true; int n = 0; const uint64_t J = 0x1000;
    ok &= directPlan(true, J, 3, 4, &n) == 1 && n == 3;                       // found: three from the hand (Hidden Blade), no quick-fire
    ok &= directPlan(true, J, NAN, 4, &n) == 0;
    n = 0; ok &= directPlan(true, J, 5, 4, &n) == 1 && n == 5;                // the charm equipped: five
    ok &= directPlan(true, J, 3, -1, &n) == 1;                                // the stock not read: still thrown (the game's count is the judge)
    ok &= directPlan(false, J, 3, 4, &n) == 0;                                // no definition: cannot throw it ourselves
    ok &= directPlan(true, 0, 3, 4, &n) == 0;                                 // no Jin (a load screen)
    ok &= directPlan(true, J, 3, 0, &n) == -1;                                // none left: nothing
    ok &= directPlan(true, J, 9, 1, &n) == 1 && n == 5;                       // never more than five
    ok &= directPlan(true, J, 0, 1, &n) == 1 && n == 1;                       // never fewer than one
    uint8_t b[0x40] = {}; const uint64_t NAT = 0x7FF6283C57D0ull; memcpy(b, &NAT, 8); const uint32_t id = KDEF_ID, f0 = 0x12, f1 = 0x14; const uint64_t h = KDEF_HASH;
    memcpy(b + 0x18, &id, 4); memcpy(b + 0x20, &h, 8); memcpy(b + 0x28, &f0, 4); memcpy(b + 0x2C, &f1, 4);
    ok &= defLooksRight(b, NAT);                                              // the bytes of the three sessions
    ok &= !defLooksRight(b, NAT + 0x10);                                      // the native beside it not 0xCE57D0
    uint8_t c[0x40]; memcpy(c, b, 0x40); c[0x18] ^= 1; ok &= !defLooksRight(c, NAT);   // another id
    memcpy(c, b, 0x40); c[0x20] ^= 1; ok &= !defLooksRight(c, NAT);         // another name hash
    memcpy(c, b, 0x40); c[0x28] ^= 1; ok &= !defLooksRight(c, NAT);         // other fields
    memcpy(c, b, 0x40); c[0x2C] ^= 1; ok &= !defLooksRight(c, NAT);
    return ok; }
static inline bool has(const char *s, const char *w) { if (!s) return false; for (; *s; s++) { const char *a = s, *b = w; while (*a && *b && *a == *b) { a++; b++; } if (!*b) return true; } return false; }
// ---- self-tests (each fails with its rule taken out; see gotvr.cpp stThrow)
struct Rig { Cfg c; In in{}; Sys S; Out o; float hip[3], pouch[3];
    Rig() { in.head[1] = 1.7f; in.headQ[3] = 1; in.valid[0] = in.valid[1] = true; in.allowed = true; in.handFree[0] = in.handFree[1] = true; in.kunai = 5; in.gadgetKind = 1; in.gadgetCount = 3; in.t = 10.0f; hipPoint(in, c, hip); pouchPoint(in, c, pouch);
        in.handQ[0][3] = in.handQ[1][3] = 1.0f; in.gadgetSpeed = 11.0f; in.gadgetGravity = 9.81f; in.gadgetN = 5; for (int i = 0; i < 5; i++) in.gadgetList[i] = i + 1; }
    void at(int hd, const float *p) { for (int k = 0; k < 3; k++) in.hand[hd][k] = p[k]; }
    void tick(float dt = 0.0111f, const Enemy *e = nullptr, int n = 0) { in.t += dt; S.step(in, c, e, n, o); } };
// a flick: the kunai taken at the hip, wound back, flicked forward at ~6 m/s with the grip held, then the grip eases: released at the
// easing frame, the velocity from the regression (forward, ~6 m/s), the origin at the hand where the easing began (not where it went after)
static inline bool selfTestFlick(float *outSpeed = nullptr, float *outFromZ = nullptr) {
    Rig r; r.at(1, r.hip); r.in.grip[1] = 0; r.tick(); r.in.grip[1] = 1; r.tick(); bool ok = r.o.took == KUNAI && r.o.tookHand == 1 && r.o.pulse[1];
    float p[3] = {r.hip[0], r.hip[1], r.hip[2]};
    for (int i = 0; i < 10; i++) { p[2] += 0.015f; r.at(1, p); r.tick(); }            // wind back (slowly, +z)
    for (int i = 0; i < 8; i++) { p[2] -= 6.0f * 0.0111f; p[1] += 1.0f * 0.0111f; float q[3] = {p[0], p[1], p[2]}; if (i == 6) q[2] -= 0.02f;   // the flick, grip still full; one sample
        r.at(1, q); r.tick(); ok &= !r.o.threw; }                                                                                           // 2 cm off (tracking noise: a peak would take it)
    const float easeZ = p[2]; r.in.grip[1] = 0.70f; p[2] -= 6.0f * 0.0111f; r.at(1, p); r.tick();   // the grip eases 30 % (follow-through goes on)
    ok &= r.o.threw && !r.o.dropped && r.o.kind == KUNAI && r.o.hand == 1;
    ok &= r.o.speedRaw > 5.0f && r.o.speedRaw < 7.0f && r.o.dir[2] < -0.9f && r.o.dir[1] > 0.05f;   // the regression: forward, a little up, ~6 m/s
    ok &= fabsf(r.o.speed - r.o.speedRaw * r.c.scaleMax) < 1e-3f;                                // 0.22.80 above 3.5 m/s: x1.15
    ok &= fabsf(r.o.from[2] - easeZ) < 1e-4f;                                                    // backdated: the hand where the easing began
    ok &= r.o.pulse[1] && r.o.pulseAmp[1] >= 0.9f && r.S.h[1].held == NONE;
    if (outSpeed) *outSpeed = r.o.speed; if (outFromZ) *outFromZ = r.o.from[2] - easeZ;
    return ok; }
// a slow carry and open: under minMps - a drop (at the feet)
static inline bool selfTestCarryDrop() {
    Rig r; r.at(1, r.hip); r.in.grip[1] = 0; r.tick(); r.in.grip[1] = 1; r.tick(); float p[3] = {r.hip[0], r.hip[1], r.hip[2]};
    for (int i = 0; i < 60; i++) { p[2] -= 0.5f * 0.0111f; r.at(1, p); r.tick(); }   // 0.5 m/s for 0.67 s: 33 cm of travel, slow
    r.in.grip[1] = 0.1f; r.tick(); bool ok = r.o.dropped && !r.o.threw && r.o.speed < r.c.minMps && fabsf(r.o.landing[1] - r.c.floorY) < 1e-4f && fabsf(r.o.landing[0] - p[0]) < 1e-3f;
    // a swing that stops before the hand opens: still (0.3 m/s) for longer than the peak window when it lets go - a drop by the speed rule (the
    // travel rule switched off here to show it). 0.22.80: a stop shorter than the window counts the swing (Alyx: the peak of the last frames)
    Rig q; q.c.minTravelM = 0.0f; q.at(1, q.hip); q.in.grip[1] = 0; q.tick(); q.in.grip[1] = 1; q.tick(); float s[3] = {q.hip[0], q.hip[1], q.hip[2]};
    for (int i = 0; i < 6; i++) { s[2] -= 4.0f * 0.0111f; q.at(1, s); q.tick(); } for (int i = 0; i < 14; i++) { s[2] -= 0.3f * 0.0111f; q.at(1, s); q.tick(); }   // 0.22.80 stopped for 0.16 s (the peak window is the last 10 samples)
    q.in.grip[1] = 0.1f; q.tick(); ok &= q.o.dropped && !q.o.threw && q.o.speed < q.c.minMps;
    return ok; }
// a jiggle: fast but going nowhere (2.5 cm back and forth at 4.5 m/s) - under minTravelM, a drop
static inline bool selfTestJiggle() {
    Rig r; r.at(1, r.hip); r.in.grip[1] = 0; r.tick(); r.in.grip[1] = 1; r.tick(); float p[3] = {r.hip[0], r.hip[1], r.hip[2]};
    for (int i = 0; i < 28; i++) { p[2] += ((i / 4) % 2 == 0 ? -0.02f : 0.02f); r.at(1, p); r.tick(); }   // 2 cm a frame (1.8 m/s), turning every 4 frames: 8 cm each way
    r.in.grip[1] = 0.5f; r.tick(); return r.o.dropped && !r.o.threw && r.o.speed >= r.c.minMps; }   // fast enough, but nowhere: dropped by the travel rule
// the enemy you meant: 10 deg off the throw and 20 deg off the gaze is chosen (the throw turned toward it, at most maxAssistDeg); one 40 deg
// off the throw is not (an honest miss)
static inline bool selfTestAssist() {
    bool ok = true; Cfg c; const float from[3] = {0.2f, 1.2f, 0.0f}, dir[3] = {0, 0, -1};
    auto rot = [](float deg, float *o) { const float a = deg * 0.01745329f; o[0] = sinf(a); o[1] = 0; o[2] = -cosf(a); };
    float gz[3]; rot(-10.0f, gz);   // looking 10 deg left of the throw
    Enemy e[2]; float d[3]; rot(10.0f, d); for (int k = 0; k < 3; k++) e[0].p[k] = from[k] + d[k] * 8.0f; e[0].attacking = false; e[0].id = 7;   // 10 deg right of the throw, 20 off the gaze
    rot(40.0f, d); for (int k = 0; k < 3; k++) e[1].p[k] = from[k] + d[k] * 6.0f; e[1].attacking = true; e[1].id = 9;      // 40 deg off the throw (nearer, attacking)
    float off = 0; ok &= pickEnemy(c, from, dir, gz, e, 2, c.assistConeDeg, off) == 0 && fabsf(off - 10.0f) < 0.1f;
    ok &= pickEnemy(c, from, dir, gz, e + 1, 1, c.assistConeDeg, off) == -1;      // 40 deg off the throw alone: none
    { float g30[3]; rot(30.0f, g30); ok &= pickEnemy(c, from, dir, g30, e + 1, 1, c.assistConeDeg, off) == -1; }   // even looking right at it (10 deg off the gaze): 40 off the throw is too far
    { float g60[3]; rot(-50.0f, g60); ok &= pickEnemy(c, from, dir, g60, e, 1, c.assistConeDeg, off) == -1; }   // 10 deg off the throw but 60 off where you look: none
    float o[3], t[3] = {e[1].p[0] - from[0], e[1].p[1] - from[1], e[1].p[2] - from[2]}; turnToward(dir, t, c.maxAssistDeg, o); ok &= fabsf(angDeg(dir, o) - c.maxAssistDeg) < 0.05f;   // turned at most 20 deg
    // through step(): a flick at the enemy 10 deg off; the thrown direction is the enemy's, the target id given
    Rig r; float hd[3]; r.at(1, r.hip); r.in.grip[1] = 0; r.tick(); r.in.grip[1] = 1; r.tick(); float p[3] = {r.hip[0], r.hip[1], r.hip[2]};
    for (int i = 0; i < 8; i++) { p[2] -= 6.0f * 0.0111f; r.at(1, p); r.tick(); }
    r.in.headQ[0] = 0; r.in.headQ[1] = sinf(-0.5f * -10.0f * 0.01745329f); r.in.headQ[2] = 0; r.in.headQ[3] = cosf(-0.5f * -10.0f * 0.01745329f);   // the headset turned 10 deg left
    Enemy re; rot(10.0f, hd); for (int k = 0; k < 3; k++) re.p[k] = p[k] + hd[k] * 8.0f; re.attacking = false; re.id = 3;
    r.in.grip[1] = 0.6f; r.in.t += 0.0111f; r.S.step(r.in, r.c, &re, 1, r.o); float want[3] = {re.p[0] - r.o.from[0], re.p[1] - r.o.from[1], re.p[2] - r.o.from[2]};
    ok &= r.o.threw && r.o.targetId == 3 && angDeg(r.o.dir, want) < 0.5f && r.o.assistDeg > 5.0f;
    {   // 22 deg off the throw (inside the 25 deg cone): turned toward it by maxAssistDeg (20), not all the way - the game's homing does the rest
        Rig r2; r2.at(1, r2.hip); r2.in.grip[1] = 0; r2.tick(); r2.in.grip[1] = 1; r2.tick(); float p2[3] = {r2.hip[0], r2.hip[1], r2.hip[2]};
        for (int i = 0; i < 8; i++) { p2[2] -= 6.0f * 0.0111f; r2.at(1, p2); r2.tick(); }
        Enemy e2; float d2[3]; rot(22.0f, d2); for (int k = 0; k < 3; k++) e2.p[k] = p2[k] + d2[k] * 8.0f; e2.attacking = false; e2.id = 4;
        r2.in.grip[1] = 0.6f; r2.in.t += 0.0111f; r2.S.step(r2.in, r2.c, &e2, 1, r2.o);
        ok &= r2.o.threw && r2.o.targetId == 4 && fabsf(r2.o.assistDeg - r2.c.maxAssistDeg) < 0.2f; }
    return ok; }
// 0.22.58 a busy hand takes nothing; the other one still does: the right hand holding the katana takes no kunai, but the left takes one from
// the right hip (and the gadget from the pouch); the left on the sheath takes nothing, the right then still does
static inline bool selfTestBusyHand() {
    Rig r; r.in.handFree[1] = false; r.at(1, r.hip); r.in.grip[1] = 0; r.tick(); bool ok = !r.o.pulse[1]; r.in.grip[1] = 1; r.tick(); ok &= r.o.took == NONE && r.S.h[1].held == NONE && !r.o.pulse[1];
    r.at(0, r.hip); r.in.grip[0] = 0; r.tick(); r.in.grip[0] = 1; r.tick(); ok &= r.o.took == KUNAI && r.o.tookHand == 0;   // the katana in the right hand: the left throws
    Rig q; q.in.handFree[0] = false; q.at(0, q.pouch); q.in.grip[0] = 0; q.tick(); q.in.grip[0] = 1; q.tick(); ok &= q.o.took == NONE;
    q.at(1, q.pouch); q.in.grip[1] = 0; q.tick(); q.in.grip[1] = 1; q.tick(); ok &= q.o.took == GADGET && q.o.tookHand == 1;
    return ok; }
// no stock = no take, no tick, no event; an unknown count (-1) is left to the game
static inline bool selfTestStock() {
    bool ok = true; { Rig r; r.in.kunai = 0; r.at(1, r.hip); r.in.grip[1] = 0; r.tick(); ok &= !r.o.pulse[1]; r.in.grip[1] = 1; r.tick(); ok &= r.o.took == NONE && !r.o.pulse[1] && !r.o.ev; }
    { Rig r; r.in.kunai = -1; r.at(1, r.hip); r.in.grip[1] = 0; r.tick(); r.in.grip[1] = 1; r.tick(); ok &= r.o.took == KUNAI; }
    { Rig r; r.in.gadgetKind = 0; r.at(0, r.pouch); r.in.grip[0] = 0; r.tick(); r.in.grip[0] = 1; r.tick(); ok &= r.o.took == NONE; }   // no gadget selected
    return ok; }
// zones: a hand at the right hip takes a kunai, not in front or at the left hip (the sheath's place); behind the back the gadget; the katana out
// of its sheath: no kunai for the right hand. 0.22.58 either hand at either place; a hand inside both takes from the nearer
static inline bool selfTestZones() {
    bool ok = true; { Rig r; ok &= r.hip[0] > 0.1f && r.hip[1] < 1.3f && r.pouch[2] > 0.15f && fabsf(r.pouch[0]) < 1e-4f; }   // right is +x, behind is +z (looking down -z)
    { Rig r; const float front[3] = {0.2f, 1.1f, -0.4f}; r.at(1, front); r.in.grip[1] = 0; r.tick(); r.in.grip[1] = 1; r.tick(); ok &= r.o.took == NONE; }
    { Rig r; const float lhip[3] = {-0.17f, 1.15f, 0.05f}; r.at(1, lhip); r.in.grip[1] = 0; r.tick(); r.in.grip[1] = 1; r.tick(); ok &= r.o.took == NONE;
      r.at(0, lhip); r.in.grip[0] = 0; r.tick(); r.in.grip[0] = 1; r.tick(); ok &= r.o.took == NONE; }
    { Rig r; r.in.handFree[1] = false; r.at(1, r.hip); r.in.grip[1] = 0; r.tick(); r.in.grip[1] = 1; r.tick(); ok &= r.o.took == NONE; }
    { Rig r; r.at(0, r.hip); r.in.grip[0] = 0; r.tick(); r.in.grip[0] = 1; r.tick(); ok &= r.o.took == KUNAI && r.o.tookHand == 0 && r.S.h[0].held == KUNAI; }    // the left hand at the right hip
    { Rig r; r.at(1, r.pouch); r.in.grip[1] = 0; r.tick(); r.in.grip[1] = 1; r.tick(); ok &= r.o.took == GADGET && r.o.tookHand == 1 && r.S.h[1].held == GADGET; }   // the right hand behind the back
    { Rig r; float m[3]; const float pz[3] = {r.pouch[0], r.hip[1], r.pouch[2]};   // the pouch's place at the hip's height (inside the hip capsule's span)
      for (int k = 0; k < 3; k++) m[k] = r.hip[k] + (pz[k] - r.hip[k]) * 0.10f; ok &= hipDist(r.in, r.c, m, r.hip) < r.c.grabM;   // 0.22.97 beside the body (6.5 cm behind the headset): the hip's
      r.at(1, m); r.in.grip[1] = 0; r.tick(); r.in.grip[1] = 1; r.tick(); ok &= r.o.took == KUNAI;
      Rig q; for (int k = 0; k < 3; k++) m[k] = q.pouch[k]; m[0] += 0.12f; ok &= hipDist(q.in, q.c, m, q.hip) < q.c.grabM && dist3(m, q.pouch) < q.c.pouchGrabM;   // inside both, the pouch nearer
      q.at(0, m); q.in.grip[0] = 0; q.tick(); q.in.grip[0] = 1; q.tick(); ok &= q.o.took == KUNAI; }   /* 0.22.153 test: since 0.22.139 the hip is never within hipInMinM of the middle, so the overlap is right of the pouch, where the 0.22.99 rule gives the kunai */
    // 0.22.60 the hip zone is big and upright: a hand at the real hip 25 cm under the hip point, 20 cm off it sideways, takes; 45 cm off does not (and the pouch behind the back, 23 cm off, stays the pouch's)
    { Rig r; const float low[3] = {r.hip[0], r.hip[1] - 0.25f, r.hip[2]}; r.at(1, low); r.in.grip[1] = 0; r.tick(); r.in.grip[1] = 1; r.tick(); ok &= r.o.took == KUNAI; }
    { Rig r; const float side[3] = {r.hip[0] + 0.20f, r.hip[1] + 0.1f, r.hip[2]}; r.at(1, side); r.in.grip[1] = 0; r.tick(); r.in.grip[1] = 1; r.tick(); ok &= r.o.took == KUNAI; }
    { Rig r; const float farP[3] = {r.hip[0] + 0.45f, r.hip[1], r.hip[2]}; r.at(1, farP); r.in.grip[1] = 0; r.tick(); r.in.grip[1] = 1; r.tick(); ok &= r.o.took == NONE; }
    // 0.22.97 the pouch is a box across the lower back (owner: "I couldn't seem to grab anything from my back"): places the old 15 cm ball missed take a
    // gadget - the middle of the lower back 12 cm behind / 70 cm under the headset, its left side, its right side behind the hip (inside the hip's
    // capsule: behind the back is the pouch's); in front, above it (the shoulders: the bow's arrows) and below it take nothing
    auto take = [](Rig &r, int hd, const float *p) { r.at(hd, p); r.in.grip[hd] = 0; r.tick(); r.in.grip[hd] = 1; r.tick(); return r.o.took; };
    { Rig r; const float p[3] = {0.0f, 1.7f - 0.70f, 0.16f}; ok &= dist3(p, r.pouch) > r.c.pouchGrabM && take(r, 1, p) == GADGET; }
    { Rig r; const float p[3] = {-0.22f, 1.7f - 0.60f, 0.17f}; ok &= take(r, 0, p) == GADGET; }
    { Rig r; const float p[3] = {0.20f, 1.7f - 0.65f, 0.25f}; ok &= hipDist(r.in, r.c, p, r.hip) < r.c.grabM && take(r, 1, p) == GADGET; }   // 0.22.99 deep behind the hip: the pouch
    // 0.22.99 (owner: "I keep grabbing it when trying to grab kunai"): just behind the right hip (18 cm behind the headset) and 12 cm behind it, still in the
    // pouch's old box: the kunai; 12 cm behind in the middle of the back (old box, not the new): nothing from the pouch; the left of the back: the pouch
    { Rig r; const float p[3] = {0.20f, 1.7f - 0.65f, 0.18f}; ok &= pouchBoxDist(r.in, r.c, p) < r.c.pouchEdgeM && take(r, 1, p) == KUNAI; }
    { Rig r; const float p[3] = {0.15f, 1.7f - 0.60f, 0.12f}; ok &= take(r, 1, p) == KUNAI; }
    { Rig r; const float p[3] = {-0.15f, 1.7f - 0.60f, 0.10f}; ok &= take(r, 0, p) == NONE; }
    { Rig r; const float p[3] = {-0.15f, 1.7f - 0.60f, 0.18f}; ok &= take(r, 0, p) == GADGET; }
    { Rig r; r.in.kunai = 0; const float p[3] = {0.20f, 1.7f - 0.65f, 0.18f}; ok &= take(r, 1, p) == GADGET; }   // no kunai: the pouch there
    { Rig r; const float p[3] = {0.0f, 1.7f - 0.20f, 0.18f}; ok &= take(r, 1, p) == NONE; }
    { Rig r; const float p[3] = {-0.10f, 1.7f - 1.0f, 0.18f}; ok &= take(r, 1, p) == NONE; }
    { Rig r; r.c.pouchBox = 0; const float p[3] = {0.0f, 1.7f - 0.70f, 0.16f}; ok &= take(r, 1, p) != GADGET; }   // throw_pouch_box 0: the ball as before (this is the hip's then)
    { Rig r; const float knee[3] = {r.hip[0], r.hip[1] - 0.60f, r.hip[2]}; r.at(1, knee); r.in.grip[1] = 0; r.tick(); r.in.grip[1] = 1; r.tick(); ok &= r.o.took == NONE; }   // the knee: not
    { Rig r; r.at(0, r.hip); r.at(1, r.pouch); r.in.grip[0] = r.in.grip[1] = 0; r.tick(); r.in.grip[0] = r.in.grip[1] = 1; r.tick(); ok &= r.S.h[0].held == KUNAI && r.S.h[1].held == GADGET;   // both at once
      r.in.grip[0] = r.in.grip[1] = 0.1f; r.tick(); ok &= r.o.hand == 0 && r.o.dropped && r.S.h[1].held == GADGET;   // both let go together: one this step ...
      r.tick(); ok &= r.o.hand == 1 && r.o.dropped && r.o.kind == GADGET && r.S.h[1].held == NONE; }   // ... the other the next, not lost
    { Rig r; r.in.bodyFwd[0] = 1; r.in.bodyFwd[2] = 0; float h2[3]; hipPoint(r.in, r.c, h2); ok &= h2[2] > 0.1f; r.at(1, h2); r.in.grip[1] = 0; r.tick(); r.in.grip[1] = 1; r.tick(); ok &= r.o.took == KUNAI; }   // the torso turned right: the hip follows it, not the headset
    { Rig r; r.at(1, r.hip); r.in.grip[1] = 0; r.tick(); r.in.grip[1] = 1; r.tick(); r.in.allowed = false; r.tick(); ok &= r.o.cancelled && !r.o.threw && r.S.h[1].held == NONE; }   // not allowed any more: put away, never thrown
    return ok; }
// tracking lost while holding: put away, never thrown
static inline bool selfTestTracking() { Rig r; r.at(1, r.hip); r.in.grip[1] = 0; r.tick(); r.in.grip[1] = 1; r.tick(); r.in.valid[1] = false; r.tick(); return r.o.cancelled && !r.o.threw && !r.o.dropped && r.S.h[1].held == NONE; }
// the gadget from behind your back: let go without a swing = dropped at your feet (the floor below the hand); lobbed forward at 5 m/s from
// 1.2 m = it lands ahead, where the ballistic arc meets the floor
static inline bool selfTestGadget() {
    bool ok = true; { Rig r; r.at(0, r.pouch); r.in.grip[0] = 0; r.tick(); r.in.grip[0] = 1; r.tick(); ok &= r.o.took == GADGET && r.o.tookHand == 0;
      r.in.grip[0] = 0.2f; r.tick(); ok &= r.o.dropped && r.o.kind == GADGET && fabsf(r.o.landing[1] - r.c.floorY) < 1e-4f && fabsf(r.o.landing[0] - r.pouch[0]) < 1e-3f && fabsf(r.o.landing[2] - r.pouch[2]) < 1e-3f; }
    { Cfg c; const float p[3] = {0, 1.2f, 0}, v[3] = {0, 0, -5.0f}; float o[3]; landing(c, p, v, o); const float t = sqrtf(2 * 1.2f / c.gravity); ok &= fabsf(o[2] + 5.0f * t) < 1e-3f && fabsf(o[0]) < 1e-5f; }
    return ok; }
// 0.22.113 the pouch: a firm tick on entering with an empty hand, then a soft one every pouchHoverS while the hand stays in it
static inline bool selfTestPouchHover() {
    // Empty and unknown inventory must remain silent, including periodic ticks.
    for(int count=-1;count<=0;++count) { Rig empty; empty.in.gadgetCount=count;empty.in.kunai=count;
        empty.at(1,empty.pouch);for(int i=0;i<50;++i){empty.tick();if(empty.o.pulse[1])return false;}
        empty.at(1,empty.hip);for(int i=0;i<50;++i){empty.tick();if(empty.o.pulse[1])return false;}
    }
    Rig r; const float out[3] = {r.pouch[0] - 0.9f, r.pouch[1], r.pouch[2]}; r.at(1, out); r.tick(); bool ok = !r.o.pulse[1];
    r.at(1, r.pouch); r.tick(); ok &= r.o.pulse[1] && fabsf(r.o.pulseAmp[1] - r.c.pouchEnterAmp) < 1e-4f;   // in: the firm tick
    int soft = 0; for (int i = 0; i < 40; i++) { r.tick(); if (r.o.pulse[1]) { soft++; ok &= fabsf(r.o.pulseAmp[1] - r.c.pouchHoverAmp) < 1e-4f; } }   // held there ~0.45 s (rig ticks): soft ticks only
    ok &= soft >= 1 && soft <= 3;
    r.at(1, out); r.tick(); for (int i = 0; i < 40; i++) { r.tick(); ok &= !r.o.pulse[1]; }   // out: nothing
    return ok; }
// the hover tick: once on entering, again only after the hand has left beyond leaveMul x the radius
static inline bool selfTestHover() {
    Rig r; const float out[3] = {r.hip[0] + 0.7f, r.hip[1], r.hip[2]}, edge[3] = {r.hip[0] + 0.3f, r.hip[1], r.hip[2]};
    r.at(1, out); r.tick(); r.at(1, r.hip); r.tick(); bool ok = r.o.pulse[1];
    r.at(1, edge); r.tick(); r.at(1, r.hip); r.tick(); ok &= !r.o.pulse[1];   // 30 cm out (under 1.75 x 22): no second tick
    r.at(1, out); r.tick(); r.at(1, r.hip); r.tick(); ok &= r.o.pulse[1];   // well out and back: ticks again
    return ok; }
// ---- 0.22.80 the estimator (§2): a throw whose follow-through slows down while the grip is still full is measured at its peak, not at the slowing
// tail; the two newest samples (a tracking jump as the hand opens) are left out; the lever arm is clamped; the scale curve
static inline bool takeGadget(Rig &r, int hd) { r.at(hd, r.pouch); r.in.grip[hd] = 0; r.tick(); r.in.grip[hd] = 1; r.tick(); return r.o.took == GADGET && r.S.h[hd].held == GADGET; }
static inline bool selfTestPeakWindow(float *outSp = nullptr) {
    Rig r; bool ok = takeGadget(r, 1); float p[3] = {r.pouch[0], r.pouch[1], r.pouch[2]};
    const float sp[11] = {2, 4, 6, 8, 8, 7, 6, 5, 4, 3.5f, 3};   // up to 8 m/s, then the follow-through slows with the grip held
    for (int i = 0; i < 11; i++) { p[2] -= sp[i] * 0.0111f; r.at(1, p); r.tick(); }
    r.in.grip[1] = 0.6f; p[2] -= 3.0f * 0.0111f; r.at(1, p); r.tick();
    ok &= r.o.threw && r.o.speedRaw > 7.0f && r.o.speedRaw < 8.6f && r.o.dir[2] < -0.95f; if (outSp) *outSp = r.o.speedRaw;
    return ok; }
static inline bool selfTestDeadZone() {
    Rig r; bool ok = takeGadget(r, 1); float p[3] = {r.pouch[0], r.pouch[1], r.pouch[2]};
    for (int i = 0; i < 10; i++) { p[2] -= 5.0f * 0.0111f; r.at(1, p); r.tick(); }
    float g[3] = {p[0], p[1], p[2] + 0.12f}; r.at(1, g); r.tick();   // the last full-grip sample jumps 12 cm back (tracking, the hand opening)
    r.in.grip[1] = 0.6f; r.at(1, p); r.tick();
    ok &= r.o.threw && r.o.dir[2] < -0.95f && r.o.speedRaw > 4.5f && r.o.speedRaw < 5.5f;
    return ok; }
static inline bool selfTestLever(float clamp, float *outSp = nullptr) {
    Rig r; r.c.objOff[2] = -0.3f; r.c.leverClamp = clamp; float a = -6.0f * 0.0111f * 13.0f;   // the wrist turning at 6 rad/s (about x: the object 30 cm out swings up at 1.8 m/s), level at the release
    for (int i = 0; i < 20; i++) { r.in.handQ[1][0] = sinf(0.5f * a); r.in.handQ[1][3] = cosf(0.5f * a); r.tick(); }   // held at the start angle before the take
    bool ok = takeGadget(r, 1); float p[3] = {r.pouch[0], r.pouch[1], r.pouch[2]};
    for (int i = 0; i < 14; i++) { p[2] -= 3.0f * 0.0111f; a += 6.0f * 0.0111f; r.in.handQ[1][0] = sinf(0.5f * a); r.in.handQ[1][1] = 0; r.in.handQ[1][2] = 0; r.in.handQ[1][3] = cosf(0.5f * a); r.at(1, p); r.tick(); }
    r.in.grip[1] = 0.6f; p[2] -= 3.0f * 0.0111f; r.at(1, p); r.tick();   // out: how far the lever arm moved the hand's own 3 m/s (|v - v_hand|)
    if (outSp) { const float v[3] = {r.o.rawDir[0] * r.o.speedRaw, r.o.rawDir[1] * r.o.speedRaw, r.o.rawDir[2] * r.o.speedRaw + 3.0f}; *outSp = len3(v); }
    return ok && r.o.threw; }
static inline bool selfTestLeverAll() {   // the swing adds w x r = 1.8 m/s: clamped to half the hand's 3 m/s (1.5); unclamped (x10) all of it; clamp 0 none
    float a = 0, b = 0, c = 0; const bool ok = selfTestLever(0.5f, &a) && selfTestLever(0.0f, &b) && selfTestLever(10.0f, &c);
    return ok && b < 0.1f && a > 1.3f && a < 1.56f && c > 1.65f && c < 2.0f; }
static inline bool selfTestScale() {
    Cfg c; bool ok = speedScale(c, 2.0f) == 1.0f && speedScale(c, 2.5f) == 1.0f && fabsf(speedScale(c, 3.5f) - 1.15f) < 1e-5f && fabsf(speedScale(c, 10.0f) - 1.15f) < 1e-5f;
    const float m = speedScale(c, 3.0f); ok &= m > 1.0f && m < 1.15f; float last = 1.0f; for (float v = 2.5f; v <= 4.0f; v += 0.05f) { const float f = speedScale(c, v); ok &= f >= last - 1e-6f && f >= 1.0f; last = f; }
    return ok; }
// ---- 0.22.80 the arc (§3)
static inline void raiseFree(Rig &r, int fr, float dy, float fwdM, float sideDeg) { const float a = sideDeg * 0.01745329f; const float q[3] = {r.in.head[0] + sinf(a) * fwdM, r.in.head[1] + dy, r.in.head[2] - cosf(a) * fwdM}; r.at(fr, q); }
static inline bool selfTestArcGesture() {
    bool ok = true;
    { Rig r; ok &= takeGadget(r, 1); raiseFree(r, 0, -0.05f, 0.45f, 0.0f); r.tick(); for (int i = 0; i < 9; i++) { r.tick(); ok &= !r.o.arcShown; }   // ~0.1 s raised and still: not yet
      for (int i = 0; i < 3; i++) r.tick(); ok &= r.o.arcShown && r.o.arcHand == 1;                                                      // 120 ms: shown
      raiseFree(r, 0, -0.6f, 0.3f, 0.0f); r.tick(0.05f); ok &= r.o.arcShown; raiseFree(r, 0, -0.6f, 0.3f, 0.0f); r.tick(0.05f); ok &= r.o.arcShown;   // lowered: 0.1 s on still shown
      r.tick(0.10f); ok &= r.o.arcShown; r.tick(0.06f); ok &= !r.o.arcShown; }                                                           // 0.22.101: 250 ms after: hidden (0.2 s: still shown)
    // 0.22.101 (owner: "lifting my free hand did not cause any aim line to appear"): at shoulder height (25 cm under the eyes), 45 deg to the side, with
    // the hand shaking at 0.6 m/s - shown
    { Rig r; ok &= takeGadget(r, 1); bool any = false; for (int i = 0; i < 30; i++) { raiseFree(r, 0, -0.25f + ((i & 1) ? 0.0066f : 0.0f), 0.45f, 45.0f); r.tick(); any |= r.o.arcShown; } ok &= any; }
    { Rig r; ok &= takeGadget(r, 1); float y = -0.1f; for (int i = 0; i < 30; i++) { y += 0.015f; raiseFree(r, 0, y, 0.45f, 0.0f); r.tick(); ok &= !r.o.arcShown; } }   // rising at 1.35 m/s (a wind-up): never
    { Rig r; ok &= takeGadget(r, 1); for (int i = 0; i < 30; i++) { raiseFree(r, 0, -0.05f, 0.45f, 75.0f); r.tick(); ok &= !r.o.arcShown; } }  // 75 deg to the side: never (0.22.101: 60 deg the limit)
    { Rig r; ok &= takeGadget(r, 1); for (int i = 0; i < 30; i++) { raiseFree(r, 0, -0.4f, 0.45f, 0.0f); r.tick(); ok &= !r.o.arcShown; } }   // below the shoulder (40 cm under the eyes): never
    { Rig r; for (int i = 0; i < 30; i++) { raiseFree(r, 0, -0.05f, 0.45f, 0.0f); r.tick(); ok &= !r.o.arcShown; } }                         // nothing held: never
    { Rig r; r.c.arcMode = 0; ok &= takeGadget(r, 1); for (int i = 0; i < 30; i++) { raiseFree(r, 0, -0.05f, 0.45f, 0.0f); r.tick(); ok &= !r.o.arcShown; } }   // throw_arc_mode 0
    { Rig r; r.in.gadgetSpeed = 0.0f; ok &= takeGadget(r, 1); for (int i = 0; i < 30; i++) { raiseFree(r, 0, -0.05f, 0.45f, 0.0f); r.tick(); ok &= !r.o.arcShown; } }   // the quick-fire class (no speed of its own): never
    return ok; }
// the arc's end: a level hand lobs 35 deg up (11 m/s from 1.2 m: ~12.8 m); the hand pointed 35 deg down throws level (shorter)
static inline float lobRange(float h, float sp, float deg, float g) { const float a = deg * 0.01745329f, vy = sp * sinf(a), vx = sp * cosf(a); const float t = (vy + sqrtf(vy * vy + 2 * g * h)) / g; return vx * t; }
static inline bool selfTestArcEnd(float *outLevel = nullptr) {
    bool ok = true;
    { Rig r; ok &= takeGadget(r, 1); const float hp[3] = {0.2f, 1.2f, -0.3f}; r.at(1, hp); for (int i = 0; i < 14; i++) { raiseFree(r, 0, -0.05f, 0.45f, 0.0f); r.tick(); }
      const float h = 1.2f + r.c.objOff[1] - r.c.floorY; const float want = lobRange(h, 11.0f, 35.0f, 9.81f); const float got = -(r.o.arcEnd[2] - (hp[2] + r.c.objOff[2]));
      ok &= r.o.arcShown && fabsf(got - want) < 0.05f && fabsf(r.o.arcEnd[1] - r.c.floorY) < 1e-4f && got > 11.0f && got < 14.0f; if (outLevel) *outLevel = got;
      ok &= fabsf(angDeg(r.o.arcDir, (const float[3]){0, 0, -1}) - 35.0f) < 0.1f && r.o.arcN >= 2; }
    { Rig r; ok &= takeGadget(r, 1); const float hp[3] = {0.2f, 1.2f, -0.3f}; r.at(1, hp); const float a = -35.0f * 0.01745329f; r.in.handQ[1][0] = sinf(0.5f * a); r.in.handQ[1][3] = cosf(0.5f * a);   // pitched 35 deg down
      for (int i = 0; i < 14; i++) { raiseFree(r, 0, -0.05f, 0.45f, 0.0f); r.tick(); } const float want = lobRange(1.2f - r.c.floorY, 11.0f, 0.0f, 9.81f);
      const float got = sqrtf((r.o.arcEnd[0] - r.o.arcFrom[0]) * (r.o.arcEnd[0] - r.o.arcFrom[0]) + (r.o.arcEnd[2] - r.o.arcFrom[2]) * (r.o.arcEnd[2] - r.o.arcFrom[2]));
      ok &= r.o.arcShown && fabsf(got - want) < 0.15f && got < 7.0f; }
    return ok; }
// the snap: an enemy within 1.5 m of the arc's end, inside the gaze cone, takes the arc (re-solved through its chest); 2 m off, or behind your gaze, does not
static inline bool selfTestArcSnap() {
    bool ok = true; auto run = [&](float offM, float gazeDeg, Out &o, Enemy &e) { Rig r; bool k = takeGadget(r, 1); const float hp[3] = {0.2f, 1.2f, -0.3f}; r.at(1, hp);
        const float gy = gazeDeg * 0.01745329f; r.in.headQ[1] = sinf(-0.5f * gy); r.in.headQ[3] = cosf(-0.5f * gy);
        const float want = lobRange(1.2f + r.c.objOff[1] - r.c.floorY, 11.0f, 35.0f, 9.81f); e.p[0] = hp[0] + offM * 0.7071f; e.p[1] = 1.0f; e.p[2] = hp[2] + r.c.objOff[2] - want + offM * 0.7071f; e.attacking = false; e.id = 5;   // nearer and to the side (within reach)
        for (int i = 0; i < 14; i++) { raiseFree(r, 0, -0.05f, 0.45f, gazeDeg); r.in.t += 0.0111f; r.S.step(r.in, r.c, &e, 1, r.o); } o = r.o; return k; };   // the free hand raised where you look
    { Out o; Enemy e; ok &= run(1.0f, 0.0f, o, e); ok &= o.arcShown && o.arcSnapped && o.arcTarget == 5 && dist3(o.arcEnd, e.p) < 1e-4f;
      const float need = speedFor(o.arcFrom, e.p, o.arcDir, 9.81f); ok &= fabsf(need - o.arcSpeed) < 0.05f && o.arcN >= 2 && dist3(o.arcPts[o.arcN - 1], e.p) < 0.3f; }   // the arc reaches its chest
    { Out o; Enemy e; ok &= run(2.0f, 0.0f, o, e); ok &= o.arcShown && !o.arcSnapped && o.arcTarget == -1; }      // 2 m off: no snap
    { Out o; Enemy e; ok &= run(1.0f, 70.0f, o, e); ok &= o.arcShown && !o.arcSnapped; }                         // you look 70 deg away: no snap
    return ok; }
// the release with the arc shown: a real throw near its line takes the arc's launch exactly; a backwards flick, the physical throw; under the deadzone, a drop
static inline bool selfTestArcRelease() {
    bool ok = true; auto prep = [&](Rig &r) { bool k = takeGadget(r, 1); const float hp[3] = {0.2f, 1.2f, -0.3f}; r.at(1, hp); for (int i = 0; i < 14; i++) { raiseFree(r, 0, -0.05f, 0.45f, 0.0f); r.tick(); } return k && r.o.arcShown; };
    { Rig r; ok &= prep(r); Out a = r.o; float p[3] = {0.2f, 1.2f, -0.3f}; for (int i = 0; i < 8; i++) { p[2] -= 6.0f * 0.0111f; p[1] += 2.0f * 0.0111f; r.at(1, p); r.tick(); }
      r.in.grip[1] = 0.6f; r.tick(); ok &= r.o.threw && r.o.usedArc && dist3(r.o.dir, r.S.arc.snap.arcDir) < 1e-6f && r.o.speed == r.S.arc.snap.arcSpeed && dist3(r.o.landing, r.S.arc.snap.arcEnd) < 1e-6f;
      ok &= fabsf(r.o.speed - 11.0f) < 1e-4f && angDeg(r.o.dir, a.arcDir) < 3.0f; }
    { Rig r; ok &= prep(r); float p[3] = {0.2f, 1.2f, -0.3f}; for (int i = 0; i < 8; i++) { p[2] += 6.0f * 0.0111f; r.at(1, p); r.tick(); }   // a backwards flick
      r.in.grip[1] = 0.6f; r.tick(); ok &= r.o.threw && !r.o.usedArc && r.o.dir[2] > 0.9f; }
    { Rig r; ok &= prep(r); float p[3] = {0.2f, 1.2f, -0.3f}; for (int i = 0; i < 8; i++) { p[2] -= 0.8f * 0.0111f; r.at(1, p); r.tick(); }   // a half-hearted push (0.8 m/s)
      r.in.grip[1] = 0.6f; r.tick(); ok &= r.o.dropped && !r.o.usedArc && !r.o.threw; }
    return ok; }
// cycling: Y next, X previous, wrapping, one step per press, only while a gadget is held; cycleNext on its own
static inline bool selfTestCycle() {
    bool ok = true; const int L[5] = {1, 2, 3, 4, 5};
    ok &= cycleNext(L, 5, 2, 1) == 3 && cycleNext(L, 5, 2, -1) == 1 && cycleNext(L, 5, 5, 1) == 1 && cycleNext(L, 5, 1, -1) == 5 && cycleNext(L, 5, 9, 1) == 1 && cycleNext(L, 0, 2, 1) == 0;
    { const int L2[2] = {2, 4}; ok &= cycleNext(L2, 2, 4, 1) == 2 && cycleNext(L2, 2, 2, -1) == 4; }   // the empty / locked ones not in the list: skipped
    { Rig r; r.in.gadgetKind = 2; r.in.btnY = true; r.tick(); ok &= r.o.cycleTo == 0; r.in.btnY = false; r.tick();   // nothing held: no cycling
      ok &= takeGadget(r, 1); r.in.btnY = true; r.tick(); ok &= r.o.cycleTo == 3; r.tick(); ok &= r.o.cycleTo == 0;   // one step per press
      r.in.btnY = false; r.tick(); r.in.gadgetKind = 3; r.in.btnX = true; r.tick(); ok &= r.o.cycleTo == 2; r.in.btnX = false; r.tick();
      r.in.gadgetKind = 5; r.in.btnY = true; r.tick(); ok &= r.o.cycleTo == 1; r.in.btnY = false; r.tick(); }        // wraps
    { Rig r; r.c.cycleMode = 0; r.in.gadgetKind = 2; ok &= takeGadget(r, 1); r.in.btnY = true; r.tick(); ok &= r.o.cycleTo == 0; }   // throw_cycle_buttons 0
    return ok; }
// 0.22.92 the quick throwables at the hip: the hip gives the quick selection (the kunai, or a sticky / smoke bomb as a gadget held from the hip);
// X / Y while one from the hip is held cycle the quick list (the held kind switches with it, reported as a take); the pouch cycles its own list;
// quickN 0: the hip gives the kunai as before
static inline bool takeHip(Rig &r, int hd) { r.at(hd, r.hip); r.in.grip[hd] = 0; r.tick(); r.in.grip[hd] = 1; r.tick(); return r.o.took != NONE; }
static inline bool selfTestQuickHip() {
    bool ok = true; auto setQ = [](Rig &r, int k) { r.in.quickN = 3; r.in.quickList[0] = QK_KUNAI; r.in.quickList[1] = 2; r.in.quickList[2] = 1; r.in.quickKind = k; r.in.quickCount = 4; r.in.quickSpeed = 25.0f;
        r.in.gadgetN = 3; r.in.gadgetList[0] = 3; r.in.gadgetList[1] = 4; r.in.gadgetList[2] = 5; r.in.gadgetKind = 3; };
    { Rig r; setQ(r, QK_KUNAI); ok &= takeHip(r, 1) && r.o.took == KUNAI && r.S.h[1].src == 0; }                                   // the kunai selected: a kunai
    { Rig r; setQ(r, 2); ok &= takeHip(r, 1) && r.o.took == GADGET && r.S.h[1].held == GADGET && r.S.h[1].src == 0;                // the sticky bomb selected: a gadget from the hip
      r.in.btnY = true; r.tick(); ok &= r.o.quickTo == 1 && r.o.cycleTo == 0 && r.o.took == GADGET && r.o.tookCycle; r.in.quickKind = 1; r.tick(); ok &= r.o.quickTo == 0; r.in.btnY = false; r.tick();   /* one step per press */   // Y: the smoke bomb (the pouch's list untouched)
      r.in.quickKind = 1; r.in.btnY = true; r.tick(); ok &= r.o.quickTo == QK_KUNAI && r.S.h[1].held == KUNAI && r.o.took == KUNAI; r.in.btnY = false; r.tick();   // Y again: the kunai, wrapping - the held kind switches
      r.in.quickKind = QK_KUNAI; r.in.btnX = true; r.tick(); ok &= r.o.quickTo == 1 && r.S.h[1].held == GADGET; r.in.btnX = false; r.tick(); }   // X: back to the smoke bomb
    { Rig r; setQ(r, 2); r.in.quickCount = 0; r.at(1, r.hip); r.in.grip[1] = 0; r.tick(); r.in.grip[1] = 1; r.tick(); ok &= r.o.took == NONE; }   // none in stock: nothing taken
    { Rig r; setQ(r, QK_KUNAI); ok &= takeGadget(r, 1) && r.S.h[1].src == 1; r.in.btnY = true; r.tick(); ok &= r.o.cycleTo == 4 && r.o.quickTo == 0; r.in.btnY = false; r.tick(); }   // the pouch: its own (aimed) list
    { Rig r; ok &= takeHip(r, 1) && r.o.took == KUNAI; r.in.btnY = true; r.tick(); ok &= r.o.quickTo == 0 && r.o.cycleTo == 0 && r.S.h[1].held == KUNAI; }   // off (quickN 0): the kunai, no cycling at the hip
    return ok; }
// 0.22.97 (owner: "make sure X and Y don't do anything while throwables are held BESIDES cycling the throwables / kunai"): while anything thrown is in
// a hand the game gets neither X nor Y (the kunai too - 0.22.80 held them back for a gadget only); a button already down when the throwable is taken
// or let go stays held back until it is released, so the game never sees half a press (a heal / the wheel / an attack as you put one back)
struct XYGate { bool latch[2] = {false, false};
    void step(bool x, bool y, bool held, bool &xo, bool &yo) { const bool in[2] = {x, y}; bool o[2];
        for (int i = 0; i < 2; i++) { if (!in[i]) latch[i] = false; else if (held) latch[i] = true; o[i] = in[i] && !held && !latch[i]; } xo = o[0]; yo = o[1]; } };
static inline bool selfTestXYGate() {
    bool ok = true, x = false, y = false; XYGate g;
    g.step(true, false, false, x, y); ok &= x && !y;              // nothing held: X goes through
    g.step(false, false, false, x, y); g.step(false, true, true, x, y); ok &= !x && !y;   // held: Y held back
    g.step(false, true, false, x, y); ok &= !y;                   // let go with Y still down: still held back
    g.step(false, false, false, x, y); g.step(false, true, false, x, y); ok &= y;   // released, pressed again: it goes through
    g.step(true, false, false, x, y); ok &= x; g.step(true, false, true, x, y); ok &= !x;   // X down, then a take: held back at once ...
    g.step(true, false, false, x, y); ok &= !x; g.step(false, false, false, x, y); g.step(true, false, false, x, y); ok &= x;   // ... until let go
    return ok; }
// 0.22.96 (review 0.22.95) one ghost weapon at a time: the held model and its kind are one for both hands, so the other hand takes no second gadget
// (not from the pouch, not a sticky / smoke bomb from the hip) and a hip cycle does not turn its kunai into one - a kunai is still taken
static inline bool selfTestOneGadget() {
    bool ok = true; auto setQ = [](Rig &r, int k) { r.in.quickN = 3; r.in.quickList[0] = QK_KUNAI; r.in.quickList[1] = 2; r.in.quickList[2] = 1; r.in.quickKind = k; r.in.quickCount = 4; r.in.quickSpeed = 25.0f;
        r.in.gadgetN = 3; r.in.gadgetList[0] = 3; r.in.gadgetList[1] = 4; r.in.gadgetList[2] = 5; r.in.gadgetKind = 3; };
    { Rig r; setQ(r, 2); ok &= takeGadget(r, 0); r.at(1, r.pouch); r.in.grip[1] = 0; r.tick(); r.in.grip[1] = 1; r.tick(); ok &= r.o.took == NONE && r.S.h[1].held == NONE; }   // the pouch: not a second
    { Rig r; setQ(r, 2); ok &= takeGadget(r, 0); ok &= !takeHip(r, 1) && r.S.h[1].held == NONE; }                                        // a sticky bomb from the hip: not either
    { Rig r; setQ(r, QK_KUNAI); ok &= takeGadget(r, 0); ok &= takeHip(r, 1) && r.o.took == KUNAI && r.S.h[1].held == KUNAI;              // a kunai: yes
      r.in.btnY = true; r.tick(); ok &= r.o.quickTo == 0 && r.S.h[1].held == KUNAI && r.S.h[0].held == GADGET; r.in.btnY = false; r.tick(); }   // and Y does not make it a gadget
    { Rig r; setQ(r, 2); ok &= takeHip(r, 1) && r.S.h[1].held == GADGET; r.at(0, r.pouch); r.in.grip[0] = 0; r.tick(); r.in.grip[0] = 1; r.tick(); ok &= r.S.h[0].held == NONE; }   // the other way round
    { Rig r; setQ(r, 2); r.at(0, r.pouch); r.at(1, r.pouch); r.in.grip[0] = r.in.grip[1] = 0; r.tick(); r.in.grip[0] = r.in.grip[1] = 1; r.tick();   // both at once: one
      ok &= (r.S.h[0].held == GADGET) != (r.S.h[1].held == GADGET); }
    { Rig r; setQ(r, 2); ok &= takeGadget(r, 0); r.in.grip[0] = 0.1f; r.tick(); r.tick(); ok &= r.S.h[0].held == NONE; r.at(1, r.pouch); r.in.grip[1] = 0; r.tick(); r.in.grip[1] = 1; r.tick(); ok &= r.S.h[1].held == GADGET; }   // put back: the other hand may
    return ok; }
// a gadget at the enemy you meant: its speed raised toward the arc that reaches it (at most x1.25), never lowered
static inline bool selfTestSpeedAssist() {
    bool ok = true; auto run = [&](float mps, float upDeg, float distM, float dy, Out &o) { Rig r; r.c.scaleMax = 1.0f; bool k = takeGadget(r, 1); float p[3] = {0.2f, 1.2f, -0.3f}; r.at(1, p); for (int i = 0; i < 12; i++) r.tick();
        const float ua = upDeg * 0.01745329f; for (int i = 0; i < 8; i++) { p[2] -= mps * cosf(ua) * 0.0111f; p[1] += mps * sinf(ua) * 0.0111f; r.at(1, p); r.tick(); }
        Enemy e; e.p[0] = p[0]; e.p[1] = p[1] + dy; e.p[2] = p[2] - distM; e.attacking = false; e.id = 2; r.in.grip[1] = 0.6f; r.in.t += 0.0111f; r.S.step(r.in, r.c, &e, 1, r.o); o = r.o; return k; };
    { Out o; ok &= run(4.0f, 15.0f, 10.0f, 2.0f, o); ok &= o.threw && o.targetId == 2 && o.speed > o.speedRaw * 1.01f && fabsf(o.speed - o.speedRaw * 1.25f) < 1e-3f; }   // 4 m/s at 15 deg up, 10 m out: raised, capped at x1.25
    { Out o; ok &= run(16.0f, 10.0f, 8.0f, -0.3f, o); ok &= o.threw && o.targetId == 2 && fabsf(o.speed - o.speedRaw) < 1e-4f; }                                       // 16 m/s, 8 m out: long enough - kept
    return ok; }
// 0.22.82 the held ghost weapon's model in your hand: its grip in the controller's grip frame (rows forward / left / up, position), forward / left / up
// cm and yaw (about up) / pitch (about left) / roll (about forward) degrees; the left hand gets it mirrored across the grip's left axis (a proper
// rotation: S R S, the offset's left part negated). Out: the model's world matrix, row-vector (rows = its axes, row 3 = position), u units per cm.
struct Grip { float fwdCm = 0.0f, leftCm = 0.0f, upCm = 0.0f, yawDeg = 0.0f, pitchDeg = 0.0f, rollDeg = 0.0f; };
static inline void gripPlace(const float *G, const Grip &g, bool left, float u, float *m) {
    const float d2r = 0.0174532925f, cy = cosf(g.yawDeg * d2r), sy = sinf(g.yawDeg * d2r), cp = cosf(g.pitchDeg * d2r), sp = sinf(g.pitchDeg * d2r), cr = cosf(g.rollDeg * d2r), sr = sinf(g.rollDeg * d2r);
    const float Rz[3][3] = {{cy, sy, 0}, {-sy, cy, 0}, {0, 0, 1}}, Ry[3][3] = {{cp, 0, -sp}, {0, 1, 0}, {sp, 0, cp}}, Rx[3][3] = {{1, 0, 0}, {0, cr, sr}, {0, -sr, cr}};   // rows: the model's axes in grip coordinates
    float A[3][3], R[3][3]; for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) { A[i][j] = 0; for (int k = 0; k < 3; k++) A[i][j] += Rx[i][k] * Ry[k][j]; }
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) { R[i][j] = 0; for (int k = 0; k < 3; k++) R[i][j] += A[i][k] * Rz[k][j]; }
    float t[3] = {g.fwdCm, g.leftCm, g.upCm};
    if (left) { for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) if ((i == 1) != (j == 1)) R[i][j] = -R[i][j]; t[1] = -t[1]; }
    for (int i = 0; i < 3; i++) { for (int c = 0; c < 3; c++) m[i * 4 + c] = R[i][0] * G[c] + R[i][1] * G[4 + c] + R[i][2] * G[8 + c]; m[i * 4 + 3] = 0.0f; }
    for (int c = 0; c < 3; c++) m[12 + c] = G[12 + c] + (t[0] * G[c] + t[1] * G[4 + c] + t[2] * G[8 + c]) * u; m[15] = 1.0f; }
static inline bool selfTestGripPlace() {
    bool ok = true; const float G[16] = {0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, 10, 20, 30, 1};   // forward +y, left -x, up +z, at (10, 20, 30)
    auto nr = [](const float *a, float x, float y, float z) { return fabsf(a[0] - x) < 1e-4f && fabsf(a[1] - y) < 1e-4f && fabsf(a[2] - z) < 1e-4f; };
    auto rigid = [](const float *m) { float d = 0; for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) { float x = 0; for (int c = 0; c < 3; c++) x += m[i * 4 + c] * m[j * 4 + c]; d += fabsf(x - (i == j ? 1.0f : 0.0f)); }
        const float det = m[0] * (m[5] * m[10] - m[6] * m[9]) - m[1] * (m[4] * m[10] - m[6] * m[8]) + m[2] * (m[4] * m[9] - m[5] * m[8]); return d < 1e-4f && fabsf(det - 1.0f) < 1e-4f; };
    float m[16]; Grip g;
    gripPlace(G, g, false, 1.0f, m); ok &= nr(m, 0, 1, 0) && nr(m + 4, -1, 0, 0) && nr(m + 8, 0, 0, 1) && nr(m + 12, 10, 20, 30);   // nothing: the grip itself
    g.fwdCm = 5; g.leftCm = 2; g.upCm = 1; gripPlace(G, g, false, 1.0f, m); ok &= nr(m + 12, 8, 25, 31);                                   // 5 forward (+y), 2 left (-x), 1 up
    gripPlace(G, g, true, 1.0f, m); ok &= nr(m + 12, 12, 25, 31) && nr(m + 4, -1, 0, 0) && rigid(m);                                      // left hand: the offset's left part mirrored (no turn: the rows as the grip's)
    gripPlace(G, g, false, 2.0f, m); ok &= nr(m + 12, 6, 30, 32);                                                                            // units per cm
    Grip y; y.yawDeg = 90; gripPlace(G, y, false, 1.0f, m); ok &= nr(m, -1, 0, 0) && rigid(m);                                              // yaw 90: forward turns to left
    Grip p; p.pitchDeg = 90; gripPlace(G, p, false, 1.0f, m); ok &= nr(m, 0, 0, -1) && rigid(m);                                            // pitch 90 about left: forward turns down
    Grip r; r.rollDeg = 90; gripPlace(G, r, false, 1.0f, m); ok &= nr(m + 4, 0, 0, 1) && nr(m, 0, 1, 0) && rigid(m);                     // roll 90 about forward: left turns up
    Grip pr; pr.pitchDeg = 90; pr.rollDeg = 90; gripPlace(G, pr, false, 1.0f, m); ok &= nr(m, 0, 0, -1) && nr(m + 4, 0, 1, 0) && rigid(m);   // yaw, then pitch, then roll (each about the turned model): pitch 90 + roll 90 = forward down, left forward
    Grip c; c.yawDeg = 30; c.pitchDeg = -20; c.rollDeg = 45; gripPlace(G, c, false, 1.0f, m); ok &= rigid(m); float ml[16]; gripPlace(G, c, true, 1.0f, ml); ok &= rigid(ml)
        && fabsf(ml[1] - m[1]) < 1e-4f && fabsf(ml[0] + m[0]) < 1e-4f;   // mirrored: the forward row's left part (-x here) flips, its forward part (y) kept
    return ok; }
// 0.22.89 the kunai's model (the game's Mongol throwing dagger, gotvr.cpp kmod): there is one model, so one hand shows it. A hand gets it when it TAKES a
// kunai (held now, not held last tick) and the model is ready, the right hand first when both take at once; it keeps it while it holds that kunai.
// 0.22.91 (review BOMB_MODELS_AND_UI_REVIEW 6): when the model's hand lets go and the other hand still holds a kunai, the model moves to that hand (it
// was the stand-in there); a hand already holding when the model becomes ready gets it too. Out: the hand (-1 none), and hide = it was shown and is not now.
struct KModel { int hand = -1; bool shown = false; bool was[2] = {false, false}; };
struct KStep { int hand = -1; bool show = false, hide = false; };
static inline KStep kmodelStep(KModel &s, bool heldL, bool heldR, bool ready) {
    const bool h[2] = {heldL, heldR}; KStep o;
    if (s.hand >= 0 && (!h[s.hand] || !ready)) s.hand = -1;
    if (s.hand < 0 && ready) for (int i = 1; i >= 0; i--) if (h[i] && !s.was[i]) { s.hand = i; break; }
    if (s.hand < 0 && ready) for (int i = 1; i >= 0; i--) if (h[i]) { s.hand = i; break; }   // 0.22.91 no take: a hand still holding
    s.was[0] = heldL; s.was[1] = heldR;
    o.hand = s.hand; o.show = s.hand >= 0; o.hide = !o.show && s.shown; s.shown = o.show; return o; }
static inline bool selfTestKModel() {
    bool ok = true; KModel s; KStep o;
    o = kmodelStep(s, false, true, false); ok &= o.hand == -1 && !o.show && !o.hide;      // not ready: the right hand's take gets no model (the stand-in)
    o = kmodelStep(s, false, true, true); ok &= o.hand == 1 && o.show;                     // 0.22.91 ready later in the same hold: the holding hand gets it
    o = kmodelStep(s, false, false, true); ok &= o.hand == -1 && o.hide;
    o = kmodelStep(s, false, true, true); ok &= o.hand == 1 && o.show && !o.hide;          // the right hand takes: the model there
    o = kmodelStep(s, true, true, true); ok &= o.hand == 1;                                // the left hand takes too: it stays in the right
    o = kmodelStep(s, true, false, true); ok &= o.hand == 0 && o.show && !o.hide;          // 0.22.91 the right hand throws: the model moves to the left hand's kunai
    o = kmodelStep(s, true, false, true); ok &= o.hand == 0 && !o.hide;
    o = kmodelStep(s, false, false, true); ok &= o.hand == -1 && o.hide;                   // the left throws too: hidden once
    o = kmodelStep(s, true, false, true); ok &= o.hand == 0 && o.show;                     // the left hand takes a new one: the model there
    o = kmodelStep(s, true, false, false); ok &= o.hand == -1 && o.hide;                   // the model gone (a reload): hidden, none
    o = kmodelStep(s, false, false, true); KModel b; o = kmodelStep(b, true, true, true); ok &= o.hand == 1;   // both take at once: the right hand
    return ok; }
// 0.22.89 (owner: "reuse all the grip keys and have them act on the currently held object only"): one press of a grip key on a held model's grip -
// forward / back / right / left / up / down 1 cm (kept within 30 cm), pitch / yaw / roll 5 degrees (kept within -180..180), or back to the default.
enum GripKey { GK_FWD, GK_BACK, GK_RIGHT, GK_LEFT, GK_UP, GK_DOWN, GK_PITCH_UP, GK_PITCH_DOWN, GK_YAW_LEFT, GK_YAW_RIGHT, GK_ROLL_LEFT, GK_ROLL_RIGHT, GK_RESET, GK_N };
static inline Grip gripNudge(const Grip &g0, int key, const Grip &def) {
    Grip g = g0; auto cm = [](float &v, float d) { v = fmaxf(-30.0f, fminf(30.0f, v + d)); }; auto deg = [](float &v, float d) { v += d; if (v > 180.0f) v -= 360.0f; if (v < -180.0f) v += 360.0f; };
    switch (key) {
        case GK_FWD: cm(g.fwdCm, 1.0f); break; case GK_BACK: cm(g.fwdCm, -1.0f); break; case GK_RIGHT: cm(g.leftCm, -1.0f); break; case GK_LEFT: cm(g.leftCm, 1.0f); break;
        case GK_UP: cm(g.upCm, 1.0f); break; case GK_DOWN: cm(g.upCm, -1.0f); break;
        case GK_PITCH_UP: deg(g.pitchDeg, -5.0f); break; case GK_PITCH_DOWN: deg(g.pitchDeg, 5.0f); break;   // pitch is about the left axis: + turns forward down
        case GK_YAW_LEFT: deg(g.yawDeg, 5.0f); break; case GK_YAW_RIGHT: deg(g.yawDeg, -5.0f); break;         // yaw about up: + turns forward to the left
        case GK_ROLL_LEFT: deg(g.rollDeg, -5.0f); break; case GK_ROLL_RIGHT: deg(g.rollDeg, 5.0f); break;
        case GK_RESET: g = def; break; default: break; }
    return g; }
static inline bool selfTestGripNudge() {
    bool ok = true; Grip d; d.fwdCm = 5.0f; Grip g = d;
    g = gripNudge(g, GK_FWD, d); ok &= g.fwdCm == 6.0f && g.leftCm == 0.0f;
    g = gripNudge(g, GK_RIGHT, d); ok &= g.leftCm == -1.0f; g = gripNudge(g, GK_LEFT, d); g = gripNudge(g, GK_LEFT, d); ok &= g.leftCm == 1.0f;
    g = gripNudge(g, GK_UP, d); ok &= g.upCm == 1.0f; g = gripNudge(g, GK_DOWN, d); g = gripNudge(g, GK_DOWN, d); ok &= g.upCm == -1.0f;
    g = gripNudge(g, GK_BACK, d); ok &= g.fwdCm == 5.0f;
    g = gripNudge(g, GK_PITCH_DOWN, d); ok &= g.pitchDeg == 5.0f; g = gripNudge(g, GK_PITCH_UP, d); g = gripNudge(g, GK_PITCH_UP, d); ok &= g.pitchDeg == -5.0f;
    g = gripNudge(g, GK_YAW_LEFT, d); ok &= g.yawDeg == 5.0f; g = gripNudge(g, GK_YAW_RIGHT, d); ok &= g.yawDeg == 0.0f;
    g = gripNudge(g, GK_ROLL_RIGHT, d); ok &= g.rollDeg == 5.0f; g = gripNudge(g, GK_ROLL_LEFT, d); ok &= g.rollDeg == 0.0f;
    Grip f = d; for (int i = 0; i < 40; i++) f = gripNudge(f, GK_FWD, d); ok &= f.fwdCm == 30.0f;          // kept within 30 cm
    Grip r = d; r.yawDeg = 178.0f; r = gripNudge(r, GK_YAW_LEFT, d); ok &= fabsf(r.yawDeg + 177.0f) < 1e-4f;   // wrapped
    g = gripNudge(g, GK_RESET, d); ok &= g.fwdCm == 5.0f && g.leftCm == 0.0f && g.upCm == 0.0f && g.pitchDeg == 0.0f && g.yawDeg == 0.0f && g.rollDeg == 0.0f;
    Grip u = gripNudge(d, GK_N, d); ok &= u.fwdCm == 5.0f;                                                   // no key: unchanged
    return ok; }
// A forward toss below LOCAL zero must be the same throw after an
// arbitrary shift of the tracking origin, also with the other hand busy.
static inline bool selfTestRoomThrow() {
    for (float hz : {60.f,72.f,80.f,90.f,120.f,144.f}) for (int hd=0;hd<2;++hd)
    for (bool busy : {false,true}) for (float vy : {-2.3f,0.f,2.f}) {
        float reference=0;
        for (float floorY : {0.f,-1.682f,-2.42f,.75f}) {
            Rig r; r.in.head[1]=floorY+1.69f;
            RoomFloor ground{floorY,7,100};
            r.c.floorY=ground.resolve(r.in.head[1],7,120);
            r.in.gadgetGravity=12.6f;
            r.in.handFree[1-hd]=!busy;
            r.in.hand[1-hd][1]=floorY+.9f;
            pouchPoint(r.in,r.c,r.pouch);
            if (!takeGadget(r,hd)) return false;
            const float dt=1.f/hz;
            for(int i=0;i<24;++i) {
                const float t=float(i-23)*dt;
                float p[3]={hd?.2f:-.2f,floorY+1.5f+vy*t,-.6f-7.f*t};
                r.at(hd,p);r.tick(dt);
            }
            r.in.grip[hd]=.1f;r.tick(dt);
            const auto &o=r.o;
            const float travel=o.from[2]-o.landing[2];
            if(!o.threw || o.kind!=GADGET || o.hand!=hd || o.usedArc ||
               !(travel>2.f) || fabsf(o.landing[1]-floorY)>.001f) return false;
            if (floorY==0.f) reference=travel;
            else if (!(fabsf(reference-travel)<.002f)) return false;
        }
    }
    const RoomFloor stale{.5f,3,100};
    return !stale.usable(1.6f,3,600) && !stale.usable(1.6f,4,101)
        && !stale.usable(0,3,101) && fabsf(stale.resolve(.008f,4,101)+1.682f)<.001f;
}
static inline bool selfTest() { return selfTestRoomThrow() && selfTestFlick() && selfTestCarryDrop() && selfTestJiggle() && selfTestAssist() && selfTestBusyHand() && selfTestStock() && selfTestZones() && selfTestHover() && selfTestPouchHover() && selfTestTracking() && selfTestGadget() && selfTestDirect()
    && selfTestPeakWindow() && selfTestDeadZone() && selfTestScale() && selfTestArcGesture() && selfTestArcEnd() && selfTestArcSnap() && selfTestArcRelease() && selfTestCycle() && selfTestSpeedAssist() && selfTestLeverAll() && selfTestGripPlace(); }
} // namespace thr

// 0.22.61 the held kunai's spin blur (gotvr.cpp sweepSet): the launched kunai's only visual is a spin-blur stand-in whose render variable VAR is the
// angle the blur sweeps (the kunai's 35 = the full disc, 0 = nothing drawn). While held it is 0 (unless keepBlur); the game's value, remembered from
// the first held kunai, is put back once it is thrown or put away. Nothing is written when nothing changes, and an unknown value is never invented.
namespace ksweep {
static const unsigned long long VAR = 0x0027aaad7f5b9698ull;
struct R { float v, orig; bool write; };
static inline R step(float cur, float orig, bool holding, bool keepBlur) {
    if (!std::isfinite(cur)) return {cur, orig, false};
    if (holding) { if (keepBlur) return {cur, orig, false}; const float o = cur > 0.0f ? cur : orig; return {0.0f, o, cur != 0.0f}; }
    if (cur == 0.0f && orig > 0.0f) return {orig, orig, true};
    return {cur, orig, false}; }
static inline bool selfTest() {
    bool ok = true;
    { R r = step(35.0f, 0.0f, true, false); ok &= r.write && r.v == 0.0f && r.orig == 35.0f; }   // taken: the disc hidden, the game's value kept
    { R r = step(0.0f, 35.0f, true, false); ok &= !r.write && r.orig == 35.0f; }                 // held on: nothing to write, the value not lost
    { R r = step(0.0f, 35.0f, false, false); ok &= r.write && r.v == 35.0f; }                   // thrown / put away: the game's value back
    { R r = step(35.0f, 35.0f, false, false); ok &= !r.write; }                                 // already the game's: untouched
    { R r = step(0.0f, 0.0f, false, false); ok &= !r.write && r.v == 0.0f; }                    // never known: nothing invented
    { R r = step(35.0f, 0.0f, true, true); ok &= !r.write && r.v == 35.0f; }                    // throw_kunai_in_hand_blur 1: the game's disc kept
    { R r = step(NAN, 35.0f, true, false); ok &= !r.write; }                                    // not a number: left alone
    return ok; }
} // namespace ksweep

