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
// Synthetic paths through the two recorded closest points. The log did
// not record the preceding packet, so also try the same endpoints with a
// broken approach. Distances along the socket are relative to the catch.
struct EndRig : Rig {
    float side=0;
    EndRig(int hz,bool hip,bool recent=true) {
        in.dt=dt=1.f/hz;
        in.returnSample=1000000000;
        in.guide.ok=true;
        in.movingReturn=in.combatLeftReturn=true;
        in.noSwingSheath=recent;
        in.combatBaseDeg=55.f; in.unassistedTipCm=12.f;
        g.guardCm=17.5f; g.rightCm=9.f; g.mouthAx=g.leftAx=11.5f;
        g.tipLenCm=32.f; g.sheathInWinCm=40.f; g.sheathTipCm=36.f;
        in.alt=hip;
        in.axis2[0]=1.f; in.axis2[2]=0.f;
        in.mouth2[1]=180.f;
        side=hip ? in.mouth2[1] : 0.f;
        in.returnLeft[0][1]=in.returnLeft[1][1]=1.f;
    }
    void point(float along,float off,float wrist,float angle=20.f) {
        in.returnSample+=std::llround(1.e9*dt);
        in.hand[1][0]=wrist; in.hand[1][1]=side;
        tick(along+g.mouthAx,side-off,0.f,cosf(angle*.01745329252f),sinf(angle*.01745329252f),0.f);
    }
};
static void continuedReturn(int hz,bool hip,bool recent,bool deep) {
    const int before=fails;
    EndRig r(hz,hip,recent);
    const float v=deep?460.f:370.f, dir=(deep?45.f:35.f)*.01745329252f;
    const float wrist=deep?236.f:218.f;
    for(int n=hz/4;n>=0 && r.S.state==S_DRAWN;--n){
        const float back=n*r.dt;
        r.point((deep?-50.3f:-43.5f)+v*cosf(dir)*back,
                (deep?11.7f:9.7f)+v*sinf(dir)*back,22.f+wrist*back,deep?20.f:18.f);
    }
    auto& t=hip?r.S.tipB:r.S.tipA;
    // At some sample phases the preexisting single-step moving aid
    // catches the shallow case before the tip reaches 12 cm.
    const bool original=!recent && !deep && !t.endReturn && t.movingAssist &&
                        t.ax>-46.f && t.perp<14.f && t.radius<=14.f;
    c(r.S.state==S_SHEATHING && r.S.caughtBy==(hip?2:1) && t.ax<=-40.f &&
      t.ax>=-52.f && (original || t.perp<12.f) && t.direct && r.o.pulseMs[1]==30,
      "an uninterrupted return enters the same socket with the usual haptic");
    if(!original)c(t.endReturn && t.endAgeMs>=0 && t.endAgeMs<=45.f &&
                      fabsf(t.wristIn-wrist)<.05f && t.radius==12.f,
                      "late convergence uses only the unassisted radius and controller clock");
    r.in.hand[1][0]-=5.f; r.S.step(r.in,r.g,r.o);
    c(r.S.state==S_SHEATHED && r.S.onHilt && r.o.pulseMs[1]==110,"home feedback and grip preserved");
    r.in.hand[1][0]+=50.f; r.S.step(r.in,r.g,r.o);
    c(r.S.state==S_DRAWN && r.S.onHilt,"an immediate held draw is still possible");
    if(fails!=before) printf("case %d Hz hip=%d recent=%d deep=%d along=%.2f off=%.2f age=%.2f direct=%d\n",
        hz,hip,recent,deep,t.ax,t.perp,t.endAgeMs,t.direct);
}
static void endControls(bool hip){
    EndRig base(90,hip);
    base.point(-35.f,18.5f,35.f);
    base.point(-40.3f,14.5f,32.f);
    auto rail=[&](EndRig& r)->Sys::TipAt&{return hip?r.S.tipB:r.S.tipA;};
    c(base.S.state==S_DRAWN && rail(base).endAgeMs>=0,"a clean crossing alone cannot take the blade");
    auto finish=[](EndRig& r){r.point(-44.3f,11.5f,29.f);};
    auto reject=[&](auto interrupt,const char* label){
        EndRig r=base; interrupt(r); finish(r);
        c(r.S.state==S_DRAWN && !rail(r).endReturn,label);
    };
    {
        EndRig r=base;
        const float age=rail(r).endAgeMs;
        for(int n=0;n<10;n++)r.S.step(r.in,r.g,r.o);
        c(rail(r).endAgeMs==age,"repeated eyes do not advance the crossing time");
        finish(r);
        c(r.S.state==S_SHEATHING && rail(r).endReturn,"control accepts a continued return");
    }
    reject([](EndRig& r){r.in.guide.center++;},"recenter breaks continuity");
    reject([](EndRig& r){r.in.guide.scene++;},"scene change breaks continuity");
    reject([](EndRig& r){r.S.pauseGeometry();},"tracking pause clears a crossing");
    reject([](EndRig& r){r.in.valid[0]=false;},"off-hand loss cancels the return");
    reject([](EndRig& r){r.in.grip[1]=0;},"release cancels the held return");
    reject([](EndRig& r){r.in.grip[0]=1;},"left support is not a one-hand return");
    reject([](EndRig& r){r.in.noSheath=true;},"blocked state stays absolute");
    reject([](EndRig& r){r.in.combatLeftReturn=false;},"no transfer through fading support");
    reject([](EndRig& r){r.in.combatBaseDeg=0;},"the continuation is combat-only");
    reject([](EndRig& r){r.in.movingReturn=false;},"no extension after stopping");
    reject([](EndRig& r){r.in.leftBusy=true;r.S.step(r.in,r.g,r.o);r.in.leftBusy=false;},
           "even a duplicate packet must release a claim on support transfer");
    reject([](EndRig& r){r.in.returnSample+=55000000;},"a long packet gap cannot resume");
    reject([](EndRig& r){r.in.unassistedTipCm=10;},"a smaller configured radius wins");
    reject([](EndRig& r){r.in.guide.anchor[0]=30;},"a discontinuous wrist step is not a push");
    reject([](EndRig& r){r.point(-41.5f,14.f,32.f);},"a still wrist cancels the crossing");
    reject([](EndRig& r){r.point(-41.5f,14.f,33.f);},"a reversed wrist cancels the crossing");
    reject([](EndRig& r){r.point(-40.1f,14.f,31.f);},"an outward tip cancels filtered inward motion");
    reject([](EndRig& r){r.point(-41.5f,14.f,31.f,57.f);},"a cut cannot resume a direct crossing");
    reject([](EndRig& r){r.point(-41.5f,11.5f,31.f);},"a lateral sweep cannot start or resume a return");
    reject([](EndRig& r){r.in.guide.origin++;},"origin change breaks continuity");
    reject([](EndRig& r){r.in.returnSample=0;r.dt=0.f;},"a missing controller clock breaks continuity");
    reject([](EndRig& r){r.in.preserveHilt=true;},"scripted ownership cancels the return");
    reject([](EndRig& r){r.in.keepInHand=true;},"a forced hold cannot be consumed");
    reject([](EndRig& r){r.in.noDraw=true;},"mode changes clear the return");
    reject([](EndRig& r){r.in.carrySheath=true;},"a carried sheath cannot acquire a late return");
    reject([](EndRig& r){r.in.alt=true;r.in.mouth[1]=180.f;r.in.mouth2[1]=0.f;},
           "a crossing cannot transfer to the other socket");
    if(hip)reject([](EndRig& r){r.in.hipFallback=true;},"a changed hip reference clears the crossing");
    {
        EndRig r(90,hip);r.point(-40.3f,14.5f,32.f);finish(r);
        c(r.S.state==S_DRAWN,"starting behind the window never arms a return");
    }
    {
        EndRig r=base;r.dt=.025f;r.point(-52.1f,11.5f,26.f);
        c(r.S.state==S_DRAWN,"overrun greater than 12 cm stays out");
    }
    {
        EndRig r=base;r.point(-44.3f,12.1f,29.f);
        c(r.S.state==S_DRAWN,"an offset outside 12 cm stays out");
    }
    // Equal distances and directions, 40 ms vs 50 ms of sustained motion.
    for(int hz=80;hz<=100;hz+=20){
        EndRig r=base;r.dt=1.f/hz;
        for(int n=1;n<=4;n++)r.point(-40.3f-n,14.5f-.7f*n,32.f-n);
        c((r.S.state==S_SHEATHING)==(hz==100),"45 ms is measured from the crossing, not by packet count");
    }
    {
        EndRig r(90,hip);r.in.leftBusy=true;r.point(-35.f,18.5f,35.f);
        r.in.leftBusy=false;r.point(-40.3f,14.5f,32.f);finish(r);
        c(r.S.state==S_DRAWN,"the crossing itself needs two one-hand packets");
    }
    {
        EndRig r=base;r.in.valid[1]=false;r.S.step(r.in,r.g,r.o);
        r.in.valid[1]=true;r.point(-42.3f,13.f,30.5f);finish(r);
        c(r.S.state==S_DRAWN,"tracking loss and rebase cannot reuse a crossing");
    }
}
// 3927203: a post-swing return at the physical hip. Reconstruct the
// previous packet from the logged filtered speed (the first delta is halved).
// Replay the same geometry at each socket, changing one limit at a time.
static void alignmentControls(int hz,bool hip) {
    const int before=fails;
    constexpr float rad=.01745329252f;
    auto replay=[&](float angle,float toward,float off=10.5f,float limit=0.f,bool recent=true){
        EndRig r(hz,hip,recent);
        if(limit>0.f)r.g.sheathDirectDeg=limit;
        const float outward=off<9.5f ? 2.f:9.5f,z=sqrtf(off*off-outward*outward);
        auto sample=[&](float back){
            r.in.returnSample+=std::llround(1.e9*r.dt);
            r.in.hand[1][0]=68.f+141.f*back;
            r.in.hand[1][1]=r.side+60.f;
            r.tick(r.g.mouthAx+3.1f+640.f*back*cosf(toward*rad),
                   r.side+outward+640.f*back*sinf(toward*rad),z,
                   cosf(angle*rad),sinf(angle*rad),0.f);
        };
        sample(r.dt);sample(0.f);
        return r;
    };
    EndRig r=replay(47.f,28.f);
    const auto& t=hip?r.S.tipB:r.S.tipA;
    c(t.precise && t.fast && t.direct && t.in && t.radius==12.f &&
      fabsf(t.perp-10.5f)<.01f && fabsf(t.ax-3.1f)<.01f && fabsf(t.deg-47.f)<.01f &&
      fabsf(t.dirDeg-28.f)<.01f && fabsf(t.spd-320.f)<.05f && fabsf(t.wristIn-141.f)<.05f,
      "3927203 is inside the unchanged precise window at the recorded angles and speed");
    c(r.S.state==S_SHEATHING && r.S.caughtBy==(hip?2:1) && r.o.pulseMs[1]==30 &&
      !t.leftReturn && !t.movingAssist && !t.endReturn,"47 degrees enters directly after a swing");
    auto rejected=[](const EndRig& q,int reason){
        return q.S.state==S_DRAWN && q.S.refused==reason && q.S.onHilt && !q.o.pulseHand[1];
    };
    c(replay(48.9f,28.f).S.state==S_SHEATHING && rejected(replay(49.1f,28.f),2),
      "49 degrees bounds the additional alignment tolerance");
    c(rejected(replay(47.f,28.f,10.5f,45.f),2),"an explicit 45 degree limit still wins");
    c(rejected(replay(47.f,28.f,12.1f),0),"no extra radius for a post-swing return");
    c(rejected(replay(47.f,50.1f),2),"the travel direction still stops at 50 degrees");
    c(rejected(replay(57.f,39.f,7.1f,0.f,false),3),"fast oblique passes remain outside alignment");
    // An angled grip can remain beyond 55 cm for longer than the sideways
    // escape timer. Continued progress is required to keep the guide.
    EndRig idle=r;
    idle.in.bladeOk=r.in.bladeOk=false;
    for(int i=0;i<hz/4;++i){
        idle.S.step(idle.in,idle.g,idle.o);
        r.in.hand[1][0]-=40.f*r.dt;
        r.S.step(r.in,r.g,r.o);
    }
    c(idle.S.state==S_DRAWN && r.S.state==S_SHEATHING && r.S.s<r.S.s0,
      "a moving return keeps guidance only with continued progress");
    r.in.hand[1][0]-=30.f;
    r.S.step(r.in,r.g,r.o);
    c(r.S.state==S_SHEATHED && r.S.onHilt && r.o.pulseMs[1]==110,"the guided return still seats normally");
    if(fails!=before)printf("alignment case %d Hz hip=%d\n",hz,hip);
}
int main() {
    const float D = 3.14159265f / 180.0f;
    // Dec 12. Two real fight catches on the outer edge of the assisted radius.
    // Recreate the logged *filtered* velocity. Sys smooths a first delta by 1/2.
    const int rates[] = {20, 30, 36, 45, 60, 72, 80, 90, 120, 144};
    for(int hip=0;hip<2;++hip){
        endControls(hip!=0);
        for(int hz:rates)alignmentControls(hz,hip!=0);
        for(int hz=30;hz<=144;++hz)for(int flags=0;flags<4;++flags)
            continuedReturn(hz,hip!=0,(flags&1)!=0,(flags&2)!=0);
    }
    for (int hz : rates) {
        // .227 ended with a 12-13 cm miss at 16-18 degrees and 3.3 m/s.
        // Reconstruct an outward pass, plus the same geometry on other sides.
        // The previous log had no signed offset so this is a synthetic trajectory.
        auto attempt=[&](float y,float z,float theta,float speed,int check=0,float x=0.f){
            Rig r;
            r.in.dt=r.dt=1.f/hz;
            r.in.unassistedTipCm=12.f;
            r.in.noSwingSheath=true;
            r.in.combatBaseDeg=55.f;
            r.in.combatLeftReturn=check!=1;
            r.in.noSheath=check==2;
            r.in.leftBusy=check==3;
            r.in.preserveHilt=check==4;
            r.in.keepInHand=check==5;
            r.in.outOk=r.in.outOk2=check!=6;
            // Body shifted across the root. Confirm the precise path uses
            // the live anatomical left, even when the old vector points right.
            r.in.outDir[1]=r.in.outDir2[1]=-1.f;
            if (check!=6) r.in.returnLeft[0][1]=r.in.returnLeft[1][1]=1.f;
            r.g.sheathOutMult=check==7 ? 1.f : 2.f;
            r.g.sheathTipCm=36.f;
            r.g.sheathInWinCm=40.f;
            if(check==8 || check==9) {
                r.in.alt=true;
                r.in.axis2[0]=1.f;
                r.in.axis2[2]=0.f;
                r.in.mouth2[1]=check==8 ? 130.f : y;
                if (check==8) y+=130.f;
            }
            const float travel=2.f*r.dt*speed*100.f;
            const float prior=check==10 ? x+.5f : x+travel;
            r.tick(prior,y,z,cosf(theta*D),sinf(theta*D),0.f);
            if(check==11)r.S.pauseGeometry();
            r.tick(x,y,z,cosf(theta*D),sinf(theta*D),0.f);
            return r.S.state==S_SHEATHING ? r.S.caughtBy : 0;
        };
        c(attempt(14.f,0.f,18.f,3.3f)==1,"offset straight combat return at visible rail");
        c(attempt(14.f,0.f,18.f,3.3f,8)==2,"offset straight combat return at physical hip");
        c(attempt(14.f,0.f,18.f,3.3f,9)==2,"exact other rail wins before widened catch");
        c(!attempt(-14.f,0.f,18.f,3.3f) && !attempt(0.f,14.f,18.f,3.3f),"no inward or vertical widening");
        c(!attempt(16.5f,0.f,18.f,3.3f),"leftward extension stays local");
        c(!attempt(14.f,0.f,40.f,3.3f) && !attempt(14.f,0.f,18.f,8.f),"no wide or high speed swing admission");
        c(!attempt(14.f,0.f,18.f,-3.3f),"withdrawal never starts a return");
        // First motion delta is smoothed by half, so a 5 m/s filtered
        // approach can be crossing the mouth at 10 m/s.
        c(!attempt(14.f,0.f,18.f,5.f),"fast first delta does not use the extra leftward margin");
        {
            Rig r;
            r.in.dt=1.f/hz;
            r.in.unassistedTipCm=12.f; r.in.combatBaseDeg=55.f;
            r.in.combatLeftReturn=true; r.in.returnLeft[0][1]=1.f;
            r.in.noSwingSheath=true; r.g.sheathTipCm=36.f;
            r.tick(20.f+400.f/hz,14.f,0.f,1.f,0.f,0.f);
            r.in.noSheath=true;
            r.tick(20.f,14.f,0.f,1.f,0.f,0.f);
            r.in.noSheath=false;
            r.tick(20.f+40.f/hz,14.f,0.f,1.f,0.f,0.f);
            c(r.S.state==S_DRAWN,"a filtered inward velocity on withdrawal is not an intentional return");
        }
        for(int k=1;k<=7;++k)c(!attempt(14.f,0.f,18.f,3.3f,k),"respect gesture, occupancy, configured assistance and mode gates");
        c(attempt(13.f,0.f,18.f,3.3f,0,-44.f)==1,"one sample across the back edge");
        c(!attempt(13.f,0.f,18.f,3.3f,0,-47.f) && !attempt(13.f,0.f,18.f,3.3f,10,-44.f),"never catch too deep or start from behind");
        c(!attempt(13.f,0.f,18.f,3.3f,11),"tracking gap invalidates speed");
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
