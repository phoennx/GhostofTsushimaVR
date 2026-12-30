// GoTVR 0.18.26 the physical katana draw (owner: "the left hand grips near the top of the sheath, the right hand grips the hilt;
// they unsheathe the blade along the hilt - the sheath acts as rails - until near the top, where the blade is fully in the player's
// control; the grip has controller feedback, and a slight rumble while the blade comes out").
// 0.18.29 (owner: "the player shouldn't have to draw it so far - until the arm is mostly extended"; "sheathe the sword if the tip is
// inserted into the sheath, where you guide it along rails back in"):
//  - the draw has a GAIN: the blade comes out drawCm of hand travel for drawnFrac of its length (40 cm of pull for 66 of 72 cm), the
//    way a real draw also pulls the sheath back with the left hand (saya-biki) - the blade travels further than the right hand alone
//  - S_SHEATHING: a drawn blade whose tip is brought to the sheath mouth, lined up with the sheath, goes back onto the rail and slides
//    home as you push (the same gain); pulling back out frees it again; letting go mid-way slides it home
//  - letting go mid-draw slides the blade home (no longer instant)
// Pure state machine (self-tested), fed every frame with the two grip points, the sheath's rail (mouth + outward axis) and, while
// drawn, the blade's tip and direction in world units. References (playbook ch02 / pattern catalog):
//  - HAND-013 / VRIK slots: a holster is a pose, a hand and an accept-list; cross-body by default (the katana on the LEFT hip is drawn by
//    the RIGHT hand); discoverability by a haptic tick on hover.
//  - "Hysteresis on the grab threshold" (VRIK x1.75 distance, RE4VR grip 0.333 / 0.363): entry and exit always differ.
//  - HAND-017: one hand owns (the right hand on the hilt); the support hand (left on the sheath) never takes the blade.
//  - God of War VR (MIT): the Blades / axe are equipped by a reach-and-grab at the shoulder, with a pulse on the catch.
#pragma once
#include <cmath>
#include <cstdint>
#include "grab_zone.h"
namespace sword {
enum State { S_SHEATHED = 0, S_DRAWING = 1, S_DRAWN = 2, S_SHEATHING = 3 };
static const char *kStateName[4] = {"in the sheath", "being drawn", "drawn (in your hand)", "going back into the sheath"};
struct Cfg {
    float grabCm = 12.0f, hiltGrabCm = 10.0f, leaveMul = 1.75f;   // grab radius around the sheath mouth / along the hilt, leave at x1.75
    float gripOn = 0.5f, gripOff = 0.3f;        // grip hysteresis
    float hiltCm = 25.0f, bladeCm = 72.0f;     // the hilt sticks out of the mouth hiltCm; the blade is bladeCm long
    float drawnFrac = 0.92f;                    // past this much of the blade the katana is free in the hand
    float drawCm = 40.0f;                       // 0.18.29: hand travel along the rail that frees the blade (the gain = drawnFrac * bladeCm / drawCm)
    float homeCmS = 220.0f;                     // 0.18.29: a let-go blade slides home at this speed
    float sheathOutMult = 2.0f;   // 0.22.68 (owner: "increase the sheathing radius to the left of the body, I keep missing"): the tip may be this many times sheathTipCm off the mouth's line outward (to the left)
    float sheathTipCm = 8.0f, sheathDeg = 35.0f;   // 0.18.29: the tip within this of the mouth's line, the blade within this angle of the sheath
    float sheathOutCm = 8.0f, sheathInCm = 4.0f;   //          and the tip between sheathOutCm outside and sheathInCm inside the mouth
    float unsheathCm = 6.0f;                    // 0.18.29: pulling the hand this far back out of a full-length sheathing frees the blade again
    int needSheathHand = 0;                     // 1 = the blade only DRAWS while the left hand holds the sheath (0.18.30 default 0, owner: "draw with just the right hand on the grip")
    float freeMinFrac = 0.6f, freeExt = 0.93f;   // 0.18.31 (owner: "a tiny bit longer"): 0.5 / 0.9 -> 0.6 / 0.93   // 0.18.30 (owner: "until the arm is mostly extended"): past half the blade, an arm at 90 % of its reach frees it
    // 0.18.38 (owner: "the ini settings for grip placement don't seem to do anything - the right hand is still too far up the hilt no matter
    // what I change"): the rail's origin (the katana joint) is NOT the guard - the guard sits guardCm further out along the rail (from your
    // captured left grip: about 16 cm). The hilt you can grab is guardCm .. guardCm + hiltCm, the right fist sits rightCm below the guard
    // wherever you took the hilt, the left fist on the sheath at leftAx along the rail. (0.18.32's gripLowerCm, relative to where your
    // controller took the hilt and clamped to the wrong segment, is gone.)
    float guardCm = 0.0f, rightCm = 6.0f, leftAx = 0.0f;
    // 0.18.40 (owner: "I want sheathing to be player driven, not an animation - once the sword tip reaches the sheath mouth (around where
    // the left hand sits), the player must slide it back in"; playbook ch02 guided insertion: a line, a depth along it, the hand riding it):
    //  - mouthAx: the real sheath mouth along the rail (the guard's place less sword_mouth_below_guard_cm); the tip is taken there, with a
    //    window that reaches sheathInWinCm INTO the sheath (the blade's true length is not known exactly - the window absorbs it)
    //  - the blade may sit up to sheathOverCm further out than "fully out" while it is being guided in (no jump at the catch)
    //  - releaseHome = 0: letting go of a drawn katana keeps it in Jin's hand (it only goes away by sheathing it); 1 = 0.18.26's return
    //  - autoHome = 0: letting go mid-draw / mid-sheathe leaves the blade where it is in the sheath (take the hilt again to go on); 1 = it slides home
    // 0.18.41 tipLenCm: from the rail's origin as carried by the drawn katana to the REAL tip (sword_blade_out_cm - mouthAx): the 0.18.40
    // log had the tip 45 cm too deep with bladeCm (72) - the blade clears the mouth after ~45 cm of rail, which is where your draws free it
    float mouthAx = 0.0f, sheathInWinCm = 25.0f, sheathOverCm = 40.0f, tipLenCm = 72.0f; int releaseHome = 0, autoHome = 0;
    float handHalfCm = 4.5f;                    // 0.18.30: the fist's half width - its centre stays this far from the guard / the pommel
    float rumbleFullCmS = 80.0f, rumbleMax = 0.35f;
    // 0.18.98 (owner: "sometimes I would try and move my sword upwards around the sheathe mouth but it thought I was sheathing it - you need to
    // go down to sheathe"): the tip is only caught while it moves INTO the sheath (down its axis) at sheathInSpeedCmS or more (0 = any)
    float sheathInSpeedCmS = 12.0f;
    // 30 Nov (owner: the sword "disappeared" twice in a fight - the mouth took a blade swung into an enemy's weapon at 45.9 m/s, 57 deg to the sheath,
    // and one at 83 deg while he defended; "I don't want this to happen again ... BUT MAKE SURE MOVING THE SWORD DOWN RELATIVELY DIRECTLY INTO THE
    // SHEATHE AT FAST SPEEDS WILL STILL SHEATHE IT"). A swing turns the blade - its tip moves ACROSS the blade's line; sheathing pushes the tip ALONG
    // it. "Straight in" = the blade within sheathDirectDeg of the sheath's line AND the tip's movement (from the mouth's own point of view, so Jin's
    // walking does not count) within sheathDirectDirDeg of the way in. A tip moving at sheathFastCmS or more is taken only when it comes straight in;
    // slower, the window is what it was. In::noSwingSheath (the 0.7 s after a swing / cut / clash / defence) also gives way to a straight-in blade.
    // sheathFastCmS 0 = no speed rule.
    // 49 / 50 deg: wide on purpose (the owner: "RELATIVELY directly") - a hand sheathing past its own hip points the blade 30 - 60 deg down, the scabbard
    // hangs 25; his two swings came at 57 and 83 deg to it, with the tip moving across the blade.
    float sheathFastCmS = 250.0f, sheathDirectDeg = 49.0f, sheathDirectDirDeg = 50.0f;
    grab_zone::Zone hiltZone{}; // Only the seated right-hand pickup, never the visible rail itself.
    float gain() const { return drawCm > 1.0f ? drawnFrac * bladeCm / drawCm : 1.0f; }
};
// Snapshot the accepted insertion line in the camera frame before room-scale
// head motion. The drawn blade still follows the visible scabbard.
struct GuideRef {
    float anchor[3]{},yaw=0;
    unsigned scene=0,origin=0,center=0;
    bool ok=false;
    bool valid() const {return ok && std::isfinite(anchor[0]+anchor[1]+anchor[2]+yaw);}
};
struct Guide {
    GuideRef base{};
    float offset[3]{},direction[3]{},mouth[3]{},axis[3]{};
    bool model=false;
    // True when the old and new hand projections cannot be compared.
    bool locate(const GuideRef& ref,bool alt,const float *p,const float *d,bool start){
        const bool had=base.valid(),have=ref.valid();
        if(!start && had && have && base.scene==ref.scene && base.origin==ref.origin &&
           base.center==ref.center){
            const float delta=ref.yaw-base.yaw,c=cosf(delta),sn=sinf(delta);
            mouth[0]=ref.anchor[0]+offset[0]*c-offset[1]*sn;
            mouth[1]=ref.anchor[1]+offset[0]*sn+offset[1]*c;
            mouth[2]=ref.anchor[2]+offset[2];
            axis[0]=direction[0]*c-direction[1]*sn;
            axis[1]=direction[0]*sn+direction[1]*c;
            axis[2]=direction[2];
            return false;
        }
        // With no matched anchor, follow the available physical socket.
        // A source change must not cause an artificial push or withdrawal.
        const bool rebase=!start && (had || have || model!=(!alt));
        model=!alt;
        base=ref;
        for(int k=0;k<3;k++){
            mouth[k]=p[k];axis[k]=d[k];
            if(have){offset[k]=p[k]-ref.anchor[k];direction[k]=d[k];}
        }
        return rebase;
    }
};
struct In { bool carrySheath=false; bool noSword = false;   /* 0.22.277 no sword on Jin's hip: no hover ticks, no grab of the sheath or the hilt */ bool noDraw = false;   /* 0.19.57 on a beam / log / rope (Jin's mode 4 / 18): the blade does not come out */ bool noGrab = false;   /* 0.19.30 after the crouch drop: the hilt is not taken again until the grip is let go */ bool noSheath = false;   /* 0.19.28 Jin knocked down / thrown (mode 17): his pose swings the sheath onto the blade - no sheathing */ bool noSwingSheath = false;   /* 30 Nov the 0.22.272 time after a swing / a cut / a clash / a defence in a fight: no catch unless the blade comes straight in (Cfg::sheathDirectDeg) */ bool alt = false; float mouth2[3] = {0, 0, 0}, axis2[3] = {0, 0, 1}, outDir2[3] = {0, 0, 0}; bool outOk2 = false;   /* 30 Nov a second place where the blade is taken: the scabbard as it would hang at YOUR hip (gotvr.cpp ownHip); the blade is still shown going into Jin's */ bool keepInHand = false;   /* 0.19.22 a standoff after your strike: letting go never puts the katana back */ bool leftBusy = false;   /* 0.18.92: the left hand holds the hilt with the right (two hands) - it never takes the sheath then */
    GuideRef guide{};
    std::int64_t returnSample=0; // Pose timestamp (ns), independent of the number of rendered eyes.
    bool movingReturn=false, hipFallback=false;
    float hand[2][3]; float grip[2]; bool valid[2]; float mouth[3], axis[3]; float dt, unitsPerCm; float armExt = 0.0f;   // armExt: the right arm's reach used (0..1+), from the job's IK
            bool bladeOk; float tip[3], dir[3];
            float combatBaseDeg = 0.f; // Angle before combat assistance. Zero outside combat.
            float unassistedTipCm = 0.f; // Before outward and running/combat assistance, on either rail.
            // Level anatomical left at each mouth. A missing basis grants no extra reach.
            float returnLeft[2][2]{};
            bool combatLeftReturn = false; // Worn, free off hand, no ongoing or fading support grip.
            bool preserveHilt = false; // Scripted hilt holds (e.g. standoff).
            float roomHiltCm = 1e9f; // Distance to the chosen body-relative center, in real centimetres.
            // The riding hand can offer a competing target. Only a new
            // pickup on the seated rail is affected, never an existing hold.
            float hiltPriorityCm = 1e9f;
            bool ownHipGrab = false; // Independent admission for the left hand. Does not enable a second hilt.
            float roomHipCm = 1e9f; // LOCAL reach distance only, never a socket.
            float outDir[3] = {0, 0, 0}; bool outOk = false; };   // 0.22.68 outDir: unit, from Jin's body out through the sheath mouth (his left, level) - the catch is wider that way   // dir: the blade's unit direction tip -> pommel (= the rail axis when it is in the sheath)
struct Out { int pulseHand[2]; float pulseAmp[2]; int pulseMs[2]; float rumble; bool event; const char *what; bool yieldedGrip = false; };
struct Sys {
    int state = S_SHEATHED; bool onSheath = false, onHilt = false, hoverSheath = false, hoverHilt = false, homing = false;
    float s = 0.0f, speed = 0.0f, dSheath = 0.0f, dHilt = 0.0f;   // s: how far the blade is out (cm)
    float a0 = 0.0f, s0 = 0.0f, hiltT = 0.0f;   // 0.18.29: hand axial position and s at the grab / sheathing start; where along the hilt the hand holds (cm from the guard)
    float tipAx = 0.0f, tipPerp = 0.0f, tipDeg = 0.0f; bool tipNear = false;   // the drawn blade's tip against the mouth (logged)
    bool trackingPaused = false, requireGripRelease = false;
    bool lostHilt = false;
    bool gripWas[2]{},supportWas=false,supportPressed=false;
    float pickupOffsetCm = 0; // Initial separation of a custom grab from the visible hilt.
    void interruptGrabs() { gripWas[0]=gripWas[1]=supportWas=true; supportPressed=false; }
    void sampleSupport(bool valid,float squeeze) {
        supportPressed=grab_zone::sample(supportWas,valid,squeeze,.65f,.35f,true).pressed;
    }
    float awayS = 0; // Physical separation, integrated only on usable controller samples.
    float prevTipAx = 0.0f, tipInVel = 0.0f; bool prevTipOk = false;   // 0.18.98 the tip's speed along the sheath axis (cm/s, negative = going in)
    // 30 Nov the tip against one mouth: A = Jin's scabbard (tipAx / tipPerp / tipDeg / tipInVel above mirror it), B = the scabbard at your own hip
    struct TipAt {
        float wristIn=0; // Signed cm/s toward this socket while moving.
        bool movingAssist=false;
        // A brief continuation of a measured crossing, private to this rail.
        float endAgeMs=-1.f, endAxis[3]{};
        bool endReady=false, endReturn=false;
        void cancelEnd(){endReady=endReturn=false;endAgeMs=-1.f;}
        float ax = 0, perp = 0, deg = 0, inVel = 0, spd = 0, dirDeg = 180.0f, prevAx = 0, prevRel[3] = {0, 0, 0}, vel[3] = {0, 0, 0}; float radius = 0, outward = 0; bool leftReturn = false, prevOk = false, in = false, close = false, direct = false, fast = false, precise = false; };
    TipAt tipA, tipB; int caughtBy = 0;   // which mouth took the blade last: 1 Jin's scabbard, 2 your own hip
    int refused = 0;   // this step a tip inside a mouth's window, moving in, was NOT taken: 1 knocked down / Ghost Stance, 2 the time after a swing and not straight in, 3 fast and not straight in
    float hAxLast = 0.0f;   // the hand along the line the slide is measured on (Jin's rail, or your own hip's while a catch there is guided home)
    Guide guidedHip{};
    // A return to the visible socket during locomotion can also be
    // guided in controller space. This never changes the rendered socket.
    bool movingRail=false;
    float closestReturnCm=0;
    static constexpr float drawStartCm=1.5f;
    bool wideReturn=false,seatStill=false;
    GuideRef prevGuide{};
    std::int64_t prevReturnSample=0;
    bool prevFallback=false, prevBlocked=false;
    float prevWrist[3]{};
    static float dist(const float *a, const float *b) { const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; return sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); }
    static float rightT(const Cfg &c) { const float lo = c.guardCm + c.handHalfCm, hi = c.guardCm + c.hiltCm - c.handHalfCm, v = c.guardCm + c.rightCm; return v < lo ? lo : v > hi ? (hi > lo ? hi : lo) : v; }
    void reset() {
        movingRail=seatStill=wideReturn=false; guidedHip={}; prevGuide={};
        prevReturnSample=0; prevFallback=prevBlocked=false; closestReturnCm=0;
        pickupOffsetCm=0; lostHilt = false; awayS = 0; caughtBy = 0; refused = 0; tipA = TipAt{}; tipB = TipAt{}; requireGripRelease = false; trackingPaused = false; prevTipOk = false; state = S_SHEATHED; onSheath = onHilt = hoverSheath = hoverHilt = homing = tipNear = false; s = speed = a0 = s0 = hiltT = 0.0f; }
    void resetForScene() { reset(); interruptGrabs(); requireGripRelease = true; }
    void pauseGeometry() { if(state!=S_SHEATHED)seatStill=false; interruptGrabs(); awayS = 0; tipNear = false; trackingPaused = true; prevTipOk = false; tipInVel = speed = 0.0f; tipA.prevOk = tipB.prevOk = false; tipA.cancelEnd(); tipB.cancelEnd(); }
    void step(const In &in, const Cfg &c, Out &o) {
        o.yieldedGrip = false;
        o.pulseHand[0] = o.pulseHand[1] = 0; o.pulseAmp[0] = o.pulseAmp[1] = 0; o.pulseMs[0] = o.pulseMs[1] = 0; o.rumble = 0; o.event = false; o.what = ""; refused = 0;
        // Consume each squeeze before testing reach, occupancy, unlocks or
        // state. Moving the hand, changing modes or widening the volume while
        // running cannot turn a rejected press into a later acquisition.
        bool pressed[2];
        for (int h=0; h<2; ++h)
            pressed[h]=grab_zone::sample(gripWas[h],in.valid[h],in.grip[h],c.gripOn,c.gripOff,true).pressed;
        // A held grip across death/loading is not a new grab. Missing tracking
        // is not a release either. Require a real released sample, then let a
        // subsequent squeeze use the ordinary hilt-distance/draw rules.
        if (requireGripRelease) {
            if (in.valid[1] && std::isfinite(in.grip[1]) && in.grip[1] < c.gripOff)
                requireGripRelease = false;
            return;
        }
        // Missing pose is not a release. Freeze ownership and rail progress; never
        // estimate insertion speed across a tracking gap. The first recovered pose
        // rebases the rail so reacquisition cannot draw/sheath by itself.
        if (!in.valid[1]) {
            pauseGeometry();
            return;
        }
        // A hand-carried sheath has its own two-controller progress frame.
        // Relinquish the worn A guide on transfer to this or a scripted owner.
        const bool dropRail=movingRail && (in.carrySheath || in.preserveHilt || in.keepInHand);
        if(dropRail || state!=S_SHEATHING)movingRail=false;
        if (trackingPaused) {
            trackingPaused = false; prevTipOk = false; tipInVel = speed = 0.0f; tipA.prevOk = tipB.prevOk = false;
            const bool resumeHip=state==S_SHEATHING && caughtBy==2 && in.guide.valid() &&
                (in.alt || (guidedHip.base.valid() && guidedHip.base.scene==in.guide.scene &&
                 guidedHip.base.center==in.guide.center && guidedHip.base.origin==in.guide.origin));
            if(movingRail)guidedHip.locate(in.guide,false,in.mouth,in.axis,false);
            else if(resumeHip)guidedHip.locate(in.guide,in.alt,in.mouth2,in.axis2,false);
            else if(caughtBy==2)caughtBy=1;
            const float u0 = in.unitsPerCm > 0 ? in.unitsPerCm : 1.0f;
            const float *rail=(resumeHip||movingRail)?guidedHip.mouth:in.mouth,*axis=(resumeHip||movingRail)?guidedHip.axis:in.axis;
            a0=0;
            for(int k=0;k<3;++k)a0+=(in.hand[1][k]-rail[k])*axis[k]/u0;
            if(seatStill && onHilt && state==S_SHEATHED && in.guide.valid())
                guidedHip.locate(in.guide,false,in.hand[1],in.axis,true);
            else seatStill=false;
            hAxLast=a0;
            s0 = s;
            return;
        }
        const float u = in.unitsPerCm > 0 ? in.unitsPerCm : 1.0f, g = c.gain();
        auto pulse = [&](int h, float a, int ms) { o.pulseHand[h] = 1; if (a > o.pulseAmp[h]) { o.pulseAmp[h] = a; o.pulseMs[h] = ms; } };
        auto ev = [&](const char *w) { o.event = true; o.what = w; };
        auto axial = [&](const float *p) { const float d[3] = {p[0] - in.mouth[0], p[1] - in.mouth[1], p[2] - in.mouth[2]}; return (d[0] * in.axis[0] + d[1] * in.axis[1] + d[2] * in.axis[2]) / u; };
        // Separate grip targets, never a capsule spanning the empty space
        // between the player's hip and the animated socket. The same minimum
        // drives entry, hover and leave hysteresis. Keep the visible rail and
        // right-hand draw coordinates intact until explicit detachment.
        auto leftDistance = [&](const float *mouth,const float *axis) {
            float q[3];
            for(int k=0;k<3;++k)q[k]=mouth[k]+axis[k]*c.leftAx*u;
            return in.valid[0] ? dist(in.hand[0],q)/u : 1e9f;
        };
        const float modelCm=leftDistance(in.mouth,in.axis);
        const bool canReachHip=in.ownHipGrab && in.valid[0] && !in.carrySheath;
        const float altCm=canReachHip && in.alt ? leftDistance(in.mouth2,in.axis2) : 1e9f;
        const bool byRoom=canReachHip && in.roomHipCm>=0 && in.roomHipCm<altCm && in.roomHipCm<modelCm;
        const float hipCm=byRoom ? in.roomHipCm : altCm;
        const bool byOwnHip=hipCm<modelCm && std::isfinite(hipCm);
        dSheath=byOwnHip ? hipCm : modelCm;
        const float hAxRail = in.valid[1] ? axial(in.hand[1]) : 0.0f;
        auto axial2 = [&](const float *p) { const float d[3] = {p[0] - guidedHip.mouth[0], p[1] - guidedHip.mouth[1], p[2] - guidedHip.mouth[2]}; return (d[0] * guidedHip.axis[0] + d[1] * guidedHip.axis[1] + d[2] * guidedHip.axis[2]) / u; };
        // 30 Nov a blade taken at your own hip is guided home along THAT line (Jin's rail can be turned 27 - 51 deg from it in the sword stance - a push
        // down your own hip would move the blade only 0.6 - 0.9 of the way). Whenever that guiding ends, the hand is rebased onto Jin's rail.
        const bool guidingReturn=state==S_SHEATHING && (caughtBy==2 || movingRail);
        const bool useB=caughtBy==2 && in.alt;
        const bool rebase=dropRail || (guidingReturn && guidedHip.locate(in.guide,useB,useB?in.mouth2:in.mouth,
                                                                useB?in.axis2:in.axis,false));
        float hAx = guidingReturn ? axial2(in.hand[1]) : hAxRail; hAxLast = hAx;
        if(rebase){s0=s;a0=hAx;awayS=0;}
        auto toRail = [&]() { if (caughtBy==2 || movingRail) { movingRail=false; a0 = hAxRail - (hAx - a0); hAx = hAxRail; hAxLast = hAx; caughtBy = 1; } };   // keep the slide's progress, measure on Jin's rail again
        {   // 0.18.28: the hilt is a segment (mouth .. pommel, riding out with the blade): any point along it can be grabbed
            dHilt = 1e9f; if (in.valid[1]) { float t = hAx - s; t = t < c.guardCm ? c.guardCm : t > c.guardCm + c.hiltCm ? c.guardCm + c.hiltCm : t;
                float q[3]; for (int k = 0; k < 3; k++) q[k] = in.mouth[k] + in.axis[k] * (t + s) * u; dHilt = dist(in.hand[1], q) / u; }
        }
        const float physicalHiltCm=dHilt;
        const bool custom=state==S_SHEATHED && !in.carrySheath && c.hiltZone.enabled();
        if (custom) dHilt=in.roomHiltCm;
        const float reach=custom ? c.hiltZone.radiusCm : c.hiltGrabCm;
        // ---- the left hand on the sheath ----
        const bool hs = !in.noSword && dSheath < c.grabCm; if (hs && !hoverSheath && !onSheath && !in.leftBusy && in.valid[0]) pulse(0, 0.12f, 10); hoverSheath = hs;
        if (!onSheath && !in.leftBusy && !in.noSword && pressed[0] && dSheath < c.grabCm) { onSheath = true; pulse(0, 0.45f, 25); ev(byRoom ? "left hand took the sheath at your physical left hip" : byOwnHip ? "left hand took the sheath at your own hip" : "left hand took the sheath"); }
        else if (onSheath && !in.carrySheath && (!in.valid[0] || in.grip[0] < c.gripOff || dSheath > c.grabCm * c.leaveMul)) { onSheath = false; ev("left hand let go of the sheath"); }
        // Only capture a new hilt after relaxing the grip if tracking moved far
        // off a seated handle. Do not take the left hand out of service.
        if (in.grip[1] < c.gripOff) lostHilt = false;
        // A moving return can end with the original squeeze held. Keep
        // the seated baseline while that same wrist stays still in the room.
        // No timer, and no deadzone subtracted from the first actual pull.
        if(seatStill && (!in.guide.valid() || !onHilt || in.grip[1]<c.gripOff ||
           in.carrySheath || c.needSheathHand || in.noDraw || in.noGrab || in.noSword ||
           in.preserveHilt || in.keepInHand || (state!=S_SHEATHING && state!=S_SHEATHED)))seatStill=false;
        if(seatStill && state==S_SHEATHED){
            guidedHip.locate(in.guide,false,in.hand[1],in.axis,false);
            // Sideways wrist movement cannot draw a seated sword. Preserve
            // the full axial pull on the first sample above normal draw onset.
            const float baseline=axial(guidedHip.mouth);
            seatStill=g*(hAx-baseline)<=drawStartCm;
            a0=seatStill?hAx:baseline;
        }
        // The last measured right-hand step still applies on the very frame
        // the left hand takes the worn sheath or another action.
        if(onSheath || in.leftBusy || (in.valid[0] && in.grip[0]>=c.gripOff))seatStill=false;
        const int state0=state;
        const float s1 = s;
        // ---- the right hand on the hilt (sheathed / being drawn) ----
        if (state == S_SHEATHED || state == S_DRAWING) {
            const bool yield = state==S_SHEATHED && !onHilt && in.hiltPriorityCm < 1e9f &&
                (lostHilt || in.noSword || in.noGrab || !(dHilt < reach && dHilt < in.hiltPriorityCm));
            o.yieldedGrip = yield && pressed[1];
            const bool hh = !yield && !lostHilt && !in.noSword && dHilt < reach;
            if (hh && !hoverHilt && !onHilt && !in.noGrab && in.valid[1]) pulse(1, 0.12f, 10);
            hoverHilt = hh;
            if (!onHilt && hh && !in.noGrab && pressed[1]) {
                // Let an intentionally distant grab stay seated. Subsequent
                // withdrawal is still measured against the moving real handle.
                pickupOffsetCm=custom ? fmaxf(0.f,physicalHiltCm-12.f) : 0.f;
                onHilt = true; homing = false; a0 = hAx; s0 = s; hiltT = rightT(c);   // 0.18.38: always rightCm below the guard (the fist clear of the guard and the pommel)
                pulse(1, 0.6f, 30); ev("right hand took the hilt");
            } else if (onHilt && (!in.valid[1] || in.grip[1] < c.gripOff)) { onHilt = false; homing = c.autoHome && s > 0.0f; ev(s > 1.0f ? "right hand let go - the blade slides home" : "right hand let go of the hilt"); pulse(1, 0.3f, 20); }
            const bool canSlide = onHilt && (onSheath || !c.needSheathHand) && !(in.noDraw && state == S_SHEATHED);
            if (onHilt && in.noDraw && state == S_SHEATHED) { a0 = hAx; s0 = 0.0f; s = 0.0f; }   // held, but it stays in: the pull starts from here once allowed
            if (canSlide) { const float t = s0 + g * (hAx - a0), top = s0 > c.bladeCm ? fminf(s0, c.bladeCm + c.sheathOverCm) : c.bladeCm; s = t < 0.0f ? 0.0f : t > top ? top : t; }
            else if (onHilt && s > 0.0f) { a0 = hAx; s0 = s; }   // the left hand let go mid-draw: the blade stays, the pull starts again from here
            if (!onHilt && homing) { s = fmaxf(0.0f, s - c.homeCmS * in.dt); if (s <= 0.0f) homing = false; }
            if (s > drawStartCm && state == S_SHEATHED) { state = S_DRAWING; ev("the blade is coming out"); }
            if (s <= 0.5f && state == S_DRAWING) { state = S_SHEATHED;   /* 0.18.31: 1.5 / 0.5 cm hysteresis (the log flickered out / in at 1 cm) */ s = onHilt ? s : 0.0f; homing = false; ev("the blade is back in the sheath"); pulse(1, 0.5f, 25); pulse(0, 0.35f, 25); }
            if (state == S_DRAWING && onHilt && (s >= c.drawnFrac * c.bladeCm || (s >= c.freeMinFrac * c.bladeCm && in.armExt >= c.freeExt))) { state = S_DRAWN; tipNear = false; prevTipOk = false; pulse(1, 0.9f, 60); pulse(0, 0.5f, 40); ev("DRAWN - the katana is free in your hand"); }
        } else if (state == S_DRAWN) {
            if (c.releaseHome && !in.keepInHand && (!in.valid[1] || in.grip[1] < c.gripOff)) {   // sword_release_home = 1: letting go of a drawn katana puts it back
                state = S_SHEATHED; onHilt = false; homing = false; s = 0.0f; pulse(1, 0.4f, 25); ev("right hand let go of the drawn katana - back in the sheath");
            } else if (!in.bladeOk) { prevTipOk = false; tipNear = false; tipA.cancelEnd(); tipB.cancelEnd(); }
            else if (in.bladeOk) {   // the tip at the mouth, lined up -> back onto the rail (it stays in Jin's hand otherwise, grip or not)
                // 0.18.42 the catch at the LEFT HAND while it holds the sheath (where you feel the mouth), within 10 cm of the setting's place
                // Keep the original visible catch when both grab volumes overlap.
                // A remote hand must not shift Jin's socket while held only at our hip.
                float mAx = c.mouthAx; if (onSheath && in.valid[0] && (!byOwnHip || modelCm<=c.grabCm*c.leaveMul)) { const float la = axial(in.hand[0]); mAx = la < c.mouthAx - 10.0f ? c.mouthAx - 10.0f : la > c.mouthAx + 10.0f ? c.mouthAx + 10.0f : la; }
                // Compare two distinct controller packets. Repeated eye ticks
                // and the first pose after a discontinuity cannot drive a catch.
                const bool clocked=in.returnSample>0 && prevReturnSample>0;
                const bool framed=in.guide.valid();
                const bool continuous=prevTipOk && framed==prevGuide.valid() &&
                    (!framed || (prevGuide.scene==in.guide.scene && prevGuide.origin==in.guide.origin &&
                                 prevGuide.center==in.guide.center)) && !(prevBlocked && !in.noSheath);
                // Ownership must hold on both packets, even when the same pose
                // is reused after a support hand or gameplay state change.
                const bool canContinue=framed && in.returnSample>0 && in.movingReturn &&
                    in.combatLeftReturn && in.combatBaseDeg>0 && onHilt && !onSheath &&
                    in.valid[0] && in.grip[0]<c.gripOff && in.grip[1]>=c.gripOff &&
                    !in.leftBusy && !in.carrySheath && !in.noSheath && !in.keepInHand &&
                    !in.preserveHilt && !in.noGrab && !in.noDraw && !in.noSword;
                if(!canContinue) tipA.cancelEnd();
                if(!canContinue || !in.alt || in.hipFallback!=prevFallback) tipB.cancelEnd();
                if(continuous && clocked && in.returnSample==prevReturnSample){
                    prevBlocked=in.noSheath;
                    return;
                }
                const float dt=clocked ? float(in.returnSample-prevReturnSample)*1.e-9f : in.dt;
                const bool paired=continuous && dt>1.e-4f && dt<=.065f;
                if(!paired) tipA=tipB=TipAt{};
                else if(in.hipFallback!=prevFallback) tipB=TipAt{};
                const bool moving=paired && framed && in.movingReturn && !onSheath && !in.carrySheath &&
                    !in.noSheath && !in.leftBusy && !in.preserveHilt && !in.keepInHand;
                // Transport the old tip delta and grip into this sample's
                // basis. Running, smooth turning and snap turns are not pushes.
                const float yaw=paired && framed ? in.guide.yaw-prevGuide.yaw : 0.f;
                const float cs=moving ? cosf(yaw) : 1.f, sn=moving ? sinf(yaw) : 0.f;
                auto turn=[&](float *v) {
                    const float x=v[0], y=v[1];
                    v[0]=cs*x-sn*y; v[1]=sn*x+cs*y;
                };
                float gripDelta[3]{};
                if(framed) {
                    if(moving) turn(prevWrist);
                    for(int k=0;k<3;k++){
                        const float wrist=(in.hand[1][k]-in.guide.anchor[k])/u;
                        gripDelta[k]=prevWrist[k]-wrist;
                        prevWrist[k]=wrist;
                    }
                }
                // 30 Nov one test, run against each place the blade can be taken (Jin's scabbard; your own hip when In::alt). Returns the tip along that line.
                auto evalTip = [&](TipAt &t, const float *mouth, const float *axis, float mouthAx, const float *outDir, bool outOk, const float *left) {
                    const float d[3] = {in.tip[0] - mouth[0], in.tip[1] - mouth[1], in.tip[2] - mouth[2]};
                    const float ta0 = (d[0] * axis[0] + d[1] * axis[1] + d[2] * axis[2]) / u, ta = ta0 - mouthAx; float pp[3]; for (int k = 0; k < 3; k++) pp[k] = d[k] - axis[k] * ta0 * u;
                    float perp = sqrtf(pp[0] * pp[0] + pp[1] * pp[1] + pp[2] * pp[2]) / u;
                    const float actual = perp;
                    t.outward = outOk ? (pp[0] * outDir[0] + pp[1] * outDir[1] + pp[2] * outDir[2]) / u : 0.f;
                    if (outOk && c.sheathOutMult > 1.0f) { const float po = t.outward; if (po > 0.0f) { const float rest = perp * perp - po * po; perp = sqrtf((rest > 0.0f ? rest : 0.0f) + (po / c.sheathOutMult) * (po / c.sheathOutMult)); } }   // 0.22.68 outward (left) off the line counts less
                    const float rel[3] = {d[0] / u, d[1] / u, d[2] / u};
                    float prior[3] = {t.prevRel[0],t.prevRel[1],t.prevRel[2]};
                    const bool motion=moving && t.prevOk;
                    if(motion) {turn(prior);turn(t.vel);}
                    const float dx=prior[0]-rel[0],dy=prior[1]-rel[1],dz=prior[2]-rel[2];
                    const float dist2=dx*dx+dy*dy+dz*dz;
                    const float inward=dx*axis[0]+dy*axis[1]+dz*axis[2];
                    t.wristIn=motion ? (gripDelta[0]*axis[0]+gripDelta[1]*axis[1]+gripDelta[2]*axis[2])/dt : 0.f;
                    if(t.prevOk && paired) {
                        // Project both samples onto the *same* axis, so the
                        // animated socket cannot turn an exit into an entry.
                        const float v=motion ? -inward/dt : (ta0-t.prevAx)/dt;
                        t.inVel=.5f*t.inVel+.5f*v;
                        for(int k=0;k<3;k++) t.vel[k]=.5f*t.vel[k]+.5f*(rel[k]-prior[k])/dt;
                        t.spd = sqrtf(t.vel[0] * t.vel[0] + t.vel[1] * t.vel[1] + t.vel[2] * t.vel[2]);
                        float ci = t.spd > 1.0f ? -(t.vel[0] * axis[0] + t.vel[1] * axis[1] + t.vel[2] * axis[2]) / t.spd : -1.0f; ci = ci > 1 ? 1 : ci < -1 ? -1 : ci; t.dirDeg = acosf(ci) * 57.2957795f; }
                    else { t.inVel = 0.0f; t.spd = 0.0f; t.dirDeg = 180.0f; t.vel[0] = t.vel[1] = t.vel[2] = 0.0f; }
                    const bool crossedEnd = t.prevOk && t.prevAx - mouthAx > -c.sheathInWinCm &&
                        t.prevAx - mouthAx < c.sheathOutCm && ta <= -c.sheathInWinCm;
                    t.prevAx = ta0; for (int k = 0; k < 3; k++) t.prevRel[k] = rel[k]; t.prevOk = true;
                    float cd = in.dir[0] * axis[0] + in.dir[1] * axis[1] + in.dir[2] * axis[2]; cd = cd > 1 ? 1 : cd < -1 ? -1 : cd; const float deg = acosf(cd) * 57.2957795f;
                    t.fast = c.sheathFastCmS > 0.0f && t.spd >= c.sheathFastCmS;
                    // Eleven one-hand catches in the intro were 15-35 cm off
                    // the mouth, yet passed both direction tests. Never expand
                    // a follow-through into an insertion. Keep this decision
                    // through the deceleration of that same pass, even when the
                    // swing detector has no event. Holding the sheath is intent.
                    const bool samePass = t.precise && prevTipOk && ta < c.sheathOutCm * 2.f &&
                        ta > -c.sheathInWinCm - 5.f && actual < c.sheathTipCm * 2.f && t.inVel < 0;
                    t.precise = !onSheath && !in.carrySheath && in.unassistedTipCm > 0.f &&
                        (in.noSwingSheath || t.fast || samePass);
                    t.radius = t.precise ? fminf(in.unassistedTipCm, c.sheathTipCm) : c.sheathTipCm;
                    // Keep the full assisted reach up to the normal insertion angle.
                    // Only taper the extra radius at the edge of the combat cone.
                    // A held scabbard, precise swing and ordinary running keep their own rules.
                    if (!t.precise && !onSheath && !in.carrySheath && in.combatBaseDeg > 0.f &&
                        in.unassistedTipCm > 0.f && t.radius > in.unassistedTipCm &&
                        c.sheathDeg > in.combatBaseDeg && deg > in.combatBaseDeg) {
                        const float edge = fminf(1.f, (deg - in.combatBaseDeg) / (c.sheathDeg - in.combatBaseDeg));
                        t.radius -= (t.radius - in.unassistedTipCm) * (0.16f * edge);
                    }
                    t.direct = deg <= c.sheathDirectDeg && t.dirDeg <= c.sheathDirectDirDeg;
                    // In combat the precise catch ignores leftward assistance.
                    // Give a straight, one-handed return a small part of it back
                    // on the outside only. Keep both ordinary catches preferable.
                    t.leftReturn = t.movingAssist = false;
                    // During locomotion allow a steeper return only if the
                    // controller itself pushes down the rail. A stationary hand,
                    // a flick around the wrist or a cut across the hip cannot
                    // claim the extra reach. Preserve the post-swing limits.
                    const bool basicGripPush=motion && !in.noSwingSheath && inward>0.f &&
                        t.wristIn>fmaxf(12.f,.18f*inward/dt) &&
                        inward*inward>=.59f*dist2 && dist2<=(750.f*dt)*(750.f*dt) &&
                        t.inVel < -c.sheathInSpeedCmS;
                    const bool push=basicGripPush && t.dirDeg<=fminf(32.f,c.sheathDirectDirDeg);
                    if(push && t.precise && t.fast && !t.direct && actual<fminf(12.f,t.radius) &&
                       deg<fminf(80.f,c.sheathDeg) && deg<=c.sheathDirectDeg+35.f)
                        t.movingAssist=true;
                    const bool offLeft=in.combatLeftReturn || push;
                    if (t.precise && offLeft) {
                        t.outward = (pp[0] * left[0] + pp[1] * left[1]) / u;
                    }
                    if (t.precise && offLeft && t.direct && !in.noSheath &&
                        !in.leftBusy && !in.preserveHilt && !in.keepInHand &&
                        t.outward > actual * .5f && c.sheathOutMult > 1.f &&
                        deg <= 35.f && t.dirDeg <= 30.f && t.spd <= 600.f &&
                        t.inVel < -c.sheathInSpeedCmS && dt > 0.f && dt <= .055f) {
                        const float side = t.outward / c.sheathOutMult;
                        const float bonus = actual - sqrtf(fmaxf(0.f, actual*actual - t.outward*t.outward) + side*side);
                        const float added = fminf(4.f, fminf(t.radius / 3.f, bonus));
                        const float limit = fminf(c.sheathTipCm, t.radius + added);
                        // One sample may cross the far end. Never move the
                        // window itself or acquire a blade already behind it.
                        const bool crossed = crossedEnd && ta > -c.sheathInWinCm - 6.f;
                        // Filtered speed starts at half the first delta and
                        // can stay inward for one tick after a reversal.
                        const float maxStep = 750.f * dt;
                        if (inward > 0.f && inward*inward >= .5f*dist2 && dist2 <= maxStep*maxStep &&
                            actual < limit && ((actual >= t.radius && ta > -c.sheathInWinCm) || crossed)) {
                            t.radius = limit;
                            t.leftReturn = true;
                        }
                    }
                    // A straight push just outside the unassisted radius
                    // can also cross the bottom of the volume in one sample.
                    const bool atEnd=crossedEnd && ta > -c.sheathInWinCm-6.f;
                    const bool tailPush=atEnd && basicGripPush && t.dirDeg<=fminf(40.f,c.sheathDirectDirDeg);
                    if((push || tailPush) && t.precise && t.direct && deg<=35.f && t.spd<=600.f &&
                       (actual>=t.radius || atEnd) && !t.leftReturn){
                        const float reach=fminf(c.sheathTipCm,t.radius+fminf(2.f,t.radius*.2f));
                        if(actual<reach) { t.radius=reach; t.movingAssist=true; }
                    }
                    // A close, direct return can cross the deep end between
                    // packets and only then enter the unassisted radius. Time
                    // from the interpolated crossing, never from the first
                    // rendered frame after it. No new reach to either side.
                    t.endReturn=false;
                    const float depth=-c.sheathInWinCm-ta;
                    if(canContinue && t.endReady && motion && clocked && dt<=.040f &&
                       depth>=0.f && depth<=12.f && ta<t.ax && t.direct && deg<=30.f &&
                       t.dirDeg<=47.f && t.spd<=600.f && t.inVel < -c.sheathInSpeedCmS &&
                       inward>60.f*dt && inward*inward>=.45f*dist2 && dist2<=(650.f*dt)*(650.f*dt) &&
                       t.wristIn>fmaxf(60.f,.35f*inward/dt) && actual<24.f) {
                        turn(t.endAxis);
                        const float align=t.endAxis[0]*axis[0]+t.endAxis[1]*axis[1]+t.endAxis[2]*axis[2];
                        const float hand2=gripDelta[0]*gripDelta[0]+gripDelta[1]*gripDelta[1]+gripDelta[2]*gripDelta[2];
                        const float age=crossedEnd && inward>depth ? 1000.f*dt*depth/inward :
                            t.endAgeMs>=0.f ? t.endAgeMs+1000.f*dt : -1.f;
                        const bool steady=align>.98f && hand2<=(600.f*dt)*(600.f*dt) &&
                            (t.wristIn*dt)*(t.wristIn*dt)>=.25f*hand2;
                        t.endAgeMs=steady && age>=0.f && age<=45.f ? age : -1.f;
                        if(t.endAgeMs>=0.f && actual<fminf(12.f,in.unassistedTipCm) &&
                           !t.leftReturn && !t.movingAssist){
                            t.endReturn=t.movingAssist=true;
                            t.radius=fminf(12.f,in.unassistedTipCm);
                            perp=actual;
                        }
                    } else t.endAgeMs=-1.f;
                    t.endReady=canContinue;
                    if(canContinue)for(int k=0;k<3;k++)t.endAxis[k]=axis[k];
                    const float radius = t.radius;
                    if(t.precise) perp = actual;
                    t.ax = ta; t.perp = perp; t.deg = deg;
                    t.close = perp < radius * 1.5f && ta < c.sheathOutCm * 2.0f && ta > -c.sheathInWinCm - 5.0f && deg < c.sheathDeg * 1.5f;
                    t.in = (!motion || (inward>0.f && t.wristIn>3.f)) &&
                        perp < radius && ta < c.sheathOutCm && (ta > -c.sheathInWinCm ||
                            t.endReturn || (t.leftReturn && crossedEnd) || (t.movingAssist && tailPush && t.direct && deg<=35.f)) && deg < c.sheathDeg && (c.sheathInSpeedCmS <= 0.0f || t.inVel < -c.sheathInSpeedCmS);
                    return ta0; };
                const float ta0 = evalTip(tipA, in.mouth, in.axis, mAx, in.outDir, in.outOk, in.returnLeft[0]); float ta0B = 0.0f;
                if (in.alt) ta0B = evalTip(tipB, in.mouth2, in.axis2, c.mouthAx, in.outDir2, in.outOk2, in.returnLeft[1]); else tipB = TipAt{};
                prevGuide=in.guide; prevReturnSample=in.returnSample;
                prevFallback=in.hipFallback; prevBlocked=in.noSheath;
                tipAx = tipA.ax; tipPerp = tipA.perp; tipDeg = tipA.deg; tipInVel = tipA.inVel; prevTipAx = ta0; prevTipOk = true;
                const bool closeTip = !in.noSheath && ((tipA.close && !tipA.precise) || (tipB.close && !tipB.precise));
                if (closeTip && !tipNear && !in.noSheath && !in.noSwingSheath) pulse(1, 0.15f, 12); tipNear = closeTip;   // a tick: the tip is close to the mouth
                // -1 not in this mouth's window; 0 taken; 1 knocked down / Ghost Stance; 2 the time after a swing and not straight in; 3 fast and not straight in
                auto verdict = [&](const TipAt &t) { return !t.in ? -1 : in.noSheath ? 1 : (in.noSwingSheath && !t.direct) ? 2 : (t.fast && !t.direct && !t.movingAssist) ? 3 : 0; };
                const int va = verdict(tipA), vb = in.alt ? verdict(tipB) : -1; refused = 0;
                if (va == 0 || vb == 0) { const bool byHip = va != 0 || ((tipA.leftReturn || tipA.movingAssist) && vb==0 && !tipB.leftReturn && !tipB.movingAssist);
                    seatStill=moving;
                    // Keep the original moving rail guidance for accepted off-axis returns.
                    wideReturn=moving && (byHip ? tipB.deg : tipA.deg)>fminf(45.f,c.sheathDirectDeg);
                    caughtBy = byHip ? 2 : 1;
                    movingRail=!byHip && moving;
                    if(byHip || movingRail)guidedHip.locate(in.guide,byHip,byHip?in.mouth2:in.mouth,
                                                           byHip?in.axis2:in.axis,true);
                    state = S_SHEATHING; s = fminf(c.bladeCm + c.sheathOverCm, fmaxf(0.0f, c.tipLenCm + (byHip ? ta0B : ta0))); s0 = s; hAx = (byHip || movingRail) ? axial2(in.hand[1]) : hAxRail; hAxLast = hAx; a0 = hAx; homing = false; onHilt = true;   // where the blade IS (no jump)
                    pulse(1, 0.55f, 30); pulse(0, 0.3f, 20); ev("the tip is in the sheath mouth - guide it home");
                } else refused = va > 0 ? va : vb > 0 ? vb : 0;
            }
        } else if (state == S_SHEATHING) {
            if (!in.valid[1] || ((c.releaseHome || in.carrySheath) && in.grip[1] < c.gripOff)) { toRail(); onHilt = false; homing = c.autoHome != 0;   /* 0.18.40: the katana stays in the hand (sword_release_home 0) until it is home, grip or not */ ev(c.autoHome ? "right hand let go - the blade slides home" : "right hand let go - the blade stays where it is in the sheath"); pulse(1, 0.3f, 20); a0 = hAx; s0 = s; state = S_DRAWING; }
            else {
                const float t = s0 + g * (hAx - a0);
                if (hAx - a0 > c.unsheathCm) { toRail(); state = S_DRAWN; tipNear = false; prevTipOk = false; pulse(1, 0.5f, 25); ev("pulled back out - the katana is free again"); }
                else { const float top = fminf(s0, c.bladeCm + c.sheathOverCm); s = t < 0.0f ? 0.0f : t > top ? top : t;
                    if (s <= 1.0f) {
                        if(seatStill)guidedHip.locate(in.guide,false,in.hand[1],in.axis,true);
                        toRail(); state = S_SHEATHED; s = 0.0f; a0 = hAx; s0 = 0.0f; pulse(1, 1.0f, 110); pulse(0, 0.85f, 100); ev("SHEATHED - the blade is home"); } }   /* 0.22.199 (owner: "heavier feedback when it fully sheathes"): 0.8 / 40 ms -> 1.0 / 110 ms */
            }
        }
        // Once on the rail, the normal draw only sees the axial component.
        // A large perpendicular withdrawal used to leave the fist pinned to
        // the hip indefinitely. Use the *current* handle segment, not the
        // last sample or an expanded hover volume. Give angled insertions,
        // tracking noise and a normal fast pull time to finish first.
        if (!onHilt || state==S_DRAWN || in.carrySheath) pickupOffsetCm=0;
        if (state != S_DRAWN) tipNear = false;
        const bool guided = onHilt && state != S_DRAWN && !in.preserveHilt && !in.carrySheath &&
            !in.keepInHand && !in.noDraw && !in.noGrab && !in.noSword && !onSheath &&
            in.grip[1] >= c.gripOff && in.dt > 0 && in.dt <= .1f;
        if (guided) {
            const bool other = state == S_SHEATHING && (caughtBy==2 || movingRail);
            const float h = other ? axial2(in.hand[1]) : hAxRail;
            const float a = fminf(c.guardCm+c.hiltCm+s, fmaxf(c.guardCm+s, h));
            float q[3];
            for(int k=0;k<3;k++) q[k]=other ? guidedHip.mouth[k]+guidedHip.axis[k]*a*u : in.mouth[k]+in.axis[k]*a*u;
            const float miss=dist(in.hand[1],q)/u;
            // Do not free a part-drawn blade merely because the hip moved.
            // Releasing a seated hilt only frees the fist. It cannot draw,
            // even if the still-squeezed hand returns to the grab radius.
            const bool seated = state == S_SHEATHED;
            const float limit = (seated ? 42.f : 55.f) + pickupOffsetCm;
            // A wide accepted angle may put the controller more than 55 cm
            // from the seated hilt on the very first sample. Only continuous
            // progress with no extra separation can suspend the escape timer.
            const bool inserting=state==S_SHEATHING && (caughtBy==2 || (wideReturn && movingRail));
            if(inserting) closestReturnCm=(state0==S_SHEATHING && !rebase) ? fminf(closestReturnCm,miss) : miss;
            const bool guiding=inserting && state0==S_SHEATHING && s1-s>10.f*in.dt && miss<92.f && miss<=closestReturnCm+4.f;
            if (!std::isfinite(miss) || miss < limit-5.f || guiding) awayS = 0;
            else if (miss > limit) awayS += fminf(in.dt, .05f);
            if (awayS >= .18f) {
                if (seated || state == S_DRAWING) {
                    onHilt=false; lostHilt=true;
                    if (seated) s=s0=0;
                    homing=!seated && c.autoHome;
                    ev("grip left the constrained hilt - released the hand until grip up");
                } else if (state == S_SHEATHING && !c.needSheathHand) {
                    toRail(); state=S_DRAWN; prevTipOk=false; tipNear=false;
                    ev("pulled clear of the mouth sideways - the katana is free again");
                }
                awayS=0;
            }
        } else awayS=0;
        speed = in.dt > 0.0f ? fabsf(s - s1) / in.dt : 0.0f;
        if ((state == S_DRAWING || state == S_SHEATHING) && speed > 0.5f) { float r = speed / c.rumbleFullCmS; r = r > 1 ? 1 : r; o.rumble = 0.18f + (c.rumbleMax - 0.18f) * r; }   /* 0.22.199 (owner: "light feedback when the controller is sliding in and out"): at least 0.18 while it slides (was 0.06) */
    }
};
} // namespace sword
