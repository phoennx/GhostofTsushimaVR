#pragma once
#include "avatar_rig.h"
#include "contact_geometry.h"
#include "tsushimavr_recoil.h"
#include "third_party/cyberpunk-vr/visual_contact.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <mutex>

// One deterministic copy of each reference spring response, sampled by impact age.
namespace defense_recoil {
using namespace contact_constraints;
inline constexpr uint64_t lifetimeMs=520;
// A guarded outgoing cut checks near contact, then lightly rebounds. Both
// components reuse the sampled reference response, independent of eye rate.
inline constexpr uint64_t checkRate=2, reboundMs=60, checkLifetimeMs=216;
inline constexpr float maxTurn=.13962634f; // eight degrees, including simultaneous blows
inline constexpr float trialMaxTurn=.17453293f; // ten degrees maximum on the displayed rig
inline float trialGain(int outcome,bool joined){
    if(outcome==11)return 1.f;
    // The reference profile already has a 0.6 support-hand multiplier.
    // A firm second grip still helps, without hiding the contact cue.
    return (outcome==9?9.5f/6.f:7.5f/4.f)*(joined?.84f/tsushimavr_recoil::kBothHands:1.f);
}
inline float strength(int outcome){
    switch(outcome){case 9:return .104719755f;case 10:return .06981317f;case 11:return .02908882f;default:return 0;}
}
inline unsigned profileFor(int outcome,bool twoHands){
    return static_cast<unsigned>(outcome-9)*2u+static_cast<unsigned>(twoHands);
}
struct SpringProfiles {
    std::array<std::array<float,lifetimeMs>,6> turn{};
    SpringProfiles(){
        const float blade[3]={0,0,1},incoming[3]={1,0,0};
        for(int outcome=9;outcome<=11;++outcome){
            for(bool twoHands:{false,true}){
                tsushimavr_recoil::Recoil spring;
                const float amplitude=strength(outcome)*(twoHands?tsushimavr_recoil::kBothHands:1.f);
                spring.Push(blade,incoming,amplitude);
                auto &samples=turn[profileFor(outcome,twoHands)];
                for(size_t age=1;age<samples.size();++age){
                    float result[3]{};
                    spring.Update(tsushimavr_recoil::kStep,result);
                    samples[age]=result[1];
                }
            }
        }
    }
};
struct TrackedBlade {
    avatar_rig::Owner owner{};uint64_t at=0;V guard{},tip{},face{};
    bool current(avatar_rig::Owner rig,uint64_t now)const{
        return owner.matches(rig)&&at&&now>=at&&now-at<=150&&finite(guard)&&finite(tip)&&length(sub(tip,guard))>.001f;
    }
    bool deflection(V incoming,V &out)const{
        V way,move;
        if(!contact_geometry::normal(sub(tip,guard),way)||!contact_geometry::normal(incoming,move))return false;
        if(length(contact_geometry::cross(way,move))>.05f){out=move;return true;}
        // An axial incoming blow has no inferred left/right side. Use the
        // measured flat of the actual held sword for the confirmed guard.
        return contact_geometry::normal(sub(face,mul(way,dot(face,way))),out);
    }
};
// Reuse successful game weapon-pose reads. Sampling never looks up an enemy
// or requests a skeleton just to produce a visual accent.
class EnemyMotion {
    struct Pair {uintptr_t actor=0;uint64_t epoch=0,oldAt=0,at=0;V oldA{},oldB{},a{},b{};};
    std::array<Pair,16> pairs{};
    std::mutex guard;
public:
    void observe(uintptr_t actor,uint64_t epoch,uint64_t at,V a,V b){
        if(!actor||!epoch||!at||!finite(a)||!finite(b))return;
        std::unique_lock<std::mutex> lock(guard,std::try_to_lock);if(!lock.owns_lock())return;
        Pair *slot=&pairs[0];
        for(auto &p:pairs){
            if(p.actor==actor&&p.epoch==epoch){slot=&p;break;}
            if(p.at<slot->at)slot=&p;
        }
        if(slot->actor!=actor||slot->epoch!=epoch)*slot={actor,epoch};
        if(at<=slot->at||at-slot->at<4)return;
        slot->oldAt=slot->at;slot->oldA=slot->a;slot->oldB=slot->b;
        slot->at=at;slot->a=a;slot->b=b;
    }
    bool direction(uintptr_t actor,uint64_t epoch,uint64_t now,V nearPoint,float units,V &out){
        if(!finite(nearPoint)||!std::isfinite(units)||units<=0)return false;
        std::unique_lock<std::mutex> lock(guard,std::try_to_lock);if(!lock.owns_lock())return false;
        for(const auto &p:pairs)if(p.actor==actor&&p.epoch==epoch&&p.oldAt&&now>=p.at&&
                now-p.at<=80&&p.at-p.oldAt<=100){
            const V axis=sub(p.b,p.a);const float size=dot(axis,axis);
            if(size<.0001f)return false;
            const float along=std::clamp(dot(sub(nearPoint,p.a),axis)/size,0.f,1.f);
            const V motion=add(mul(sub(p.a,p.oldA),1-along),mul(sub(p.b,p.oldB),along));
            const float speed=length(motion)*1000.f/(units*float(p.at-p.oldAt));
            return speed>=.25f&&speed<=25.f&&contact_geometry::normal(motion,out);
        }
        return false;
    }
};
// Native reaction callbacks can arrive before the next valid right-hand pose,
// or after the defense-query logger has moved to another enemy.
class Confirmations {
public:
    struct Blow {
        uintptr_t actor=0,component=0;uint64_t epoch=0,first=0,at=0;
        uint32_t instance=0;int outcome=0;bool pending=false;
    };
private:
    std::array<Blow,16> rows{};
    size_t next=0;
    std::atomic<bool> waiting{false};
    std::atomic<uint64_t> latestImpact{0};
    std::mutex guard;
public:
    void record(uintptr_t actor,uintptr_t component,uint32_t instance,uint64_t epoch,
                uint64_t first,uint64_t at,int outcome){
        if(!actor||!epoch||!at||!strength(outcome))return;
        std::lock_guard<std::mutex> lock(guard);
        for(auto &r:rows){
            if(r.actor!=actor||r.epoch!=epoch||at<r.at)continue;
            const bool sameQuery=first&&r.first&&first==r.first;
            const bool sameNative=component&&component==r.component&&instance==r.instance&&
                                  (!first||!r.first)&&at-r.at<=175;
            const bool sameCallback=!component&&!r.component&&(!first||!r.first)&&at-r.at<=20;
            if(at!=r.at&&!sameQuery&&!sameNative&&!sameCallback)continue;
            if(!r.first)r.first=first;
            if(r.pending)r.outcome=std::max(r.outcome,outcome);
            return;
        }
        rows[next++%rows.size()]={actor,component,epoch,first,at,instance,outcome,true};
        if(at>latestImpact.load(std::memory_order_relaxed))latestImpact.store(at,std::memory_order_release);
        waiting.store(true,std::memory_order_release);
    }
    bool recentImpact(uint64_t epoch,uint64_t now,uint64_t maxAge){
        const auto latest=latestImpact.load(std::memory_order_acquire);
        if(!latest || (now>=latest && now-latest>maxAge))return false;
        std::lock_guard<std::mutex> lock(guard);
        for(const auto& blow:rows)
            if(blow.epoch==epoch && blow.at && now>=blow.at && now-blow.at<=maxAge)return true;
        return false;
    }
    template<class F> void deliver(uint64_t epoch,uint64_t now,F publish){
        if(!waiting.load(std::memory_order_acquire))return;
        std::lock_guard<std::mutex> lock(guard);
        bool remaining=false;
        for(auto &r:rows)if(r.pending){
            if(r.epoch!=epoch||now<r.at||now-r.at>175||publish(r))r.pending=false;
            else remaining=true;
        }
        waiting.store(remaining,std::memory_order_release);
    }
};
struct Event {
    uint64_t at=0,stream=0;uintptr_t attacker=0;avatar_rig::Owner owner{};V axis{};unsigned profile=0;
    float gain=1.f;
    bool trial=false;
    uint64_t visualStart=0;
    V push{}; // world-space impulse direction, independent of the rotation axis
};
// Game-thread publication, animation-thread acceptance. No logging, pose
// copies or locks on the drawing path just to gather these counts.
struct Presentation {
    uint64_t at=0;
    unsigned kind=0; // block, parry, perfect, outgoing guard
    bool trial=false;
    V shift{}; // actual signed spring sample, in metres

};
struct VisualStats {
    struct Channel {
        std::atomic<unsigned> requests{0},shown{0},peak{0};
        uint64_t last=0; // animation thread only
    };
    Channel channel[4]{};
    std::atomic<unsigned> refused{0},limited{0},unavailable{0},partners{0};
    std::atomic<bool> changed{false};
    uint64_t reportAt=0;
    void queued(unsigned kind){
        channel[kind].requests.fetch_add(1,std::memory_order_relaxed);
        changed.store(true,std::memory_order_release);
    }
    void drew(const Presentation& p,float radians,float fraction){
        if(!p.trial)return;
        auto& c=channel[p.kind];
        if(c.last!=p.at){c.last=p.at;c.shown.fetch_add(1,std::memory_order_relaxed);}
        const auto peak=unsigned(radians*fraction*572.9578f+.5f);
        if(peak>c.peak.load(std::memory_order_relaxed))c.peak.store(peak,std::memory_order_relaxed);
        if(fraction<.999f)limited.fetch_add(1,std::memory_order_relaxed);
        changed.store(true,std::memory_order_release);
    }
    void report(uint64_t now,void (*write)(const char*,...)){
        if(now<reportAt||!changed.exchange(false,std::memory_order_acq_rel))return;
        reportAt=now+2000;
        const auto &b=channel[0],&r=channel[1],&p=channel[2],&g=channel[3];
        write("SWORD VISUAL palette edits/queued peak degrees: block %u/%u %.1f, parry %u/%u %.1f, perfect %u/%u %.1f, guarded swing %u/%u %.1f; rejected checks %u, clipped poses %u, unavailable poses %u, stereo replays %u",
              b.shown.load(),b.requests.load(),b.peak.load()*.1,r.shown.load(),r.requests.load(),r.peak.load()*.1,
              p.shown.load(),p.requests.load(),p.peak.load()*.1,g.shown.load(),g.requests.load(),g.peak.load()*.1,
              refused.load(),limited.load(),unavailable.load(),partners.load());
    }
};
// Keep the native queue, its receipt stream and its collision privileges
// independent. At most one outgoing check can affect the current palette.
inline constexpr size_t nativeSlots=8;
using Events=std::array<Event,nativeSlots+1>;
class Mailbox {
    std::mutex guard;
    Events slots{};
    size_t next=0;
    std::atomic<uint64_t> recent{0},shown{0},lastCheck{0};
public:
    VisualStats stats;
    bool active(uint64_t now)const{
        const uint64_t at=recent.load(std::memory_order_acquire);
        return at&&now>=at&&now-at<lifetimeMs;
    }
    bool publish(avatar_rig::Owner owner,uintptr_t attacker,uint64_t stream,uint64_t at,
                 int nativeOutcome,V blade,V inward,bool twoHands,bool trial=false){
        V way,move,axis;
        const float angle=strength(nativeOutcome)*(twoHands?.6f:1.f);
        if(!owner.valid()||!attacker||!stream||!at||!angle||
           !contact_geometry::normal(blade,way)||!contact_geometry::normal(inward,move))return false;
        const V tangent=contact_geometry::cross(way,move);
        if(length(tangent)<=.05f||!contact_geometry::normal(tangent,axis))return false;
        std::lock_guard<std::mutex> lock(guard);
        for(size_t i=0;i<nativeSlots;++i){
            const auto &old=slots[i];
            if(old.at&&old.owner.matches(owner)&&old.attacker==attacker&&old.stream==stream)return false;
        }
        const float gain=trial?trialGain(nativeOutcome,twoHands):1.f;
        slots[next++%nativeSlots]={at,stream,attacker,owner,axis,profileFor(nativeOutcome,twoHands),gain,trial,0,move};
        if(trial)stats.queued(unsigned(nativeOutcome-9));
        recent.store(std::max(at,recent.load(std::memory_order_relaxed)),std::memory_order_release);
        return true;
    }
    bool checkActive(uint64_t now)const{
        const uint64_t at=lastCheck.load(std::memory_order_acquire);
        return at&&now>=at&&now-at<checkLifetimeMs;
    }
    bool publishCheck(avatar_rig::Owner owner,uintptr_t actor,uint64_t stroke,uint64_t at,uint64_t now,
                      const TrackedBlade &sample,V point,V velocity,float units,bool twoHands,bool trial){
        if(!trial)return false;
        const auto reject=[&](){stats.refused.fetch_add(1,std::memory_order_relaxed);stats.changed.store(true,std::memory_order_release);return false;};
        if(!actor||!stroke||!at||now<at||now-at>85||!sample.current(owner,now)||
           now-sample.at>50||!finite(point)||!finite(velocity)||!(units>0)||!std::isfinite(units))return reject();
        const V blade=sub(sample.tip,sample.guard);
        const float size=dot(blade,blade),speed=length(velocity)/units;
        if(!(speed>=.25f&&speed<=40.f))return reject();
        const float along=std::clamp(dot(sub(point,sample.guard),blade)/size,0.f,1.f);
        const float miss=length(sub(point,add(sample.guard,mul(blade,along))))/units;
        if(!(miss<=.24f+std::min(.20f,speed*.001f*float(now-at))))return reject();
        // Project the measured contact velocity onto the plane normal to the
        // blade. Axial motion has no unambiguous side to kick toward.
        V way,move,axis;
        if(!contact_geometry::normal(blade,way)||!contact_geometry::normal(mul(velocity,-1.f),move))return reject();
        const V tangent=contact_geometry::cross(way,move);
        if(length(tangent)<=.05f||!contact_geometry::normal(tangent,axis))return reject();
        std::lock_guard<std::mutex> lock(guard);
        auto &old=slots.back();
        if(old.owner.matches(owner)&&(old.stream==stroke||old.at>=at))return reject();
        // The physical receipt can predate its guard verdict by multiple
        // frames. Keep its ID and deadline, but don't spend the whole kick
        // before the first drawable frame.
        const uint64_t start=now-std::min<uint64_t>(12,now-at);
        const float gain=(8.5f/6.f)*(twoHands?.84f/tsushimavr_recoil::kBothHands:1.f);
        old={at,stroke,actor,owner,axis,profileFor(9,twoHands),gain,true,start,move};
        stats.queued(3);
        lastCheck.store(at,std::memory_order_release);
        return true;
    }
    void noteShown(const Events &events,avatar_rig::Owner owner,uint64_t at,uint64_t after){
        uint64_t applied=0;
        for(size_t i=0;i<nativeSlots;++i){
            const auto &e=events[i];
            if(e.at>after&&e.at<=at&&at-e.at<lifetimeMs&&e.owner.matches(owner))applied=std::max(applied,e.at);
        }
        if(applied>shown.load(std::memory_order_relaxed))shown.store(applied,std::memory_order_release);
    }
    uint64_t lastShown()const{return shown.load(std::memory_order_acquire);}
    void read(Events &last){
        std::unique_lock<std::mutex> lock(guard,std::try_to_lock);
        if(lock.owns_lock())last=slots;
    }
};
inline V angleAt(const Events &events,avatar_rig::Owner owner,uint64_t now,uint64_t after=0,Presentation *presentation=nullptr){
    static const SpringProfiles spring;
    V total{};
    Presentation visible{};
    // As in the displacement branch of TsushimaVR Recoil.h, the wrist
    // translates in the impact direction while the blade turns about it.
    // Sample the same spring for both, once per simulation time, not per eye.
    V travel{};
    for(size_t i=0;i<nativeSlots;++i){
        const auto &e=events[i];
        if(e.at>after&&e.at<=now&&now-e.at<lifetimeMs&&e.owner.matches(owner)){
            const float radians=e.gain*spring.turn[e.profile][now-e.at];
            total=add(total,mul(e.axis,radians));
            if(e.trial){
                const float metres=(e.profile/2==0?.055f:e.profile/2==1?.036f:.015f);
                const float peak=(e.profile/2==0?.16580628f:e.profile/2==1?.13089969f:.02908882f);
                travel=add(travel,mul(e.push,radians*metres/peak));
            }
            if(e.at>=visible.at)visible={e.at,e.profile/2,e.trial};
        }
    }
    // Protect a new incoming defense, including its zero crossing. Do not let
    // a tail lasting half a second hide a later, distinct guarded swing.
    const auto &c=events.back();
    if(c.at>after&&c.at<=now&&c.visualStart<=now&&now-c.at<checkLifetimeMs&&c.owner.matches(owner)&&
       (!visible.at || (c.at>visible.at&&c.at-visible.at>=120))){
        const auto sample=[&](uint64_t elapsed){
            const auto index=elapsed*checkRate;
            return index<lifetimeMs?spring.turn[c.profile][index]:0.f;
        };
        const uint64_t elapsed=now-c.visualStart;
        const float rebound=elapsed>reboundMs?.60f*sample(elapsed-reboundMs):0.f;
        const float tail=std::min(1.f,float(checkLifetimeMs-(now-c.at))/40.f);
        const float check=c.gain*(sample(elapsed)-rebound)*tail;
        total=mul(c.axis,check);
        travel=mul(c.push,check*(.033f/.14835299f));
        visible={c.at,3,true};
    }
    if(presentation){
        if(visible.trial){
            const float distance=length(travel);
            visible.shift=distance>.060f?mul(travel,.060f/distance):travel;
        }
        *presentation=visible;
    }
    const float limit=visible.trial?trialMaxTurn:maxTurn;
    const float magnitude=length(total);
    if(magnitude>limit)total=mul(total,limit/magnitude);
    return total;
}
}
