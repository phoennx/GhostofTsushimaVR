#pragma once
#include "combat_style.h"
#include "blade_clash_policy.h"

// Visual ownership only. An AI plan can outlive its physical stroke.
// Only a fresh observed Blocked animation may satisfy a new contact.
namespace guard_response {
using blade_clash::GuardKey;
using blade_clash::Time;
enum class Step { Idle, Wait, Native, Replay, Expired };

// The game can still be running the previous Blocked reaction. Check
// the live reaction as well as its owner, even when DefSet was missed.
// Never replace an attack, a dodge, another opponent's reaction or a
// presentation for another scene. Only mod-owned replays may be stopped.
inline bool canPresent(int attack,int defence,bool ownBlock,bool earlierStart,bool liveTiming){
    return attack==-1 && (defence==-1 ||
        (defence>=0 && defence<=2 && ownBlock && (earlierStart || liveTiming)));
}

// An AI response belongs to the first physical swing that actually used
// it, not necessarily the stroke that originally requested the button.
struct BlockPlan {
    GuardKey contact{};
    Time press=0;
    bool accepts(const GuardKey &k,Time at){
        if(!k.actor || !k.stroke || !at)return true;
        if(press==at && contact.scene==k.scene)return contact.same(k);
        press=at;contact=k;return true;
    }
};
// The paired animation can be rebound after native Blocked starts. The
// defence instance, unlike that animation slot, is stable until state -1.
// These identities are compared only. Never dereference a saved pointer.
struct NativeBlock {
    const void *component=nullptr, *attacker=nullptr, *resource=nullptr;
    std::uint64_t hash=0;
    std::uint32_t instance=0xffffffffu;
    bool sameCycle(const NativeBlock &live) const {
        return component && component==live.component && attacker && attacker==live.attacker &&
            resource && resource==live.resource && hash && hash==live.hash &&
            instance!=0xffffffffu && instance==live.instance;
    }
};
struct Response {
    GuardKey key{};
    NativeBlock native{};
    Time observed=0, consumed=0, lastTry=0;
    bool pending=false;
    char busy[128]{};
    bool owns(const GuardKey &k) const {
        return key.actor==k.actor && key.scene==k.scene && key.generation==k.generation;
    }
    void newDefence(){
        // EVERY new defence invalidates the old proof, even on a miss,
        // foreign attacker, unrecognized action or unreadable animation.
        observed=consumed=0; native={};
    }
    void note(const GuardKey &k,Time now,NativeBlock receipt={}){
        if(!k.actor || !now)return;
        if(!owns(k)){*this={};key=k;}
        observed=now; native=receipt;
    }
    bool start(const GuardKey &k,Time now){
        if(!k.actor || !k.stroke || !blade_clash::recent(now,k.at,blade_clash::maxContactAge))return false;
        if(!owns(k))*this={};
        else if(key.same(k) || (key.at && k.at<key.at))return false;
        key=k; pending=true;lastTry=0;busy[0]=0;
        return true;
    }
    Step step(Time now){
        if(!pending)return Step::Idle;
        if(!blade_clash::recent(now,key.at,120)){pending=false;return Step::Expired;}
        if(observed>consumed && observed<=now && (observed>=key.at || key.at-observed<=leadMs)){
            pending=false;consumed=observed;return Step::Native;
        }
        // One short opportunity to observe a real clip. Never wait for a
        // whole earlier 900 ms plan or the former 1200 ms injection marker.
        if(now-key.at<32 || (lastTry && now-lastTry<12))return Step::Wait;
        lastTry=now;
        return Step::Replay;
    }
    static constexpr Time leadMs=140;
    bool previousNative(Time now) const {
        // A native start can precede the physical contact by more than
        // 140 ms. It cannot satisfy a new stroke, but can still explain
        // the matching defence state. playBlock checks the live owner again.
        return observed && observed<key.at && blade_clash::recent(now,observed,1200);
    }
    bool recovering(const GuardKey &k,Time now,int attack,int defence,const NativeBlock &live) const {
        // The old presentation either served a different stroke or began
        // too early to satisfy this one. Require the exact defence cycle.
        return attack==-1 && defence==2 && pending && key.same(k) &&
            previousNative(now) && (observed==consumed || key.at-observed>leadMs) &&
            native.sameCycle(live);
    }
};
}
