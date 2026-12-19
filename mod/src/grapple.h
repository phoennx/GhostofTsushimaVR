// The grappling hook (owner: "a grappling hook on the body; grabbing it shows a reticle where it points, like the bow; the right trigger
// pulls you toward the aimed point"). Pure decision core, no game access, self-tested. Units: metres. Positions in the headset's LOCAL
// (room) space: x right, y up, -z forward (OpenXR).
//  - the hook hangs on the right of the chest (the hips, the lower back and the shoulders are taken): the RIGHT grip closed within grabM
//    of that point, the hand free, takes it; opening the grip puts it away (and stops a pull).
//  - held: the right controller's pointing ray aims it (the game side casts it and shows the reticle on the hit).
//  - the right trigger pressed while held fires: the game side pulls Jin toward the hit.
#pragma once
#include <cmath>
namespace grapple {
struct Cfg {
    float sideM = 0.15f, downM = 0.30f, fwdM = 0.08f;   // the chest point: right of, below and ahead of the headset (level facing) - above the katana's hilt
    float grabM = 0.18f;                               // grab radius around it
    float gripOn = 0.6f, gripOff = 0.3f;               // grip closed / open
    float trigOn = 0.6f, trigOff = 0.3f;               // trigger pressed / released
};
struct In {
    float head[3], headQ[4];   // headset position, orientation (x y z w)
    float hand[3]; bool valid; // the right grip pose
    float grip, trig;
    bool allowed;              // gameplay, first person, nothing else in the right hand
};
struct Out { bool took = false, dropped = false, fired = false, pressed = false; float distM = 0; };   // pressed: the grip closed with the hook away (distM from the chest point)
static inline void chestPoint(const float head[3], const float q[4], const Cfg &c, float out[3]) {
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    float f[3] = {-(2 * (x * z + w * y)), 0.0f, -(1 - 2 * (x * x + y * y))};   // -Z of the headset, level
    float l = sqrtf(f[0] * f[0] + f[2] * f[2]); if (l < 1e-4f) { f[0] = 0; f[2] = -1; l = 1; } f[0] /= l; f[2] /= l;
    const float r[3] = {-f[2], 0.0f, f[0]};
    for (int k = 0; k < 3; k++) out[k] = head[k] + r[k] * c.sideM + f[k] * c.fwdM;
    out[1] -= c.downM;
}
struct Sys {
    bool held = false, gripWas = true, trigWas = true;   // "was" starts closed: a hand already closed does not take it
    void step(const In &in, const Cfg &c, Out &o) {
        o = Out{};
        const bool gripClosed = in.grip > (gripWas ? c.gripOff : c.gripOn), trigDown = in.trig > (trigWas ? c.trigOff : c.trigOn);
        if (held) {
            if (!gripClosed || !in.valid || !in.allowed) { held = false; o.dropped = true; }
            else if (trigDown && !trigWas) o.fired = true;
        } else if (gripClosed && !gripWas && in.valid) {
            float p[3]; chestPoint(in.head, in.headQ, c, p);
            const float d[3] = {in.hand[0] - p[0], in.hand[1] - p[1], in.hand[2] - p[2]};
            o.pressed = true; o.distM = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            if (in.allowed && o.distM <= c.grabM) { held = true; o.took = true; }
        }
        gripWas = gripClosed; trigWas = trigDown;
    }
};
// The pull's stop rule: arrived, out of time, or no longer moving (a wall, the game holding Jin): under 5 cm over a full 0.3 s window
// (movedM: since the window began windowS ago).
static inline const char *pullEnd(float leftM, float arriveM, float elapsedS, float limitS, float movedM, float windowS) {
    if (leftM <= arriveM) return "arrived";
    if (elapsedS >= limitS) return "out of time";
    if (windowS >= 0.3f && movedM < 0.05f) return "blocked";
    return nullptr;
}
// Something on the way (owner: "a pull got me stuck in a tree"): the game moved Jin under 40 % of the step the velocity we set asks for, three
// ticks running - his collision is holding him, so stop pushing before he is forced into the obstacle. A step too small to tell resets it.
struct Progress {
    int slow = 0;
    bool step(float moved, float expected, float minStep) {
        if (!(expected > minStep)) { slow = 0; return false; }
        slow = moved < 0.4f * expected ? slow + 1 : 0;
        return slow >= 3;
    }
};
static inline bool selfTest() {
    bool ok = true; Cfg c; Sys s; Out o; In in{};
    in.headQ[3] = 1; in.head[1] = 1.6f; in.valid = true; in.allowed = true;
    float p[3]; chestPoint(in.head, in.headQ, c, p);
    ok &= fabsf(p[0] - 0.15f) < 1e-4f && fabsf(p[1] - 1.3f) < 1e-4f && fabsf(p[2] + 0.08f) < 1e-4f;   // right, below, ahead (-z)
    in.hand[0] = p[0]; in.hand[1] = p[1]; in.hand[2] = p[2];
    in.grip = 1; s.step(in, c, o); ok &= !s.held;                     // closed from the start: not taken
    in.grip = 0; s.step(in, c, o); in.grip = 1; s.step(in, c, o); ok &= s.held && o.took;
    in.trig = 1; s.step(in, c, o); ok &= o.fired; s.step(in, c, o); ok &= !o.fired;   // one shot per press
    in.trig = 0; s.step(in, c, o); in.grip = 0; s.step(in, c, o); ok &= !s.held && o.dropped;
    in.hand[0] += 0.3f; in.grip = 1; s.step(in, c, o); ok &= !s.held && o.pressed && fabsf(o.distM - 0.3f) < 1e-4f;  // away from the chest
    in.hand[0] = p[0]; in.grip = 0; s.step(in, c, o); in.allowed = false; in.grip = 1; s.step(in, c, o); ok &= !s.held;
    ok &= pullEnd(0.2f, 0.5f, 0.1f, 2, 0, 0) && !pullEnd(5, 0.5f, 0, 2, 0, 0) && !pullEnd(5, 0.5f, 0.2f, 2, 0, 0.2f);   // arrived; the first tick and a young window are not "blocked"
    ok &= pullEnd(5, 0.5f, 0.4f, 2, 0.01f, 0.3f) && !pullEnd(5, 0.5f, 0.4f, 2, 1, 0.3f) && pullEnd(5, 0.5f, 2.1f, 2, 1, 0.1f);
    Progress g; ok &= !g.step(0, 10, 1) && !g.step(0, 10, 1) && g.step(0, 10, 1);   // three blocked ticks
    g = Progress{}; ok &= !g.step(0, 10, 1) && !g.step(9, 10, 1) && !g.step(0, 10, 1) && !g.step(0, 10, 1) && !g.step(0, 0.5f, 1) && !g.step(0, 10, 1);   // free, or too small: reset
    return ok;
}
} // namespace grapple
