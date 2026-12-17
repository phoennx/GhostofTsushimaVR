// GoTVR 0.19.59 the bow in VR (design doc [ARCHERY]: "Reaching over the player's left shoulder grabs the bow once unlocked. It should work
// like a traditional bow and arrow, where grabbing over the right shoulder with the bow held grabs arrows, which can be loaded into the bow
// to fire. When held, holding left trigger enables the slow-down time mechanic for everyone but the player, and pressing Y with the bow
// held switches to the long bow if unlocked." Parameters: regular / long bow drawback speed, regular / long bow weight).
// Pure decision core, no game access (playbook HAND-004), self-tested. Units: metres, ms. Positions in the headset's LOCAL (room) space:
// x right, y up, -z forward (OpenXR).
//  - the bow: the LEFT grip closed within grabM of the left-shoulder point (beside and behind your head) takes it; opening the grip puts
//    it away (an arrow in hand or on the string goes with it).
//  - an arrow: with the bow held, the RIGHT grip closed within grabM of the right-shoulder point takes one.
//  - nocking (0.19.80): the arrow hand brought from your side of the bow to within nockM of the string point (braceM behind the bow hand,
//    toward your head) puts it on the string; from there the draw is how far the arrow hand has pulled away from where it was nocked,
//    over drawM (the full draw), limited by the bow's drawback speed (full draws per second) - so a heavier bow takes longer to draw.
//  - firing: past fireMin of a draw the game's draw is pressed and held until the arrow leaves the string; opening the right grip then
//    looses it (the game shoots); let go before that and the arrow is dropped (no shot).
//  - the game: the bow held = its aim (left trigger) held; the arrow drawn = its draw (right trigger) held, released = the shot. Your
//    left trigger with the bow held taps the game's Concentration (R3); Y taps the game's bow switch (left trigger + a D-pad direction).
#pragma once
#include "grab_zone.h"
#include <cmath>
#include <cstdint>
#include <initializer_list>
namespace bow {
enum : int { B_AWAY = 0, B_HELD = 1 };
enum : int { A_NONE = 0, A_HAND = 1, A_NOCKED = 2 };
static inline float steadyTime(float base,float steady,float turn,float slow,float fast) {
    if (!(steady>base)) return base;
    float weight=fast>slow?(turn-slow)/(fast-slow):1.f;
    weight=fminf(1.f,fmaxf(0.f,weight));
    weight=weight*weight*(3.f-2.f*weight);
    return steady+(base-steady)*weight;
}
// The native reticle, bow pivot and released arrow all use this weighted line.
struct AimFilter {
    float direction[3]{0,0,-1},previous[3]{0,0,-1},turn=0;
    bool ready=false,havePrevious=false;
    float step(const float line[3],float dt,float base,bool steady,float hold,float slow,float fast) {
        if(havePrevious&&dt>1e-4f){
            const float cosine=fminf(1.f,fmaxf(-1.f,line[0]*previous[0]+line[1]*previous[1]+line[2]*previous[2]));
            const float speed=acosf(cosine)*57.2957795f/dt;
            turn+=(fminf(speed,2000.f)-turn)*(1.f-expf(-dt/.1f));
        }else turn=0;
        for(int i=0;i<3;++i)previous[i]=line[i];
        havePrevious=true;
        const float tau=steady&&ready?steadyTime(base,hold,turn,slow,fast):base;
        const float k=!ready||tau<=0?1.f:1.f-expf(-dt/tau);
        for(int i=0;i<3;++i)direction[i]+=(line[i]-direction[i])*k;
        const float length=sqrtf(direction[0]*direction[0]+direction[1]*direction[1]+direction[2]*direction[2]);
        if(length>1e-4f)for(float &v:direction)v/=length;
        ready=true;
        return tau;
    }
};
struct Cfg {
    float grabM = 0.22f;                         // grab radius around the shoulder points
    float arrowGrabM = 0.32f;                    // 0.22.47 (owner: "make the radius for grabbing arrows from right shoulder bigger"): the arrow's own radius (bow_arrow_grab_m)
    float sideM = 0.17f, downM = 0.08f, backM = 0.10f;   // the shoulder points: this far to the side, below and behind the headset
    float nockM = 0.20f;                         // 0.19.63 the arrow hand this close to the STRING (not the bow hand) = on the string
    float braceM = 0.16f;                        // 0.19.63 the string at rest: this far behind the bow hand, toward you, along the bow's line
    float nockBackM = 0.04f;                     // 0.19.78 the arrow hand at least this far behind the bow hand along its line to nock
    float nockConeDeg = 40.0f;                   // 0.22.34 and within this angle of the bow's own line, seen from the bow hand (not from the side)
    float nockTallM = 0.22f;                     // 0.22.234 (owner: "make the radius to nock an arrow taller (more rectangular - not more out to the side) ... I have to put the arrow perfectly in the middle"): the zone reaches this far ALONG THE STRING (up / down the bow) from the string point; sideways it stays nockSideM (bow_nock_tall_m)
    float nockSideM = 0.09f;                     // 0.22.49 (owner: "the radius for nocking the arrow is too far out to the right, so the bow keeps snapping to the right"): and at most this far from the bow's line, sideways (bow_nock_side_m)
    float drawM = 0.55f, drawLongM = 0.62f;      // the full draw (arrow hand from the string point)
    float speed = 2.5f, speedLong = 1.6f;        // drawback speed: full draws per second at most (regular / long bow)
    float resist = 0.55f, resistLong = 0.75f;    // 0.22.32 the bow's weight grows as it is drawn: the drawback speed falls by this fraction at full draw, and the string's rumble grows (regular / long bow)
    float fireMin = 0.10f;                       // 0.19.80 the draw that starts the game's draw (its button held from then on): letting go after it shoots
    float gripOn = 0.6f, gripOff = 0.35f, trigOn = 0.6f, trigOff = 0.4f;
    grab_zone::Zone zone[2]{}; // Bow (also blowgun), arrow.
};
struct In {
    float head[3]; float headQ[4];               // headset position and orientation (x y z w)
    float hand[2][3]; bool valid[2]; float grip[2]; float lTrig; bool yBtn;
    bool allowed;                                // first person, gameplay, the katana in its sheath and not in your hand
    bool longbow;                                // the long bow is the one in hand (the switch toggles it)
    bool haveBow;                                // 0.22.27 the game says the bow is unlocked (unknown = false): without it the left shoulder does nothing at all
    int arrows;                                  // 0.22.27 the game's count of the selected arrows (-1 = unknown): none / unknown = the right shoulder does nothing
    bool gameShot;                               // 0.22.27 the game launched the arrow by itself (owner: "The game automatically shoots after held for too long")
    float bowUp[3] = {0, 0, 0}; bool upOk = false;   // 0.22.234 the way the bow's limbs / string run (unit, room) - for the taller nock zone
    float bowFwd[3]; bool fwdOk;                 // 0.19.63 where the bow points (unit, room): its string is behind the bow hand along it
    float dt;
    float bodyYawOffset=0;
    bool permitPress[2]={true,true};
};
struct Out { bool aimHold = false, drawHold = false, tapConcentrate = false, tapSwitch = false, fired = false, pulseBoth = false; int pulseHand = -1; float pulseAmp = 0; int pulseMs = 0; const char *ev = nullptr; float draw = 0; };
static inline void yawBasis(const float q[4], float right[3], float fwd[3]) {   // the headset's facing, level
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    float f[3] = {-(2 * (x * z + w * y)), -(2 * (y * z - w * x)), -(1 - 2 * (x * x + y * y))};   // -Z of the rotation
    f[1] = 0; float l = sqrtf(f[0] * f[0] + f[2] * f[2]); if (l < 1e-4f) { f[0] = 0; f[2] = -1; l = 1; } f[0] /= l; f[2] /= l;
    fwd[0] = f[0]; fwd[1] = 0; fwd[2] = f[2]; right[0] = -f[2]; right[1] = 0; right[2] = f[0]; }
// 0.22.32 a real bow: the further it is drawn, the harder it pulls back. The drawback speed falls with the draw (by r at full draw),
// so a heavier bow (larger r) takes longer to draw fully, and the string's rumble grows with the square of the draw.
static inline float drawStep(float draw, float want, float sp, float r, float dt) {
    r = r < 0 ? 0 : r > 0.9f ? 0.9f : r; const float d = draw < 0 ? 0 : draw > 1 ? 1 : draw;
    const float up = sp * (1.0f - r * d) * (dt > 0 ? dt : 0.0f);
    return want > draw ? (want < draw + up ? want : draw + up) : want; }
static inline float tension(float draw, float r) { const float a = 0.05f + (0.25f + 0.35f * r) * draw * draw; return a > 1.0f ? 1.0f : a; }
static inline float dist(const float *a, const float *b) { const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; return sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); }
static inline void shoulder(const In &in, const Cfg &c, int side, float out[3]) {   // side 0 left, 1 right
    if (c.zone[side].enabled()) {
        float f[3]; grab_zone::bodyForward(in.headQ,in.bodyYawOffset,f);
        c.zone[side].centerM(in.head,f,out); return;
    }
    float r[3], f[3]; yawBasis(in.headQ, r, f); const float s = side ? c.sideM : -c.sideM;
    for (int k = 0; k < 3; k++) out[k] = in.head[k] + r[k] * s - f[k] * c.backM; out[1] -= c.downM; }
// A large radius must not turn the chest into a back-mounted holster.
// Use yaw only so looking down does not move the reach gate onto the torso.
static inline bool bowReach(const In &in,const Cfg &c) {
    float r[3],f[3],target[3];yawBasis(in.headQ,r,f);shoulder(in,c,0,target);
    if(c.zone[0].enabled()) return dist(in.hand[0],target)<c.zone[0].radiusM();
    const float dx=in.hand[0][0]-in.head[0],dz=in.hand[0][2]-in.head[2];
    const float forward=dx*f[0]+dz*f[2],side=dx*r[0]+dz*r[2];
    return forward<=0.0f && side<=-0.04f && in.hand[0][1]>=in.head[1]-c.downM-0.12f && dist(in.hand[0],target)<c.grabM;
}
struct Sys {
    int bowSt = B_AWAY, arrow = A_NONE; bool gripWas[2] = {false, false}, trigWas = false, yWas = false, latched = false; float draw = 0, restD = 0;
    void reset() { bowSt = B_AWAY; arrow = A_NONE; draw = 0; restD = 0; latched = false; }
    void step(const In &in, const Cfg &c, Out &o) {
        o = Out{};
        bool g[2],press[2];
        for(int h=0;h<2;++h) {
            const auto grip=grab_zone::sample(gripWas[h],in.valid[h],in.grip[h],c.gripOn,c.gripOff);
            g[h]=grip.down;press[h]=grip.pressed && in.permitPress[h];
        }
        auto pulse = [&](int h, float a, int ms) { if (a > o.pulseAmp) { o.pulseHand = h; o.pulseAmp = a; o.pulseMs = ms; } };
        if (!in.allowed) { if (bowSt != B_AWAY) o.ev = "bow put away (not allowed now)"; reset(); }
        else {
            float ls[3], rs[3]; shoulder(in, c, 0, ls); shoulder(in, c, 1, rs);
            // 0.22.27 (owner: "make sure the player can't grab the bow unless they have unlocked it (no feedback, etc)"; "make sure the player cant grab
            // an arrow if they are out (no rumble feedback over right shoulder, cant nook, etc)"): no bow / no arrows = no state, no rumble, no event.
            // An arrow already in hand or on the string is kept (the game may count it off before the shot)
            if (bowSt == B_AWAY && in.haveBow && press[0] && bowReach(in,c)) { bowSt = B_HELD; arrow = A_NONE; draw = 0; pulse(0, 0.8f, 70); o.ev = "bow taken from over the left shoulder"; }
            else if (bowSt == B_HELD && !g[0]) { reset(); pulse(0, 0.3f, 25); o.ev = "bow put away (left grip opened)"; }
            if (bowSt == B_HELD) {
                if (arrow == A_NONE && in.arrows > 0 && press[1] && dist(in.hand[1], rs) < (c.zone[1].enabled()?c.zone[1].radiusM():c.arrowGrabM)) { arrow = A_HAND; pulse(1, 0.45f, 30); o.ev = "arrow taken from over the right shoulder"; }
                if (arrow == A_NOCKED && in.gameShot) { o.ev = "arrow LOOSED by the game itself (the draw held too long)"; pulse(0, 0.9f, 60); pulse(1, 0.7f, 40); arrow = A_NONE; draw = 0; latched = false; }   // 0.22.27 it is gone: nothing left on the string
                else if (arrow != A_NONE && !g[1]) {
                    if (arrow == A_NOCKED && latched) { o.ev = "arrow LOOSED"; o.fired = true; pulse(0, 0.9f, 60); pulse(1, 0.7f, 40); }   // 0.19.80 the game's draw held = the game shoots
                    else if (arrow == A_NOCKED) o.ev = "arrow let go before a draw - dropped (no shot)"; else o.ev = "arrow let go";
                    arrow = A_NONE; draw = 0; latched = false; }
                // 0.19.80 (owner, v76: "nocking is still to the side, and it keeps firing the moment I put in an arrow"; v76: the shot came 110 ms after the
                // nock - the draw counted from a fixed 16 cm, so an arrow nocked further back was already "drawn" and the game's draw button tapped; research:
                // Valve's Longbow, Valheim VR, BotW BetterVR, Thief2VR): the string point is bow_brace_m behind the bow hand TOWARD YOUR HEAD (the way you
                // draw - no bow axis involved), the arrow hand must come from that side (nockBackM along it), the draw counts from where the arrow was nocked,
                // and the game's draw button is pressed once the draw passes fireMin and then HELD until the arrow leaves the string (no taps)
                float th[3] = {in.head[0] - in.hand[0][0], in.head[1] - in.hand[0][1], in.head[2] - in.hand[0][2]}; { const float l = sqrtf(th[0] * th[0] + th[1] * th[1] + th[2] * th[2]); if (l > 1e-3f) for (auto &v : th) v /= l; else { th[0] = 0; th[1] = 0; th[2] = 1; } }
                float sp0[3]; for (int k = 0; k < 3; k++) sp0[k] = in.hand[0][k] + th[k] * c.braceM;
                const float rel[3] = {in.hand[1][0] - in.hand[0][0], in.hand[1][1] - in.hand[0][1], in.hand[1][2] - in.hand[0][2]};
                const bool behind = rel[0] * th[0] + rel[1] * th[1] + rel[2] * th[2] > c.nockBackM;
                // 0.22.34 (owner: "it kept pulling the bow to the side where my back hand was when coming into contact with it just from the side"): nocked, the
                // bow turns onto the line from the arrow hand through the bow hand (0.22.27) - so an arrow hand that touched the string zone from the side nocked
                // there and swung the bow round to it. It nocks only from behind the bow: within nockConeDeg of the bow's own line (when that line is known)
                // 0.22.234 (owner: "make the radius to nock an arrow taller (more rectangular - not more out to the side) so I can nock an arrow when I insert it
                // a bit higher up / lower. Right now I keep missing it because I have to put the arrow perfectly in the middle"): the 9 cm side limit and the
                // 40 deg cone were measured all round the bow's line, so 9 cm ABOVE or BELOW the string point missed as well. With the bow's string direction
                // known, the offset along the string is taken out of both tests and has its own, taller limit (nockTallM, 22 cm each way from the string
                // point); sideways nothing changes (nockSideM, the cone)
                bool inCone = true, inZone = dist(sp0, in.hand[1]) < c.nockM;
                if (in.fwdOk) { float r2[3] = {rel[0], rel[1], rel[2]}; float up[3] = {0, 0, 0}; bool tall = false;
                    if (in.upOk && c.nockTallM > c.nockSideM) { float d = in.bowUp[0] * in.bowFwd[0] + in.bowUp[1] * in.bowFwd[1] + in.bowUp[2] * in.bowFwd[2]; for (int k = 0; k < 3; k++) up[k] = in.bowUp[k] - d * in.bowFwd[k];
                        const float lu = sqrtf(up[0] * up[0] + up[1] * up[1] + up[2] * up[2]); if (lu > 0.3f) { for (auto &v : up) v /= lu; tall = true; } }
                    float vert = 0.0f; if (tall) { const float s0[3] = {in.hand[1][0] - sp0[0], in.hand[1][1] - sp0[1], in.hand[1][2] - sp0[2]}; vert = s0[0] * up[0] + s0[1] * up[1] + s0[2] * up[2];
                        const float ru = rel[0] * up[0] + rel[1] * up[1] + rel[2] * up[2]; for (int k = 0; k < 3; k++) r2[k] -= ru * up[k];   // the offset along the string out of the side / cone tests
                        const float fl[3] = {s0[0] - vert * up[0], s0[1] - vert * up[1], s0[2] - vert * up[2]}; inZone = fabsf(vert) <= c.nockTallM && sqrtf(fl[0] * fl[0] + fl[1] * fl[1] + fl[2] * fl[2]) < c.nockM; }
                    const float l = sqrtf(r2[0] * r2[0] + r2[1] * r2[1] + r2[2] * r2[2]);
                    const float al = r2[0] * in.bowFwd[0] + r2[1] * in.bowFwd[1] + r2[2] * in.bowFwd[2]; const float sd2 = l * l - al * al;
                    inCone = l > 1e-4f && -al / l >= cosf(c.nockConeDeg * 0.01745329f) && sd2 <= c.nockSideM * c.nockSideM; }   // 0.22.49 the side limit
                if (arrow == A_HAND && behind && inCone && inZone) { arrow = A_NOCKED; restD = dist(in.hand[0], in.hand[1]); draw = 0; latched = false; pulse(1, 0.5f, 25); pulse(0, 0.3f, 20); o.ev = "arrow on the string"; }
                if (arrow == A_NOCKED) {
                    const float full = in.longbow ? c.drawLongM : c.drawM, sp = in.longbow ? c.speedLong : c.speed;
                    float want = (dist(in.hand[0], in.hand[1]) - restD) / (full > 0.05f ? full : 0.05f); want = want < 0 ? 0 : want > 1 ? 1 : want;
                    const float rs = in.longbow ? c.resistLong : c.resist;
                    draw = drawStep(draw, want, sp, rs, in.dt);   // pulls in at most the bow's speed, slower the further it is drawn; lets out at once
                    if (draw >= c.fireMin) latched = true;
                    if (draw > 0.05f) { pulse(1, tension(draw, rs), 20); o.pulseBoth = true; } }   // the string's tension: grows with the draw, more for a heavier bow; 0.22.33 in both hands (the bow hand feels it too)
                const bool tr = trigWas ? in.lTrig > c.trigOff : in.lTrig > c.trigOn;
                if (tr && !trigWas) { o.tapConcentrate = true; o.ev = "Concentration (left trigger)"; } trigWas = tr;
                // 0.22.33 (owner: "Make sure the player can't switch bows mid draw"): Y does nothing while an arrow is on the string
                if (in.yBtn && !yWas) { if (arrow == A_NOCKED) o.ev = "bow switch (Y) refused - an arrow is on the string"; else { o.tapSwitch = true; o.ev = "bow switch (Y)"; } } yWas = in.yBtn;
            } else { trigWas = in.lTrig > c.trigOn; yWas = in.yBtn; }
        }
        o.aimHold = bowSt == B_HELD; o.drawHold = bowSt == B_HELD && arrow == A_NOCKED && latched; o.draw = draw;
    }
};
static inline bool has(const char *s, const char *w) { if (!s) return false; for (; *s; s++) { const char *a = s, *b = w; while (*a && *b && *a == *b) { a++; b++; } if (!*b) return true; } return false; }
// 0.22.27 the unlock / arrow gates: a press over the shoulder with no bow, or no arrows, changes nothing and gives no rumble or event
static inline bool selfTestGates() {
    bool ok = true; Cfg c; In in{}; Out o;
    in.head[1] = 1.6f; in.headQ[3] = 1; in.valid[0] = in.valid[1] = true; in.allowed = true; in.dt = 0.011f; in.haveBow = false; in.arrows = 20;
    float ls[3], rs[3]; shoulder(in, c, 0, ls); shoulder(in, c, 1, rs);
    auto at = [&](int h, const float *p) { for (int k = 0; k < 3; k++) in.hand[h][k] = p[k]; };
    { Sys S; at(0, ls); in.grip[0] = 1; S.step(in, c, o);   // the bow not unlocked: nothing
      ok &= S.bowSt == B_AWAY && !o.aimHold && o.pulseHand < 0 && !o.ev;
      in.grip[0] = 0; S.step(in, c, o); in.haveBow = true; in.grip[0] = 1; S.step(in, c, o); ok &= S.bowSt == B_HELD && o.pulseHand == 0; }   // unlocked: taken
    { Sys S; in.haveBow = true; in.grip[0] = 0; in.grip[1] = 0; S.step(in, c, o); at(0, ls); in.grip[0] = 1; S.step(in, c, o); ok &= S.bowSt == B_HELD;
      const float front[3] = {-0.1f, 1.4f, -0.5f}; at(0, front);
      for (int n : {0, -1}) { in.arrows = n; in.grip[1] = 0; S.step(in, c, o); at(1, rs); in.grip[1] = 1; S.step(in, c, o);   // out of arrows / count unknown: nothing
          ok &= S.arrow == A_NONE && o.pulseHand < 0 && !o.ev;
          const float nock[3] = {-0.05f, 1.42f, -0.45f}; at(1, nock); for (int i = 0; i < 5; i++) S.step(in, c, o); ok &= S.arrow == A_NONE && !o.drawHold && o.pulseHand < 0; }   // and nothing to nock
      in.arrows = 1; in.grip[1] = 0; S.step(in, c, o); at(1, rs); in.grip[1] = 1; S.step(in, c, o); ok &= S.arrow == A_HAND && o.pulseHand == 1;   // one arrow: taken
      in.arrows = 0; const float nock[3] = {-0.05f, 1.42f, -0.45f}; at(1, nock); S.step(in, c, o); ok &= S.arrow == A_NOCKED; }   // counted off already: the arrow in hand still nocks
    {   // the game shoots by itself while the arrow is drawn: the arrow is gone (no arrow left on the string, the draw let go), a later grip release shoots nothing
        Sys S; in.haveBow = true; in.arrows = 5; in.gameShot = false; S.bowSt = B_HELD; S.arrow = A_NOCKED; S.latched = true; S.draw = 0.8f; S.gripWas[0] = S.gripWas[1] = true; in.grip[0] = in.grip[1] = 1;
        const float front[3] = {-0.1f, 1.4f, -0.5f}, back[3] = {-0.05f, 1.42f, 0.0f}; at(0, front); at(1, back);
        in.gameShot = true; S.step(in, c, o); ok &= S.arrow == A_NONE && !o.drawHold && !o.fired && has(o.ev, "by the game"); in.gameShot = false;
        in.grip[1] = 0; S.step(in, c, o); ok &= !o.fired && S.arrow == A_NONE; }
    return ok; }
static inline bool selfTest() {
    bool ok = true; Cfg c; Sys S; In in{}; Out o;
    in.head[0] = 0; in.head[1] = 1.6f; in.head[2] = 0; in.headQ[0] = in.headQ[1] = in.headQ[2] = 0; in.headQ[3] = 1; in.valid[0] = in.valid[1] = true; in.allowed = true; in.dt = 0.011f; in.haveBow = true; in.arrows = 20;
    auto at = [&](int h, float x, float y, float z) { in.hand[h][0] = x; in.hand[h][1] = y; in.hand[h][2] = z; };
    float ls[3], rs[3]; shoulder(in, c, 0, ls); shoulder(in, c, 1, rs);
    ok &= ls[0] < -0.1f && rs[0] > 0.1f && ls[2] > 0.05f && fabsf(ls[1] - (1.6f - c.downM)) < 1e-4f;   // looking down -z: left is -x, behind is +z
    at(0, 0, 1.0f, -0.3f); at(1, 0.3f, 1.0f, -0.3f); in.grip[0] = 1; S.step(in, c, o); ok &= S.bowSt == B_AWAY && !o.aimHold;   // a grip at the waist: nothing
    in.grip[0] = 0; S.step(in, c, o);
    at(0, ls[0], ls[1], ls[2]); in.grip[0] = 1; S.step(in, c, o); ok &= S.bowSt == B_HELD && o.aimHold && !o.drawHold;   // over the left shoulder: the bow
    at(0, -0.1f, 1.4f, -0.5f);                                                                                        // held out in front
    at(1, 0.2f, 1.2f, -0.3f); in.grip[1] = 1; S.step(in, c, o); ok &= S.arrow == A_NONE;                               // a grip in front: no arrow
    in.grip[1] = 0; S.step(in, c, o); at(1, rs[0], rs[1], rs[2]); in.grip[1] = 1; S.step(in, c, o); ok &= S.arrow == A_HAND;   // over the right shoulder: an arrow
    at(1, -0.05f, 1.42f, -0.45f); S.step(in, c, o); ok &= S.arrow == A_NOCKED && !o.drawHold;                           // to the bow hand: on the string
    const float r0 = dist(in.hand[0], in.hand[1]);
    in.bowFwd[0] = 0; in.bowFwd[1] = 0; in.bowFwd[2] = -1; in.fwdOk = true;                                     // the bow points ahead: its string 16 cm toward you
    at(1, -0.05f, 1.42f, -0.5f + c.braceM + c.drawM); S.step(in, c, o); ok &= o.draw > 0.0f && o.draw <= c.speed * in.dt + 1e-4f;   // a full pull at once: limited by the drawback speed
    for (int i = 0; i < 60; i++) S.step(in, c, o); ok &= o.draw > 0.9f && o.drawHold; (void)r0;                       // held there: fully drawn
    in.grip[1] = 0; S.step(in, c, o); ok &= has(o.ev, "LOOSED") && o.fired && S.arrow == A_NONE && !o.drawHold && o.aimHold;   // "arrow LOOSED"
    // a weak pull: dropped, no shot
    at(1, rs[0], rs[1], rs[2]); in.grip[1] = 1; S.step(in, c, o); at(1, -0.05f, 1.42f, -0.45f); S.step(in, c, o); at(1, -0.05f, 1.42f, -0.40f); for (int i = 0; i < 20; i++) S.step(in, c, o);
    in.grip[1] = 0; S.step(in, c, o); ok &= has(o.ev, "before a draw") && S.arrow == A_NONE;                               // "arrow let go before a draw"
    // the long bow draws slower
    { Sys L; Out lo; In li = in; li.longbow = true; L.bowSt = B_HELD; L.arrow = A_NOCKED; L.restD = 0.05f; li.grip[0] = li.grip[1] = 1; L.gripWas[0] = L.gripWas[1] = true;
      li.hand[0][0] = 0; li.hand[0][1] = 1.4f; li.hand[0][2] = -0.5f; li.hand[1][0] = 0; li.hand[1][1] = 1.4f; li.hand[1][2] = -0.5f + 0.05f + c.drawLongM;
      for (int i = 0; i < 30; i++) L.step(li, c, lo); Sys R = L; R.draw = 0; In ri = li; ri.longbow = false; Out ro; for (int i = 0; i < 30; i++) R.step(ri, c, ro); ok &= lo.draw < ro.draw; }
    // 0.22.32 the draw resists: the further drawn, the slower it comes; the long bow resists more; the rumble grows with the draw
    { const float dt = 0.011f; float d0 = 0, d1 = 0; int n0 = 0, n1 = 0;
      while (d0 < 0.999f && n0 < 1000) { d0 = drawStep(d0, 1.0f, c.speed, 0.0f, dt); n0++; }
      while (d1 < 0.999f && n1 < 1000) { d1 = drawStep(d1, 1.0f, c.speed, c.resist, dt); n1++; }
      ok &= n1 > n0 * 5 / 4;   // the weighted draw takes at least 25 % longer to full
      const float early = drawStep(0.1f, 1.0f, c.speed, c.resist, dt) - 0.1f, late = drawStep(0.9f, 1.0f, c.speed, c.resist, dt) - 0.9f;
      ok &= late < early * 0.6f && late > 0.0f;   // near full draw it comes much slower than at the start, but it still comes
      float h = 0, l = 0; int nh = 0, nl = 0; while (h < 0.999f && nh < 2000) { h = drawStep(h, 1.0f, c.speedLong, c.resist, dt); nh++; } while (l < 0.999f && nl < 2000) { l = drawStep(l, 1.0f, c.speedLong, c.resistLong, dt); nl++; }
      ok &= c.resistLong > c.resist && nl > nh;   // the long bow's weight: slower to full at the same speed
      ok &= drawStep(0.8f, 0.2f, c.speed, c.resist, dt) == 0.2f;   // let out: at once
      ok &= tension(0.9f, c.resist) > tension(0.3f, c.resist) * 3.0f && tension(0.9f, c.resistLong) > tension(0.9f, c.resist);
      Sys W; Out wo; In wi = in; wi.longbow = false; W.bowSt = B_HELD; W.arrow = A_NOCKED; W.restD = 0.05f; wi.grip[0] = wi.grip[1] = 1; W.gripWas[0] = W.gripWas[1] = true;   // through step(): the same
      wi.hand[0][0] = 0; wi.hand[0][1] = 1.4f; wi.hand[0][2] = -0.5f; wi.hand[1][0] = 0; wi.hand[1][1] = 1.4f; wi.hand[1][2] = -0.5f + 0.05f + c.drawM;
      Cfg nc = c; nc.resist = 0; Sys F = W; Out fo; for (int i = 0; i < 30; i++) { W.step(wi, c, wo); F.step(wi, nc, fo); } ok &= wo.draw < fo.draw - 0.05f && wo.pulseAmp > 0.0f; }
    // left trigger and Y with the bow held: one tap each per press
    in.lTrig = 1.0f; S.step(in, c, o); ok &= o.tapConcentrate; S.step(in, c, o); ok &= !o.tapConcentrate; in.lTrig = 0; S.step(in, c, o);
    in.yBtn = true; S.step(in, c, o); ok &= o.tapSwitch; S.step(in, c, o); ok &= !o.tapSwitch; in.yBtn = false;
    {   // 0.22.33 no switching with an arrow on the string; the draw rumbles in both hands
        Sys N2 = S; Out no2; In ni2 = in; N2.arrow = A_NOCKED; N2.restD = 0.05f; N2.yWas = false; ni2.grip[0] = ni2.grip[1] = 1; N2.gripWas[0] = N2.gripWas[1] = true; ni2.lTrig = 0; ni2.yBtn = true; N2.step(ni2, c, no2); ok &= !no2.tapSwitch && has(no2.ev, "refused");
        ni2.yBtn = false; ni2.hand[0][0] = 0; ni2.hand[0][1] = 1.4f; ni2.hand[0][2] = -0.5f; ni2.hand[1][0] = 0; ni2.hand[1][1] = 1.4f; ni2.hand[1][2] = -0.5f + 0.05f + 0.3f;
        for (int i = 0; i < 10; i++) N2.step(ni2, c, no2); ok &= no2.draw > 0.05f && no2.pulseBoth; }
    // the left grip opened: put away
    in.grip[0] = 0; S.step(in, c, o); ok &= S.bowSt == B_AWAY && !o.aimHold;
    // 0.19.63 nocking at the string: the arrow hand 16 cm behind the bow hand (where the string is) nocks, 30 cm from it too (the zone);
    // the arrow hand 22 cm IN FRONT of the bow hand (past the bow) does not; the draw counts from the string
    { Sys N; Out no; In ni = in; ni.allowed = true; ni.grip[0] = ni.grip[1] = 1; N.bowSt = B_HELD; N.arrow = A_HAND; N.gripWas[0] = N.gripWas[1] = true; ni.fwdOk = true; ni.bowFwd[0] = 0; ni.bowFwd[1] = 0; ni.bowFwd[2] = -1;
      ni.hand[0][0] = 0; ni.hand[0][1] = 1.4f; ni.hand[0][2] = -0.5f; ni.hand[1][0] = 0; ni.hand[1][1] = 1.4f; ni.hand[1][2] = -0.5f - 0.22f; N.step(ni, c, no); ok &= N.arrow == A_HAND;
      ni.hand[1][2] = -0.5f - 0.02f; ni.hand[1][0] = 0.05f; N.step(ni, c, no); ok &= N.arrow == A_HAND;   // 0.19.78 beside / a little in front of the bow hand (within nockM of the string point): not nocked
      ni.hand[1][2] = -0.5f + 0.02f; ni.hand[1][0] = 0.12f; N.step(ni, c, no); ok &= N.arrow == A_HAND;   // out to the side, barely behind: not nocked
      ni.hand[1][2] = -0.5f; ni.hand[1][0] = 0.15f; N.step(ni, c, no); ok &= N.arrow == A_HAND;   // 0.19.80 straight out to the side: not nocked
      { float th2[3] = {ni.head[0] - ni.hand[0][0], ni.head[1] - ni.hand[0][1], ni.head[2] - ni.hand[0][2]}; const float l2 = sqrtf(th2[0] * th2[0] + th2[1] * th2[1] + th2[2] * th2[2]); for (auto &v : th2) v /= l2;
        In ns = ni; for (int k = 0; k < 3; k++) ns.hand[1][k] = ni.hand[0][k] + th2[k] * c.braceM; ns.hand[1][0] += 0.17f; Sys Ns = N; Out nso; Ns.step(ns, c, nso);
        ok &= Ns.arrow == A_HAND; }   // 0.22.34 17 cm to the side of the string point (in the zone, behind): from the side - not nocked
      {   // 0.22.49 behind the bow, inside the cone and the zone but 10 cm to the side of the bow's line: not nocked; 4 cm: nocked
        In nr = ni; nr.hand[1][0] = 0.10f; nr.hand[1][1] = 1.40f; nr.hand[1][2] = -0.30f; Sys Nr = N; Out nro; Nr.step(nr, c, nro); ok &= Nr.arrow == A_HAND;
        nr.hand[1][0] = 0.04f; nr.hand[1][1] = 1.41f; nr.hand[1][2] = -0.32f; Sys Nq = N; Out nqo; Nq.step(nr, c, nqo); ok &= Nq.arrow == A_NOCKED; }
      {   // 0.22.234 the taller zone: 15 cm ABOVE the string point, 4 cm to the side - missed without the bow's string direction (as before), nocked with it;
          // 15 cm BELOW too; 30 cm above: not; 15 cm up but 15 cm out to the side: not (sideways nothing changed)
        In nt = ni; nt.hand[1][0] = 0.04f; nt.hand[1][1] = 1.41f + 0.15f; nt.hand[1][2] = -0.32f; { Sys Na = N; Out oa; Na.step(nt, c, oa); ok &= Na.arrow == A_HAND; }
        nt.bowUp[0] = 0; nt.bowUp[1] = 1; nt.bowUp[2] = 0; nt.upOk = true; { Sys Nb = N; Out ob; Nb.step(nt, c, ob); ok &= Nb.arrow == A_NOCKED; }
        nt.hand[1][1] = 1.41f - 0.15f; { Sys Nc = N; Out oc; Nc.step(nt, c, oc); ok &= Nc.arrow == A_NOCKED; }
        nt.hand[1][1] = 1.41f + 0.30f; { Sys Nd = N; Out od; Nd.step(nt, c, od); ok &= Nd.arrow == A_HAND; }
        nt.hand[1][1] = 1.41f + 0.15f; nt.hand[1][0] = 0.15f; { Sys Ne = N; Out oe; Ne.step(nt, c, oe); ok &= Ne.arrow == A_HAND; } }
      ni.hand[1][2] = -0.5f + c.braceM + 0.12f; ni.hand[1][0] = 0.05f; N.step(ni, c, no); ok &= N.arrow == A_NOCKED && no.draw < 0.05f;   // within the zone around the string point (one frame of draw at most); 0.22.49 5 cm to the side (was 10 - now outside bow_nock_side_m)
      const float rN = dist(ni.hand[0], ni.hand[1]);
      for (int i = 0; i < 30; i++) N.step(ni, c, no); ok &= no.draw < 0.01f && !no.drawHold;   // 0.19.80 nocked further back than the brace: no draw, the game's draw not pressed (v76 fired here)
      ni.hand[1][0] = 0; ni.hand[1][2] = -0.5f + rN + c.drawM + 0.02f; for (int i = 0; i < 80; i++) N.step(ni, c, no); ok &= no.draw > 0.99f && no.drawHold; }
    // 0.19.80 the game's draw latches: pulled past fireMin and let back in, it stays held (no tap), and letting go then shoots
    { Sys L; Out lo; In li = in; li.allowed = true; li.grip[0] = li.grip[1] = 1; L.bowSt = B_HELD; L.arrow = A_NOCKED; L.restD = 0.10f; L.gripWas[0] = L.gripWas[1] = true; li.longbow = false;
      li.hand[0][0] = 0; li.hand[0][1] = 1.4f; li.hand[0][2] = -0.5f; li.hand[1][0] = 0; li.hand[1][1] = 1.4f; li.hand[1][2] = -0.5f + 0.10f + 0.03f;
      for (int i = 0; i < 20; i++) L.step(li, c, lo); const bool under = !lo.drawHold;                      // 3 cm: under fireMin (5.5 cm), not pressed
      li.hand[1][2] = -0.5f + 0.10f + 0.15f; for (int i = 0; i < 20; i++) L.step(li, c, lo); const bool pressed = lo.drawHold;
      li.hand[1][2] = -0.5f + 0.10f; for (int i = 0; i < 5; i++) L.step(li, c, lo); const bool held = lo.drawHold && lo.draw < 0.01f;   // let back in: still held
      li.grip[1] = 0; L.step(li, c, lo); ok &= under && pressed && held && lo.fired && !lo.drawHold; }
    // not allowed (the katana out): never taken
    in.allowed = false; at(0, ls[0], ls[1], ls[2]); in.grip[0] = 1; S.step(in, c, o); ok &= S.bowSt == B_AWAY;
    ok &= selfTestGates();
    {   // 0.22.47 the arrow is taken within bow_arrow_grab_m (0.32) of the right-shoulder point; the bow still within bow_grab_m (0.22) of the left
        Cfg c; In in{}; Out o; in.head[1] = 1.6f; in.headQ[3] = 1; in.valid[0] = in.valid[1] = true; in.allowed = true; in.dt = 0.011f; in.haveBow = true; in.arrows = 5;
        float ls[3], rs[3]; shoulder(in, c, 0, ls); shoulder(in, c, 1, rs);
        Sys S; for (int k = 0; k < 3; k++) in.hand[0][k] = ls[k]; in.hand[0][0] += 0.28f; in.grip[0] = 1; S.step(in, c, o); ok &= S.bowSt == B_AWAY;   // 28 cm from the left point: no bow
        in.grip[0] = 0; S.step(in, c, o); for (int k = 0; k < 3; k++) in.hand[0][k] = ls[k]; in.grip[0] = 1; S.step(in, c, o); ok &= S.bowSt == B_HELD;
        for (int k = 0; k < 3; k++) in.hand[1][k] = rs[k]; in.hand[1][1] += 0.28f; in.grip[1] = 0; S.step(in, c, o); in.grip[1] = 1; S.step(in, c, o); ok &= S.arrow == A_HAND;   // 28 cm from the right point: an arrow
        Sys S2; S2.bowSt = B_HELD; S2.gripWas[0] = true; in.grip[1] = 0; S2.step(in, c, o); in.hand[1][1] = rs[1] + 0.36f; in.grip[1] = 1; S2.step(in, c, o); ok &= S2.arrow == A_NONE; }   // 36 cm: none
    return ok; }
// 0.22.27 (owner, t5: "the rotation is worse - it shouldn't just freely rotate, it still needs to be anchored around the backhand like it was before with
// some weight to it" / "By anchored around the back hand I mean when an arrow is nocked"; Valve's Longbow does the same: nocked, the bow's pivot turns to
// look from the string hand through the grip): the line the bow faces (and the arrow flies). Nocked, with the hands at least minM apart and the arrow
// hand behind the bow hand (the line within 90 deg of the bow's own facing): from your arrow hand through your bow hand. Otherwise the bow's own line.
static bool aimLine(int arrowSt, const float *bowHand, const float *arrowHand, const float *visDir, float minM, float *out) {
    float v[3] = {visDir[0], visDir[1], visDir[2]}; float lv = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (arrowSt == A_NOCKED) { float d[3] = {bowHand[0] - arrowHand[0], bowHand[1] - arrowHand[1], bowHand[2] - arrowHand[2]}; const float l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (l >= minM && (lv < 1e-6f || d[0] * v[0] + d[1] * v[1] + d[2] * v[2] > 0.0f)) { for (int k = 0; k < 3; k++) out[k] = d[k] / l; return true; } }
    if (lv < 1e-6f) return false; for (int k = 0; k < 3; k++) out[k] = v[k] / lv; return false; }
// 0.22.34 (owner: "after shooting an arrow, when I grab another one quickly, no arrow appears in hand and I cant shoot; I believe this is because it is
// still waiting for the regular game animation to end"; u0233: an arrow nocked 0.8 s after a shot, drawn at once - the game's draw button held through
// its own reload, and the game's arrow froze 45 cm off the bow for 3 s; the game seats its next arrow ~1.0 s after a shot): the game's draw button is
// first pressed only once the game has its next arrow at rest on the bow again after the last shot (seen away from it, then back), or reloadMaxMs
// after the shot whatever happens; once pressed it is held as before
static inline bool gameDrawReady(unsigned long long now, unsigned long long shotAt, unsigned long long awayAt, unsigned long long restAt, unsigned long long reloadMaxMs) {
    if (!shotAt || now < shotAt || now - shotAt >= reloadMaxMs) return true;
    return awayAt > shotAt && restAt > awayAt; }
static inline bool selfTestDrawReady() {
    bool ok = true; const unsigned long long T = 100000;
    ok &= gameDrawReady(T, 0, 0, 0, 2500);                              // no shot yet: ready
    ok &= !gameDrawReady(T + 600, T, T + 100, T - 50, 2500);             // 0.6 s after a shot, the arrow away in the reload: wait
    ok &= !gameDrawReady(T + 300, T, 0, T + 50, 2500);                   // just after the shot (not yet seen away): wait
    ok &= gameDrawReady(T + 1000, T, T + 100, T + 950, 2500);            // seated again after the reload: press
    ok &= gameDrawReady(T + 2600, T, T + 100, T - 50, 2500);             // never seen back: pressed after 2.5 s anyway
    return ok; }
static bool selfTestAimLine() {
    bool ok = true; const float bh[3] = {0.0f, 1.4f, -0.5f}, vis[3] = {0.0f, 0.0f, -2.0f}; float o[3];
    { const float ah[3] = {0.3f, 1.4f, 0.0f}; const bool n = aimLine(A_NOCKED, bh, ah, vis, 0.05f, o);   // nocked, drawn back and to the right: from the arrow hand through the bow hand
      const float l = sqrtf(0.09f + 0.25f); ok &= n && fabsf(o[0] + 0.3f / l) < 1e-4f && fabsf(o[1]) < 1e-4f && fabsf(o[2] + 0.5f / l) < 1e-4f; }
    { const float ah[3] = {0.3f, 1.4f, 0.0f}; const bool n = aimLine(A_HAND, bh, ah, vis, 0.05f, o); ok &= !n && fabsf(o[2] + 1.0f) < 1e-4f; }   // not nocked: the bow's own line
    { const float ah[3] = {0.01f, 1.4f, -0.49f}; const bool n = aimLine(A_NOCKED, bh, ah, vis, 0.05f, o); ok &= !n && fabsf(o[2] + 1.0f) < 1e-4f; }   // hands together: no line
    { const float ah[3] = {0.0f, 1.4f, -0.9f}; const bool n = aimLine(A_NOCKED, bh, ah, vis, 0.05f, o); ok &= !n && fabsf(o[2] + 1.0f) < 1e-4f; }   // arrow hand in front: never turned round
    return ok; }
} // namespace bow
