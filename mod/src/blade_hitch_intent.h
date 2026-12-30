#pragma once
#include "blade_hitch_contact.h"
#include "combat_contact_identity.h"

namespace blade_hitch {
// A hitch can hide the end of an attack as well as a hit. Re-run only
// recognition on private copies through the contact interval. A different
// gesture may never inherit this pass's eligibility, even if it also cuts.
// This routine can veto a proposed hit. It never supplies game input.
inline bool samePass(const atk::Intent& before,const combat_contact::BladePass& existing,
                     const Path& path,const melee::Cfg& rules,const atk::Cfg& cfg,
                     const melee::Hit& hit,uint64_t fromMs,uint64_t nowMs) {
    if(path.count<3 || path.count>GV_BLADE_HISTORY || !hit.stroke ||
       existing.id!=hit.stroke || !existing.recognizedPass || existing.rearmed ||
       !hit.reviewedAt || hit.reviewedAt<=fromMs || hit.reviewedAt>=nowMs ||
       nowMs-fromMs<=100 || nowMs-fromMs>225 || !(hit.recoveredTipSpeed>0) ||
       before.n<2 || before.n>atk::HN || before.charge || before.heavyReady() ||
       before.armed || !before.motionAt || !before.swingBeganAt ||
       before.turns!=existing.turns || !before.lastNow || before.tms[before.n-1]!=before.lastNow ||
       before.lastNow>fromMs || fromMs-before.lastNow>16 || rules.rearmMs<0)return false;
    const auto& first=path.poses[0];
    const auto end=path.poses[path.count-1].time;
    if(first.time<=0 || end<=first.time || end-first.time>225000000 ||
       end-first.time<=100000000)return false;
    const auto vec=[](V3 p){return atk::v3(p.x,p.y,p.z);};
    const auto matches=[&](V3 p,atk::V3 q){
        return atk::len(atk::sub(vec(p),q))<.1f;
    };
    const int n=before.n-1;
    if(!matches(first.tip,before.tp[n]) || !matches(first.hand,before.grip[n]))return false;

    auto intent=before;
    auto pass=existing;
    for(unsigned i=1;i+1<path.count;++i){
        const auto& s=path.poses[i];
        const auto previous=path.poses[i-1].time;
        if(s.time<=previous || s.time-previous>60000000 || s.time>=end ||
           !detail::finite(s.tip) || !detail::finite(s.hand))return false;
        const auto elapsed=offset(path,i,nowMs-fromMs);
        const auto tick=fromMs+elapsed;
        if(tick>hit.reviewedAt)return false;
        // The intent and the contact solver may have polled QPC on
        // opposite sides of a millisecond boundary in the same tick.
        const auto sample=before.lastNow+elapsed;
        if(sample<=intent.lastNow || sample-intent.lastNow>60)return false;
        const atk::V3 hands[2]={{},vec(s.hand)};
        // Only the light stroke is under review. No trigger, controller
        // actions, support-hand transitions or thrust can start here.
        const auto ev=intent.step(sample,vec(s.tip),hands,false,0.f,cfg,true,false,true);
        pass.sample(sample,intent.motionAt,intent.swingBeganAt,(ev&atk::E_SWING)!=0,
                    intent.armed,intent.lastSpeed<cfg.rearmSpeed,intent.turns,
                    uint64_t(rules.rearmMs));
        if(ev || pass.id!=existing.id || pass.rearmed || !pass.recognizedPass ||
           pass.turns!=existing.turns)return false;
        if(tick==hit.reviewedAt)return true;
    }
    return false;
}
}
