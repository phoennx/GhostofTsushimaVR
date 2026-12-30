#pragma once
#include "combat_contact_identity.h"

// A failed guard can reverse on either side of the native HP callback.
// Bind to the physical pass. Only a verified steel crossing at impact
// can also identify the immediate turn at the edge of that same sample.
namespace failed_defense {
using combat_contact::Time;
using combat_contact::AttackOwner;
using combat_contact::EnemyAttack;
using combat_contact::ContactReceipts;

struct Evidence {
    // Sample, pass and measuredAt use the room motion tracker's clock.
    Time sample=0,pass=0,measuredAt=0;
    bool closeGuard=false,moving=true;
};

// The permissive low-body helper can queue before the swept blade even
// runs. A crouching attacker can have every joint below 110 cm while
// hitting Jin. Do not use that helper to replay the very swing he hit.
// Normal measured cuts still go through the existing contact rules.
struct Interrupted {
    const void *actor=nullptr;
    Time scene=0,draw=0,stroke=0,hurt=0;
    std::uint32_t world=0,generation=0;
    bool oscillating=false;

    bool matches(const void* target,Time epoch,std::uint32_t map,std::uint32_t gen,
                 Time currentDraw,Time pass,Time touch,bool assist) const {
        return (assist || oscillating) && actor && actor==target && scene==epoch &&
            world==map && generation==gen && draw && draw==currentDraw &&
            stroke && pass==stroke && hurt && touch>=hurt &&
            touch-hurt<=(assist?450u:280u);
    }
};

struct Receipt {
    const void *actor=nullptr;
    Time scene=0,draw=0,stroke=0,hurt=0;
    std::uint32_t world=0,generation=0;

    // QPC for the steel and turn, game clock for damage and delivery.
    // An impact-only receipt does not convert an already committed cut to a miss.
    Time impactPose=0,turn=0;
    bool impactOnly=false,posture=false;

    // Caller holds the attack-book lock. Never accept more than one new ID.
    bool matches(const void* target,Time epoch,std::uint32_t map,std::uint32_t gen,
                 Time currentDraw,Time pass,Time touch) {
        if(!actor || actor!=target || scene!=epoch || world!=map || generation!=gen ||
           draw!=currentDraw || (!stroke && !posture) || !pass || !hurt || touch<hurt)return false;
        if(posture){
            // Bind exactly one unresolved movement. A change of direction
            // at impact can start a new ID on either side of the HP call.
            if(touch-hurt>120)return false;
            if(pass==stroke){
                if(impactOnly)return false;
            }else if(pass<=stroke || !impactPose ||
                     (pass<impactPose ? impactPose-pass>40 : pass-impactPose>40))return false;
            if(!turn)turn=pass;
            return pass==turn;
        }
        if(stroke==pass)return !impactOnly && touch-hurt<=120;
        if(!impactPose || touch-hurt>175 || pass<=stroke)return false;
        // Recognition can take several frames. It is the first segment,
        // not the recognition or queue time, that must straddle the hit.
        if(pass<impactPose ? impactPose-pass>40 : pass-impactPose>40)return false;
        if(!turn)turn=pass;
        return turn==pass;
    }
};

// Only the live, rejected ordinary-block path can supply this evidence.
// Old steel crossings retain their independent rules below.
inline Receipt guardAtImpact(const EnemyAttack& a,Time hurt,Time draw,Time pass,
                             Time sample,Time measuredAt,bool recognized) {
    if(!a.actor || !a.attack || !a.first || !a.activeAt(hurt) || a.last>hurt ||
       hurt-a.last>65 || a.nativeBlock || a.nativeParry || a.nativePerfect ||
       !draw || draw>hurt || !sample || measuredAt<sample || measuredAt-sample>60 ||
       pass>sample)return {};
    // A held blade can have no current pass. In that case match only a
    // turn whose start straddles impact. Never cancel a committed cut.
    // The tracker keeps an ID through a slow windup or a held pose. Its
    // start can be older than 240 ms even at the very first recognition.
    // Only the current sample must be fresh. A new cut gets a different ID.
    const bool same=pass && !recognized;
    return {a.actor,a.owner.scene,draw,pass,hurt,a.owner.world,a.owner.generation,
            measuredAt,0,!same,true};
}

inline bool closeGuard(float bladeGap,float gripGap,float cosAngle,bool approaching,bool braced) {
    // Real measured steel, including a grip that narrowly missed the parry.
    // This is evidence only for damage attribution, never a defensive outcome.
    return (approaching || braced) && cosAngle>=0.f && cosAngle<=.8f &&
        ((bladeGap>=0.f && bladeGap<=16.f) || (gripGap>=0.f && gripGap<=16.f));
}

inline Receipt capture(const EnemyAttack& a,const AttackOwner& owner,const ContactReceipts& contacts,
                       Time hurt,Time draw,Time recognized,const Evidence& motion,
                       const ContactReceipts* closedSteel=nullptr) {
    if(!a.actor || !a.first || !a.attack || !owner.component || !owner.generation ||
       !owner.occurrence || !a.activeAt(hurt) || a.last>hurt || hurt-a.last>65 ||
       a.nativeBlock || a.nativeParry || a.nativePerfect ||
       !motion.pass || motion.sample<motion.pass || motion.measuredAt<motion.sample ||
       motion.measuredAt-motion.sample>60)return {};
    // Do not take a cut that was already underway before this inbound attack.
    if(recognized && (recognized<a.first || recognized>hurt))return {};
    const bool fresh=motion.measuredAt-motion.pass<=95 && (!recognized || hurt-recognized<=95);
    bool crossed=false,impact=false;
    for(const auto& e:contacts.recent){
        if(e.hurt || !e.stroke || e.at<a.first || e.at>hurt || hurt-e.at>95 ||
           !e.identifies(a.actor,a.attack,a.first,owner))continue;
        // If steel was met by an earlier pass, only the movement already
        // turning over at impact can be its continuation.
        if(e.stroke==motion.pass){
            crossed=true;
            if(hurt-e.at<=32 && motion.measuredAt-motion.pass<=260 && draw && draw<=e.at){
                impact=true;
                break;
            }
        }else if(motion.measuredAt-motion.pass<=48 && (!recognized || recognized>=e.at))crossed=true;
    }
    // A stop at the apex is common. In that case only veto the immediate
    // return pass, never the existing swing. Closed-phase evidence likewise
    // cannot suppress the original pass, or create a block or parry.
    if(!impact && closedSteel && draw && motion.measuredAt-motion.pass<=260){
        for(const auto& e:closedSteel->recent){
            if(e.stroke==motion.pass && !e.hurt && e.at>=a.first && e.at>=draw &&
               e.at<=hurt && hurt-e.at<=32 && e.identifies(a.actor,a.attack,a.first,owner)){
                impact=true;
                break;
            }
        }
    }
    const bool original=motion.moving && fresh && (crossed || motion.closeGuard);
    if(!original && !impact)return {};
    return {a.actor,owner.scene,draw,motion.pass,hurt,owner.world,owner.generation,
            impact ? motion.measuredAt : 0,0,!original};
}
} // namespace failed_defense
