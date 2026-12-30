#pragma once
#include "attack.h"
#include "combat_contact_identity.h"
#include "guard_focus.h"

// Negative evidence for outgoing adult light damage only. The ordinary
// block/parry solver still has to earn its own result against live steel.
namespace defensive_raise {
using Tick=uint64_t;
struct Lift {
    float gripUp=0,tipUp=0,handAcross=0,tipAcross=0;
    Tick from=0;
    bool raised=false;
    atk::V3 direction{};
    bool translated=false;
};
inline Lift measure(const atk::Intent& hand,Tick now,Tick pass) {
    const int end=hand.n-1;
    Lift v{};
    if(!pass || end<1 || end>=atk::HN || now<hand.lastNow || now-hand.lastNow>50 ||
       hand.tms[end]!=hand.lastNow || pass>=hand.lastNow || hand.charge==2 ||
       hand.lastNow<hand.heavyUntil)return v;
    const Tick start=hand.motionAt>pass ? hand.motionAt : pass;
    int i=end;
    // Observe only the current lift. Do not borrow a raise from the far
    // side of a stopped hand, a tracking gap or a downward counter.
    while(i>0 && hand.tms[i-1]>=start && hand.tms[i-1]<hand.tms[i] &&
          hand.tms[i]-hand.tms[i-1]<=65 && hand.lastNow-hand.tms[i-1]<=120) {
        const auto grip=atk::sub(hand.grip[i],hand.grip[i-1]);
        const auto tip=atk::sub(hand.tp[i],hand.tp[i-1]);
        if(!(grip.z>=-1.5f && tip.z>=-2.f))break;
        --i;
    }
    if(i==end)return v;
    v.from=start; // The lift can outlast the sample window.
    const auto h=atk::sub(hand.grip[end],hand.grip[i]);
    const auto t=atk::sub(hand.tp[end],hand.tp[i]);
    v.direction=t;
    v.translated=atk::dot(h,t)>.25f*atk::len(h)*atk::len(t);
    v.gripUp=h.z;v.tipUp=t.z;
    v.handAcross=sqrtf(h.x*h.x+h.y*h.y);
    v.tipAcross=sqrtf(t.x*t.x+t.y*t.y);
    // Head-relative measurements in cm. A lifted hand with the blade
    // rising across the torso, or a wrist rotation that raises the point
    // into guard. Advancing thrusts and lateral cuts stay independent.
    const auto& g=hand.grip[end];
    const auto& tip=hand.tp[end];
    if(!(g.z>=-62.f && tip.z>=-46.f && tip.z>=g.z-12.f &&
         v.handAcross<80.f && v.tipAcross<160.f && v.tipUp<150.f && v.gripUp<90.f))return v;
    const float dt=float(hand.lastNow-hand.tms[i]);
    // At high update rates, twelve samples can cover less than half
    // a lift. Only scale when we filled the ring and have a continuous
    // earlier onset. A new pass, hitch, stop or reversal gets no credit.
    const bool full=i==0 && hand.n==atk::HN && start<hand.tms[0] &&
                    hand.motionAt && hand.motionAt<=hand.tms[0];
    const float window=full ? fminf(1.f,fmaxf(.50f,dt/90.f)) : 1.f;
    const bool lifted=v.gripUp>=4.f*window && v.gripUp>=.7f*v.handAcross &&
        v.tipUp>=9.f*window && v.tipUp>=.56f*v.tipAcross && v.gripUp>=.045f*dt;
    const bool rotated=v.gripUp>=-1.f && v.handAcross<=10.f*window && v.tipUp>=18.f*window &&
        v.tipUp>=.9f*v.tipAcross && tip.z>=g.z+12.f;
    v.raised=(lifted || rotated) && v.tipUp>=.10f*dt;
    return v;
}
// A charging enemy can bring his chest onto the inside of an upright
// sword before the blades cross. A short diagonal lift moves hand and
// point together. Check that measured segment, not the body-relative
// 120 ms closing distance or an old whoosh from the tip history.
inline bool startingGuard(const Lift& lift,const atk::Intent& hand,
                          const combat_contact::BladePass& pass,
                          float radius,float closing,float minTravel) {
    if(pass.rearmed || pass.recognizedPass || !hand.motionAt || !lift.from ||
       hand.lastNow<=lift.from || hand.lastNow-lift.from>75 ||
       !(radius>=0.f && radius<=38.f && closing>0.f && std::isfinite(closing)))return false;
    if(!lift.translated || hand.charge || hand.n<2 || hand.n>atk::HN)return false;
    const float dt=float(hand.lastNow-lift.from);
    // The tracked controller axis differs from the actual blade. Check
    // the guard posture in world space at the contact, not in this sample.
    // The point sweeping past the hand is an independent cutting arc.
    if(!(lift.gripUp>=.05f*dt && lift.tipUp>=.04f*dt &&
         lift.gripUp>=.30f*lift.handAcross && lift.tipUp>=.25f*lift.tipAcross))return false;
    const float grip=sqrtf(lift.gripUp*lift.gripUp+lift.handAcross*lift.handAcross);
    const float tip=sqrtf(lift.tipUp*lift.tipUp+lift.tipAcross*lift.tipAcross);
    const float travel=fmaxf(grip,tip);
    return travel<minTravel && travel<16.f && tip<=1.2f*grip && grip<=1.5f*tip &&
           travel*10.f<=.6f*closing*dt;
}
// The wrist can pivot a point down while the grip rises or carry the
// blade into a low guard. Neither an upright blade nor a positive tip
// velocity is required here. This only selects a bounded evidence check.
// Cuts led by the point, preemptive cuts and paid actions stay immediate.
inline bool carried(const Lift& v,const atk::Intent& hand,Tick now,Tick pass,
                    Tick touch,Tick began,Tick recognized,float upright,float gap) {
    if(!v.from || !pass || !hand.motionAt || hand.charge || hand.lastNow<hand.heavyUntil ||
       hand.lastNow>now || now-hand.lastNow>50 || !began || began>touch ||
       (recognized && (recognized>touch || recognized<began ||
                       touch-recognized>combat_contact::LateIntercept::waitMs)) ||
       !(gap>=0.f && gap<=70.f && fabsf(upright)>=.35f && fabsf(upright)<=1.001f))
        return false;
    if(!(v.translated && v.gripUp>=2.f && v.gripUp>=.20f*v.handAcross &&
         v.tipUp>=-.65f*v.gripUp && v.handAcross<80.f && v.gripUp<90.f))return false;
    const float h=v.gripUp*v.gripUp+v.handAcross*v.handAcross;
    const float t=v.tipUp*v.tipUp+v.tipAcross*v.tipAcross;
    return h>=16.f && t<=1.44f*h;
}

// A quick diagonal lift can enter a body before meeting its weapon. Test
// the grip as well as the point. This evidence can only ask for a later
// crossing/receipt, never discard a cut, block or change a parry grade.
inline bool rising(const Lift& v,const atk::Intent& hand,Tick pass,Tick touch,
                   Tick began,Tick recognized,float upright,float gap) {
    if(!v.from || !v.translated || !pass || !hand.motionAt || hand.charge ||
       !began || began>touch || !recognized || recognized<began || recognized>touch ||
       touch-recognized>combat_contact::LateIntercept::waitMs ||
       !(upright>=.20f && upright<=1.001f && gap>=0.f && gap<=66.f))return false;
    return v.gripUp>=2.f && v.gripUp>=.20f*v.handAcross && v.tipUp>=4.f &&
           v.tipUp>=.25f*v.tipAcross && v.handAcross<80.f && v.tipAcross<160.f &&
           v.gripUp<90.f && v.tipUp<150.f;
}

// The recognizer measures an onset. Impact speed measured later can be
// much higher on the very same lift. Never infer an incoming defense just
// from these speeds. Only allow a weakly recognized onset to ask for proof.
inline bool softOnset(const atk::Intent& hand,Tick published,float minimum) {
    return hand.swingBeganAt && hand.swingBeganAt==published && !hand.charge &&
           hand.recognizedSpeed>0.f && minimum>0.f &&
           hand.recognizedSpeed<=fminf(3.f,minimum*1.3f);
}
inline bool blueApproach(const Lift& v,const atk::Intent& hand,Tick touch,Tick moving,
                         Tick recognized,float gap,float closing,float steel) {
    if(!v.from || !hand.motionAt || !v.translated || !moving || moving>touch ||
       recognized<moving || recognized>touch || touch-recognized>combat_contact::LateIntercept::waitMs ||
       !(gap>=0.f && closing>0.f && steel>0.f))return false;
    // Against a charging enemy, an ascending diagonal may point down.
    // Use measured closing distance instead of a fixed upright or gap
    // cutoff. Hard cuts, level sweeps and thrusts have a separate path.
    const float reach=steel+fminf(closing,10.f)*float(combat_contact::LateIntercept::liftWaitMs)*.1f;
    return gap<=reach && v.gripUp>=2.f && v.gripUp>=.20f*v.handAcross &&
           v.tipUp>=4.f && v.tipUp>=.25f*v.tipAcross &&
           v.handAcross<80.f && v.tipAcross<160.f && v.gripUp<90.f && v.tipUp<150.f;
}
// Contact during an uninterrupted upright guard is sometimes recognized
// as a swing on the tick immediately before/after the guard fails. Admit
// no new pass here. A committed cut recognized before impact remains a
// trade. A fast movement first recognized after impact needs nearby steel.
inline bool guardExit(const combat_contact::ContactReceipts::Entry& e,Tick began,
                      Tick recognized,Tick touched,bool soft,float gap,float steel){
    if(!e.guardDraw || !e.hurt || e.blue || !e.windup || began<e.windup ||
       began>=e.at || e.at-began>220 || recognized<began || recognized>touched ||
       touched<e.at || touched-e.at>combat_contact::LateIntercept::liftWaitMs)return false;
    if(recognized<e.at)return soft && e.at-recognized<=32;
    return recognized-e.at<=32 && (soft || (steel>0.f && gap>=0 && gap<=2.f*steel));
}
inline bool interruptedBlue(const combat_contact::ContactReceipts::Entry& e,
                            Tick began,Tick recognized,float gap,float steel,float tracked,float closing) {
    // The native callback can clear phase before the body contact. The
    // pass may have started just as the runner entered committed windup.
    // Only a confirmed injury on *that* pass can disqualify this trade.
    const Tick interval=combat_contact::LateIntercept::waitMs;
    return e.blue && e.hurt && e.windup && began && recognized>=began &&
           recognized>=e.windup && (began>=e.windup || e.windup-began<=interval) &&
           recognized<e.at && e.at-recognized<=interval && e.at-began<=300 &&
           tracked>0.f && tracked<=6.f && closing>0.f && closing<=7.f &&
           steel>0.f && gap>=0.f && gap<=steel+tracked*float(interval)*.1f;
}

// A cost paid to a real incoming melee hit can terminate its attack
// state before the VR solver processes that frame. The original movement
// may still have contained the blade. Do not turn that into a free hit.
// Explicit recognition before impact, a new cut, and a strong independent
// trade are not an interrupted lift. Keep tracking and game clocks apart.
inline bool interrupted(const combat_contact::ContactReceipts::Entry& e,
                        Tick began,Tick recognized,float fromGuardCm,float tracked,float closing) {
    if(!e.hurt || !e.windup || !e.at || began<e.windup || began>=e.at ||
       (recognized && recognized<e.at) || !(fromGuardCm>=0.f && tracked>=0.f && closing>0.f))
        return false;
    const bool heel=!recognized && fromGuardCm<=23.f && closing<=.8f*tracked;
    return heel || (tracked<=6.f && closing<=7.f && e.at-began<=150);
}
inline bool redirected(const atk::Intent& hand,const atk::Cfg& cfg,Tick touch,atk::V3 rise) {
    const int n=hand.n;
    if(n<2 || n>atk::HN || hand.tms[n-1]!=hand.lastNow ||
       !hand.motionAt || hand.motionAt>touch || hand.lastNow<=touch ||
       hand.lastNow-touch>120 || hand.swingBeganAt>touch || !hand.swingBeganAt)return false;
    const auto tail=atk::sub(hand.tp[n-1],hand.tp[n-2]);
    float path=0;
    for(int i=n-2;i>=0 && hand.tms[i]>=touch;--i) {
        const auto dt=hand.tms[i+1]-hand.tms[i];
        const auto part=atk::sub(hand.tp[i+1],hand.tp[i]);
        if(!dt || dt>60 || !(atk::dot(tail,part)>0.f && atk::len(part)*10.f>=cfg.rearmSpeed*dt))break;
        path+=atk::len(part);
        const auto v=atk::sub(hand.tp[n-1],hand.tp[i]);
        const float length=atk::len(v);
        if(length>=cfg.minTravelCm && length>=.86f*path &&
           length*10.f>=cfg.minSpeed*float(hand.lastNow-hand.tms[i]) &&
           atk::len(tail)*10.f>=cfg.minSpeed*float(hand.lastNow-hand.tms[n-2]) &&
           (v.z<-.6f*length || atk::dot(v,rise)<-.5f*length*atk::len(rise)))return true;
    }
    return false;
}
// A query is addressed to the hero by the native outcome callback. A
// current hero target can confirm a query received after the lift began.
// Reused actors, completed attacks and engagements with an ally are out.
inline bool threat(const combat_contact::EnemyAttack& a,const void* actor,Tick key,
                   const combat_contact::AttackOwner& live,guard_focus::Read focus,
                   Tick registered,Tick touched,Tick started,Tick moving) {
    if(!actor || !key || !registered || !started || !moving || started<registered ||
       moving<started || moving>touched || touched-started>=3000 ||
       guard_focus::offTarget(focus))return false;
    const bool matched=a.actor==actor && a.attack==key && a.first && a.first>=registered &&
        a.owner.component && a.owner.accepts(live) && !a.nextWindup;
    if(matched && (a.nativeParry || a.nativePerfect || a.nativeBlock || a.learned))return false;
    if(!matched || a.last>touched || !a.activeAt(touched)){
        // The target alone is insufficient if the attack changed, was
        // resolved, or no query against the player has identified it.
        return false;
    }
    return (a.first<=moving || (a.windup && a.windup<=moving) ||
           (focus==guard_focus::Read::Hero && started<=moving));
}
}
