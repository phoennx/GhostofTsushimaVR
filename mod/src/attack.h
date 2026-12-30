// GoTVR 0.18.48 the attack intent around the blade contact (melee.h): the design doc's [COMBAT DESIGN] attack parameters.
// Pure, self-tested, no game access. Units: cm, ms, m/s. Intent uses coherent tracked hand-to-head
// positions, without game locomotion or head rotation (playbook INPUT-010). Subtracting Jin's
// root from a rendered blade is NOT equivalent: those can belong to different simulation times.
//  - Swing (design doc "Minimum Speed", "Minimum Travel Distance"; "Rumble feedback light attack / heavy attack"): the blade tip's
//    speed over the last 150 ms past minSpeed with at least minTravelCm of tip travel -> one swing event (a light tick in the hand),
//    re-armed when the tip slows under rearmSpeed (playbook / FEAR: re-arm on low speed, not on a timer).
//  - Heavy charge (design doc: "Heavy attacks are triggered when the player holds right trigger down while 'charging' their attack
//    (with both hands on the katana)", "Minimum heavy attack charging time", "Maximum hand movement during heavy attack charge"):
//    two hands + right trigger held; the hands must stay within chargeMoveCm of where the charge began (else it starts over) for
//    chargeMs -> CHARGED; the charge is kept while the trigger stays held (the swing itself may move), lost graceMs after release,
//    spent by a blow.
//  - Lunge (design doc: "the player's body lunges forward a bit", "Player travel distance", "... Heavy", "Travel Distance Modifier",
//    "Player travel distance cooldown"): on a blow, toward the enemy struck, base * (1 + modifier * speed fraction), never within
//    the cooldown, never past the enemy (stops standoffCm short of it).
//  - Katana weight (design doc "Katana weight - how heavy the katana feels to swing (one hand)"; 0.18.58 after Blade & Sorcery and
//    the playbook ch02 "simulated weapon weight is a follow filter"): the blade's direction is pulled to the hand's by a rotational
//    spring-damper (B&S: a spring that pulls the weapon back to the hand and a damper that gives it inertia, the weapon builds speed
//    slowly and is hard to stop) - natural period weight * 45 ms, damping 0.85 (a hint of follow-through); gravity bends the held
//    direction down a little when the blade is level (sagDeg * weight, one-handed); a second hand on the hilt is a second joint:
//    twoHandFactor of the lag and a fifth of the sag; the lag angle is compressed asymptotically past lagSoftDeg toward lagMaxDeg
//    (playbook: a hard clamp in a tracked path reads as a wall). 0 = rigid. Resets are the caller's (an enumerated list, gotvr.cpp).
#pragma once
#include <cmath>
#include <cstdint>
namespace atk {
struct V3 { float x = 0, y = 0, z = 0; };
static inline V3 v3(float x, float y, float z) { V3 r; r.x = x; r.y = y; r.z = z; return r; }
static inline V3 sub(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline V3 add(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline V3 mul(V3 a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
static inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline float len(V3 a) { return sqrtf(dot(a, a)); }
struct Cfg {
    float minSpeed = 2.2f, minTravelCm = 18.0f, rearmSpeed = 0.8f;        // swing (shared with melee::Cfg's minSpeed / minTravelCm)
    int chargeMs = 450; float chargeMoveCm = 35.0f; int graceMs = 250; float chargeTrigger = 0.6f;   // heavy charge
    bool heavyTwoHands = false; int heavySwingMs = 300;   // 0.18.62 (owner: "hold trigger to charge the attack, then just swing for a heavy attack (trigger can still be held)")
    float lungeCm = 35.0f, lungeHeavyCm = 60.0f, lungeMod = 0.5f, fullSpeed = 8.0f; int lungeCooldownMs = 600; float standoffCm = 70.0f;   // lunge
    float weight = 0.0f;                                                   // katana weight (0 = rigid)
    // 30 Nov 14:39 (owner: "when i go from enemy to enemy quickly, my sword attacks just randomly get blocked/dropped"; his 14:21 run: touches with
    // the hand at 9 - 20 m/s logged as "stroke recognized 641 / 1344 ms ago", one stroke recognised a second while he made two or three). A
    // stroke was re-armed only when the tip's NET speed over 150 ms fell under rearmSpeed, and where a stroke "began" was only reset when the tip
    // itself slowed under it. In fast slashing the tip never slows: a stroke back the other way was recognised late or not at all, and it
    // "began" where the very first one did - so no stroke after the first was a new stroke for the rules that ask for one (the fresh stroke
    // after a parry, the perfect-parry counter). Now a stroke in a new direction is a new stroke: once the tip has travelled turnCm against
    // the recognised stroke's direction (segments more than acos(turnCos) off it, at rearmSpeed or more), the recogniser is armed again and
    // the new stroke is measured from that turn - its speed, its travel and where it began. turnCm 0 = as before (sword_swing_turn_cm,
    // gotvr.ini, read only).
    float turnCm = 10.0f, turnCos = -0.5f;
    float sagDeg = 3.0f, twoHandFactor = 0.33f, lagSoftDeg = 16.0f, lagMaxDeg = 28.0f, damping = 0.85f;   // 0.18.58 weight model
};
enum : uint32_t { E_SWING = 1, E_CHARGE_START = 2, E_CHARGED = 4, E_CHARGE_LOST = 8 };
// LOCAL metres -> player-relative centimetres, axes right/forward/up. Never use
// headset orientation here: looking around must not move an otherwise still sword.
static inline V3 relativeGrip(const float *hand,const float *head) {
    return v3((hand[0]-head[0])*100.f, -(hand[2]-head[2])*100.f, (hand[1]-head[1])*100.f);
}
static inline V3 relativeTip(const float *hand,const float *q,const float *head,float lengthCm) {
    const float x=q[0],y=q[1],z=q[2],w=q[3];
    const V3 direction=v3(-2.f*(x*z+w*y),1.f-2.f*(x*x+y*y),-2.f*(y*z-w*x));
    return add(relativeGrip(hand,head),mul(direction,lengthCm));
}
struct ChargePulse { float amplitude=0; int ms=0,mask=0; };
struct ChargeHaptics {
    uint64_t last=0;
    ChargePulse step(uint64_t now,uint32_t event,int phase,uint64_t began,int chargeMs,float full) {
        if(event&E_CHARGED){last=now;return {full,90,3};}
        if(event&E_CHARGE_START){last=now;return {.3f,25,2};}
        if(phase==1&&now>=last&&now-last>=150){last=now;
            const float p=chargeMs>0?fminf(1.f,float(now-began)/chargeMs):1.f;
            return {.3f+.3f*p,25,3};}
        return {}; // Charged: silence until a real swing/contact or a new charge.
    }
};
static const int HN = 12;
struct Intent {
    // tip history (body-relative cm) for the swing window
    V3 tp[HN], grip[HN], swingGrip{}; uint64_t tms[HN]; int n = 0; bool armed = true; float lastSpeed = 0;
    uint64_t motionAt = 0, swingBeganAt = 0;
    float recognizedSpeed = 0; // Preserve speed at E_SWING, independent of later acceleration.
    V3 sdir; bool haveDir = false; float revCm = 0; uint64_t revAt = 0, winFrom = 0; uint32_t turns = 0;   /* 30 Nov 14:39 the recognised stroke's direction, the travel against it, the turn */
    // charge
    int charge = 0; uint64_t chargeAt = 0, releasedAt = 0; V3 chargeHand[2];   // 0 none, 1 charging, 2 charged
    uint64_t lastLunge = 0, heavyUntil = 0, lastNow = 0; uint32_t swings = 0, heavies = 0, restarts = 0; float swDz = 0.0f; float swDx = 0.0f, swDy = 0.0f;   /* 0.22.234 the tip's level travel over the swing (cm, the game's axes) */   /* 0.19.31 swDz: the tip's rise over the swing (cm, + = up) */
    // Keep the fixed 12 samples used by other gestures. At very high
    // rates a continuous straight cut may never fit the minimum travel
    // within those samples. Evicted points can only prove net travel for
    // the current uncompromised light swing, never supply its speed.
    struct Past { V3 p; uint64_t at; };
    Past past[HN]{}; int lastPast=0, kept=0; uint64_t eligibleFrom=0;
    bool longCut(uint64_t now,V3 tip,const Cfg &c)const{
        if (n!=HN || !motionAt || motionAt>tms[0] || revCm>0.f || now-tms[0]>=75) return false;
        const V3 tail=sub(tip,tp[n-2]);
        const float tailLen=len(tail);
        const float tailSpeed=tailLen*10.f/float(now-tms[n-2]);
        if (!(tailSpeed>=c.minSpeed && tailSpeed*float(now-tms[0]+1u)<10.f*c.minTravelCm))return false;
        for(int i=0;i<kept;++i){
            const auto& old=past[(lastPast+HN-1-i)%HN];
            if (old.at<motionAt || old.at>=tms[0] || now-old.at>100)break;
            const V3 arc=sub(tip,old.p);
            const float dist=len(arc);
            if(dist>=c.minTravelCm && dist*10.f>=c.minSpeed*float(now-old.at) &&
                dot(arc,tail)>=.8f*dist*tailLen)return true;
        }
        return false;
    }
    // one frame. tip: the blade tip, hands[0..1]: left / right grip, all body-relative cm; twoHands: both on the hilt; trigger 0..1
    bool thrustStroke = false; // belongs to the recognized stroke, never the next held charge
    uint32_t step(uint64_t now, V3 tip, const V3 *hands, bool twoHands, float trigger, const Cfg &c, bool allowSwing=true, bool thrust=false, bool adult=false) {
        uint32_t ev = 0; lastNow = now;
        // Suppress BEFORE recognition can spend a charge. Do not carry a draw,
        // recenter or unavailable-tracking segment into the next allowed swing.
        if(!allowSwing){n=0;motionAt=0;armed=true;thrustStroke=false;revCm=0;winFrom=0;haveDir=false;}
        if (n > 0 && (now <= tms[n - 1] || now - tms[n - 1] > 100)) { n = 0; motionAt = 0; thrustStroke=false; revCm = 0; winFrom = 0; haveDir = false; }   // a hitch: start again
        // Recognition happens after sufficient travel; it is not the start of
        // the motion. Preserve onset so a parrying stroke recognized late is
        // not mistaken for a new counterattack. This does not change detection.
        if (n > 0) {
            const float segmentSpeed = len(sub(tip, tp[n - 1])) * 10.f / float(now - tms[n - 1]);
            if (segmentSpeed < c.rearmSpeed) motionAt = 0;
            else if (!motionAt) motionAt = tms[n - 1];
            if (haveDir && c.turnCm > 0.0f) {   // 30 Nov 14:39 the blade turned back: a new stroke begins at the turn
                const V3 seg = sub(tip, tp[n - 1]); const float sl = len(seg), along = dot(seg, sdir);
                if (segmentSpeed >= c.rearmSpeed && sl > 1e-4f && along < c.turnCos * sl) { if (revCm <= 0.0f) revAt = tms[n - 1]; revCm += sl;
                    if (revCm >= c.turnCm) { armed = true; motionAt = revAt; winFrom = revAt; revCm = 0.0f; haveDir = false; turns++; } }
                else if (along > 0.0f || segmentSpeed < c.rearmSpeed) revCm = 0.0f; }
        }
        if(!adult || !allowSwing || charge || trigger>=c.chargeTrigger || now<heavyUntil || !armed){
            kept=0; eligibleFrom=0;
        }else{
            if(!eligibleFrom || !n || !motionAt || (n>=2 && dot(sub(tip,tp[n-1]),sub(tp[n-1],tp[n-2]))<0.f))
                eligibleFrom=now;
            if(n==HN && motionAt && now-tms[1]<75 && tms[0]>=motionAt && tms[0]>=eligibleFrom){
                past[lastPast]={tp[0],tms[0]};lastPast=(lastPast+1)%HN;
                if(kept<HN)++kept;
            }else kept=0;
        }
        if (n == HN) { for (int i = 1; i < HN; i++) { tp[i - 1] = tp[i]; grip[i - 1] = grip[i]; tms[i - 1] = tms[i]; } n--; }
        tp[n] = tip; grip[n] = hands[1]; tms[n] = now; n++;
        int o = n - 1; while (o > 0 && now - tms[o - 1] <= 150) o--;
        // A charged stroke starts after a deliberate still hold. Including that
        // hold in its velocity adds a rate-dependent delay. Match the thrust
        // classifier's moving segment; keep the full history for ordinary swings.
        if(charge==2 && motionAt)while(o<n-1 && tms[o]<motionAt)++o;
        if (winFrom) { if (now - winFrom > 150) winFrom = 0; else while (o < n - 1 && tms[o] < winFrom) ++o; }   /* 30 Nov 14:39 a stroke armed by a turn is measured from the turn */
        float speed = 0, travel = 0;
        if (o < n - 1) { for (int i = o + 1; i < n; i++) travel += len(sub(tp[i], tp[i - 1])); const float dt = (now - tms[o]) * 0.001f; speed = dt > 0 ? len(sub(tip, tp[o])) * 0.01f / dt : 0; }
        lastSpeed = speed;
        if (allowSwing && armed && ((speed >= c.minSpeed && (travel >= c.minTravelCm || (kept && longCut(now,tip,c)))) || (thrust && charge==2))) { armed = false; swings++; ev |= E_SWING; swDz = tip.z - tp[o].z; swDx = tip.x - tp[o].x; swDy = tip.y - tp[o].y;
            int gripStart=o;
            while (gripStart<n-1 && motionAt && tms[gripStart]<motionAt) ++gripStart;
            swingGrip=sub(hands[1],grip[gripStart]);
            thrustStroke = thrust && charge==2;
            swingBeganAt = motionAt ? motionAt : tms[o];
            recognizedSpeed = speed;
            { const V3 d = sub(tip, tp[o]); const float dl = len(d); haveDir = dl > 1e-3f; if (haveDir) sdir = mul(d, 1.0f / dl); revCm = 0.0f; }   /* winFrom stays until the window has passed the turn: the samples before it must not re-arm this stroke */
            if (charge == 2) { charge = 0; releasedAt = 0; heavies++; heavyUntil = now + (uint64_t)c.heavySwingMs; } }   // 0.18.62 the charged swing IS the heavy attack (its blows within heavySwingMs)
        else if (!armed && speed < c.rearmSpeed) armed = true;
        // heavy charge
        const bool want = (twoHands || !c.heavyTwoHands) && trigger >= c.chargeTrigger && now >= heavyUntil;
        if (want) {
            releasedAt = 0;
            if (charge == 0) { charge = 1; chargeAt = now; chargeHand[0] = hands[0]; chargeHand[1] = hands[1]; ev |= E_CHARGE_START; }
            else if (charge == 1) {
                const float m = fmaxf(twoHands ? len(sub(hands[0], chargeHand[0])) : 0.0f, len(sub(hands[1], chargeHand[1])));   // 0.18.63: a free left hand never spends a one-handed charge
                if (m > c.chargeMoveCm) { chargeAt = now; chargeHand[0] = hands[0]; chargeHand[1] = hands[1]; restarts++; }   // moved: begin again
                else if (now - chargeAt >= (uint64_t)c.chargeMs) { charge = 2; ev |= E_CHARGED; }
            }
        } else if (charge) {
            if (!releasedAt) releasedAt = now;
            if (charge == 1 || now - releasedAt >= (uint64_t)c.graceMs) { charge = 0; releasedAt = 0; ev |= E_CHARGE_LOST; }
        }
        return ev;
    }
    bool heavyReady() const { return charge == 2 || lastNow < heavyUntil; }
    int strikeKind() const { return heavyReady() ? (thrustStroke && lastNow<heavyUntil ? 2 : 1) : 0; }
    void spend() { if (charge == 2) { charge = 0; releasedAt = 0; heavies++; } heavyUntil = 0; }
    // the lunge for a blow at closing speed `speed` toward an enemy `dist` cm away (horizontal): the distance to travel (0 = none)
    float lunge(uint64_t now, float speed, float dist, bool heavy, const Cfg &c) {
        if (lastLunge && now - lastLunge < (uint64_t)c.lungeCooldownMs) return 0.0f;
        const float u = fminf(1.0f, fmaxf(0.0f, (speed - c.minSpeed) / fmaxf(0.1f, c.fullSpeed - c.minSpeed)));
        float d = (heavy ? c.lungeHeavyCm : c.lungeCm) * (1.0f + c.lungeMod * u);
        d = fminf(d, fmaxf(0.0f, dist - c.standoffCm)); if (d < 2.0f) return 0.0f;
        lastLunge = now; return d;
    }
};
// katana weight: the blade direction pulled toward the hand's (unit vectors) by a rotational spring-damper; twoW = 0 one hand .. 1 two
static inline V3 nrm(V3 a, V3 fb) { const float l = len(a); return l > 1e-6f ? mul(a, 1.0f / l) : fb; }
struct Weight {
    V3 dir, vel; bool have = false; float lastLagDeg = 0, lastSagDeg = 0;
    V3 held(V3 target, float twoW, const Cfg &c) const {   // the hand's direction with gravity's sag (world z up)
        const float sag = c.sagDeg * c.weight * (1.0f - 0.8f * twoW) * 0.0174533f; if (sag <= 0.0f) return target;
        const float lvl = sqrtf(fmaxf(0.0f, 1.0f - target.z * target.z));   // 1 level, 0 pointing straight up / down
        return nrm(sub(target, v3(0, 0, tanf(sag) * lvl)), target); }
    V3 step(V3 target, float dt, float twoW, const Cfg &c) {
        twoW = twoW < 0 ? 0 : twoW > 1 ? 1 : twoW;
        const float period = c.weight * 0.045f * (1.0f + (c.twoHandFactor - 1.0f) * twoW);
        if (!std::isfinite(target.x + target.y + target.z)) return have ? dir : target;
        const V3 t = held(target, twoW, c);
        if (!have || period <= 1e-4f || dt <= 0 || dt > 0.1f) { dir = t; vel = v3(0, 0, 0); have = true; lastLagDeg = 0; return dir; }
        // 0.18.62 (owner: two hands on the hilt "causes the weapon to flicker left and right very fast"; log: tip speeds of 1600-1800 m/s):
        // the explicit step blew up - two-handed the period is 15 ms, a 67 fps frame is 15 ms (w dt = 1) and any hitch is far past stable.
        // Now the IMPLICIT step (stable for every dt): v' = (v - dt w^2 e) / (1 + 2 z w dt + w^2 dt^2), x' = x + dt v'
        const float w = 1.0f / period; const V3 e = sub(dir, t);
        vel = mul(sub(vel, mul(e, dt * w * w)), 1.0f / (1.0f + 2.0f * c.damping * w * dt + w * w * dt * dt)); dir = nrm(add(dir, mul(vel, dt)), t);
        vel = sub(vel, mul(dir, dot(vel, dir)));   // tangent only (a direction cannot grow)
        // soft limit on how far the blade may trail the hand: 1:1 to lagSoftDeg, then compressed toward lagMaxDeg, never a wall
        const float cs = fminf(1.0f, fmaxf(-1.0f, dot(dir, t))); const float ang = acosf(cs) * 57.29578f;
        if (ang > c.lagSoftDeg && c.lagMaxDeg > c.lagSoftDeg) {
            const float span = c.lagMaxDeg - c.lagSoftDeg, a2 = c.lagSoftDeg + span * (1.0f - expf(-(ang - c.lagSoftDeg) / span));
            const V3 perp = nrm(sub(dir, mul(t, cs)), dir); const float r = a2 * 0.0174533f; dir = nrm(add(mul(t, cosf(r)), mul(perp, sinf(r))), t);
            vel = mul(vel, a2 / ang); lastLagDeg = a2; } else lastLagDeg = ang;
        lastSagDeg = acosf(fminf(1.0f, fmaxf(-1.0f, dot(t, target)))) * 57.29578f;
        if (!std::isfinite(dir.x + dir.y + dir.z + vel.x + vel.y + vel.z)) { dir = t; vel = v3(0, 0, 0); }
        return dir;
    }
};
static inline bool selfTest() {
    bool ok = true; Cfg c; Intent I; V3 h[2] = {v3(0, 0, 100), v3(0, 10, 100)}; uint64_t t = 1000; int swings = 0;
    // a 4 m/s slash (7.2 cm per 18 ms) over 40 cm: one swing; held still: re-armed; another slash: a second swing
    for (int i = 0; i < 12; i++) { t += 18; swings += (I.step(t, v3(i * 7.2f, 50, 120), h, false, 0, c) & E_SWING) ? 1 : 0; }
    ok &= swings == 1;
    for (int i = 0; i < 12; i++) { t += 18; swings += (I.step(t, v3(86.4f, 50, 120), h, false, 0, c) & E_SWING) ? 1 : 0; } ok &= I.armed;
    for (int i = 0; i < 12; i++) { t += 18; swings += (I.step(t, v3(86.4f - i * 7.2f, 50, 120), h, false, 0, c) & E_SWING) ? 1 : 0; } ok &= swings == 2;
    // 30 Nov 14:39 slashing back and forth at 4 m/s with no pause: every stroke is recognised once, each one begun at its own turn
    { for (int pass = 0; pass < 2; pass++) { Cfg ct = c; if (pass) ct.turnCm = 0.0f; Intent B; int sw = 0; uint64_t tb = 50000, began[8] = {}, turnAt[8] = {}; float x = 0.0f; int dirn = 1, nturn = 0;
          for (int i = 0; i < 60; i++) { tb += 18; if (i && i % 12 == 0) { dirn = -dirn; turnAt[nturn < 7 ? ++nturn : 7] = tb - 18; } x += dirn * 7.2f;
              if (B.step(tb, v3(x, 50, 120), h, false, 0, ct) & E_SWING) { if (sw < 8) began[sw] = B.swingBeganAt; sw++; } }
          ok &= sw == 5; for (int k = 1; k < 5 && k < sw; k++) ok &= pass ? began[k] == began[0] : began[k] == turnAt[k]; }   /* as before: each "began" at the first stroke's start */
      // a blade that keeps going the same way, or wobbles 5 cm back, is still the same stroke
      Intent K; int sk = 0; uint64_t tk = 90000; float xk = 0.0f; for (int i = 0; i < 40; i++) { tk += 18; xk += (i == 20 ? -5.0f : 7.2f); sk += (K.step(tk, v3(xk, 50, 120), h, false, 0, c) & E_SWING) ? 1 : 0; } ok &= sk == 1; }
    // slow (1.5 m/s) or short (a 10 cm flick): no swing
    Intent S; int s2 = 0; for (int i = 0; i < 30; i++) { t += 18; s2 += (S.step(t, v3(i * 2.7f, 0, 0), h, false, 0, c) & E_SWING) ? 1 : 0; } ok &= s2 == 0;
    Intent F; int s3 = 0; for (int i = 0; i < 3; i++) { t += 18; s3 += (F.step(t, v3(i * 5.0f, 0, 0), h, false, 0, c) & E_SWING) ? 1 : 0; } for (int i = 0; i < 10; i++) { t += 18; s3 += (F.step(t, v3(10, 0, 0), h, false, 0, c) & E_SWING) ? 1 : 0; } ok &= s3 == 0;
    // heavy charge: two hands + trigger, held still 450 ms -> charged; one hand: never; moving 15 cm during the charge restarts it
    Intent H; uint32_t ev = 0; for (int i = 0; i < 30; i++) { t += 18; ev |= H.step(t, v3(0, 0, 0), h, true, 1.0f, c); } ok &= (ev & E_CHARGED) && H.heavyReady();
    { Cfg c2 = c; c2.heavyTwoHands = true; Intent O; for (int i = 0; i < 40; i++) { t += 18; O.step(t, v3(0, 0, 0), h, false, 1.0f, c2); } ok &= !O.heavyReady() && O.charge == 0; }
    { Intent O1; uint32_t e1 = 0; for (int i = 0; i < 30; i++) { t += 18; e1 |= O1.step(t, v3(0, 0, 0), h, false, 1.0f, c); } ok &= (e1 & E_CHARGED) && O1.heavyReady(); }   // 0.18.62 one hand charges too (default)
    { Intent O2; uint32_t e2 = 0; V3 hh[2] = {h[0], h[1]}; for (int i = 0; i < 30; i++) { t += 18; hh[0] = v3((float)(i * 6), 0, 0); e2 |= O2.step(t, v3(0, 0, 0), hh, false, 1.0f, c); } ok &= (e2 & E_CHARGED) != 0; }   // 0.18.63 the free left hand waving does not spend it
    Intent M; for (int i = 0; i < 20; i++) { t += 18; V3 hm[2] = {h[0], h[1]}; if (i >= 15) hm[1].x += c.chargeMoveCm + 5; M.step(t, v3(0, 0, 0), hm, true, 1.0f, c); } ok &= M.charge == 1 && M.restarts == 1;
    // charged then swing (moving is fine once charged), trigger let go: kept for the grace, then lost; spent by a blow
    for (int i = 0; i < 5; i++) { t += 18; const V3 hm[2] = {v3(i * 7.f, 0, 100), v3(i * 7.f, 10, 100)}; H.step(t, v3(i * 7.2f, 0, 0), hm, true, 1.0f, c); } ok &= H.heavyReady();
    t += 18; H.step(t, v3(0, 0, 0), h, true, 0.0f, c); ok &= H.heavyReady(); t += 300; H.step(t, v3(0, 0, 0), h, true, 0.0f, c); ok &= !H.heavyReady();
    Intent P; for (int i = 0; i < 30; i++) { t += 18; P.step(t, v3(0, 0, 0), h, true, 1.0f, c); } P.spend(); ok &= !P.heavyReady() && P.heavies == 1;
    // lunge: light 35 cm at the minimum speed, more when faster, heavy 60, never inside the cooldown, never past the enemy
    Intent L; float d = L.lunge(10000, 2.2f, 500, false, c); ok &= fabsf(d - 35.0f) < 0.01f;
    ok &= L.lunge(10300, 8.0f, 500, false, c) == 0.0f;   // cooldown
    d = L.lunge(11000, 8.0f, 500, false, c); ok &= fabsf(d - 52.5f) < 0.01f;
    d = L.lunge(12000, 2.2f, 500, true, c); ok &= fabsf(d - 60.0f) < 0.01f;
    d = L.lunge(13000, 8.0f, 90, true, c); ok &= fabsf(d - 20.0f) < 0.01f;   // 90 cm away, stop 70 short
    ok &= L.lunge(14000, 8.0f, 60, false, c) == 0.0f;   // already close
    // weight: 0 = rigid; 1 = lags then settles; two hands settle faster
    Weight W0; const V3 a = v3(1, 0, 0), b = v3(0, 1, 0); W0.step(a, 0.011f, 0.0f, c); V3 r0 = W0.step(b, 0.011f, 0.0f, c); ok &= fabsf(r0.y - 1.0f) < 1e-5f;
    Cfg cw = c; cw.weight = 1.0f; cw.sagDeg = 0.0f; Weight W1, W2; W1.step(a, 0.011f, 0.0f, cw); W2.step(a, 0.011f, 1.0f, cw);
    V3 r1 = W1.step(b, 0.011f, 0.0f, cw), r2 = W2.step(b, 0.011f, 1.0f, cw); ok &= r1.y < 0.95f && r2.y > r1.y;   // a 90 deg snap trails (at most lagMaxDeg), two hands less
    for (int i = 0; i < 100; i++) { r1 = W1.step(b, 0.011f, 0.0f, cw); } ok &= r1.y > 0.999f;
    // the lag never exceeds lagMaxDeg (a 90 deg snap trails at most 28 deg), and sag: a level blade one-handed droops sagDeg * weight
    Weight W3; W3.step(a, 0.011f, 0.0f, cw); W3.step(b, 0.011f, 0.0f, cw); ok &= W3.lastLagDeg <= cw.lagMaxDeg + 0.01f && W3.lastLagDeg > cw.lagSoftDeg;
    Cfg cs = c; cs.weight = 1.0f; Weight W4; V3 r4 = a; for (int i = 0; i < 200; i++) r4 = W4.step(a, 0.011f, 0.0f, cs);
    ok &= fabsf(asinf(-r4.z) * 57.29578f - 3.0f) < 0.05f;
    Weight W5; V3 r5 = a; for (int i = 0; i < 200; i++) r5 = W5.step(a, 0.011f, 1.0f, cs); ok &= fabsf(asinf(-r5.z) * 57.29578f - 0.6f) < 0.05f;   // two hands: a fifth
    { Cfg cf = cw; cf.twoHandFactor = 0.33f; Weight Ws; V3 rs = a; bool fine = true; for (int i = 0; i < 400; i++) { const V3 tg = (i / 3) % 2 ? a : b; const float dts = (i % 7 == 0) ? 0.09f : 0.016f;   // hitches, two hands, a target flipping
          rs = Ws.step(tg, dts, 1.0f, cf); fine &= std::isfinite(rs.x + rs.y + rs.z) && len(Ws.vel) < 200.0f; } ok &= fine; }   // 0.18.62 stable at any frame time
    Weight W6; V3 up = v3(0, 0, 1), r6 = up; for (int i = 0; i < 50; i++) r6 = W6.step(up, 0.011f, 0.0f, cs); ok &= r6.z > 0.9999f;   // pointing up: no sag
    return ok;
}
} // namespace atk
