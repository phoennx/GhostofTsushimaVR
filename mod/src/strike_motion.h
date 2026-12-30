#pragma once
#include "attack.h"
#include "sword_rhythm.h"

// The general gesture recognizer also feeds sound, charge and defence. Its
// 150 ms history can include the previous cut, or reopen while coming to a
// stop. Automatic movement needs independent proof in controller space.
namespace strike_motion {
using Tick=std::uint64_t;
struct Evidence {
    float tipCm=0,gripCm=0,speed=0,endSpeed=0,straight=0;
    Tick elapsed=0;
    bool current=false;
    bool contact(const atk::Cfg& cfg)const{
        // A blade that is already in contact need not wait for recognition.
        // The measured edge still has to meet the full gameplay limits.
        const float minimum=fminf(11.f,fmaxf(7.f,cfg.minTravelCm*.65f));
        return current && tipCm>=minimum && speed>=fmaxf(1.55f,cfg.minSpeed*.8f)
            && straight>=.5f && (gripCm>=2.f || tipCm>=minimum+4.f);
    }
    bool assist(const atk::Cfg& cfg)const{
        return contact(cfg) && tipCm>=fminf(18.f,fmaxf(12.f,cfg.minTravelCm*.86f))
            && speed>=fmaxf(2.f,cfg.minSpeed) && endSpeed>=fmaxf(1.35f,cfg.rearmSpeed)
            && straight>=.65f && (gripCm>=4.f || tipCm>=21.f);
    }
};
inline Evidence measure(const atk::Intent& m,Tick now,Tick pass,const atk::Cfg* contactCfg=nullptr){
    Evidence e;
    const int end=m.n-1;
    if(!pass || end<1 || end>=atk::HN || (!m.motionAt && !contactCfg) || now<m.lastNow || now-m.lastNow>50 ||
       m.tms[end]!=m.lastNow || m.lastNow<=pass || m.lastNow<=m.motionAt)return e;
    const Tick start=!contactCfg && m.motionAt>pass?m.motionAt:pass;
    Tick fresh=m.lastNow;
    int i=end;
    float path=0;
    // Contiguous samples since the latest change of direction. Bound by
    // real time rather than eyes, frames or headset refresh.
    for(;i>0 && m.tms[i-1]>=start && m.lastNow-m.tms[i-1]<=100;--i) {
        if(m.tms[i-1]>=m.tms[i] || m.tms[i]-m.tms[i-1]>60)break;
        const auto v=atk::sub(m.tp[i],m.tp[i-1]);
        // A short return after a large arc cannot borrow the arc's speed.
        if(i<end && atk::dot(v,atk::sub(m.tp[end],m.tp[i]))<0.f)break;
        const float d=atk::len(v);
        if(contactCfg) {
            // A fresh advancing sample may span repeated poses at unequal
            // game and tracking rates. Never count a held endpoint, any
            // change of grip under a stationary tip, or an older slow arc.
            const auto span=m.tms[i]-m.tms[i-1];
            if(d==0.f){
                if(i==end || fresh-m.tms[i-1]>16 ||
                   atk::len(atk::sub(m.grip[i],m.grip[i-1]))!=0.f)break;
            } else {
                if(d*10.f < (i==end ? .25f : contactCfg->rearmSpeed)*float(span))break;
                fresh=m.tms[i-1];
            }
        }
        path+=d;
    }
    if(i==end || !(path>0.f))return e;
    const auto v=atk::sub(m.tp[end],m.tp[i]);
    const auto tail=atk::sub(m.tp[end],m.tp[end-1]);
    e.elapsed=m.lastNow-m.tms[i];
    e.tipCm=atk::len(v);e.gripCm=atk::len(atk::sub(m.grip[end],m.grip[i]));
    e.speed=e.tipCm*10.f/float(e.elapsed);
    e.endSpeed=atk::len(tail)*10.f/float(m.lastNow-m.tms[end-1]);
    e.straight=e.tipCm/path;
    e.current=atk::dot(v,tail)>0.f && std::isfinite(e.tipCm) && std::isfinite(e.gripCm)
        && std::isfinite(e.endSpeed) && e.endSpeed>(contactCfg ? .25f : .65f);
    return e;
}
// This measurement can only re-evaluate existing physical contact. It
// never publishes a swing or authorizes an input, step, counter or charge.
inline Tick cutStart(const atk::Intent& m,Tick now,Tick pass,const Evidence& e,
                     const atk::Cfg& cfg) {
    if(!pass || !m.motionAt || m.motionAt!=pass || !e.contact(cfg) ||
       !e.elapsed || m.lastNow<e.elapsed || m.lastNow-e.elapsed<pass ||
       now<m.lastNow || now-m.lastNow>20 || m.revCm>0.f ||
       !(e.tipCm>=cfg.minTravelCm && e.speed>=cfg.minSpeed &&
         e.endSpeed>=cfg.minSpeed && e.straight>=.8f))return 0;
    return m.lastNow-e.elapsed;
}
// A stop at the point of impact clears Intent::motionAt. The blade can
// still be travelling into the body in that exact sample. Recover only a
// continuous, recognized approach on this physical pass. Never use the
// tail of a prior swing to start movement, a telegraph or a new pass.
inline bool impactFinish(const atk::Intent& m,Tick now,Tick pass,const atk::Cfg& cfg) {
    const int end=m.n-1;
    if(!pass || !m.swings || m.armed || !m.haveDir || m.swingBeganAt!=pass ||
       end<2 || end>=atk::HN || now<m.lastNow || now-m.lastNow>50 ||
       m.tms[end]!=m.lastNow || !(m.lastSpeed>=cfg.minSpeed))return false;
    const auto tail=atk::sub(m.tp[end],m.tp[end-1]);
    const float last=atk::len(tail);
    if(!(last>0.f && atk::dot(tail,m.sdir)>.35f*last))return false;
    float path=0.f;
    bool slowed=false;
    for(int k=end;k>0;--k) {
        const Tick from=m.tms[k-1],to=m.tms[k];
        if(from<pass || to<=from || to-from>60 || m.lastNow-from>100)return false;
        const auto v=atk::sub(m.tp[k],m.tp[k-1]);
        const float d=atk::len(v);
        // One slowing interval is allowed. A hold, tiny backtrack or
        // tracking discontinuity ends the evidence immediately.
        if(!(d>0 && atk::dot(v,tail)>0 && atk::dot(v,m.sdir)>0))return false;
        const float speed=d*10.f/float(to-from);
        if(!(speed>=.25f))return false;
        if(speed<cfg.rearmSpeed){
            if(slowed)return false;
            slowed=true;
        }
        path+=d;
        const auto net=atk::sub(m.tp[end],m.tp[k-1]);
        const float travel=atk::len(net);
        if(k==end || travel<cfg.minTravelCm)continue;
        const float grip=atk::len(atk::sub(m.grip[end],m.grip[k-1]));
        if(std::isfinite(grip) && std::isfinite(travel) &&
           travel*10.f>=cfg.minSpeed*float(m.lastNow-from) &&
           travel>=.8f*path && (grip>=2.f || travel>=cfg.minTravelCm+4.f))return true;
    }
    return false;
}
// Closing speed includes the target, and a pass id survives at rest.
// Only the current controller arc may authorize an outgoing contact.
inline bool drivenContact(const atk::Intent& m,Tick now,Tick pass,const Evidence& e,
                          const atk::Cfg& cfg,bool recognized,float fast) {
    if(recognized && impactFinish(m,now,pass,cfg))return true;
    if(!e.current || (!recognized && e.straight<.8f))return false;
    // A fixed 12-sample ring can span just 46 ms at high rates. Preserve
    // continuous progress when the onset of a cut has already aged out.
    const bool full=m.n==atk::HN && m.lastNow-m.tms[0]==e.elapsed && e.elapsed>=40 &&
        float(e.elapsed)*cfg.minSpeed<cfg.minTravelCm*10.f && m.revCm==0.f &&
        e.speed>=fmaxf(1.55f,.8f*cfg.minSpeed) && e.endSpeed>=cfg.rearmSpeed &&
        e.straight>=.9f;
    if(full)return true;
    if(!e.contact(cfg))return false;
    return recognized || m.lastNow-pass<=150 ||
        e.tipCm>=cfg.minTravelCm ||
        (fast>0.f && e.speed>=fast && e.endSpeed>=cfg.minSpeed);
}
// Keep short controller-space evidence separate from swing detection.
// XrTime counts distinct predicted poses. Its deltas need not match the
// game tick. Repeated views cannot add travel or fabricate a pause.
// No new strike or counter is ever generated from this history.
struct CutTrace {
    struct Point { atk::V3 tip,grip; Tick at; std::int64_t ns; };
    static constexpr int size=40;
    Point samples[size]{};
    int count=0,next=0;
    Tick tick=0;
    bool fresh=false;
    const Point& back(int i)const {return samples[(next+size-1-i)%size];}
    void push(const atk::Intent& m, Tick now, std::int64_t ns,atk::V3 tip,atk::V3 grip) {
        fresh=false;
        if(!m.n || m.lastNow!=tick || now<=tick || now-tick>60)count=0;
        tick=now;
        if(ns<=0 || !std::isfinite(tip.x+tip.y+tip.z+grip.x+grip.y+grip.z)){
            count=0;return;
        }
        if(count){
            const auto& last=back(0);
            if(ns==last.ns){
                if(now-last.at>20 || atk::len(atk::sub(tip,last.tip))>.001f ||
                   atk::len(atk::sub(grip,last.grip))>.001f) count=0;
                return;
            }
            if(ns<last.ns || ns-last.ns>60000000 || now-last.at>60)count=0;
        }
        samples[next]={tip,grip,now,ns};next=(next+1)%size;
        if(count<size)++count;
        fresh=true;
    }
    bool finishes(const atk::Intent& m, Tick now, Tick pass,const atk::Cfg& cfg,
                  bool recognized,float stationSpeed)const {
        if(!fresh || !pass || m.n<2 || m.n>atk::HN || count<2 || now<tick || now-tick>20 ||
           tick!=m.lastNow || !(stationSpeed>0.f) || !std::isfinite(stationSpeed) ||
           m.revCm>0.f)return false;
        const auto& end=back(0);
        const auto tail=atk::sub(end.tip,back(1).tip);
        const float last=atk::len(tail);
        if(!(last>0.f) || (recognized && (!m.haveDir || m.armed)))return false;
        const float forward=recognized ? atk::dot(tail,m.sdir) : last;
        if(!(forward>0.f))return false;
        // A wrist arc can turn away from its initial tangent. Require full
        // speed over the recent chord and progression along the original cut
        // when its terminal direction alone no longer proves the strike.
        const bool bending=forward<=.35f*last;
        // With sparse updates the last measured interval can straddle a hard
        // stop. Recover only a moving, recognized blade at full station
        // speed. Earlier steps must each meet the normal strike speed.
        const auto interval=end.ns-back(1).ns;
        const bool braking=recognized && last>=.5f && stationSpeed>=cfg.minSpeed &&
            last*1.e7f<.25f*float(interval);
        float path=0.f;
        for(int k=1;k<count;++k){
            const auto &a=back(k), &b=back(k-1);
            if(a.at<pass || end.ns-a.ns>150000000 || end.at-a.at>170)break;
            const auto delta=atk::sub(b.tip,a.tip);
            const float d=atk::len(delta);
            if(!(atk::dot(tail,delta)>.45f*last*d &&
               ((k==1 && braking) || d*1.e7f>=(braking ? cfg.minSpeed : .25f)*float(b.ns-a.ns))))break;
            path+=d;
            if(path<cfg.minTravelCm)continue;
            const auto chord=atk::sub(end.tip,a.tip);
            const float net=atk::len(chord);
            if(bending && !(atk::dot(chord,m.sdir)>.35f*net))continue;
            if(net<cfg.minTravelCm || net<.90f*path || !std::isfinite(net))continue;
            // Speeds in m/s use centimetres and XrTime nanoseconds. The core
            // already required the full configured closing speed and travel.
            if(net*1.e7f>=cfg.minSpeed*float(end.ns-a.ns))return true;
            if(!bending && !braking && (recognized || last*1.e7f>=cfg.minSpeed*float(interval)) &&
               net*1.e7f>=(.8f*cfg.minSpeed)*float(end.ns-a.ns) && stationSpeed>=.25f)return true;
        }
        return false;
    }
};
// Swing recognition is muted after a draw or snap. Adult light contacts
// still run then. Keep only local tracking for the overlapping arc, never a
// gesture, charge, lunge, assist or new pass. The core must independently
// confirm motion at the actual contact point on the blade.
struct ContactSamples {
    CutTrace trace{};
    RepeatedArc arcs{};
    SwordRhythm rhythm{};
    atk::Intent arc{};
    Tick muted=0,steady=0;
    void sample(const atk::Intent& m,Tick now,atk::V3 tip,atk::V3 grip,bool observe,bool assist,std::int64_t ns) {
        trace.push(m,now,ns,tip,grip);
        arcs.push(now,ns,tip,grip);
        steady=assist ? now : 0;
        if(!m.n || arc.lastNow!=m.lastNow || now<=arc.lastNow || now-arc.lastNow>60)
            arc.n=0;
        if(!observe){
            muted=now;
            // A real local swing can straddle the first snap tick.
            if(!arc.n && m.n>0 && m.n<=atk::HN && now>m.lastNow && now-m.lastNow<=60){
                for(int i=0;i<m.n;++i){
                    arc.tms[i]=m.tms[i];arc.tp[i]=m.tp[i];arc.grip[i]=m.grip[i];
                }
                arc.n=m.n;
            }
        }
        if(!muted || now<muted || now-muted>100){arc.n=0;return;}
        if(arc.n==atk::HN){
            for(int i=1;i<arc.n;++i){
                arc.tms[i-1]=arc.tms[i];arc.tp[i-1]=arc.tp[i];arc.grip[i-1]=arc.grip[i];
            }
            --arc.n;
        }
        arc.tms[arc.n]=arc.lastNow=now;arc.tp[arc.n]=tip;arc.grip[arc.n++]=grip;
    }
    // A first contact can arrive before the 150 ms gesture average has
    // lost the preceding rest. Prove a short moving chord in both clocks.
    // Only the same XR packet seen twice can bridge a reset of motionAt.
    // A second timestamp at a held position is a real stop.
    Tick measuredApproach(const atk::Intent& m,Tick now,Tick pass,const atk::Cfg& cfg,bool recognized,
                          Tick continuousFrom=0)const {
        const int end=m.n-1;
        if(!pass || end<2 || end>=atk::HN || !m.motionAt || m.revCm>0.f ||
           m.charge || m.heavyReady() || !trace.fresh || trace.count<3 ||
           steady!=m.lastNow || trace.tick!=m.lastNow || m.tms[end]!=m.lastNow ||
           now<m.lastNow || now-m.lastNow>20 || arcs.suppress(now) || rhythm.active(now))return 0;
        const bool repeated=m.motionAt!=pass;
        // Recognition can occur on the fresh packet itself. Its recorded
        // start is then the reused packet, on this same physical pass.
        const bool late=recognized && repeated && m.swingBeganAt==m.motionAt;
        if(recognized && (!m.swings || m.armed || !m.haveDir ||
           (!late && m.swingBeganAt!=pass) || !(m.lastSpeed>=cfg.minSpeed)))return 0;
        if(!recognized && !m.armed)return 0;
        if(repeated && (end<3 || m.motionAt!=m.tms[end-1] ||
           trace.back(1).at!=m.tms[end-2] || m.tms[end-1]-m.tms[end-2]>20 ||
           atk::len(atk::sub(m.tp[end-1],m.tp[end-2]))!=0.f ||
           atk::len(atk::sub(m.grip[end-1],m.grip[end-2]))!=0.f))return 0;
        const auto& last=trace.back(0);
        const auto tail=atk::sub(last.tip,trace.back(1).tip);
        const float d=atk::len(tail);
        if(!(d>0 && tail.z<=.35f*d) || (recognized && !(atk::dot(tail,m.sdir)>.35f*d)))return 0;
        float path=0.f;
        for(int k=1;k<trace.count && k+int(repeated)<=end;++k) {
            const auto& a=trace.back(k);
            const auto& b=trace.back(k-1);
            if(a.at!=m.tms[end-k-int(repeated)] || a.at<pass ||
               last.at-a.at>100 || last.ns-a.ns>100000000)break;
            const auto step=atk::sub(b.tip,a.tip);
            const float cm=atk::len(step);
            if(!(cm>0.f && cm*10.f>=cfg.minSpeed*float(b.at-a.at) &&
               cm*1.e7f>=cfg.minSpeed*float(b.ns-a.ns) && atk::dot(step,tail)>.8f*d*cm))break;
            path+=cm;
            // An accelerating cut can start below strike speed. Its most
            // recent packets must independently supply the full travel.
            // Only a proven uninterrupted onset can omit the slower lead-in.
            const bool suffix=!repeated && continuousFrom==pass && a.at>=continuousFrom;
            if(k<2 || ((!recognized || late) && a.at!=pass && !suffix))continue;
            const auto net=atk::sub(last.tip,a.tip);
            const auto grip=atk::sub(last.grip,a.grip);
            const float run=atk::len(net),hand=atk::len(grip);
            if(run>=cfg.minTravelCm && run>=.9f*path && std::isfinite(run+hand) &&
               net.z<=.35f*run && hand>=2.f && grip.z<=.35f*hand &&
               run*10.f>=cfg.minSpeed*float(last.at-a.at) &&
               run*1.e7f>=cfg.minSpeed*float(last.ns-a.ns))return a.at;
        }
        return 0;
    }
    bool moving(const atk::Intent& m,Tick now,const atk::Cfg& cfg)const {
        if(!m.n || arc.n<2 || arc.lastNow!=m.lastNow || now<m.lastNow || now-m.lastNow>20)return false;
        const auto e=measure(arc,now,arc.tms[0],&cfg);
        return e.contact(cfg) && e.straight>=.8f;
    }
    // A recognized cut can reach its endpoint on the preceding controller
    // sample while the weighted edge is still arriving. Allow one repeated
    // pose only. Any prior rest, turn or stale sample ends the exception.
    bool finishing(const atk::Intent& m,Tick now,Tick pass,const atk::Cfg& cfg)const {
        const int end=m.n-1;
        if(end<2 || end>=atk::HN || !pass || !m.swings || m.armed || !m.haveDir || m.revCm>0 ||
           m.swingBeganAt<pass || m.tms[end-1]<pass || m.tms[end]!=m.lastNow ||
           steady!=m.lastNow || now<m.lastNow || now-m.lastNow>20 || !(m.lastSpeed>=cfg.minSpeed))return false;
        const auto tail=atk::sub(m.tp[end],m.tp[end-1]);
        const float d=atk::len(tail);
        if(!(d==0.f && m.lastNow-m.tms[end-1]<=16 &&
           atk::len(atk::sub(m.grip[end],m.grip[end-1]))==0.f))return false;
        const auto prior=atk::sub(m.tp[end-1],m.tp[end-2]);
        return m.tms[end-2]>=pass && m.lastNow-m.tms[end-2]<=60 && atk::dot(prior,m.sdir)*10.f>=
            cfg.rearmSpeed*float(m.lastNow-m.tms[end-2]);
    }
};
inline bool planMatches(Tick requested,Tick contact,int owner,int slot,
                        const void* actor,const void* target,std::uint32_t gen,
                        std::uint32_t currentGen,Tick scene,Tick currentScene){
    return contact && requested==contact && owner==slot && actor && actor==target &&
        gen==currentGen && scene==currentScene;
}
}
