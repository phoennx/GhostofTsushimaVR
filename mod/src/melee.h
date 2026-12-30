// GoTVR 0.18.47 physical katana hits: the decision core (pure, self-tested; no game access).
// Playbook rules it follows (docs ch02 "Throwing, knocking, and physical melee", ch03 "the melee rule was re-derived", HAND-004,
// INPUT-010 / INPUT-012):
//  - bill the CLOSING speed of blade and target at the point where they meet, along the line between them - not the controller's raw
//    speed (walking into an enemy with the blade out must not hit; an enemy running onto a held blade may)
//  - the blade point's own velocity (a wrist flick moves the tip, not the hand)
//  - a fast swing must not slip between frames: the tip's path since the last frame is tested too (a short swept segment)
//  - hysteresis: a target is hit once per pass - it re-arms only after the blade has left it for rearmMs; a global cooldown on top
//  - samples more than maxGapMs apart are discarded (a hitch or a load is a teleport, not a swing)
//  - the speed and the travel are both measured relative to the target, with the player's own locomotion taken off
//  - two counters that separate "never evaluated" from "evaluated but too slow" (peak closing speed, evaluated samples)
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <utility>
namespace melee {
struct V3 { float x = 0, y = 0, z = 0; };
static inline V3 v3(float x, float y, float z) { V3 r; r.x = x; r.y = y; r.z = z; return r; }
static inline V3 sub(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline V3 add(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline V3 mul(V3 a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
static inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline float len(V3 a) { return sqrtf(dot(a, a)); }
// closest points of segments p0-p1 and q0-q1: returns the squared distance, s / t the parameters
static inline float segSeg(V3 p0, V3 p1, V3 q0, V3 q1, float &s, float &t) {
    const V3 d1 = sub(p1, p0), d2 = sub(q1, q0), r = sub(p0, q0); const float a = dot(d1, d1), e = dot(d2, d2), f = dot(d2, r);
    if (a <= 1e-8f && e <= 1e-8f) { s = t = 0; return dot(r, r); }
    if (a <= 1e-8f) { s = 0; t = f / e; t = t < 0 ? 0 : t > 1 ? 1 : t; }
    else { const float c = dot(d1, r);
        if (e <= 1e-8f) { t = 0; s = -c / a; s = s < 0 ? 0 : s > 1 ? 1 : s; }
        else { const float b = dot(d1, d2), den = a * e - b * b; s = den > 1e-8f ? (b * f - c * e) / den : 0.0f; s = s < 0 ? 0 : s > 1 ? 1 : s;
            t = (b * s + f) / e; if (t < 0) { t = 0; s = -c / a; s = s < 0 ? 0 : s > 1 ? 1 : s; } else if (t > 1) { t = 1; s = (b - c) / a; s = s < 0 ? 0 : s > 1 ? 1 : s; } } }
    const V3 c1 = add(p0, mul(d1, s)), c2 = add(q0, mul(d2, t)); const V3 d = sub(c1, c2); return dot(d, d); }
struct Cfg {
    int reevalInside = 1;       /* 0.19.20 1 = a pass that has not cut is evaluated again while inside (0.19.18; it turned parry contacts into cuts) */
    float minSpeed = 2.2f;      // m/s closing speed at the contact (sword_hit_min_speed)
    float minTravelCm = 18.0f;  // cm the contact point travelled over the last 150 ms (sword_hit_min_travel_cm)
    float contactCm = 6.0f;     // extra margin around the target capsule (sword_hit_contact_cm)
    int cooldownMs = 220;       // between any two hits (sword_hit_cooldown_ms)
    int sameTargetMs = 450;     /* 0.19.31 the same target again only after a new swing, or this long after its last hit */
    int rearmMs = 40;           // the blade must be out of that target this long before it can hit it again (sword_hit_rearm_ms). 29 Nov 22:40 (owner: "make it 40 ms, not 120"; his 22:13 run: six recognised swings in 3.7 s after one hit refused - at 30 game ticks a second 120 ms is five samples in a row)
    int maxGapMs = 100;         // a sample gap above this is a hitch: the history restarts
    float bladeSkipCm = 4.0f;   // the first cm of the blade from the guard do not cut
    int oneTarget = 1;          /* 0.19.52 (owner: "only let me hit one enemy at a time"): a swing that hit one target hits no other until a new swing begins */
    float exitCm = 4.0f;        /* 29 Nov 22:40 (owner: "drop the extra 12 cm to 4") */ /* 0.19.51 after a hit the blade must be this far outside the target's capsule (beyond contactCm) for rearmMs before it can hit it again */
    // 22 Nov (owner, fourth headset run: "extending the hitbox didn't work right because I couldn't hit the last enemy" - his log: that
    // enemy stood 2.3 m away and about fifteen recognised swings in 10 s made no blade contact at all). A blade is tested where it IS at
    // each sample, plus the path of its TIP between two samples. With the frozen lesson's long blade the tip is metres past the enemy and
    // the part of the blade at the enemy's distance moves 0.5 - 1 m between two samples (36 a second): it jumps over a 64 cm wide body.
    // sweepMs > 0: the WHOLE blade's path from the sample before to this one is tested, in steps of at most sweepStepCm at its
    // fastest point - and, beyond that, the path between the samples of the last sweepMs (the frozen lesson: 150). 0 = as before.
    // Ordinary combat: 1 = the latest pair only (sword_hit_sweep, default 1). Same run, the fight after the lesson at 23 - 28 samples
    // a second: a recognised swing at 21.1 m/s (648859937) at an enemy he killed a second later made no blade contact at all - at
    // that speed the blade moves 80 cm and more between two samples, and enemies stand where its middle passes, not its tip.
    int sweepMs = 0;
    float sweepStepCm = 15.0f;
    bool rigidArc = false; // Optional complement to the latest-pair sweep in adult VR.
    uint64_t measuredPass = 0; // recognized adult controller stroke, in the sample clock
    uint64_t cutPass=0, cutFrom=0; // current uninterrupted controller arc, contact only
};
// A speed refusal can be revisited only while this exact blade pass
// stays inside this shape. No saved contact, speed or travel earns a hit.
enum class MotionReview { Cancel, Wait, Ready };
struct Lean {
    V3 spine{},neck{},head{};
    uintptr_t token=0;
    float cm=0;
    V3 left{},right{};
    uintptr_t model=0;
    bool sockets=false,upright=false;
};
struct Target;
struct MotionRetry {
    uint64_t at=0, sample=0, tick=0, scene=0;
    uint32_t generation=0, origin=0;
    float initial=0;
    bool weak=false;  // the long tracked-room window fails speed or hand share
    MotionReview (*redirect)(const Target&,MotionRetry&,uint64_t,float)=nullptr;
};
// A value copy of this actor's equipped shield. Model X is depth. Y and
// Z span the plate. No actor, item or pose memory is followed by the sweep.
struct Shield {
    uintptr_t item=0, definition=0;
    int slot=0;
    V3 center{}, axis[3]{}, radius{};
    float spike=0;
    V3 local(V3 world) const {
        const auto d=sub(world,center);
        return {dot(d,axis[0]),dot(d,axis[1]),dot(d,axis[2])};
    }
};
struct Target { int id = -1; V3 a, b; float r = 30.0f; bool reeval = false, reevalPass = false; uint64_t swingAt = 0; uint64_t stroke = 0; int owner = -1; uint64_t swingClockNow = 0; bool awaitMotion = false;   /* owner is the body ID for a shield, -1 for the body itself */
    MotionReview (*review)(const Target&,MotionRetry&,uint64_t,float)=nullptr;
    Shield shield{};
    bool shieldPending=false;
    uint64_t sampleFrom=0; // verified short approach, contact only
    uintptr_t sampleShield=0; // observed equipment at controller sampling
    bool directApproach=false; // verified stroke, no outstanding guard
    Lean lean{};
    bool firstUpper=false,upperOffer=false; // measured first entry only, never an overlap retry
};   /* 0.19.31 swingAt: your last recognised swing */   /* 0.19.21 reeval: a blade resting in it may still cut with a real swing (not while it attacks / just after a defence) */   // a capsule in world cm (feet .. head), id: stable per enemy
// A chord between two tip samples shortens the blade in mid-turn. For a
// miss only, rotate the measured cutting segment about the moving guard.
// Never infer a turn across a reach change or an ambiguous half-turn.
static inline bool rigidSweep(V3 prevGuard,V3 prevTip,V3 guard,V3 tip,
                              const Target &target,const Cfg &cfg,float limit,
                              float &distance2,float &along,V3 &point) {
    const V3 a=sub(prevTip,prevGuard), b=sub(tip,guard);
    const float la=len(a), lb=len(b), reach=fminf(la,lb);
    if (!(reach>1.f && fabsf(la-lb)<.125f && cfg.bladeSkipCm>=0.f &&
          cfg.bladeSkipCm<reach && cfg.sweepStepCm>.5f)) return false;
    const float cosine=dot(a,b)/(la*lb);
    if (!(cosine>-.999f && cosine<.999999f)) return false;
    float u,v;
    if (segSeg(prevGuard,guard,target.a,target.b,u,v)>(reach+limit)*(reach+limit)) return false;
    const V3 axis=mul(a,1.f/la), orthogonal=sub(b,mul(axis,dot(axis,b)));
    const float norm=len(orthogonal);
    if (!(norm>1e-4f)) return false;
    const V3 tangent=mul(orthogonal,1.f/norm), move=sub(guard,prevGuard);
    const float angle=acosf(cosine), travel=len(move)+reach*angle;
    if (!std::isfinite(travel)) return false;
    // Even spacing includes the midpoint, where the chord loses most reach.
    const int steps=2*(int)fminf(32.f,ceilf(travel/(2.f*cfg.sweepStepCm)));
    // The regular grid can skip a grazing contact entirely. Bracket its
    // nearest rigid sample independently of the (shorter) linear tip chord.
    // A refinement may only accept a measured point on this same arc.
    float nearest=1.e30f, best=0.f;
    bool found=false;
    const auto probe=[&](float f){
        const V3 pivot=add(prevGuard,mul(move,f));
        const V3 dir=add(mul(axis,cosf(angle*f)),mul(tangent,sinf(angle*f)));
        const V3 start=add(pivot,mul(dir,cfg.bladeSkipCm)), end=add(pivot,mul(dir,reach));
        const float d2=segSeg(start,end,target.a,target.b,u,v);
        if(d2<nearest){nearest=d2;best=f;}
        if(d2<distance2){
            distance2=d2;along=u;point=add(start,mul(sub(end,start),u));found=true;
        }
    };
    for(int i=1;i<steps;++i)probe(float(i)/steps);
    if(distance2>limit*limit && steps>0){
        const float margin=limit+.5f*travel/steps;
        if(distance2<=margin*margin){
            // Include endpoints in the bracket. A minimum can be closer
            // to the start/end than to the first/last interior sample.
            probe(0.f);probe(1.f);
            float radius=1.f/steps;
            for(int level=0;level<7 && travel*radius>.05f;++level){
                radius*=.5f;
                const float center=best;
                if(center>=radius)probe(center-radius);
                if(center+radius<=1.f)probe(center+radius);
            }
        }
    }
    return found;
}
static inline int bodyOwnerId(int slot,uint32_t generation) { return slot*4096+(int)(generation&4095u); }
static const int MAXT = 32, HIST = 8;
// Body and secondary shapes share the same scan, query and result limit.
inline constexpr int shapeLimit=16;
static_assert(shapeLimit<=MAXT);
struct Hit { int target = -1; float speed = 0, travel = 0; V3 at; uint64_t stroke = 0; float railDistance = 0; bool endedInside=false; uint64_t reviewedAt=0; int shieldSlot=0; uint64_t cutFrom=0; V3 shieldNormal{}; float stationSpeed=0; bool repeatedPose=false;
    int clearedShield=0;
    float bodyTime=2.f, plateTime=2.f; // fractions of the latest sample interval, >1 = no measured entry
    bool leanContact=false;
    float recoveredTipSpeed=0; // measured XR travel during a missing game tick
};
// The ordinary eight poses drive impact speed, aim and sweeps. On fast
// updates they can span less than 50 ms. Keep their evicted endpoints only
// for checking net travel on an already recognized, uninterrupted pass.
// They can never supply a new intersection, a new speed or another target.
struct TravelWindow {
    struct Pose { V3 start, end; uint64_t at; };
    static constexpr int capacity=24;
    Pose history[capacity]{};
    int head=0, count=0;
    void reset(){head=count=0;}
    void keep(V3 guard,V3 tip,V3 body,uint64_t at) {
        history[head]={sub(guard,body),sub(tip,body),at};
        head=(head+1)%capacity;
        if(count<capacity)++count;
    }
    float verified(uint64_t now,uint64_t onset,V3 point,V3 shortMove,float s,float currentLength,const Cfg &c) const {
        const float shortLen=len(shortMove);
        if(!(shortLen>0) || !onset || now<=onset)return 0;
        for(int i=0;i<count;++i){
            const auto &p=history[(head+capacity-1-i)%capacity];
            if(p.at<onset || now<=p.at || now-p.at>100)break;
            const V3 axis=sub(p.end,p.start);
            const float length=len(axis);
            if(!(length>c.bladeSkipCm) || fabsf(length-currentLength)>.5f)break;
            const V3 from=add(p.start,mul(axis,c.bladeSkipCm/length));
            const V3 net=sub(point,add(from,mul(sub(p.end,from),s)));
            const float distance=len(net);
            if(distance>=c.minTravelCm && distance*10.f>=c.minSpeed*float(now-p.at) &&
               dot(net,shortMove)>=.8f*distance*shortLen)return distance;
        }
        return 0;
    }
};
// Optional adult contact geometry. The separate physical samples still own
// intent, speed, travel and guard prediction. A fitted arm, wall correction
// or recoil must never manufacture controller motion.
struct Edge {
    V3 guard{}, tip{};
    float rail=0;             // reference point for the existing damage curve
    enum Source : uint8_t { Physical, Fitted, Published } source=Physical;
    // Tracked pose timestamps. A matching pair can corroborate a reused
    // controller pose. They never supply speed, travel or a new contact.
    int64_t poseNs=0;
    bool limited=false;
};
#include "shield_sweep.inc"
// Rescue an actual intersection of a fitted blade and measured anatomy
// after the ordinary sweep missed. Both move through the same interval.
// No guard prediction, authored attack reach or extra contact margin.
struct LeanTouch {
    V3 point{},a{},b{};
    float along=0,radius=0,distance2=0;
    bool ended=false;
};
static inline bool leanContact(const Edge& before,const Edge& now,const Lean& from,const Lean& to,
                               const Cfg& c,float ms,LeanTouch& out,bool first=false){
    if(!to.token || (from.token && (from.token!=to.token || from.cm!=to.cm)) || !(to.cm>0) ||
       before.limited || now.limited || before.source!=now.source ||
       before.poseNs<=0 || now.poseNs<=before.poseNs || now.poseNs-before.poseNs>60000000 ||
       !(ms>0 && ms<=60))return false;
    const auto d0=sub(before.tip,before.guard),d1=sub(now.tip,now.guard);
    if(!(dot(d0,d1)>-.999f*len(d0)*len(d1) && fabsf(len(d1)-len(d0))<.125f))return false;
    // On the first tracked swing a prior target can be upright or have
    // no anatomical sample. Use only the measured endpoint in that case.
    // A new surface requires both live frames from this actor. A single
    // bent pose can still supply the original endpoint-only check.
    if(first && (!from.token || !from.model || from.model!=to.model))return false;
    const bool sockets=first && from.sockets && to.sockets;
    if(first && (from.upright || to.upright) && !sockets)return false;
    if(!first && (from.upright || to.upright))return false;
    float moved=!from.token?0.f:fmaxf(len(sub(to.head,from.head)),
                            fmaxf(len(sub(to.spine,from.spine)),len(sub(to.neck,from.neck))));
    if(sockets)moved=fmaxf(moved,fmaxf(len(sub(to.left,from.left)),len(sub(to.right,from.right))));
    if(!(moved<=to.cm*fminf(45.f,2.f*ms)))return false;
    const shield_sweep::Path path(before,now,c);
    if(!(path.speed>0 && std::isfinite(path.speed)))return false;
    if(first){
        // Do not turn an existing anatomical overlap into a new attack.
        V3 a,b;path.sample(0,a,b);
        float s,t;
        if(segSeg(a,b,from.spine,from.neck,s,t)<=196.f*to.cm*to.cm ||
           segSeg(a,b,from.neck,from.head,s,t)<=100.f*to.cm*to.cm ||
           (sockets && segSeg(a,b,from.left,from.right,s,t)<=64.f*to.cm*to.cm))return false;
    }
    const int steps=!from.token?1:int(fminf(64.f,ceilf((path.speed+moved)/(4.f*to.cm))));
    float score=1.f;
    for(int i=steps;i>0;--i){
        const float f=float(i)/steps;
        V3 edgeA,edgeB;
        path.sample(f,edgeA,edgeB);
        const auto neck=i==steps?to.neck:shield_sweep::mix(from.neck,to.neck,f);
        for(int part=0;part<(sockets?3:2);++part){
            const auto a=part==2?shield_sweep::mix(from.left,to.left,f):
                part?neck:i==steps?to.spine:shield_sweep::mix(from.spine,to.spine,f);
            const auto b=part==2?shield_sweep::mix(from.right,to.right,f):
                part?(i==steps?to.head:shield_sweep::mix(from.head,to.head,f)):neck;
            const float radius=(part==2?8.f:part?10.f:14.f)*to.cm;
            float s=0,t=0;
            const float d2=segSeg(edgeA,edgeB,a,b,s,t);
            if(!(d2<=radius*radius*score))continue;
            score=d2/(radius*radius);
            out.point=shield_sweep::mix(edgeA,edgeB,s);
            out.along=s;
            out.a=a;out.b=b;out.radius=radius;out.distance2=d2;
        }
    }
    if(!out.radius)return false;
    float u,v;
    V3 start,end;
    path.sample(1,start,end);
    out.ended=segSeg(start,end,to.spine,to.neck,u,v)<=196.f*to.cm*to.cm ||
              segSeg(start,end,to.neck,to.head,u,v)<=100.f*to.cm*to.cm ||
              (sockets && segSeg(start,end,to.left,to.right,u,v)<=64.f*to.cm*to.cm);
    return true;
}
// Input-only trace of the closest surface actually tested on this sample.
// This never admits a target and never feeds into the next swing.
struct BladeTrace {
    int shape=-1;
    float gap=1e9f;
    bool plate=false;
    void observe(int which,float gapCm,bool shield) {
        if(gapCm<gap){shape=which;gap=gapCm;plate=shield;}
    }
};
struct Core {
    Edge edges[HIST]{};
    shield_sweep::Pose equipped[MAXT]{};
    Lean leanHistory[MAXT]{};
    void breakPath() { hn=0; older.reset(); } // preserve per-owner pass/cooldown

    TravelWindow older;
    uint64_t trackedSince=0;
    // blade samples (world cm): guard g, tip t, with their time
    V3 hg[HIST], ht[HIST], hb[HIST]; bool hbOk[HIST]; uint64_t hms[HIST]; int hn = 0;   /* 0.22.52 hb: the player's body at each sample */
    int thBy[MAXT];
    // thAt is the high-resolution sample time used for all elapsed windows.
    // Recognition runs on Windows ticks. Compare it to the contact's paired
    // tick, never to a timestamp from a different clock. Single-clock callers
    // can leave Target::swingClockNow at zero.
    uint64_t thSwingClock[MAXT]{};
    void stamp(int slot, uint64_t sample, uint64_t tick = 0) {
        thAt[slot] = sample;
        thSwingClock[slot] = tick ? tick : sample;
    }
    int hitOwner[MAXT]{}; uint64_t ownerStroke[MAXT]{}, ownerAt[MAXT]{};   /* 30 Nov 16:00 the shape whose hit set this shape's thAt (another shape of the same enemy), -1 = its own */
    int tid[MAXT]; uint64_t inAt[MAXT], thAt[MAXT]; bool inside[MAXT], passHit[MAXT];   /* 0.19.18 passHit: this pass already cut it (a pass that has not cut is evaluated again) */ uint64_t outSince[MAXT]; bool needExit[MAXT]; uint64_t exitSince[MAXT], swingAfter[MAXT]; V3 tpos[MAXT]; uint64_t tms[MAXT]; int nt = 0;
    uint64_t lastHit = 0; int lastHitId = -1; uint64_t lastHitSwing = 0; float peakSpeed = 0; uint32_t evaluated = 0, contacts = 0, tooSlow = 0, tooShort = 0, cooling = 0, sameStroke = 0, refusedStroke = 0, hits = 0, notOut = 0, otherTarget = 0;
    // 22 Nov (owner, fifth run: "my sword just went through like air numerous seconds after parrying them"; his log: recognised swings of
    // 20 - 39 m/s at enemies 1.2 m away with "blade contacts 0" - and nothing that says why). The ways a recognised swing is NOT judged,
    // counted (they were silent): the blade has not left the enemy since its last touch, it came back in within rearmMs of leaving, the
    // blade's history had just restarted; and how close the blade's path came to an enemy's box when it did not touch one.
    uint32_t waitingMotion=0, resumedCuts=0, lateCuts=0;
    uint32_t stillInside = 0, backTooSoon = 0, noHistory = 0; float nearMissCm = 1e9f;
    // 22 Nov (owner: "if my sword is in the enemy when the no damage after parry rule, and then I try and swing, does it count as inside the enemy and
    // thus can't register a new swing? ... the enemies were invulnerable FAR after a parry but before they started to attack"). Yes: a contact
    // this core reported used the pass up (passHit) and demanded that the blade leave the enemy by exitCm for rearmMs (needExit) - also when the
    // blow was then swallowed by a defence rule and the game never got it. In a close fight the blade does not leave the enemy's box, so nothing
    // counted again. unhit(): a reported contact that was NOT delivered gives the pass back; it is judged again from retryMs later.
    MotionRetry pendingMotion[MAXT]{};
    uint64_t refusedPass[MAXT]{}; int refusedOwner[MAXT]{};
    uint64_t stoppedAt[MAXT]{}, retryAt[MAXT]; uint32_t unhits = 0;
    void unhit(int id, uint64_t now, uint64_t retryMs) { for (int z = 0; z < nt; z++) if (thBy[z] == id) { stamp(z, 0); thBy[z] = -1; }   /* the pause it started for the enemy's other shapes goes with it */
        for (int i = 0; i < nt; i++) if (tid[i] == id) { pendingMotion[i]={}; ownerAt[i]=ownerStroke[i]=0; passHit[i] = false; needExit[i] = false; exitSince[i] = 0; stamp(i, 0); thBy[i] = -1; stoppedAt[i] = 0; retryAt[i] = now + retryMs;
            if (lastHitId == id) { lastHit = 0; lastHitId = -1; } unhits++; return; } }
    // A defensive brush did not damage this enemy. Reserve only that rejected
    // stroke, so a new counter can start inside the same capsule.
    void rejectStroke(int id,uint64_t stroke,uint64_t now,MotionRetry retry={},bool weakContact=false) {
        for (int i=0;i<nt;++i) if (tid[i]==id) {
            if (stroke && ownerStroke[i]!=stroke) {
                if (refusedPass[i]==stroke) pendingMotion[i]={};
                return;
            }
            // A moving actor can meet the stationary blade before the
            // player has started a pass. Only an undelivered, weak body
            // contact can later yield to an independently measured cut.
            const bool idle=weakContact && !stroke && hitOwner[i]==id &&
                !ownerStroke[i] && ownerAt[i]==now;
            refusedPass[i]=stroke; refusedOwner[i]=hitOwner[i];
            unhit(id,now,stroke ? 0 : 150);
            if (idle) stoppedAt[i]=now;
            if (stroke && retry.at==now && refusedOwner[i]==id) pendingMotion[i]=retry;
            break;
        }
    }
    // The intercepted stroke did not land. Retain the quiet period but
    // do not make the player withdraw from the body before a separate cut.
    // Actual hits, enemy guards and the secondary shield shape never enter.
    void stopCut(int id,uint64_t stroke,uint64_t now,uint64_t quietMs) {
        if (!stroke) return;
        for (int i=0;i<nt;++i) if (tid[i]==id && hitOwner[i]==id &&
                ownerStroke[i]==stroke && ownerAt[i]==now) {
            rejectStroke(id,stroke,now);
            stoppedAt[i]=now;
            retryAt[i]=now+quietMs;
            return;
        }
    }
    void reset() { hn = 0; nt = 0; older.reset(); }
    // 22 Nov: the blade's path is kept while no stroke is recognised yet (the frozen lesson: the targets are offered only after the
    // recognition, and the stroke has usually begun 50 - 250 ms before it). No target is looked at and none is remembered.
    void seed(uint64_t now, V3 guard, V3 tip, const Cfg &c, const V3 *body=nullptr) {
        nt = 0; older.reset();
        if (hn > 0 && (now <= hms[hn - 1] || now - hms[hn - 1] > (uint64_t)c.maxGapMs)) hn = 0;
        if (hn == HIST) { for (int i = 1; i < HIST; i++) { edges[i - 1] = edges[i]; hg[i - 1] = hg[i]; ht[i - 1] = ht[i]; hb[i - 1] = hb[i]; hbOk[i - 1] = hbOk[i]; hms[i - 1] = hms[i]; } hn--; }
        edges[hn]={guard,tip}; hg[hn] = guard; ht[hn] = tip; hb[hn] = body ? *body : V3(); hbOk[hn] = body!=nullptr; hms[hn] = now; hn++; }
    // Which single body or shield lies under the current blade or its short
    // continuation? A native attack button has no target parameter.
    int guardTarget(uint64_t now, V3 guard, V3 tip, V3 body, const Target *targets,
                    int count, const Cfg &cfg, float inputMs) const {
        V3 moveGuard{}, moveTip{};
        const int last = hn - 1;
        if (last >= 0 && hbOk[last] && now > hms[last] &&
            now-hms[last] <= (uint64_t)cfg.maxGapMs) {
            const V3 bodyMove = sub(body, hb[last]);
            moveGuard = sub(sub(guard, hg[last]), bodyMove);
            moveTip = sub(sub(tip, ht[last]), bodyMove);
            // Extrapolate at most one input pulse and half a blade length.
            const float travel = fmaxf(len(moveGuard), len(moveTip));
            const float factor = fminf(inputMs/(float)(now-hms[last]),
                                       0.5f*len(sub(tip,guard))/fmaxf(travel,0.001f));
            moveGuard = mul(moveGuard, factor);
            moveTip = mul(moveTip, factor);
        }
        int matched = -1;
        for (int i=0; i<count; ++i) {
            const Target &target=targets[i];
            const int owner=target.owner >= 0 ? target.owner : target.id;
            if (owner==matched) continue;
            const float reach=target.r+cfg.contactCm;
            for (int sample=0; sample<=2; ++sample) {
                const float t=0.5f*sample;
                float u,v;
                const auto a=add(guard,mul(moveGuard,t)),b=add(tip,mul(moveTip,t));
                const float d2=segSeg(a,b,target.a,target.b,u,v);
                if (!(d2<=reach*reach)) {
                    if(!target.shield.item)continue;
                    const auto blade=sub(b,a);
                    const float length=len(blade);
                    if(!(length>cfg.bladeSkipCm) || !shield_sweep::contact(target.shield,
                         add(a,mul(blade,cfg.bladeSkipCm/length)),b,0.f,u))continue;
                }
                if (matched>=0) return -1;
                matched=owner;
                break;
            }
        }
        return matched;
    }
    // 0.19.51 a target struck without the blade's own contact (the riposte assist): it needs the blade to leave it AND a new swing begun after now
    void markStruck(int id, uint64_t now, uint64_t swingClockNow) {   /* now: step()'s clock; swingClockNow: Target::swingAt's clock */ for (int i = 0; i < nt; i++) if (tid[i] == id) { pendingMotion[i]={}; needExit[i] = true; exitSince[i] = 0; swingAfter[i] = swingClockNow; stamp(i, now, swingClockNow); return; }
        int i = nt; if (nt >= MAXT) { i = 0; for (int k = 1; k < nt; k++) if (tms[k] < tms[i]) i = k; } else nt++;
        tid[i] = id; pendingMotion[i]={}; refusedPass[i]=0; ownerAt[i]=ownerStroke[i]=0; inAt[i] = 0; stamp(i, now, swingClockNow); thBy[i] = -1; inside[i] = false; passHit[i] = false; outSince[i] = 0; needExit[i] = true; exitSince[i] = 0; swingAfter[i] = swingClockNow; stoppedAt[i] = retryAt[i] = 0; tpos[i] = V3(); tms[i] = 0; }
    int slot(int id, const V3 &mid, uint64_t now) { for (int i = 0; i < nt; i++) if (tid[i] == id) return i;
        int i = nt; if (nt >= MAXT) { i = 0; for (int k = 1; k < nt; k++) if (tms[k] < tms[i]) i = k; } else nt++;   // full: the one unseen longest
        tid[i] = id; pendingMotion[i]={}; refusedPass[i]=0; ownerAt[i]=ownerStroke[i]=0; inAt[i] = 0; stamp(i, 0); thBy[i] = -1; inside[i] = false; passHit[i] = false; outSince[i] = 0; needExit[i] = false; exitSince[i] = 0; swingAfter[i] = 0; stoppedAt[i] = retryAt[i] = 0; tpos[i] = mid; tms[i] = now; return i; }
    // one frame: the blade guard -> tip now (world cm), the targets; returns the number of hits written to out.
    // selfVel (cm/s): the player's own body velocity - taken off the blade's, so walking / turning into an enemy with the blade held
    // out is not a swing (playbook INPUT-010: bill the swing, not the locomotion); an enemy running onto the blade still is.
    // 0.22.52 (owner: "one enemy got hit right after a parry, which was bad"; u0251: every blow after a perfect parry came with the riposte step - Jin
    // carried 117-134 cm toward the enemy - and met it at 45-71 m/s "closing" (the swings were 5-18 m/s): the body's move was taken off as ONE frame's
    // velocity while the blade's was measured over up to 150 ms, so a step that ended before the contact stayed in the blade's speed). body: the
    // player's body now (world cm); when given, the body's own displacement over the SAME window is taken off the blade's (selfVel then unused)
    int step(uint64_t now, V3 guard, V3 tip, const Target *tg, int ntg, const Cfg &c, Hit *out, int maxOut, V3 selfVel = V3(), const V3 *body = nullptr, uint64_t motionSince = 0, const Edge *edge = nullptr, BladeTrace *trace = nullptr) {
        int no = 0;
        if (hn > 0 && (now <= hms[hn - 1] || now - hms[hn - 1] > (uint64_t)c.maxGapMs)) hn = 0;   // a hitch or a stall: start again
        const Edge current=edge ? *edge : Edge{guard,tip};
        // Source changes are not sweeps. Keep genuine controller motion, but
        // never connect a missing-palette fallback to a corrected pose.
        if(c.rigidArc && body && hn==HIST && hbOk[0])
            older.keep(hg[0],ht[0],hb[0],hms[0]);
        else older.reset();
        if (hn == HIST) { for (int i = 1; i < HIST; i++) { edges[i - 1] = edges[i]; hg[i - 1] = hg[i]; ht[i - 1] = ht[i]; hb[i - 1] = hb[i]; hbOk[i - 1] = hbOk[i]; hms[i - 1] = hms[i]; } hn--; }
        edges[hn]=current; hg[hn] = guard; ht[hn] = tip; hb[hn] = body ? *body : V3(); hbOk[hn] = body != nullptr; hms[hn] = now; hn++;
        const V3 bd = sub(tip, guard); const float bl = len(bd); if (bl < 1.0f) return 0;
        const V3 g0 = add(guard, mul(bd, c.bladeSkipCm / bl));
        const auto cutStart=[&](const Edge &e){
            const V3 axis=sub(e.tip,e.guard);
            return add(e.guard,mul(axis,c.bladeSkipCm/fmaxf(1.f,len(axis))));
        };
        const float cutLength=len(sub(current.tip,current.guard));
        if(edge && !(cutLength>c.bladeSkipCm && cutLength>1.f))return 0;
        const V3 start=edge ? cutStart(current) : g0;
        const bool continuous=hn>=2 && edges[hn-2].source==current.source;
        if(!continuous || !c.rigidArc || !body || !hbOk[hn-2] || current.limited ||
           edges[hn-2].limited || edges[hn-2].poseNs<=0 || current.poseNs<=edges[hn-2].poseNs ||
           now-hms[hn-2]>60)trackedSince=now;
        for (int k = 0; k < ntg; k++) {
            const Target &T = tg[k]; const V3 mid = mul(add(T.a, T.b), 0.5f); const int si = slot(T.id, mid, now); if (si < 0) continue;
            auto &pending=pendingMotion[si];
            if (pending.at && (!continuous || tms[si]!=hms[hn-2] || !inside[si] ||
                !T.stroke || T.stroke!=refusedPass[si] || T.owner>=0 || (!pending.redirect && !T.review) ||
                (pending.redirect && (current.limited || edges[hn-2].limited)) ||
                !c.reevalInside || !c.rigidArc || motionSince || T.awaitMotion ||
                now<=pending.at || now-pending.at>150)) pending={};
            const float dtT = tms[si] && now > tms[si] ? (now - tms[si]) * 0.001f : 0.0f; const V3 tv = dtT > 0.0f && dtT < 0.2f ? mul(sub(mid, tpos[si]), 1.0f / dtT) : v3(0, 0, 0);
            const bool paired=continuous && tms[si]==hms[hn-2];
            tpos[si] = mid; tms[si] = now;
            float s = 0, t = 0; float d2 = segSeg(start, current.tip, T.a, T.b, s, t);
            float endDistance2=d2;
            V3 touch=add(start,mul(sub(current.tip,start),s));
            float along=c.bladeSkipCm+s*(cutLength-c.bladeSkipCm)-current.rail;
            if (continuous) {
                const Edge& prev=edges[hn-2];
                float f, t2; const float dp = segSeg(prev.tip,current.tip,T.a,T.b,f,t2);
                if(dp<d2){
                    d2=dp;s=1.f;
                    touch=add(prev.tip,mul(sub(current.tip,prev.tip),f));
                    along=bl;
                }
            }
            if (c.sweepMs > 0 && c.sweepStepCm > 0.5f) for (int i = hn - 1; i >= 1 && (i == hn - 1 || now - hms[i - 1] <= (uint64_t)c.sweepMs); i--) {
                const Edge &prev=edges[i-1], &next=edges[i];
                if(prev.source!=current.source)break;
                const float pl=len(sub(prev.tip,prev.guard)), ql=len(sub(next.tip,next.guard));
                if (pl < 1.0f || ql < 1.0f) continue;
                const V3 a0=cutStart(prev), a1=prev.tip, b0=cutStart(next), b1=next.tip;
                const float move = fmaxf(len(sub(b0, a0)), len(sub(b1, a1))); int n = (int)(move / c.sweepStepCm) + 1; if (n > 64) n = 64;
                for (int k = 0; k < n; k++) { const float f = (float)k / (float)n; float s3, t3;
                    const V3 a=add(a0,mul(sub(b0,a0),f)), b=add(a1,mul(sub(b1,a1),f));
                    const float dq=segSeg(a,b,T.a,T.b,s3,t3);
                    if (dq<d2) {
                        d2=dq; s=s3; touch=add(a,mul(sub(b,a),s3));
                        along=c.bladeSkipCm+s*(pl+f*(ql-pl)-c.bladeSkipCm)-(prev.rail+f*(next.rail-prev.rail));
                    }
                }
            }
            const float lim = T.r + c.contactCm;
            V3 arcPoint;
            const bool onArc=c.rigidArc && c.sweepMs==1 && continuous && d2>lim*lim &&
                rigidSweep(edges[hn-2].guard,edges[hn-2].tip,current.guard,current.tip,T,c,lim,d2,s,arcPoint);
            // Sample the actual upper body for a first entry even during
            // wind-up. This cannot enable review, repeat contact or a counter.
            const bool leaning=T.lean.token && c.rigidArc && c.sweepMs==1 && (T.review || T.firstUpper) &&
                !T.shield.item && !T.shieldPending && T.owner<0 && !T.awaitMotion;
            const auto prevLean=leaning && paired?leanHistory[si]:Lean{};
            if(leaning)leanHistory[si]=T.lean;
            else leanHistory[si].token=0;
            LeanTouch upper{};
            const bool upperEntry=T.firstUpper && !inside[si] && !passHit[si] && !needExit[si] &&
                !stoppedAt[si] && !refusedPass[si] && !swingAfter[si] && !pending.at &&
                c.cutPass==T.stroke && c.cutFrom>=T.stroke && c.cutFrom<now && now-c.cutFrom<=120;
            const bool bent=T.review && T.reeval && T.reevalPass && !T.lean.upright;
            if(leaning && edge && body && paired && hbOk[hn-2] && (T.reevalPass || (upperEntry && T.upperOffer)) &&
               T.stroke && T.stroke==c.measuredPass && !motionSince && d2>lim*lim &&
               ((bent && leanContact(edges[hn-2],current,prevLean.upright?Lean{}:prevLean,
                                     T.lean,c,float(now-hms[hn-2]),upper)) ||
                (upperEntry && leanContact(edges[hn-2],current,prevLean,T.lean,c,float(now-hms[hn-2]),upper,true)))){
                // As for ordinary hits the fitted model locates contact.
                // It must coincide with a moving tracked controller station.
                const float measured=c.bladeSkipCm+upper.along*(cutLength-c.bladeSkipCm)-current.rail;
                const float point=fminf(1.f,fmaxf(0.f,measured/bl));
                const auto direction=sub(ht[hn-2],hg[hn-2]);
                const auto move=sub(sub(add(guard,mul(bd,point)),add(hg[hn-2],mul(direction,point))),
                                    sub(*body,hb[hn-2]));
                const float dt=float(now-hms[hn-2]);
                if(len(move)*10.f>=dt*c.minSpeed && fabsf(len(direction)-bl)<.5f){
                    d2=upper.distance2;
                    touch=upper.point;
                    along=measured;
                    if(upper.ended)endDistance2=fminf(endDistance2,lim*lim);
                } else upper={};
            }
            if(edge){
                if(onArc) {
                    touch=arcPoint;
                    along=c.bladeSkipCm+s*(cutLength-c.bladeSkipCm)-current.rail;
                }
                // Use the matching station of the measured controller rail.
                // The newly exposed near section uses the innermost measured
                // station. Never extrapolate velocity from a fitted pose.
                s=fminf(1.f,fmaxf(0.f,(along-c.bladeSkipCm)/fmaxf(1.e-4f,bl-c.bladeSkipCm)));
            }
            // There is only one eligible strike per actor. Compare the
            // surfaces before consuming it, independently of target order.
            int shieldSlot=0;
            V3 shieldNormal{};
            shield_sweep::Contact contact{};
            bool onShield=false,nearShield=false;
            if(T.shield.item && c.rigidArc){
                auto& last=equipped[si];
                float station;
                onShield=shield_sweep::contact(T.shield,start,current.tip,0,station);
                nearShield=onShield || (needExit[si] &&
                    shield_sweep::contact(T.shield,start,current.tip,c.exitCm,station));
                const bool admitted=d2<=lim*lim;
                const bool plate=shield_sweep::beforeBody(T,last,paired?&edges[hn-2]:nullptr,
                                                          current,c,admitted,contact);
                if(plate || (!admitted && contact.bodyFirst)){
                    shieldSlot=plate?T.shield.slot:0;
                    shieldNormal=contact.normal;
                    touch=contact.point;
                    along=c.bladeSkipCm+contact.along*(cutLength-c.bladeSkipCm)-current.rail;
                    s=fminf(1.f,fmaxf(0.f,(along-c.bladeSkipCm)/fmaxf(1.e-4f,bl-c.bladeSkipCm)));
                    d2=0.f;
                    pending={}; // no body-only motion retry through a shield
                }
                // Track uninterrupted empty plate sweeps for this actor.
                // A weak earlier plate touch must not turn into a short
                // body strike one packet later, behind the same shield.
                const bool clear=contact.clear && paired && c.sweepMs==1 && !T.shieldPending &&
                    !onShield && !current.limited && !edges[hn-2].limited && last.bodyRadius==T.r &&
                    edges[hn-2].poseNs>0 && current.poseNs>edges[hn-2].poseNs;
                const auto since=clear ? (last.clearFrom ? last.clearFrom : hms[hn-2]) : 0;
                last={T.shield,T.a,T.b,T.id,T.r,since};
            }else equipped[si].owner=-1;
            const float d = sqrtf(d2);
            if(trace)trace->observe(k,d>lim?d-lim:0.f,shieldSlot!=0);
            /* 0.19.51 (owner: "make sure the sword leaves the enemy's body before allowing another hit"): after a hit on this target (or a struck mark,
               markStruck) the blade must have been clear of it - exitCm beyond the contact margin - for rearmMs before another hit; between lim and
               lim + exitCm (a capsule that moves with the body) does not count as out */
            if (needExit[si]) {
                const float clearance=lim+c.exitCm;
                if (d>clearance && !nearShield) {
                    if (!exitSince[si] || now<exitSince[si]) exitSince[si]=now;
                    if (now-exitSince[si]>=(uint64_t)c.rearmMs) { needExit[si]=false; exitSince[si]=0; }
                } else {
                    // A sweep through the target can END fully outside it.
                    // Start (never complete) the clock at that measured end,
                    // not a sample later. Any path back resets it again. Keep
                    // assisted and lesson contacts on their own exit rules.
                    exitSince[si]=c.rigidArc && c.sweepMs==1 && hn>=2 &&
                        ownerAt[si] && ownerStroke[si] && !swingAfter[si] &&
                        !nearShield && endDistance2>clearance*clearance ? now : 0;
                }
            }
            // Sweeps still count on a normal first hit. A retry requires
            // the current measured segment itself to remain in contact.
            const bool endedInside=endDistance2<=lim*lim || onShield;
            if (!endedInside) pending={};
            // For a zero-pass brush also require continuous, open body
            // contact. Cancel the exception on a lost/limited pose, an
            // intervening defense or an exit. Keep the normal retry timer.
            if (stoppedAt[si] && !refusedPass[si] && (now>=retryAt[si] ||
                !paired || !T.review || !inside[si] || T.owner>=0 || T.shield.item ||
                T.shieldPending || T.awaitMotion || !endedInside || pending.at ||
                motionSince || current.limited || edges[hn-2].limited))
                stoppedAt[si]=0;
            if (d > lim) { if (inside[si]) { inside[si] = false; passHit[si] = false; outSince[si] = now; } if (T.reevalPass && d - lim < nearMissCm) nearMissCm = d - lim; continue; }
            // 0.19.18 (owner: "I tried to attack the firecracker guy but nothing happened ... maybe my sword hitbox was already touching him before I
            // moved the sword"): a blade resting in the target was marked inside by a slow first touch and a swing that started there never counted;
            // now only a pass that already CUT stays quiet - one that has not is evaluated every frame until the swing is fast enough
            // A rejected blade cannot coast into damage once the timer
            // expires. Inside the timer only a newly recognized, separately
            // measured cut may enter the usual speed and defense checks.
            const bool stopped=stoppedAt[si]!=0;
            if(stopped && refusedPass[si] && T.stroke==refusedPass[si]) continue;
            const bool replacing=stopped && now<retryAt[si];
            if(replacing && !(c.rigidArc && body && c.reevalInside &&
                T.stroke>=stoppedAt[si] && c.measuredPass==T.stroke && c.cutPass==T.stroke &&
                c.cutFrom>=T.stroke && c.cutFrom<now && paired && T.reeval && T.reevalPass &&
                !motionSince && !current.limited && !edges[hn-2].limited && !T.awaitMotion)) continue;
            if (replacing && !refusedPass[si]) {
                MotionRetry proof{};
                if (T.review(T,proof,now,c.minSpeed)==MotionReview::Cancel || proof.at!=now) continue;
            }
            if (refusedPass[si] && T.stroke && refusedPass[si]!=T.stroke) {
                if(!replacing) {
                    refusedPass[si]=0;
                    if(stopped) stoppedAt[si]=retryAt[si]=0;
                }
                if (!passHit[si] && !needExit[si]) { inside[si]=false; outSince[si]=0; }
            }
            // Keep exits above live. Do not latch the new entry, mark a
            // hit or spend cooldown for an uncommitted follow-up. The
            // next moving sample is still eligible even at close range.
            // A short, freshly tracked approach must still move the real
            // contact station. Reject origin/pose changes, walls, plates,
            // stopped or previously judged passes, and enemy-only motion.
            const auto sampled=[&]()->uint64_t{
                // A carried shield may be clear of the cut. Require real
                // body contact, uninterrupted equipment ownership, and no
                // plate contact anywhere on this pass.
                if(!T.sampleFrom || T.sampleShield!=T.shield.item)return 0;
                const bool overlap=T.shield.item && contact.bodyTime==0.f;
                if(T.shield.item){
                    const bool entry=contact.bodyTime>0.f && contact.bodyTime<=1.f;
                    const bool continuing=overlap && T.directApproach && T.sampleFrom==T.stroke &&
                        c.cutFrom==T.stroke && inside[si] && endDistance2<T.r*T.r;
                    if(!contact.bodyFirst || (!entry && !continuing) || T.awaitMotion || shieldSlot || !(contact.time>1.f) ||
                       !equipped[si].clearFrom || equipped[si].clearFrom>T.stroke)return 0;
                }
                if(!T.stroke || T.sampleFrom<T.stroke || T.sampleFrom>=now ||
                   now-T.sampleFrom>120 || !c.rigidArc || !c.reevalInside || motionSince ||
                   !T.review || T.owner>=0 || T.shieldPending || onShield ||
                   !body || !paired || !hbOk[hn-2] || current.limited || edges[hn-2].limited ||
                   current.poseNs<=edges[hn-2].poseNs || edges[hn-2].poseNs<=0 ||
                   pending.at || stopped || refusedPass[si] || passHit[si] || needExit[si] || swingAfter[si])return 0;

                const auto end=sub(add(g0,mul(sub(tip,g0),s)),*body);
                V3 tail{};
                float last=0.f;
                for(int i=hn-2;i>=0 && hms[i]>=T.sampleFrom;--i){
                    const auto axis=sub(ht[i],hg[i]);
                    const float extent=len(axis);
                    if(!hbOk[i] || edges[i].limited || edges[i].source!=current.source ||
                       !(extent>c.bladeSkipCm && fabsf(extent-bl)<.5f) || hms[i]>=now ||
                       hms[i+1]-hms[i]>60)break;
                    const float u=s+(1.f-s)*c.bladeSkipCm/extent;
                    const auto motion=sub(end,sub(add(hg[i],mul(axis,u)),hb[i]));
                    const float dist=len(motion);
                    if(i==hn-2){
                        if(!(dist*10.f>=c.minSpeed*float(now-hms[i])))break;
                        tail=motion;last=dist;
                    }
                    if(dist>=c.minTravelCm && dist*10.f>=c.minSpeed*float(now-hms[i]) &&
                       dot(motion,tail)>.8f*dist*last){
                        if(!T.shield.item){
                            // A fresh packet cannot rescue an outward withdrawal.
                            // Compare the moving station with the current body
                            // axis at both ends, without player translation.
                            const auto before=sub(add(end,*body),motion);
                            float u,v;
                            segSeg(before,before,T.a,T.b,u,v);
                            const auto axis=add(T.a,mul(sub(T.b,T.a),v));
                            if(dot(motion,sub(axis,before))<0.f)continue;
                        }
                        if(overlap){
                            // A blade can start inside. Require a full stroke
                            // deeper into the unpadded body at the measured
                            // station. Moving the actor cannot add distance.
                            const auto at=add(end,*body),before=sub(at,motion);
                            float u,v;
                            const float after=sqrtf(segSeg(at,at,T.a,T.b,u,v));
                            const float prior=sqrtf(segSeg(before,before,T.a,T.b,u,v));
                            if(!(after<T.r && prior-after>=c.minTravelCm))continue;
                        }
                        MotionRetry proof{};
                        if(T.awaitMotion || (T.review(T,proof,now,0.f)!=MotionReview::Cancel &&
                           proof.at==now))return hms[i];
                        break;
                    }
                }
                return 0;
            }();
            if (T.awaitMotion && !sampled) { ++waitingMotion; continue; }
            if (!replacing && retryAt[si] && now < retryAt[si]) continue;   /* 22 Nov: a swallowed contact is judged again a little later, not every sample */
            if (!inside[si]) inAt[si] = now;
            // A physical pass can precede gesture recognition. Follow its
            // continuity even on frames that cannot propose any contact.
            if (pending.at && !T.reeval && !T.reevalPass) {
                if ((pending.redirect?pending.redirect:T.review)(T,pending,now,0.f)==MotionReview::Cancel) pending={};
                continue;
            }
            // At short range a real cut can both start and leave the
            // capsule within the recognizer's 150 ms speed window. Only
            // an uninterrupted controller arc on an open adult target
            // can try a shorter measurement. No sweep is remembered.
            const bool recheck=inside[si] && !(T.reeval || T.reevalPass);
            const bool live=c.cutPass && T.stroke==c.cutPass && c.cutFrom>=T.stroke &&
                c.cutFrom<now && now-c.cutFrom<=120 && c.reevalInside && c.rigidArc &&
                !motionSince && body && paired && T.review && T.owner<0 &&
                !pending.at && !passHit[si] && !needExit[si] && !swingAfter[si] &&
                !T.shield.item && !T.shieldPending && !onShield &&
                !current.limited && !edges[hn-2].limited;
            const auto from=live ? c.cutFrom : (!T.awaitMotion ? sampled : 0);
            if (inside[si] && (passHit[si] || !c.reevalInside || (recheck && !from))) { if (T.reevalPass) stillInside++; continue; }   /* 0.19.48 (owner: "if my sword starts in an enemy too slow but I speed up my swing while it is in an enemy's hitbox it should still count"): a real swing's pass is judged every frame it stays inside (was its first 250 ms); never for an enemy you just defended (reevalPass is off then) */   /* 0.19.28 reevalPass: a real swing's pass, its first 250 ms */   // 0.19.20: back to "still in it from this pass" (reevalInside off by default - 0.19.18 broke parrying)
            if (!inside[si] && outSince[si] && now - outSince[si] < (uint64_t)c.rearmMs) { if (T.reevalPass) backTooSoon++; continue; }
            // the contact point on the blade (parameter s along g0..tip) - its velocity from the oldest usable sample within 150 ms
            const V3 cp = add(g0, mul(sub(tip, g0), s)); int o = hn - 2; while (o > 0 && now - hms[o - 1] <= 150) o--;
            if (o < 0) { inside[si] = true; noHistory++; continue; }
            // Both charge release and an early new cut have a measured
            // start. Exclude the preceding hold or rebuffed movement.
            const auto since=replacing ? c.cutFrom : motionSince;
            const bool movingWindow=since && since<now;
            if(movingWindow)while(o<hn-1 && hms[o]<since)++o;
            const V3 og0 = add(hg[o], mul(sub(ht[o], hg[o]), c.bladeSkipCm / fmaxf(1.0f, len(sub(ht[o], hg[o]))))); const V3 ocp = add(og0, mul(sub(ht[o], og0), s));
            const float dts = (now - hms[o]) * 0.001f; if (dts <= 0.0f) { inside[si] = true; continue; }
            const bool bw = body && hbOk[o]; const V3 vb = bw ? mul(sub(sub(cp, ocp), sub(*body, hb[o])), 1.0f / dts) : mul(sub(cp, ocp), 1.0f / dts);
            const V3 vr = bw ? sub(vb, tv) : sub(sub(vb, selfVel), tv);   // cm/s: the swing alone (the body's own move over the same window taken off), relative to the target
            // the line from the target's axis to the contact point: the closing speed is the relative velocity INTO the target
            const V3 origin=upper.radius?upper.a:T.a;
            const V3 ax = sub(upper.radius?upper.b:T.b, origin); const float al2 = dot(ax, ax); float u = al2 > 1e-6f ? dot(sub(cp, origin), ax) / al2 : 0.0f; u = u < 0 ? 0 : u > 1 ? 1 : u;
            V3 n = sub(cp, add(origin, mul(ax, u))); const float nl = len(n); n = nl > 1e-3f ? mul(n, 1.0f / nl) : mul(vr, -1.0f / fmaxf(1e-3f, len(vr)));
            // 0.18.72 (session 26: fast swings at 5-9 m/s refused as "too short"): when the history does not yet reach back 100 ms (a hitch
            // restarted it, or the first frames of a pass at a low frame rate) the travel is the speed over 100 ms - a tremor still fails on speed
            /* 0.19.48 (owner, v57: "my attacks went through an enemy and didn't do damage"; 26 touches "too slow" at closing speeds up to 0.0 m/s): the speed INTO the target
               (along the line from its axis) is near zero for a blade already past the axis, sliding across the body or chopping down along it - the
               blade's own speed relative to the target counts too (80 %) */
            float closing = fmaxf(-dot(vr, n), 0.8f * len(vr)) * 0.01f;
            float travel = len(vr) * (!movingWindow && hn < HIST && o == 0 && dts < 0.1f ? 0.1f : dts);   // the travel relative to the target (no locomotion) too
            uint64_t cutFrom=replacing ? c.cutFrom : 0;
            if(from && (recheck || closing<c.minSpeed || travel<c.minTravelCm)){
                // Recompute speed and travel at the actual blade station
                // over the same interval as the tracked cut. Subtract
                // locomotion at both ends. A moving NPC, assisted step
                // or a new pose source cannot supply the minimum travel.
                for(int z=hn-2;z>=0;--z){
                    if(!hbOk[z] || hms[z]<from || edges[z].source!=current.source ||
                       edges[z].limited || hms[z]>=now || hms[z+1]-hms[z]>60)break;
                    const V3 axis=sub(ht[z],hg[z]);
                    const float extent=len(axis);
                    if(!(extent>c.bladeSkipCm && fabsf(extent-bl)<.5f))break;
                    const float station=(c.bladeSkipCm+s*(extent-c.bladeSkipCm))/extent;
                    const V3 move=sub(sub(cp,add(hg[z],mul(axis,station))),sub(*body,hb[z]));
                    const float run=len(move);
                    if(!(run>=c.minTravelCm))continue;
                    const float scale=1000.f/float(now-hms[z]);
                    if(!(run*scale*.01f>=c.minSpeed))continue;
                    const V3 relative=sub(mul(move,scale),tv);
                    const float speed=fmaxf(-dot(relative,n),.8f*len(relative))*.01f;
                    if(!(speed>=c.minSpeed && std::isfinite(speed)))continue;
                    const float dist=len(relative)/scale;
                    if(!(dist>=c.minTravelCm && std::isfinite(dist)))continue;
                    cutFrom=hms[z];closing=speed;travel=dist;
                }
                if(recheck && !cutFrom){++stillInside;continue;}
            }
            evaluated++; contacts++;   // 0.18.72 (review): these counters were inside the comment above
            if (closing > peakSpeed) peakSpeed = closing;
            inside[si] = true;
            MotionReview review=MotionReview::Wait;
            if (pending.at) {
                review=(pending.redirect?pending.redirect:T.review)(T,pending,now,closing);
                if (review==MotionReview::Cancel) pending={};
            }
            if (closing < c.minSpeed) { tooSlow++; continue; }
            bool extended=false;
            if (travel<c.minTravelCm && c.measuredPass && c.measuredPass==T.stroke &&
                T.reeval && T.reevalPass && c.rigidArc && (!movingWindow || replacing) && bw &&
                hn==HIST && o==0 && dts<.1f && len(vb)*.01f>=c.minSpeed){
                travel=fmaxf(travel,older.verified(now,replacing ? since : T.stroke,sub(cp,*body),vb,s,bl,c));
                // An evicted endpoint can prove full travel here. Retain that
                // same proof for the room window on a solid, continuous cut.
                extended=T.directApproach && !T.sampleShield && T.stroke>=trackedSince && c.cutFrom==T.stroke &&
                         !stopped && !refusedPass[si] && !T.awaitMotion && endDistance2<T.r*T.r;
                if(extended){
                    // A blade leaving a prior overlap cannot take this route.
                    const auto first=sub(cp,mul(vb,dts));
                    float ignored,axisAt;
                    segSeg(first,first,origin,upper.radius?upper.b:T.b,ignored,axisAt);
                    extended=dot(vb,sub(add(origin,mul(ax,axisAt)),first))>0.f;
                }
            }
            if (travel < c.minTravelCm) { tooShort++; continue; }
            // At high update rates eight samples can already prove a
            // fresh cut while the 150 ms room average still contains the
            // preceding pause. Keep the original contact speed and damage.
            // Match the shorter room window only on an open, recognized
            // pass with full tracked travel and no intervening defense.
            if (live && !cutFrom && endedInside && c.measuredPass==T.stroke &&
                    T.reeval && T.reevalPass && bw && hn==HIST && o==0 && dts<.1f &&
                    len(vb)*.01f>=c.minSpeed && (len(vb)*dts>=c.minTravelCm || extended)) {
                MotionRetry proof{};
                if (T.review(T,proof,now,closing)!=MotionReview::Cancel &&
                        proof.at==now && proof.weak)
                    cutFrom=c.cutFrom;
            }
            if(sampled && !T.awaitMotion && !cutFrom){
                MotionRetry proof{};
                if(T.review(T,proof,now,closing)!=MotionReview::Cancel && proof.at==now && proof.weak)
                    cutFrom=sampled;
            }
            if (needExit[si]) { notOut++; continue; }   /* 0.19.51 the blade has not left it since the last hit */
            if (swingAfter[si] && T.swingAt <= swingAfter[si]) { notOut++; continue; }   /* 0.19.51 struck without the blade (the riposte assist): only a new swing cuts it again */
            const int owner=T.owner >= 0 ? T.owner : T.id;
            bool alreadyHit=false;
            for (int j=0; j<nt; ++j) {
                if (T.stroke && refusedPass[j]==T.stroke && refusedOwner[j]==owner) {
                    if (j==si && review==MotionReview::Ready) continue;
                    refusedStroke++; alreadyHit=true; break;
                }
                if (!ownerAt[j] || hitOwner[j]!=owner) continue;
                if (T.stroke && ownerStroke[j]==T.stroke) { sameStroke++; alreadyHit=true; break; }
                if (now>=ownerAt[j] && now-ownerAt[j] < (uint64_t)c.cooldownMs) { alreadyHit=true; break; }
            }
            if (alreadyHit) { cooling++; continue; }
            if (c.oneTarget && no > 0) { otherTarget++; continue; }   /* 0.19.52 one target per frame */
            if (c.oneTarget && lastHitId >= 0 && T.id != lastHitId && T.swingAt <= lastHitSwing) { otherTarget++; continue; }   /* 0.19.52 this swing already hit another one */
            // 30 Nov 14:09 (owner: "Remove the one enemy per swing rule FOR SURE"; "WE NEED TO MAKE SURE ENEMY INVULNERABILITY IS PER-ENEMY, NOT JUST GENERALLY"):
            // the pause between two hits (cooldownMs, 220) was between ANY two - a swing through two enemies reaches the second inside it. With the
            // one-enemy rule off it is that enemy's own pause; another enemy is judged on its own (speed, travel, its own exit / re-arm / new-swing rules).
            if (lastHit && now - lastHit < (uint64_t)c.cooldownMs && (c.oneTarget || T.id == lastHitId)) { cooling++; continue; }
            // 30 Nov 16:00 (owner: "a finisher played on an enemy"; his 15:5x run, 71970265 / 71970328: two cuts 63 ms apart on one guarding enemy, 248.8 ->
            // 167.7 -> 90.0, and at 71814609 two in one tick, 255 -> 82 -> 0 - one through its body shape, one through its shield-arm shape, which has an id
            // of its own, so the per-enemy pause above took them for two enemies). The pause is that ENEMY's: a hit on one of its shapes starts it for
            // all of them (owner), and it is kept per shape (thAt), not only for the shape hit last.
            if (!c.oneTarget && thAt[si] && now >= thAt[si] && now - thAt[si] < (uint64_t)c.cooldownMs) { cooling++; continue; }
            if (thAt[si] && now - thAt[si] < (uint64_t)c.sameTargetMs && T.swingAt <= thSwingClock[si]) { cooling++; continue; }   /* 0.19.31 (owner: "I sometimes hit the same enemy twice mid swing") */
            if (no >= maxOut) continue;
            if(replacing) stoppedAt[si]=retryAt[si]=refusedPass[si]=0;
            const auto reviewedAt=pending.at;
            pending={};
            hitOwner[si]=owner; ownerStroke[si]=T.stroke; ownerAt[si]=now;
            lastHit = now; lastHitId = T.id; lastHitSwing = T.swingAt; hits++; passHit[si] = true; stamp(si, now, T.swingClockNow); thBy[si] = -1; needExit[si] = true; exitSince[si] = 0;
            if (!c.oneTarget) { const int own = T.owner >= 0 ? T.owner : T.id;   // the same enemy's other shapes: the pause starts for them too
                for (int q = 0; q < ntg; q++) { const Target &O = tg[q]; if (O.id == T.id || (O.owner >= 0 ? O.owner : O.id) != own) continue; for (int z = 0; z < nt; z++) if (tid[z] == O.id) { stamp(z, now, T.swingClockNow); thBy[z] = T.id; break; } } }
            // Keep speed and travel on measured endpoints. Only the impact
            // position for a newly found crossing comes from the arc.
            if(cutFrom){++resumedCuts; if(recheck)++lateCuts;}
            // Verify the latest interval of the same controller station.
            // The long-window velocity vb can stay high after a stop. The
            // target, body and fitted blade cannot supply this last step.
            auto& hit=out[no];
            hit.stationSpeed=0;hit.repeatedPose=false;hit.recoveredTipSpeed=0;
            if(c.rigidArc && paired && bw && hbOk[hn-2] && !current.limited && !edges[hn-2].limited &&
               hms[hn-2]<now && now-hms[hn-2]<=60) {
                const int z=hn-2;
                const V3 axis=sub(ht[z],hg[z]);
                const float extent=len(axis);
                if(extent>c.bladeSkipCm && fabsf(extent-bl)<.5f) {
                    const float station=(c.bladeSkipCm+s*(extent-c.bladeSkipCm))/extent;
                    const V3 move=sub(sub(cp,add(hg[z],mul(axis,station))),sub(*body,hb[z]));
                    hit.stationSpeed=len(move)*10.f/float(now-hms[z]);
                    hit.repeatedPose=dot(vb,move)>0.f && len(vb)*.01f>=c.minSpeed &&
                        len(vb)>len(tv)*2.f && z>0 && edges[z-1].source==current.source &&
                        !edges[z-1].limited && edges[z-1].poseNs>0 &&
                        edges[z-1].poseNs<edges[z].poseNs && edges[z].poseNs==current.poseNs &&
                        edges[z].poseNs-edges[z-1].poseNs<=60000000;
                }
            }
            hit.leanContact=upper.radius>0;
            hit.clearedShield=contact.bodyFirst?T.shield.slot:0;
            hit.bodyTime=contact.bodyTime;
            hit.plateTime=contact.time;
            out[no].shieldNormal=shieldNormal;
            { out[no].cutFrom=cutFrom; out[no].shieldSlot=shieldSlot; out[no].endedInside=endedInside; out[no].reviewedAt=reviewedAt; out[no].target = T.id; out[no].stroke = T.stroke; out[no].speed = closing; out[no].travel = travel; out[no].at = edge || shieldSlot ? touch : (onArc ? arcPoint : cp); out[no].railDistance = edge ? fmaxf(0,along) : len(sub(out[no].at,guard)); no++; }
        }
        return no;
    }
};
// self-test: a fast slash through a standing target hits once; the same pass held inside does not hit again; a slow push does not hit;
// walking the blade into the target at 1.5 m/s does not hit; an out-and-back-in after the re-arm time hits again; a hitch restarts
static inline bool selfTest() {
    Cfg c; Core m; Target T; T.id = 7; T.a = v3(100, 0, 0); T.b = v3(100, 0, 170); T.r = 30; Hit h[4]; bool ok = true; uint64_t t = 1000;
    // slash: the blade (horizontal, along y) sweeps in x from 30 to 100 at 4 m/s (400 cm/s, 18 ms frames)
    auto blade = [&](float x) { return std::make_pair(v3(x, -60, 120), v3(x, 40, 120)); };
    int hits = 0; for (float x = 20; x <= 110; x += 7.2f) { t += 18; auto b = blade(x); hits += m.step(t, b.first, b.second, &T, 1, c, h, 4); }
    ok &= hits == 1 && h[0].target == 7 && h[0].speed > 3.0f;
    for (int i = 0; i < 10; i++) { t += 18; auto b = blade(100); hits += m.step(t, b.first, b.second, &T, 1, c, h, 4); }   // held inside: no second hit
    ok &= hits == 1;
    Core m2; int h2 = 0; for (float x = 20; x <= 110; x += 2.7f) { t += 18; auto b = blade(x); h2 += m2.step(t, b.first, b.second, &T, 1, c, h, 4); }   // 1.5 m/s: no hit
    ok &= h2 == 0 && m2.tooSlow >= 1;
    // out, wait past the re-arm, back in fast: hits again; a 200 ms hitch in the middle restarts the history without a false hit
    for (float x = 100; x >= 20; x -= 7.2f) { t += 18; auto b = blade(x); m.step(t, b.first, b.second, &T, 1, c, h, 4); }
    t += 300; for (float x = 20; x <= 110; x += 7.2f) { t += 18; auto b = blade(x); hits += m.step(t, b.first, b.second, &T, 1, c, h, 4); }
    ok &= hits == 2;
    Core m3; t += 1000; { auto b = blade(20); m3.step(t, b.first, b.second, &T, 1, c, h, 4); } t += 250; { auto b = blade(100); ok &= m3.step(t, b.first, b.second, &T, 1, c, h, 4) == 0; }   // a teleport is not a swing
    // a thrust along the blade into the target's side (tip leads) at 4 m/s hits
    Core m4; int h4 = 0; for (float y = -140; y <= -20; y += 7.2f) { t += 18; h4 += m4.step(t, v3(100, y - 100, 120), v3(100, y, 120), &T, 1, c, h, 4); }
    ok &= h4 == 1;
    // walking with the blade held out into the target at 4 m/s (the body's own velocity): no hit; the same with the target running
    // onto the held blade at 4 m/s: a hit
    Core m5; int h5 = 0; for (float x = 20; x <= 110; x += 7.2f) { t += 18; auto b = blade(x); h5 += m5.step(t, b.first, b.second, &T, 1, c, h, 4, v3(400, 0, 0)); }
    ok &= h5 == 0;
    Core m6; int h6 = 0; for (float x = 180; x >= 0; x -= 7.2f) { t += 18; Target R = T; R.a.x = x; R.b.x = x; auto b = blade(20); h6 += m6.step(t, b.first, b.second, &R, 1, c, h, 4); }
    ok &= h6 == 1;
    // many targets: the table never fills up (the longest unseen is reused)
    // 0.19.48: in slowly (1 m/s), then the swing speeds up (5 m/s) while still inside: one hit when the swing is a real one (reevalPass), none when not
    for (int rp = 0; rp < 2; rp++) { Core m8; Target R = T; R.reevalPass = rp == 1; int h8 = 0; float x = 40;
        for (int i = 0; i < 12; i++) { t += 18; x += 1.8f; auto b = blade(x); h8 += m8.step(t, b.first, b.second, &R, 1, c, h, 4); }
        for (int i = 0; i < 5; i++) { t += 18; x += 9.0f; auto b = blade(x); h8 += m8.step(t, b.first, b.second, &R, 1, c, h, 4); }
        ok &= h8 == (rp == 1 ? 1 : 0); }
    // 0.19.51 the blade must leave the body before another hit: hit, then fast back-and-forth inside it with a NEW recognised swing each way - no
    // second hit; just outside the contact margin (not past exitCm) and back in - still none; clear of it for the re-arm time, back in - a hit
    { Core m9; Target R = T; int h9 = 0; uint64_t sw = 1; for (float x = 20; x <= 110; x += 7.2f) { t += 18; R.swingAt = sw; auto b = blade(x); h9 += m9.step(t, b.first, b.second, &R, 1, c, h, 4); }
      for (int rep = 0; rep < 4; rep++) { sw = t + 1; for (int i = 0; i < 8; i++) { t += 18; R.swingAt = sw; auto b = blade(rep & 1 ? 80.0f + i * 5.0f : 120.0f - i * 5.0f); h9 += m9.step(t, b.first, b.second, &R, 1, c, h, 4); } }
      const int inside2 = h9;   // must still be 1
      for (int i = 0; i < 12; i++) { t += 18; auto b = blade(100 - 38 - (float)(i % 3)); m9.step(t, b.first, b.second, &R, 1, c, h, 4); }   // 36-40 cm from its axis: out, but not clear
      for (float x = 60; x <= 110; x += 7.2f) { t += 18; R.swingAt = t; auto b = blade(x); h9 += m9.step(t, b.first, b.second, &R, 1, c, h, 4); }
      const int notClear = h9;   // still 1
      for (int i = 0; i < 10; i++) { t += 18; auto b = blade(30); m9.step(t, b.first, b.second, &R, 1, c, h, 4); }   // clear (70 cm) for 180 ms
      for (float x = 30; x <= 110; x += 7.2f) { t += 18; R.swingAt = t; auto b = blade(x); h9 += m9.step(t, b.first, b.second, &R, 1, c, h, 4); }
      ok &= inside2 == 1 && notClear == 1 && h9 == 2;
      // struck without the blade (the riposte assist): the same swing arriving after it does not hit; a swing begun after the mark does
      Core ma; Target Q = T; Q.swingAt = 500; ma.markStruck(Q.id, t, 600); int ha = 0;
      for (float x = 20; x <= 110; x += 7.2f) { t += 18; auto b = blade(x); ha += ma.step(t, b.first, b.second, &Q, 1, c, h, 4); }
      const int sameSwing = ha; for (int i = 0; i < 10; i++) { t += 18; auto b = blade(20); ma.step(t, b.first, b.second, &Q, 1, c, h, 4); }
      Q.swingAt = 700; for (float x = 20; x <= 110; x += 7.2f) { t += 18; auto b = blade(x); ha += ma.step(t, b.first, b.second, &Q, 1, c, h, 4); }
      ok &= sameSwing == 0 && ha == 1; }
    // 0.19.52 one enemy per swing: one sweep through two targets side by side hits only the first; after a new swing the other is hit
    { Core mo; Target A = T, B = T; A.id = 21; B.id = 22; B.a.y = 200; B.b.y = 200; A.swingAt = B.swingAt = 5; Target two[2] = {A, B}; int ho = 0;
      auto wide = [&](float x) { return std::make_pair(v3(x, -60, 120), v3(x, 260, 120)); };   // a blade long enough to reach both
      for (float x = 20; x <= 110; x += 7.2f) { t += 18; auto b = wide(x); ho += mo.step(t, b.first, b.second, two, 2, c, h, 4); }
      const int oneSwing = ho; two[0].swingAt = two[1].swingAt = 9;
      for (int i = 0; i < 10; i++) { t += 18; auto b = wide(20); mo.step(t, b.first, b.second, two, 2, c, h, 4); }   // out of both
      for (float x = 20; x <= 110; x += 7.2f) { t += 18; auto b = wide(x); ho += mo.step(t, b.first, b.second, two, 2, c, h, 4); }
      ok &= oneSwing == 1 && ho == 2; }
    Core m7; for (int k = 0; k < 100; k++) { t += 18; Target R = T; R.id = 1000 + k; auto b = blade(400); m7.step(t, b.first, b.second, &R, 1, c, h, 4); } ok &= m7.nt == MAXT;
    return ok;
}
} // namespace melee
