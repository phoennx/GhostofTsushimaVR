#pragma once
#include <algorithm>
#include <cstdint>
#include "blade_clash_policy.h"

namespace impact_feedback {
using blade_clash::GuardKey;
using blade_clash::Time;

struct Pulse { float amp; unsigned rightMs,leftMs; };
inline Pulse contact(bool heavy,float gain,unsigned ms){
    // One full impact at physical contact. Later receipts share this cue.
    return {std::clamp(2.f*gain*(heavy?1.f:.85f),0.f,1.f),2u*(ms+(heavy?30u:0u)),2u*ms};
}

// Contact detection and a posted vibration are separate facts. Even a
// muted/covered contact belongs to the short feedback path on confirmation.
struct ContactHistory {
    struct Entry { GuardKey key{}; unsigned posted=0,waiting=0; } entries[32]{};
    unsigned next=0;
    void note(const GuardKey &key,unsigned posted){
        if(key.actor && key.stroke)entries[next++%32]={key,posted};
    }
    // No attack rumble or step while this contact can still become a
    // defense. Reserve just the participating hands for a real hit.
    void defer(const GuardKey &key,bool two){
        if(key.actor && key.stroke && key.at)entries[next++%32]={key,0,two?3u:2u};
    }
    Pulse landed(const Entry& touch,Time now,float gain,unsigned duration){
        if(!touch.waiting || !touch.key.stroke || !touch.key.actor ||
           now<touch.key.at || now-touch.key.at>150)return {};
        for(unsigned i=1;i<=32;++i){
            auto &e=entries[(next-i)%32];
            if(!e.key.same(touch.key))continue;
            if(e.key.at!=touch.key.at || !e.waiting)return {};
            const unsigned hands=e.waiting;
            // Several actors can be considered on one contact. One pulse.
            for(auto& r:entries)if(r.key.stroke==e.key.stroke && r.key.scene==e.key.scene &&
                                   r.key.at==e.key.at)r.waiting=0;
            // No earlier impact was sent for an undecided strike. Once HP
            // loss confirms it, give it the same cue as a direct light hit.
            // Only a contact already felt at onset uses the short tail below.
            auto pulse=contact(false,gain,duration);
            if(!(hands&1u))pulse.leftMs=0;
            return pulse;
        }
        return {};
    }
    Entry lookup(const GuardKey &key) const {
        if(key.actor && key.stroke)for(unsigned i=1;i<=32;++i){
            const auto &prior=entries[(next-i)%32];
            if(prior.key.same(key))return prior;
        }
        return {};
    }
};

// Owned only by the game thread. One impact can have several candidate
// enemies. A guard may accent the still-live contact, never replay or replace
// another cue. The haptic clock and actor generation must both still agree.
struct LiveContact {
    GuardKey keys[8]{};
    unsigned count=0, hands=0;
    unsigned participants=0;
    long seq[2]{};
    Time until[2]{};
    void add(const GuardKey &k){
        if(count<8 && k.actor && k.at && k.stroke)keys[count++]=k;
    }
    bool matches(const GuardKey &k) const {
        for(unsigned i=0;i<count;++i)if(keys[i].at==k.at && keys[i].same(k))return true;
        return false;
    }
    // One accent per contact group, even if the blade met several actors.
    // Count from physical touch, not from the end of native damage handling.
    Pulse confirm(const GuardKey &k,Time now,float gain,unsigned duration){
        if(!participants || !matches(k) || !blade_clash::recent(now,k.at,blade_clash::maxContactAge))return {};
        const auto age=unsigned(now-k.at);
        const auto remaining=[&](unsigned hand,unsigned cap){
            const unsigned total=std::min(duration,cap);
            return (participants&(1u<<hand)) && age<total ? total-age : 0u;
        };
        const Pulse p{std::clamp(gain,0.f,1.f),remaining(1,85),remaining(0,60)};
        participants=hands=0;
        return p;
    }
    bool accent(const GuardKey &k,Time now,unsigned hand,long currentSeq,Time &end,float &amp,float gain){
        if(hand>1 || !(hands&(1u<<hand)) || seq[hand]!=currentSeq ||
           end!=until[hand] || now>=end || !matches(k) ||
           !blade_clash::recent(now,k.at,hand?69:54))return false;
        hands&=~(1u<<hand);
        participants&=~(1u<<hand);
        const float stronger=std::min(1.f,hand?gain:.75f*gain);
        if(!(stronger>amp))return false;
        amp=stronger;
        end=std::max(end,k.at+(hand?70u:55u));
        return true;
    }
};
}
