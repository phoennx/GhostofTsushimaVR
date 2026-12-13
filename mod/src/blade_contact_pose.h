#pragma once
#include "melee.h"
#include "avatar_rig.h"
#include "contact_stereo.h"
#include <mutex>

// Contact is a consumer of one real simulation step, independent of which
// eye is drawn first, paired rendering, reprojection and generated frames.
namespace blade_contact {
using namespace melee;
struct Stamp {
    avatar_rig::Owner actor{};
    uint64_t tick=0, serial=0;
    int64_t sample=0;
    uint32_t epoch=0, origin=0;
    int32_t recenter=0;
    bool valid() const {
        return actor.valid() && actor.joints==655 && tick && serial && sample>0;
    }
    bool sameSpace(const Stamp& other)const{
        return actor.matches(other.actor) && epoch==other.epoch &&
               origin==other.origin && recenter==other.recenter;
    }
    bool matches(const Stamp& other)const{
        return valid() && sameSpace(other) && tick==other.tick &&
               serial==other.serial && sample==other.sample;
    }
    bool primary(const avatar_rig::Owner& rig, uint64_t simulation, uint32_t render,
                 uint32_t local, int32_t center, int64_t time, bool frozen, int phase)const{
        return valid() && !contact_stereo::frozenView(frozen,phase) && tick==simulation &&
               actor.matches(rig) && epoch==render && origin==local && recenter==center && sample==time;
    }
};
inline bool sane(V3 p) {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
}
struct Steel {
    V3 guard{}, tip{};
    bool wall=false;
    bool valid(float units) const {
        const float length=len(sub(tip,guard));
        return sane(guard) && sane(tip) && units>0 && length>=.15f*units && length<=1.6f*units;
    }
};
// The animation job posts a value, never a palette, actor or controller
// pointer. The game thread never waits for a job to run or consumes a
// prior simulation's result. A second job cannot overwrite the first one.
class Mailbox {
    std::mutex lock;
    Stamp pending{};
    Steel pose{};
    bool ready=false;
public:
    void begin(const Stamp& s) {
        const std::lock_guard<std::mutex> guard(lock);
        pending=s;
        ready=false;
    }
    bool publish(const Stamp &s,const Steel& p,float units){
        if(!p.valid(units))return false;
        const std::lock_guard<std::mutex> guard(lock);
        if(ready || !pending.matches(s))return false;
        pose=p; ready=true;
        return true;
    }
    bool take(const Stamp &s,Steel& p) {
        const std::lock_guard<std::mutex> guard(lock);
        if(!pending.matches(s))return false;
        pending={};
        if(!ready)return false;
        ready=false;p=pose;return true;
    }
};

// The old "guard" is the sheath rail datum. Its offset from the actual
// guard belongs to the model, not to the non-cutting margin. Count the
// margin once. Keep customised blade/bonus reach measured from the fist.
// Trimming an unusually long blade still trims from the handle end.
struct Range {
    float setback=0, trim=0, originalTrim=0;
    void applyLimit(float blade,float cut) {
        originalTrim=fmaxf(0.f,blade-cut);
        trim=fmaxf(0.f,blade+setback-cut);
    }
    bool fit(V3 datum,V3 limit,const Steel &steel,bool fitted,Edge &out)const{
        const float oldLength=len(sub(limit,datum));
        const float length=oldLength+setback+originalTrim;
        const V3 axis=sub(steel.tip,steel.guard);
        const float visible=len(axis);
        if(!sane(datum)||!sane(limit)||!sane(steel.guard)||!sane(steel.tip)||
           !std::isfinite(length) || !std::isfinite(visible) || !(visible>1 && oldLength>1 && length>1 && trim>=0))return false;
        const V3 direction=mul(axis,1.f/visible);
        const float stop=steel.wall ? fminf(length,visible) : length;
        if(!(stop-trim>1))return false;
        out={add(steel.guard,mul(direction,trim)),add(steel.guard,mul(direction,stop)),
             setback+originalTrim-trim,fitted?Edge::Fitted:Edge::Published};
        return true;
    }
};
}
