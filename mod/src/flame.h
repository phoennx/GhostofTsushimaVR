// flame.h - GoTVR 0.22.65: Way of the Flame in VR - the left hand drags along the drawn blade to light it. Pure, self-tested.
// docs/WAY_OF_THE_FLAME_BRIEF.md Ã‚Â§2 / Ã‚Â§4; the game's side from the flat research of 0.22.65 (docs/research/way-of-the-flame-r0-r1.md):
//  - Way of the Flame is quick-fire kind 21 (the global 0x1CE2D44; the game's wheel: hold RT, D-pad right); its oil is inventory item 18
//    (capacity Jin+0x40D8[18]); the quick-fire press (RB) launches Jin's ignite action 0xF936B79680F1D22C (input path), the script pays one oil
//    (0xCF8000 item 18, -1) and starts the fire on the sword entity (class 24, on joint 637) at +656 ms; the action stops at ~1330 ms
// Owner: "grip the blade with the LEFT hand, drag the hand along the blade -> the sword ignites; the left hand then detaches".
// Units: cm (the glue converts); t in ms.
#pragma once
#include <cmath>
#include <cstdint>
#include <initializer_list>

namespace flm {
typedef unsigned long long u64;
// 0.22.67 guardCm 4.5 (the fist's half width, sword.h handHalfCm) + hystCm 2: the owner's headset run gripped the blade 7-12 cm past the REAL guard;
// the glue now passes the real guard (0.22.65-66 passed the rail's origin, 17.5 cm up the blade, so only 28-44 cm past the guard could be taken)
// 0.22.104 (owner: "when I go to apply fire to the blade, my hand keeps falling through as I slide it along - keep the hand locked on the blade even when the
// controller isn't as close to it"): once the blade is taken the hand stays on it until the grip opens or the controller is holdCm (40) off its line - the
// 10 cm leave and the 1.5 s limit let go of a slow or loose slide; holdMs 0 = no time limit (flame_hold_cm / flame_hold_ms)
struct Cfg { float grabCm = 6.0f, leaveCm = 10.0f, dragCm = 25.0f, guardCm = 4.5f, tipCm = 5.0f, hystCm = 2.0f; int dragMs = 1500; float gripOn = 0.65f, gripOff = 0.35f; float holdCm = 40.0f; int holdMs = 0; };
struct In {
    float hand[3] = {0, 0, 0}; float grip = 0.0f; bool handOk = false;   // the left controller's grip point (cm) and squeeze
    float guard[3] = {0, 0, 0}, tip[3] = {0, 0, 0};                       // the drawn blade (cm)
    bool drawnInRight = false, twoHand = false, onSheathRail = false, onWipeRail = false, riding = false, lit = false, available = false; u64 t = 0; };
// The insertion probe is intentionally shorter than the visible blade.
// Use the same guard-to-tip length as the tutorial, in controller centimetres.
static inline void bladeTip(float *tip, const float *guard, const float *towardHilt, float bladeCm) {
    for (int i = 0; i < 3; ++i) tip[i] = guard[i] - towardHilt[i] * bladeCm;
}
struct Out { bool reserve = false; bool onRail = false, ignite = false, released = false, refused = false, bladeHeld = false;   /* bladeHeld (0.22.67): the left grip closed on the blade (on the rail or not) - no stance moves */ float p = 0.0f, perp = 0.0f, along = 0.0f; float railPos[3] = {0, 0, 0}; float pulseL = 0.0f, pulseR = 0.0f; const char *ev = ""; };
struct Sys {
    int st = 0; float s0 = 0.0f, p = 0.0f; u64 t0 = 0; bool gripWas = false;
    u64 requestUntil = 0;
    void cancel() { *this = Sys{}; gripWas = true; }
    void step(const In &in, const Cfg &c, Out &o) {
        o = Out{};
        const bool gripNow = in.handOk && in.grip > (gripWas ? c.gripOff : c.gripOn);
        const bool press = gripNow && !gripWas;
        gripWas = !in.handOk || gripNow; // Reacquiring tracking isn't a squeeze.
        const bool can = in.available && !in.lit && in.drawnInRight && !in.twoHand && !in.onSheathRail && !in.onWipeRail && !in.riding && in.handOk;
        float d[3] = {in.tip[0] - in.guard[0], in.tip[1] - in.guard[1], in.tip[2] - in.guard[2]}; const float L = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (!(L >= 20.0f)) { requestUntil = 0; if (st) { st = 0; o.released = true; o.ev = "the blade is not known - let go"; } return; }
        for (float &v : d) v /= L;
        const float h[3] = {in.hand[0] - in.guard[0], in.hand[1] - in.guard[1], in.hand[2] - in.guard[2]}; const float s = h[0] * d[0] + h[1] * d[1] + h[2] * d[2];
        const float q[3] = {h[0] - d[0] * s, h[1] - d[1] * s, h[2] - d[2] * s}; const float perp = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]); o.perp = perp; o.along = s;
        o.bladeHeld = st == 1 || (in.drawnInRight && gripNow && perp <= c.leaveCm && s >= 0.0f && s <= L);
        if (st == 0) {
            // Accept a palm near the steel, keeping the hilt and tip exclusions.
            // A squeeze just outside it gets one short approach window. Crossing
            // from the hilt, carrying another item or losing tracking cancels it.
            const float grab = c.grabCm + fminf(2.f, fmaxf(0.f, c.leaveCm - c.grabCm));
            const bool closeToBlade = can && s >= c.guardCm + c.hystCm && s <= L - c.tipCm && perp <= grab + 4.f;
            if (!closeToBlade || !gripNow || in.t > requestUntil) requestUntil = 0;
            if (closeToBlade && press) requestUntil = in.t + 120;
            // During the initial squeeze, don't let either hip rail win the same input.
            o.reserve = requestUntil != 0 || (closeToBlade && !gripWas && in.grip > c.gripOff && perp <= grab);
            if (!requestUntil || perp > grab) return;
            requestUntil = 0;
            st = 1; s0 = s; p = 0.0f; t0 = in.t;
            o.pulseL = 0.3f; o.ev = "the left hand took the blade";
        }
        // on the rail: the hand rides the blade's line (lateral offset removed), progress either way along it
        const bool slip = !can || !gripNow || perp > c.holdCm || (c.holdMs > 0 && in.t - t0 > (u64)c.holdMs);
        o.reserve = !slip;
        p = s - s0; o.p = p; const float sc = s < 0.0f ? 0.0f : s > L ? L : s; for (int k = 0; k < 3; k++) o.railPos[k] = in.guard[k] + d[k] * sc;
        if (!slip && fabsf(p) >= c.dragCm) { st = 0; o.ignite = true; o.released = true; o.pulseL = 0.8f; o.pulseR = 0.5f; o.ev = "dragged along the blade - lit"; return; }
        if (slip) { st = 0; o.released = true; o.refused = true; o.pulseL = 0.15f; o.ev = !can ? "the blade can not be lit now - let go" : !gripNow ? "the grip opened - let go" : perp > c.holdCm ? "the hand left the blade - let go" : "too slow - let go"; return; }
        o.onRail = true; }
};

static inline bool selfTest() {
    bool ok = true; Cfg c; Out o;
    auto mk = [](float along, float side, float grip, u64 t) { In in; in.guard[0] = 0; in.guard[1] = 0; in.guard[2] = 0; in.tip[0] = 0; in.tip[1] = 0; in.tip[2] = 70;
        in.hand[0] = side; in.hand[1] = 0; in.hand[2] = along; in.grip = grip; in.handOk = true; in.drawnInRight = true; in.available = true; in.t = t; return in; };
    {   // a grip at the hilt (behind the guard) and just past the guard (inside the hysteresis) never engages
        Sys s; In in = mk(-5, 1, 0, 0); s.step(in, c, o); in.grip = 1; in.t = 10; s.step(in, c, o); ok &= !o.onRail && s.st == 0;
        Sys s2; in = mk(5, 1, 0, 0); s2.step(in, c, o); in.grip = 1; in.t = 10; s2.step(in, c, o); ok &= !o.onRail && s2.st == 0;
        Sys s3; in = mk(68, 1, 0, 0); s3.step(in, c, o); in.grip = 1; in.t = 10; s3.step(in, c, o); ok &= !o.onRail && s3.st == 0; }   // at the tip: no
    {   // 20 cm up the blade: engages; 25 cm of travel in 1 s lights it once and lets go
        Sys s; In in = mk(20, 2, 0, 0); s.step(in, c, o); in.grip = 1; in.t = 10; s.step(in, c, o); ok &= o.onRail && s.st == 1 && fabsf(o.railPos[0]) < 1e-3f;
        int lit = 0; for (int k = 1; k <= 20; k++) { in.hand[2] = 20 + 1.5f * k; in.t = 10 + 50 * k; s.step(in, c, o); lit += o.ignite; } ok &= lit == 1 && s.st == 0;
        in.t = 2000; s.step(in, c, o); ok &= !o.onRail && !o.ignite;   // the grip still closed: no new take without a new press
    }
    {   // tip to base counts too
        Sys s; In in = mk(60, 0, 0, 0); s.step(in, c, o); in.grip = 1; in.t = 10; s.step(in, c, o); ok &= o.onRail; in.hand[2] = 33; in.t = 600; s.step(in, c, o); ok &= o.ignite; }
    {   // 0.22.104 a slow slide (20 cm in 2 s): still on the blade, no fire yet; 5 cm more lights it
        Sys s; In in = mk(20, 0, 0, 0); s.step(in, c, o); in.grip = 1; in.t = 10; s.step(in, c, o); bool fire = false, rel = false;
        for (int k = 1; k <= 40; k++) { in.hand[2] = 20 + 0.5f * k; in.t = 10 + 50 * k; s.step(in, c, o); fire |= o.ignite; rel |= o.released; } ok &= !fire && !rel && o.onRail;
        in.hand[2] = 46; in.t = 2200; s.step(in, c, o); ok &= o.ignite; }
    {   // 0.22.104 the controller 25 cm off the line: the hand stays on the blade (railPos on it); 45 cm off: let go
        Sys s; In in = mk(20, 0, 0, 0); s.step(in, c, o); in.grip = 1; in.t = 10; s.step(in, c, o); in.hand[0] = 25; in.t = 60; s.step(in, c, o); ok &= o.onRail && !o.released && fabsf(o.railPos[0]) < 1e-3f;
        in.hand[0] = 45; in.t = 110; s.step(in, c, o); ok &= o.released && !o.ignite && s.st == 0; }
    {   // the grip opens: let go
        Sys s; In in = mk(20, 0, 0, 0); s.step(in, c, o); in.grip = 1; in.t = 10; s.step(in, c, o); in.grip = 0.2f; in.t = 60; s.step(in, c, o); ok &= o.released && !o.ignite; }
    {   // not available / already lit / two hands / not drawn: nothing at all
        for (int k = 0; k < 4; k++) { Sys s; In in = mk(20, 0, 0, 0); if (k == 0) in.available = false; if (k == 1) in.lit = true; if (k == 2) in.twoHand = true; if (k == 3) in.drawnInRight = false;
            s.step(in, c, o); in.grip = 1; in.t = 10; s.step(in, c, o); ok &= !o.onRail && !o.released && !o.ignite && o.pulseL == 0.0f; } }
    {   // the grip held closed while the hand slides from the hilt onto the blade: no take (the press has to land on the blade)
        Sys s; In in = mk(-5, 0, 0, 0); s.step(in, c, o); in.grip = 1; in.t = 10; s.step(in, c, o); in.hand[2] = 20; in.t = 60; s.step(in, c, o); ok &= !o.onRail && s.st == 0; }
    {   // 0.22.67 the owner's grips, 7-12 cm past the real guard and 3-5 cm off the line: taken
        for (float a : {7.4f, 11.3f, 12.5f}) { Sys s; In in = mk(a, 4, 0, 0); s.step(in, c, o); in.grip = 1; in.t = 10; s.step(in, c, o); ok &= o.onRail && o.bladeHeld; } }
    {   // bladeHeld: the grip closed on the blade, taken or not (no oil); not on the hilt, not open, not far off the line
        Sys s; In in = mk(20, 3, 1, 0); in.available = false; s.step(in, c, o); ok &= o.bladeHeld && !o.onRail;
        Sys s2; in = mk(-8, 3, 1, 0); s2.step(in, c, o); ok &= !o.bladeHeld;   // the hilt (the two-hand hold)
        Sys s3; in = mk(20, 3, 0, 0); s3.step(in, c, o); ok &= !o.bladeHeld;   // open
        Sys s4; in = mk(20, 14, 1, 0); s4.step(in, c, o); ok &= !o.bladeHeld; } // 14 cm off
    return ok; }
} // namespace flm
