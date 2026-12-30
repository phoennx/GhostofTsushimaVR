#pragma once
#include <cmath>
#include <cstdint>
// Independent of gameplay/combat. Coordinates are absolute game-world METRES.
namespace world_spark_event {
// Insert only after existing overlays have reserved their slots. Both eyes
// share this one optional projection layer.
template<class Layer, unsigned N>
inline bool placeBelowOverlays(Layer (&layers)[N], uint32_t &count, uint32_t limit,
                               uint32_t worldLayers, Layer spark){
    if(!spark || count>=N || count>=limit || worldLayers>count)return false;
    for(uint32_t i=count;i>worldLayers;--i)layers[i]=layers[i-1];
    layers[worldLayers]=spark;
    ++count;
    return true;
}
struct Contact {uint64_t surface=0;float point[3]{},normal[3]{},speed=0;bool known=false;float inwardWorldSpeed=0;};
struct Event {
    uint64_t id=0,issuedMs=0;
    uint32_t epoch=0,localOrigin=0;
    float point[3]{},normal[3]{},power=0,units=0;
};
static_assert(sizeof(Event)==56,"shared spark record");
inline bool sane(const Contact &c){
    float n=0;for(int k=0;k<3;++k){if(!std::isfinite(c.point[k]+c.normal[k]))return false;n+=c.normal[k]*c.normal[k];}
    return c.surface&&n>.98f&&n<1.02f&&std::isfinite(c.speed)&&c.speed>=0&&c.speed<=40;
}
class Gate {
    struct Seen {uint64_t id=0,last=0;};Seen seen[16]{};
    uint64_t epoch=0,item=0,last=0,serial=0;
public:
    void clear(){for(auto &s:seen)s={};epoch=item=last=0;}
    // Whole validated sample, including clear samples. Contact pressure, a
    // lost query, item/epoch changes and enable-in-contact never invent onset.
    bool step(uint64_t e,uint64_t held,uint64_t ns,bool verified,bool metal,
              const Contact *hits,unsigned count,Contact &out,uint64_t &eventId){
        out={};eventId=0;
        if(!verified||!metal||!e||!held||!ns||count>16||(count&&!hits)){clear();return false;}
        if(ns==last&&e==epoch&&held==item)return false;
        const bool continuous=e==epoch&&held==item&&ns>last&&ns-last<=250000000ull;
        if(!continuous){clear();epoch=e;item=held;}
        last=ns;
        for(auto &s:seen)if(s.id&&ns-s.last>75000000ull)s={};
        for(unsigned i=0;i<count;++i){
            const auto &h=hits[i];if(!sane(h))continue;
            Seen *slot=nullptr;
            for(auto &s:seen)if(s.id==h.surface){slot=&s;break;}
            const bool onset=!slot;
            if(!slot)for(auto &s:seen)if(!s.id){slot=&s;break;}
            if(!slot)continue;
            *slot={h.surface,ns};
            if(continuous&&onset&&h.known&&h.speed>=1.5f&&h.speed>out.speed)out=h;
        }
        if(!out.surface)return false;
        eventId=++serial;if(!eventId)eventId=++serial;return true;
    }
};
inline constexpr uint32_t bloodDurationMs=360;
inline bool live(const Event &e,uint64_t now,uint32_t epoch,uint32_t origin,uint32_t duration=260) {
    return e.id&&e.issuedMs&&now>=e.issuedMs&&now-e.issuedMs<duration&&
           e.epoch==epoch&&e.localOrigin==origin&&std::isfinite(e.units)&&e.units>0&&
           std::isfinite(e.power)&&e.power>0&&e.power<=1;
}
} // namespace world_spark_event
