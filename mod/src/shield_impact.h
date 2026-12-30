#pragma once
#include "blade_clash_policy.h"
#include "world_spark_event.h"

namespace shield_impact {
inline constexpr unsigned emitterCount=4;
inline bool emitter(std::uint64_t object,std::uint64_t first){
    return object>=first && object-first<emitterCount;
}
// A physical plate crossing survives a missing tip-velocity sample. Keep
// this independent of the six-float hit record consumed by damage/recoil.
struct Witness {
    float at[3]{}, normal[3]{}, speed=0, units=0;
    std::uint32_t epoch=0,origin=0;
    std::uint64_t scene=0;
    int slot=0;
    bool defensiveLift=false; // already raising to defend the next blow at this contact
    // A tracked miss is neither an impact nor an ordering exception. It
    // still permits an ordinary sword guard. Zero keeps legacy witnesses
    // conservative when the order was recorded without both times.
    bool missedPlate=false;
    // The companion proof for a body hit is deliberately distinct from
    // a plate impact. It can never present a shield effect.
    blade_clash::GuardKey exposed{};
    bool clears(const blade_clash::GuardKey& key) const {
        return exposed.stroke && exposed.at && exposed.at==key.at && exposed.same(key) &&
               (slot==17 || slot==18 || slot==56);
    }

    bool current(const blade_clash::GuardKey& key,int held,std::uint64_t now,
                 std::uint32_t renderEpoch,std::uint32_t trackingOrigin) const {
        return !exposed.actor && key.actor && scene==key.scene && slot==held && (slot==17 || slot==18 || slot==56) &&
               epoch==renderEpoch && origin==trackingOrigin && units>0 && std::isfinite(units) &&
               blade_clash::recent(now,key.at,blade_clash::maxContactAge);
    }
    world_spark_event::Event event(std::uint64_t now,std::uint64_t serial) const {
        world_spark_event::Event out{};
        out.issuedMs=now;out.id=serial;out.epoch=epoch;out.localOrigin=origin;out.units=units;
        out.power=std::fmin(1.f,.48f+.095f*speed);
        for(int i=0;i<3;++i){out.point[i]=at[i]/units;out.normal[i]=normal[i];}
        return out;
    }
};
// Templated to keep the audio/receipt tests independent of the melee core.
template<class Hit,class Shield,class Point>
inline Witness sample(const Hit& h,const Shield& s,const Point& /*endOfTickGuard*/,float units,
                      std::uint64_t scene,std::uint32_t epoch,std::uint32_t origin){
    if(!h.shieldSlot || s.slot!=h.shieldSlot || !s.item || !s.definition ||
       !std::isfinite(h.speed) || h.speed<0 || !std::isfinite(units) || units<=0)return {};
    // The end-of-tick pose is only an ownership check. The sweep has
    // already determined the face in the interpolated impact pose.
    const auto axis=h.shieldNormal;
    const float n=axis.x*axis.x+axis.y*axis.y+axis.z*axis.z;
    if(!(n>.98f && n<1.02f) ||
       !std::isfinite(h.at.x+h.at.y+h.at.z))return {};
    const float face=1.f/std::sqrt(n);
    return {{h.at.x,h.at.y,h.at.z},{axis.x*face,axis.y*face,axis.z*face},
            h.speed,units,epoch,origin,scene,h.shieldSlot};
}
inline bool nativeCue(std::uint32_t event){
    return event==0xe0c92435u || event==0x6227a078u || event==0x62d8cf0du || event==0xabaa6809u;
}
} // namespace shield_impact
