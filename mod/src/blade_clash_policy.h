#pragma once
#include <cstdint>
namespace blade_clash {
using Time=std::uint64_t;
inline bool recent(Time now,Time event,Time limit) {
    return event && now>=event && now-event<=limit;
}
// Allow a short opportunity for the native effect on the original impact.
// A hitch or an unresolved defence must never flash a later blade pose.
constexpr Time nativeGrace=64, maxContactAge=85;
// Receipt for one physical blade pass on one actor. Actor pointers are valid
// only for their scene and registry generation; swing IDs use a separate clock.
struct GuardKey {
    const void *actor=nullptr;
    Time scene=0,stroke=0,at=0;
    std::uint32_t generation=0;
    bool same(const GuardKey &o) const {
        return actor&&actor==o.actor&&scene==o.scene&&generation==o.generation&&
               (stroke||o.stroke?stroke&&stroke==o.stroke:at&&at==o.at);
    }
};
struct GuardReceipt {
    GuardKey key{}; unsigned hands=0;bool confirmed=false,visualPending=false,native=false,made=false;
    const void *tpl=nullptr;
    float point[3]{}; bool hasPoint=false, nativeAudio=false; unsigned nativeInFlight=0;
};
inline bool instanceStarted(bool sinkSucceeded,const void *before,const void *after){
    return sinkSucceeded||(after&&after!=before);
}
struct GuardContacts {
    GuardReceipt slots[16]{};unsigned next=0;
    Time lastHandContact[2]{};
    GuardReceipt *find(const GuardKey& k){
        for(auto &r:slots)if(r.key.same(k))return &r;
        return nullptr;
    }
    GuardReceipt &touch(const GuardKey& k){
        if(auto *r=find(k))return *r;
        auto &r=slots[next++%16];r={};r.key=k;return r;
    }
    bool currentGeneration(const GuardKey& k){
        // The registry can reuse an address across actors in one scene.
        // Do not let its last occupant capture the next actor's particle.
        for(const auto &r:slots){
            if(r.key.actor!=k.actor||r.key.scene!=k.scene||r.key.generation==k.generation)continue;
            if(r.key.at>k.at||(r.key.at==k.at&&std::int32_t(r.key.generation-k.generation)>0))return false;
        }
        for(auto &r:slots)if(r.key.actor==k.actor&&r.key.scene==k.scene&&r.key.generation!=k.generation)r={};
        return true;
    }
    void delivered(const GuardKey& k,unsigned mask){
        if(!k.actor||!k.at||!mask||!currentGeneration(k))return;
        touch(k).hands|=mask;
        for(unsigned h=0;h<2;++h)
            if((mask&(1u<<h))&&k.at>lastHandContact[h])lastHandContact[h]=k.at;
    }
    unsigned confirm(const GuardKey& k,Time now,bool visual,bool *firstBlock=nullptr){
        if(firstBlock)*firstBlock=false;
        if(!k.actor||!recent(now,k.at,maxContactAge)||!currentGeneration(k))return 0;
        auto &r=touch(k);
        if(visual&&!r.confirmed){
            r.confirmed=true;r.visualPending=!r.native;
            if(firstBlock)*firstBlock=true;
        }
        unsigned missing=3u&~r.hands;
        // A delayed decision may still need a spark, but cannot shorten an
        // intervening, newer physical impact already being felt on this hand.
        for(unsigned h=0;h<2;++h){
            if(lastHandContact[h]>k.at)missing&=~(1u<<h);
            else if(missing&(1u<<h))lastHandContact[h]=k.at;
        }
        r.hands|=3u;return missing;
    }
    void posted(const GuardKey &k,const void *tpl){
        if(auto *r=find(k)){r->native=true;r->visualPending=false;r->tpl=tpl;}
    }
};
struct Defense {
    Time impact=0, epoch=0;
    const void *enemy=nullptr;
    bool ready(Time now,int configuredWait) const {
        const Time delay=configuredWait>0 && Time(configuredWait)<nativeGrace ? Time(configuredWait) : nativeGrace;
        return impact && now>=impact && now-impact>=delay;
    }
};
// A nearby native impact takes priority, including one posted shortly before
// the contact reached the mod. Never play catch-up audio after a game hitch.
struct SilentContact {
    Time impact=0, made=0, epoch=0;
    float world[3]{};
    const void *enemy=nullptr;
    Time stroke=0;
    bool confirmedGuard=false;
    bool covers(Time event) const {
        return event && (event>=impact || impact-event<=65);
    }
    bool due(Time now) const { return made && now>=made && now-made>=32 && now>=impact && now-impact>=100u; }
    bool valid(Time scene,Time now) const {
        return scene==epoch && recent(now,impact,190) && recent(now,made,150);
    }
};
}
