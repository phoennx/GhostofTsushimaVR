#pragma once
#include <cmath>
#include <cstdint>
#include "flank_rule.h"

namespace guard_focus {
enum class Read { Unknown, Hero, Other, DefendingOther, Rear };
enum class Purpose { Incoming, EnemyGuard, Warning };
inline bool noRun(Read r){return r==Read::Other || r==Read::DefendingOther || r==Read::Rear;}
// Only a live directed attack can waive windup protection. A rear angle
// or a defensive interaction alone says nothing about an incoming swing.
inline bool offTarget(Read r){return r==Read::Other;}

// November RVA 8711FB..87127A checks an owned interaction and resolves
// combat+510 via 884B20 (token types 0,1,7). +530 is a parry recipient,
// not a general target. Use no cached pointers or guessed last-hit actors.
template<class Copy,class Class>
inline Read query(uintptr_t enemy,uintptr_t hero,float units,Copy copy,Class cls,
                  Purpose purpose=Purpose::Incoming) {
    auto ptr=[](uintptr_t a){return a>=0x10000 && a<0x0000800000000000ULL && !(a&7);};
    if(!ptr(enemy)||!ptr(hero)||enemy==hero||!(units>0.f)||!std::isfinite(units))return Read::Unknown;
    auto read=[&](uintptr_t addr,auto& out){return copy(&out,(const void*)addr,sizeof out);};
    auto owns=[&](uintptr_t actor,uintptr_t& combat){
        uintptr_t owner=0;
        return read(actor+0x9c8,combat)&&ptr(combat)&&read(combat+0x28,owner)&&owner==actor;
    };
    float m[16]{},p[3]{};
    if(!read(enemy+0x150,m) || !read(hero+0x180,p))return Read::Unknown;
    auto nearbyActor=[&](const float* pos){
        float d2=0;
        for(int i=0;i<3;i++){const float d=m[12+i]-pos[i];d2+=d*d;}
        return std::isfinite(d2) && d2<=64.f*units*units;
    };
    if(!nearbyActor(p))return Read::Unknown;
    // A cached hero target doesn't put a guard behind the actor. Never
    // use that angle to waive protection on a swing directed at Jin.
    const bool guard=purpose==Purpose::EnemyGuard;
    const auto rear=[&](){
        const float yaw=flank_rule::offFrontDeg(m,p);
        return std::isfinite(yaw)&&yaw>=105.f;
    };
    if(guard&&rear())return Read::Rear;
    auto npc=[&](uintptr_t target,uintptr_t& other){
        float pos[3]{},hp=0;
        return ptr(target)&&target!=enemy&&target!=hero&&owns(target,other)&&
               read(target+0x1974,hp)&&std::isfinite(hp)&&hp>0.f&&
               read(target+0x180,pos)&&nearbyActor(pos)&&cls(target)==14;
    };
    uintptr_t combat=0;
    if(owns(enemy,combat)){
        int state=-1,def=-1;
        uintptr_t weapon=0,parent=0,token=0,target=0,other=0,verify=0;
        int type=-1;
        const bool attack=read(combat+0x500,state)&&(state==1||state==2)&&
            read(combat+0x570,weapon)&&ptr(weapon)&&read(weapon+0x5a8,parent)&&parent==combat&&
            read(combat+0x510,token)&&ptr(token)&&read(token+0x30,type)&&
            (type==0||type==1||type==7)&&read(token+0x38,target);
        if(attack&&target==hero)return Read::Hero;
        // Preserve an active defense against Jin. An NPC defense must
        // additionally match its incoming attack instance, as at 8712A2.
        uintptr_t att=0;
        const bool defense=read(combat+0x10b0,def)&&def>=0&&read(combat+0x10b8,att);
        // For incoming defense, preserve the conservative hero priority.
        // For a guard, a confirmed NPC attack outranks an older reaction.
        if(purpose==Purpose::Incoming&&defense&&att==hero)return Read::Hero;
        int live=-1;
        if(attack&&npc(target,other)&&read(combat+0x510,verify)&&verify==token&&
           read(token+0x38,verify)&&verify==target&&read(combat+0x500,live)&&live==state&&
           read(enemy+0x9c8,verify)&&verify==combat)return Read::Other;
        // A defensive reaction to Jin is not evidence of an incoming blow
        // at Jin. Only the attack token promotes a warning to a direct threat.
        if(defense&&att==hero)return purpose==Purpose::Warning?Read::Unknown:Read::Hero;
        uint32_t instance=0,expected=0;
        if(defense&&npc(att,other)&&read(other+0x500,live)&&(live==1||live==2)&&
           read(other+0x570,weapon)&&ptr(weapon)&&read(weapon+0x5a8,parent)&&parent==other&&
           read(weapon+0x650,instance)&&read(combat+0x1644,expected)&&instance==expected&&
           read(combat+0x10b8,verify)&&verify==att&&read(combat+0x10b0,live)&&live==def&&
           read(enemy+0x9c8,verify)&&verify==combat)return Read::DefendingOther;
    }
    return !guard&&rear() ? Read::Rear : Read::Unknown;
}
} // namespace guard_focus
