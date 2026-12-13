// g++ -std=c++17 -I mod/src tools/sword_sheath_fast_test.cpp && ./a.out
// 30 Nov: the sheath mouth against a swing (owner's two catches of 30 Nov), a fast straight-in sheathe, the time after a swing, and the second
// place the blade is taken (the scabbard at your own hip). Runs sword::Sys itself.
#include "sword.h"
#include <cstdio>
#include <cmath>
static int fails = 0;
static void c(bool ok, const char *what) { if (!ok) { fails++; printf("FAIL %s\n", what); } }
using namespace sword;
// The rail: mouth at the origin, the sheath's line along +x (out of the sheath). Units: cm.
struct Rig { Sys S; Cfg g; In in{}; Out o{}; float dt = 1.0f / 90.0f;
    Rig() { g.mouthAx = 0.0f; g.sheathTipCm = 8.0f; g.sheathDeg = 80.0f; g.sheathOutCm = 24.0f; in.unitsPerCm = 1.0f; in.dt = dt; in.axis[0] = 1; in.axis[1] = 0; in.axis[2] = 0; in.valid[0] = in.valid[1] = true; in.grip[0] = 0.0f; in.grip[1] = 1.0f;
        in.hand[1][0] = 90; in.hand[1][1] = 0; in.hand[1][2] = 0; in.hand[0][0] = 300; in.hand[0][1] = 300; in.hand[0][2] = 0; S.state = S_DRAWN; S.onHilt = true; S.s = g.bladeCm; }
    // the tip at p, the blade (tip -> pommel) along d
    void tick(float px, float py, float pz, float dx, float dy, float dz) { const float l = sqrtf(dx * dx + dy * dy + dz * dz); in.bladeOk = true; in.tip[0] = px; in.tip[1] = py; in.tip[2] = pz; in.dir[0] = dx / l; in.dir[1] = dy / l; in.dir[2] = dz / l; S.step(in, g, o); }
};
int main() {
    const float D = 3.14159265f / 180.0f;
    // Dec 12. Two real fight catches on the outer edge of the assisted radius.
    // Recreate the logged *filtered* velocity. Sys smooths a first delta by 1/2.
    const int rates[] = {20, 30, 36, 45, 60, 72, 80, 90, 120, 144};
    for (int hz : rates) {
        auto approach = [&](float offset, float speed, float angle, float toward, bool supported,
                            bool recent, bool alt, bool outward, bool sheathHeld) {
            Rig r;
            r.in.dt = r.dt = 1.f / hz;
            r.g.sheathTipCm = 36;
            r.in.noSwingSheath = recent;
            r.in.leftBusy = supported;
            r.in.grip[0] = supported || sheathHeld ? 1.f : 0.f;
            if (sheathHeld) {
                r.in.hand[0][0] = r.g.leftAx;
                r.in.hand[0][1] = 0.f;
                r.S.onSheath = true;
            }
            r.in.unassistedTipCm = 12.f;
            if (alt) {
                r.in.alt = true;
                r.in.axis2[0] = 1.f;
                r.in.axis2[2] = 0.f;
                r.in.mouth2[1] = 150.f;
            }
            r.in.outOk = r.in.outOk2 = outward;
            r.in.outDir[1] = r.in.outDir2[1] = 1.f;
            const float delta = 2.f * r.dt * speed * 100.f;
            const float y = (alt ? 150.f : 0.f) + offset;
            r.tick(3.f + delta * cosf(toward*D), y + delta * sinf(toward*D), 0, cosf(angle*D), sinf(angle*D), 0);
            r.tick(3.f, y, 0, cosf(angle*D), sinf(angle*D), 0);
            const auto &t = alt ? r.S.tipB : r.S.tipA;
            c(t.perp < r.g.sheathTipCm && t.direct && t.fast==(speed>=2.5f) && fabsf(t.dirDeg-toward)<.02f && fabsf(t.spd-speed*100.f)<.05f,
              "capture replay is inside the widened mouth at the recorded speed and angle");
            if (r.S.state == S_DRAWN) {
                c(r.S.onHilt && !r.o.event && !r.o.pulseHand[1], "refused catch keeps the held blade and has no catch feedback");
                r.tick(2.f, y, 0, cosf(angle*D), sinf(angle*D), 0);
                c(r.S.state == S_DRAWN, "decelerating just outside the mouth does not catch one frame later");
            }
            return r.S.state == S_SHEATHING ? r.S.caughtBy : 0;
        };
        c(!approach(31,5.5f,40,35,true,true,false,false,false), "111810781 two-handed follow-through stays drawn");
        c(!approach(31,3.4f,37,49.9f,true,true,false,false,false), "111902359 two-handed follow-through stays drawn");
        c(!approach(31,5.5f,40,35,true,true,true,false,false), "same protection at alternate hip");
        c(!approach(20,5.5f,40,35,true,true,false,true,false), "leftward assistance does not capture a two-hand swing");
        c(approach(3,5.5f,15,10,true,true,false,false,false)==1, "centered quick return still works");
        c(approach(3,5.5f,15,10,true,true,true,false,false)==2, "centered quick return at alternate hip still works");
        c(!approach(31,.5f,34,46,false,true,true,false,false), "199389843 one-hand parry near physical hip stays drawn");
        c(!approach(15,23.1f,27,34,false,true,false,true,false), "199389578 slash above in-game sheath stays drawn");
        c(!approach(31,5.5f,40,35,true,false,false,false,false), "fast return cannot use combat radius outside swing window");
        c(approach(31,.6f,37,36,false,false,false,false,false)==1, "deliberate slow insertion retains assistance");
        c(approach(3,5.5f,15,10,false,true,false,false,false)==1, "centered one-hand fast return");
        {
            Rig r; r.in.dt=1.f/hz;
            r.S.state=S_SHEATHED; r.S.s=0; r.S.a0=10; r.in.hand[1][0]=10; r.in.hand[1][1]=65;
            auto sample=[&](){r.S.step(r.in,r.g,r.o);};
            r.in.preserveHilt=true; for(int i=0;i<hz;++i)sample();
            c(r.S.onHilt,"standoff retains hilt");
            r.in.preserveHilt=false;
            for(int i=0;i<hz/9;++i)sample();
            r.in.valid[1]=false; sample(); r.in.valid[1]=true; sample();
            for(int i=0;i<hz/9;++i)sample();
            c(r.S.onHilt,"brief loss or reacquisition cannot drop a grip");
            for(int i=0;i<hz/4;++i)sample();
            c(!r.S.onHilt && r.S.state==S_SHEATHED,"199394015 sustained sideways departure frees the hand");
            r.in.hand[1][1]=0; sample(); c(!r.S.onHilt,"cannot recapture on same squeeze");
            r.in.grip[1]=0; sample(); r.in.grip[1]=1; sample();
            c(r.S.onHilt,"new grip restores normal draw");
            r.in.hand[1][0]+=41; sample();
            c(r.S.state==S_DRAWN,"normal axial pull draws");
            r.S.state=S_SHEATHING; r.S.s0=r.S.s=33; r.S.a0=r.in.hand[1][0]; r.S.caughtBy=1;
            r.in.hand[1][1]=63; r.in.bladeOk=false;
            for(int i=0;i<hz/3;++i)sample();
            c(r.S.state==S_DRAWN && r.S.onHilt && !r.S.tipNear,"severe sideways separation cancels an unfinished insertion");
            r.S.pauseGeometry(); r.S.tipNear=true; sample();
            c(!r.S.prevTipOk,"reacquisition resets speed"); sample();
            c(!r.S.tipNear,"missing geometry releases torso anchor");
        }
        c(approach(31,5.5f,40,35,false,false,false,false,true)==1, "left hand on the scabbard still allows assisted insertion");
    }
    {   // a swing through the mouth: the blade 57 deg to the sheath, its tip crossing at 20 m/s, a little inward
        Rig r; float y = 60.0f, x = 6.0f; for (int i = 0; i < 12 && r.S.state == S_DRAWN; i++) { r.tick(x, y, 0, cosf(57 * D), sinf(57 * D), 0); y -= 2000.0f * r.dt; x -= 150.0f * r.dt; }
        c(r.S.state == S_DRAWN, "a swing crossing the mouth at 20 m/s, 57 deg to the sheath, is not taken"); }
    {   // the same path with the speed rule off: the window alone takes it (what happened to him)
        Rig r; r.g.sheathFastCmS = 0.0f; float y = 60.0f, x = 6.0f; bool took = false; for (int i = 0; i < 12; i++) { r.tick(x, y, 0, cosf(57 * D), sinf(57 * D), 0); took |= r.S.state == S_SHEATHING; y -= 2000.0f * r.dt; x -= 150.0f * r.dt; }
        c(took, "sheathFastCmS 0: the same swing is taken, as before the rule"); }
    {   // a fast, straight sheathe: the blade 15 deg to the sheath, its tip going in along the line at 4 m/s
        Rig r; float x = 40.0f; for (int i = 0; i < 20 && r.S.state == S_DRAWN; i++) { r.tick(x, 2.0f, 0, cosf(15 * D), sinf(15 * D), 0); x -= 400.0f * r.dt; }
        c(r.S.state == S_SHEATHING && r.S.caughtBy == 1, "a fast sheathe straight in (4 m/s, 15 deg) is taken"); }
    {   // fast and straight, but coming in 30 deg off the line: still taken (inside 40)
        Rig r; float x = 30.0f, y = 16.0f; for (int i = 0; i < 20 && r.S.state == S_DRAWN; i++) { r.tick(x, y, 0, cosf(20 * D), sinf(20 * D), 0); x -= 350.0f * cosf(30 * D) * r.dt; y -= 350.0f * sinf(30 * D) * r.dt; }
        c(r.S.state == S_SHEATHING, "fast, the tip's path 30 deg off the way in, the blade 20 deg off: taken"); }
    {   // slow and at a wide angle: as before the rule (his fights' wide window stays)
        Rig r; float x = 12.0f; for (int i = 0; i < 30 && r.S.state == S_DRAWN; i++) { r.tick(x, 3.0f, 0, cosf(60 * D), sinf(60 * D), 0); x -= 60.0f * r.dt; }
        c(r.S.state == S_SHEATHING, "slow (0.6 m/s) at 60 deg: taken as before - the speed rule does not touch slow blades"); }
    {   // the time after a swing: a slow wide-angle blade is refused, and said so
        Rig r; r.in.noSwingSheath = true; float x = 12.0f; int ref = 0; for (int i = 0; i < 30 && r.S.state == S_DRAWN; i++) { r.tick(x, 3.0f, 0, cosf(60 * D), sinf(60 * D), 0); if (r.S.refused == 2) ref++; x -= 60.0f * r.dt; }
        c(r.S.state == S_DRAWN && ref > 0, "in the time after a swing a blade at 60 deg is not taken (refused = 2)"); }
    {   // ... but a straight-in blade is, slow or fast
        Rig r; r.in.noSwingSheath = true; float x = 30.0f; for (int i = 0; i < 40 && r.S.state == S_DRAWN; i++) { r.tick(x, 2.0f, 0, cosf(10 * D), sinf(10 * D), 0); x -= 100.0f * r.dt; }
        c(r.S.state == S_SHEATHING, "in the time after a swing a blade coming straight in is taken");
        Rig q; q.in.noSwingSheath = true; float x2 = 40.0f; for (int i = 0; i < 20 && q.S.state == S_DRAWN; i++) { q.tick(x2, 2.0f, 0, cosf(10 * D), sinf(10 * D), 0); x2 -= 500.0f * q.dt; }
        c(q.S.state == S_SHEATHING, "... also at 5 m/s"); }
    {   // knocked down / Ghost Stance: never, straight or not
        Rig r; r.in.noSheath = true; float x = 30.0f; for (int i = 0; i < 40 && r.S.state == S_DRAWN; i++) { r.tick(x, 2.0f, 0, 1, 0, 0); x -= 100.0f * r.dt; }
        c(r.S.state == S_DRAWN, "In::noSheath stays absolute"); }
    {   // your own hip: Jin's scabbard is 30 cm behind and turned 45 deg; you sheathe down your own hip's line
        Rig r; r.in.alt = true; const float ax2[3] = {cosf(45 * D), sinf(45 * D), 0}; r.in.mouth2[0] = 30; r.in.mouth2[1] = 10; r.in.mouth2[2] = 0; for (int k = 0; k < 3; k++) r.in.axis2[k] = ax2[k];
        float t = 40.0f; r.in.hand[1][0] = 30 + ax2[0] * 110; r.in.hand[1][1] = 10 + ax2[1] * 110; int took = -1;
        for (int i = 0; i < 40 && r.S.state == S_DRAWN; i++) { r.in.hand[1][0] = 30 + ax2[0] * (t + 70); r.in.hand[1][1] = 10 + ax2[1] * (t + 70); r.tick(30 + ax2[0] * t, 10 + ax2[1] * t, 0, ax2[0], ax2[1], 0); t -= 120.0f * r.dt; took = i; }
        c(r.S.state == S_SHEATHING && r.S.caughtBy == 2, "a blade pushed down your own hip's line is taken there (Jin's scabbard 30 cm away, turned 45 deg)");
        const float s0 = r.S.s; c(s0 > 20.0f && s0 <= r.g.bladeCm + r.g.sheathOverCm, "the blade starts where it is along that line");
        // guide it home along your own line: the hand 50 cm further in -> home (on Jin's rail the same push would be only 35 cm)
        for (int i = 0; i < 200 && r.S.state == S_SHEATHING; i++) { t -= 60.0f * r.dt; r.in.hand[1][0] = 30 + ax2[0] * (t + 70); r.in.hand[1][1] = 10 + ax2[1] * (t + 70); r.in.bladeOk = false; r.S.step(r.in, r.g, r.o); }
        c(r.S.state == S_SHEATHED, "guided home along your own hip's line"); c(r.S.caughtBy == 1, "after it is home the hand is measured on Jin's rail again");
        // the hand has not moved since: the blade must not come out by itself on the next ticks (the rebase)
        for (int i = 0; i < 5; i++) r.S.step(r.in, r.g, r.o); c(r.S.state == S_SHEATHED && r.S.s < 1.5f, "no jump out of the sheath after a catch at your own hip"); }
    {   // In::alt off: nothing changes for a blade that is only near the own-hip line
        Rig r; const float ax2[3] = {cosf(45 * D), sinf(45 * D), 0}; float t = 40.0f; for (int i = 0; i < 40 && t > 5.0f && r.S.state == S_DRAWN; i++) { r.tick(30 + ax2[0] * t, 10 + ax2[1] * t, 0, ax2[0], ax2[1], 0); t -= 120.0f * r.dt; }   // stops 13 cm off Jin's line
        c(r.S.state == S_DRAWN, "without In::alt only Jin's scabbard takes the blade"); }
    {   // a swing through the own-hip mouth is refused like one through Jin's
        Rig r; r.in.alt = true; r.in.mouth2[0] = 0; r.in.mouth2[1] = 200; r.in.axis2[0] = 1; r.in.axis2[1] = 0; float y = 260.0f, x = 6.0f;
        for (int i = 0; i < 12 && r.S.state == S_DRAWN; i++) { r.tick(x, y, 0, cosf(57 * D), sinf(57 * D), 0); y -= 2000.0f * r.dt; x -= 150.0f * r.dt; }
        c(r.S.state == S_DRAWN, "a swing crossing the own-hip mouth is not taken either"); }
    printf(fails ? "sword_sheath_fast_test: %d FAILED\n" : "sword_sheath_fast_test: all passed\n", fails); return fails ? 1 : 0;
}
