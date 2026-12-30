#pragma once
#include "blade_hitch.h"

namespace blade_hitch {
inline bool eligible(const melee::Target& t){
    return t.id>=0 && t.reeval && t.reevalPass && t.review && !t.awaitMotion &&
        t.stroke && t.swingAt && t.swingClockNow>=t.swingAt && t.owner<0 &&
        !t.shieldPending && !t.shield.item && !t.sampleShield && t.r>0.f && t.r<=32.f;
}
inline uint64_t offset(const Path& p,unsigned i,uint64_t span){
    const int64_t ticks=p.poses[p.count-1].time-p.poses[0].time;
    return uint64_t((int64_t(span)*(p.poses[i].time-p.poses[0].time)+ticks/2)/ticks);
}
inline bool exactCut(const melee::Edge& e,const melee::Target& t,float skip){
    const V3 axis=sub(e.tip,e.guard);
    const float n=len(axis);
    if(!(n>skip && skip>=0.f))return false;
    const V3 from=add(e.guard,mul(axis,skip/n));
    float u,v;
    return melee::segSeg(from,e.tip,t.a,t.b,u,v)<=t.r*t.r;
}
// Only attempt this when the game has lost a tick and the ordinary path found
// no contact. The caller passes a private copy of the pre-hitch ledger. Keep
// the real clock and normal Core gates, and require an interior tracked blade
// sample in the body. Neither the two distant endpoints nor a delayed trigger
// may be used as proof. Only the normal delivery routine can award damage.
inline bool recover(melee::Core& core,const Path& path,uint64_t fromMs,uint64_t nowMs,
                    const melee::Target& prior,const melee::Target& current,
                    const melee::Cfg& rules,V3 fromBody,V3 toBody,melee::Hit& out) {
    if(path.count<3 || path.count>GV_BLADE_HISTORY || !rules.rigidArc || rules.sweepMs<=0 ||
       !(rules.minSpeed>0 && rules.minTravelCm>0 && rules.maxGapMs>0) ||
       nowMs<=fromMs || nowMs-fromMs<=100 || nowMs-fromMs>225 ||
       !eligible(prior) || !eligible(current) || prior.id!=current.id ||
       prior.stroke!=current.stroke || prior.swingAt!=current.swingAt ||
       current.swingClockNow-current.swingAt>=400 || current.swingClockNow<=prior.swingClockNow || current.swingClockNow-prior.swingClockNow>250 ||
       prior.r!=current.r || core.hn<=0 || core.hms[core.hn-1]!=fromMs ||
       core.edges[core.hn-1].source!=melee::Edge::Fitted || core.edges[core.hn-1].limited ||
       !detail::finite(fromBody) || !detail::finite(toBody))return false;
    const uint64_t span=nowMs-fromMs;
    const auto& first=path.poses[0];
    const auto& last=path.poses[path.count-1];
    const auto& startEdge=core.edges[core.hn-1];
    if(first.time<=0 || last.time<=first.time || last.time-first.time>225000000LL ||
       last.time-first.time<=100000000LL || startEdge.poseNs!=first.time ||
       !(len(sub(startEdge.guard,first.edge.guard))<.05f && len(sub(startEdge.tip,first.edge.tip))<.05f))return false;
    const V3 travel=sub(toBody,fromBody),da=sub(current.a,prior.a),db=sub(current.b,prior.b);
    if(!(len(travel)<=55.f && len(da)<=50.f && len(db)<=50.f && len(sub(da,db))<=5.f))return false;
    if(!core.hbOk[core.hn-1] || !(len(sub(core.hb[core.hn-1],fromBody))<.1f))return false;
    bool observed=false;
    const V3 middle=mul(add(prior.a,prior.b),.5f);
    for(int k=0;k<core.nt;++k){
        if(core.tid[k]==prior.id){
            if(core.tms[k]!=fromMs || !(len(sub(core.tpos[k],middle))<.1f))return false;
            observed=true;
        }
        if(core.refusedOwner[k]==prior.id && core.refusedPass[k]==prior.stroke)return false;
        if(core.hitOwner[k]==prior.id && core.ownerStroke[k]==prior.stroke)return false;
        if(core.tid[k]==prior.id && (core.pendingMotion[k].at || core.passHit[k] || core.needExit[k] ||
           core.stoppedAt[k] || core.swingAfter[k]>=prior.swingAt || core.inside[k]))return false;
    }
    if(!observed)return false;
    for(unsigned i=0;i<path.count;++i){
        const auto& p=path.poses[i];
        if(p.edge.source!=melee::Edge::Fitted || p.edge.limited || p.edge.poseNs!=p.time ||
           !detail::finite(p.edge.guard) || !detail::finite(p.edge.tip) ||
           !detail::finite(p.hand) || !detail::finite(p.tip) || !detail::finite(p.station) ||
           (i && (p.time<=path.poses[i-1].time || p.time-path.poses[i-1].time>60000000LL)))return false;
    }
    melee::Cfg cfg=rules;
    cfg.measuredPass=prior.stroke;cfg.cutFrom=cfg.cutPass=0;
    melee::Target t=prior;
    // Never touch live parry, soft-onset or assistance tables from a replay.
    t.review=nullptr;t.lean={};t.sampleFrom=0;t.directApproach=false;
    auto poseTarget=[&](unsigned i) {
        const float k=float(path.poses[i].time-first.time)/float(last.time-first.time);
        t.a=add(prior.a,mul(da,k));t.b=add(prior.b,mul(db,k));
        t.swingClockNow=prior.swingClockNow+offset(path,i,current.swingClockNow-prior.swingClockNow);
        return add(fromBody,mul(travel,k));
    };
    if(exactCut(first.edge,prior,rules.bladeSkipCm))return false;
    for(unsigned i=1;i+1<path.count;++i){
        const auto& p=path.poses[i];
        const auto& prev=path.poses[i-1];
        const auto& e=p.edge;
        const auto tick=fromMs+offset(path,i,span);
        if(tick<=core.hms[core.hn-1] || tick-core.hms[core.hn-1]>60 || tick>=nowMs)return false;
        const auto body=poseTarget(i);
        melee::Hit hit{};
        // Match the live solver. Velocity is measured from the sheath rail
        // datum while actual contact is tested on the fitted steel.
        const auto axis=sub(e.tip,e.guard);
        const float length=len(axis);
        if(!(length>e.rail+cfg.bladeSkipCm && std::isfinite(e.rail)))return false;
        const auto datum=add(e.guard,mul(axis,e.rail/length));
        if(!core.step(tick,datum,e.tip,&t,1,cfg,&hit,1,{},&body,0,&e))continue;
        const float dt=1.e7f/float(p.time-prev.time);
        const float speed=len(sub(p.tip,prev.tip))*dt;
        if(!(hit.stroke==prior.stroke && hit.target==prior.id && !hit.shieldSlot && !hit.repeatedPose &&
             !hit.leanContact && hit.speed>=cfg.minSpeed && hit.travel>=cfg.minTravelCm &&
             hit.stationSpeed>0.f && std::isfinite(hit.stationSpeed) &&
             speed>0.f && std::isfinite(speed) && speed<55.f && localMotion(first,prev,p,cfg) &&
             fmaxf(speed,p.stationSpeed)>=cfg.minSpeed &&
             fmaxf(p.stationTravel,len(sub(p.tip,first.tip)))>=cfg.minTravelCm*.65f))return false;
        const V3 drive=sub(p.station,first.station);
        float distance=0;
        for(unsigned j=1;j<=i;++j)distance+=len(sub(path.poses[j].station,path.poses[j-1].station));
        if(!(distance>1.f && len(drive)>.72f*distance &&
             dot(drive,sub(p.station,prev.station))>0.f))return false;
        // A normal contact can occur within the tolerance shell one sample
        // before steel is actually inside. Require independent confirmation.
        bool inside=exactCut(e,t,cfg.bladeSkipCm);
        // Follow elapsed tracked time, not a fixed number of samples. At
        // 144 Hz even a deliberate cut can require several samples to move
        // the existing contact margin into the measured capsule.
        for(unsigned j=i+1;!inside && j+1<path.count;++j){
            const auto& next=path.poses[j];
            const auto& before=path.poses[j-1];
            if((j>i+1 && next.time-p.time>40000000LL) ||
               !(dot(drive,sub(next.station,before.station))>0.f &&
                 next.stationSpeed>cfg.minSpeed*.35f))break;
            poseTarget(j);
            inside=exactCut(next.edge,t,cfg.bladeSkipCm);
        }
        if(!inside)return false;
        hit.reviewedAt=tick;hit.recoveredTipSpeed=speed;
        out=hit;
        return true;
    }
    return false;
}

// Transfer only the decision for the one verified body. Game and host have
// advanced. Leave current-frame poses, unrelated cooldowns, shield sweeps,
// pass refusals and pending reviews exactly where the live step put them.
inline bool claim(melee::Core& live,const melee::Core& seen,const melee::Hit& hit,
                  uint64_t now,uint64_t swingClockNow) {
    if(hit.target<0 || !hit.stroke || !hit.reviewedAt || hit.reviewedAt>=now ||
       !(hit.recoveredTipSpeed>0.f) || hit.shieldSlot || !swingClockNow ||
       seen.lastHitId!=hit.target || seen.lastHit!=hit.reviewedAt ||
       !seen.lastHitSwing || seen.lastHitSwing>swingClockNow || live.lastHit>=seen.lastHit ||
       live.hn<1 || live.hms[live.hn-1]!=now)return false;
    int slot=-1;bool original=false;
    for(int i=0;i<seen.nt;++i)if(seen.tid[i]==hit.target &&
       seen.hitOwner[i]==hit.target && seen.ownerAt[i]==hit.reviewedAt &&
       seen.ownerStroke[i]==hit.stroke && seen.passHit[i] && seen.needExit[i])original=true;
    for(int i=0;i<live.nt;++i){
        if(live.refusedOwner[i]==hit.target && live.refusedPass[i]==hit.stroke)return false;
        if(live.hitOwner[i]==hit.target && live.ownerStroke[i]==hit.stroke)return false;
        if(live.tid[i]==hit.target)slot=i;
    }
    if(!original || slot<0 || live.tms[slot]!=now || live.passHit[slot] ||
       live.needExit[slot] || live.pendingMotion[slot].at || live.stoppedAt[slot] ||
       live.retryAt[slot]>now || live.thAt[slot]>=hit.reviewedAt)return false;
    live.hitOwner[slot]=hit.target;
    live.ownerStroke[slot]=hit.stroke;live.ownerAt[slot]=now;
    live.lastHit=now;live.lastHitId=hit.target;live.lastHitSwing=seen.lastHitSwing;
    live.passHit[slot]=true;live.stamp(slot,now,swingClockNow);live.thBy[slot]=-1;
    live.needExit[slot]=true;live.exitSince[slot]=0;++live.hits;
    return true;
}
}
