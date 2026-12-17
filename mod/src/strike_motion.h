#pragma once
#include "attack.h"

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
inline Evidence measure(const atk::Intent& m,Tick now,Tick pass){
    Evidence e;
    const int end=m.n-1;
    if(!pass || end<1 || end>=atk::HN || !m.motionAt || now<m.lastNow || now-m.lastNow>50 ||
       m.tms[end]!=m.lastNow || m.lastNow<=pass || m.lastNow<=m.motionAt)return e;
    const Tick start=m.motionAt>pass?m.motionAt:pass;
    int i=end;
    float path=0;
    // Contiguous samples since the latest change of direction. Bound by
    // real time rather than eyes, frames or headset refresh.
    for(;i>0 && m.tms[i-1]>=start && m.lastNow-m.tms[i-1]<=100;--i) {
        if(m.tms[i-1]>=m.tms[i] || m.tms[i]-m.tms[i-1]>60)break;
        const auto v=atk::sub(m.tp[i],m.tp[i-1]);
        // A short return after a large arc cannot borrow the arc's speed.
        if(i<end && atk::dot(v,atk::sub(m.tp[end],m.tp[i]))<0.f)break;
        path+=atk::len(v);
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
        && std::isfinite(e.endSpeed) && e.endSpeed>.65f;
    return e;
}
inline bool planMatches(Tick requested,Tick contact,int owner,int slot,
                        const void* actor,const void* target,std::uint32_t gen,
                        std::uint32_t currentGen,Tick scene,Tick currentScene){
    return contact && requested==contact && owner==slot && actor && actor==target &&
        gen==currentGen && scene==currentScene;
}
}
