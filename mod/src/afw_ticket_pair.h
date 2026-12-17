#pragma once
#include <cmath>
#include <cstring>
#include "gotvr_shared.h"

namespace afw_ticket_pair {
// A fixed pair of source pixels should produce the same stereo geometry on
// repeat presents. Re-deriving IPD and cant from a newer predicted head pose
// introduces float jitter, invalidating the exact AFW resolve-cache key.
// Store the actual locate target separately from the display time of the
// frame that issued it. A subsequent lead correction cannot recover either.
struct Time {
    int64_t display{},target{};
    uint32_t generation{},epoch{};
};
struct Pair {
    uint32_t ticket{},origin{};
    Time time{};
    GvPose eye[2]{};
    float fov[2][4]{};
};
struct History {
    // Turbo can publish the early locate and then refresh it under the same
    // ticket. Either sample may already have been consumed by the renderer.
    struct Slot { Pair current{},early{}; };
    Slot pairs[128]{};
    void publish(uint32_t ticket,uint32_t origin,const GvPose (&eye)[2],const float (&fov)[2][4],Time time={}) {
        if(!ticket)return;
        Slot& slot=pairs[ticket&127];
        Pair& p=slot.current;
        if(p.ticket==ticket && p.origin==origin)slot.early=p;
        else slot.early.ticket=0;
        p.ticket=ticket; p.origin=origin; p.time=time;
        std::memcpy(p.eye,eye,sizeof p.eye); std::memcpy(p.fov,fov,sizeof p.fov);
    }
    // The ticket owns timing even when the game levels roll or rebases
    // the image. Only a same-ticket Turbo refresh with a different time
    // needs an exact raw eye to disambiguate the two publications.
    const Time* timing(uint32_t ticket,uint32_t origin,int a,const GvPose& raw) const {
        const Slot& s=pairs[ticket&127];
        if(!ticket || unsigned(a)>=2 || s.current.ticket!=ticket || s.current.origin!=origin)return nullptr;
        const auto& t=s.current.time;
        if(s.early.ticket!=ticket || (t.display==s.early.time.display && t.target==s.early.time.target &&
            t.generation==s.early.time.generation && t.epoch==s.early.time.epoch))return &t;
        const bool first=!std::memcmp(&raw,&s.early.eye[a],sizeof raw);
        const bool last=!std::memcmp(&raw,&s.current.eye[a],sizeof raw);
        if(first==last)return nullptr;
        return first ? &s.early.time : &t;
    }
    const Pair* find(uint32_t ticket,uint32_t origin,int a,const GvPose& raw,const float* currentFov) const {
        const Slot& slot=pairs[ticket&127];
        if(!ticket || unsigned(a)>=2 || slot.current.ticket!=ticket || slot.current.origin!=origin)return nullptr;
        auto matches=[&](const Pair& p) {
            return !std::memcmp(&raw,&p.eye[a],sizeof raw) &&
                   !std::memcmp(currentFov,p.fov[1-a],sizeof p.fov[0]);
        };
        if(matches(slot.current))return &slot.current;
        return slot.early.ticket==ticket && matches(slot.early) ? &slot.early : nullptr;
    }
};

// Refuse runtime changes to optical geometry. Bound the worst projected
// change at the near plane, including asymmetric/canted views. Always compare
// against the original ticket, never against the preceding repeat.
inline bool subpixel(const GvPose& issued,const GvPose& live,const float* fov,float nearM,
                     uint32_t width,uint32_t height) {
    if(!(nearM>0 && nearM<=1) || !width || !height)return false;
    double d2=0,q2=0,dot=0,aa=0,bb=0;
    for(int i=0;i<3;i++){const double d=double(issued.p[i])-live.p[i];d2+=d*d;}
    for(int i=0;i<4;i++){
        const double a=issued.q[i],b=live.q[i];
        dot+=a*b;aa+=a*a;bb+=b*b;
    }
    if(!(std::abs(aa-1)<.0001 && std::abs(bb-1)<.0001))return false;
    for(int i=0;i<4;i++){
        const double d=double(issued.q[i])-(dot<0?-live.q[i]:live.q[i]); q2+=d*d;
    }
    double t[4];
    for(int i=0;i<4;i++) {
        if(!(std::abs(fov[i])<1.5707963f))return false;
        t[i]=std::tan(double(fov[i]));
    }
    if(!(t[1]>t[0] && t[2]>t[3]))return false;
    const double x=std::fmax(std::abs(t[0]),std::abs(t[1]));
    const double y=std::fmax(std::abs(t[2]),std::abs(t[3]));
    const double scale=std::fmax(width/(t[1]-t[0]),height/(t[2]-t[3]));
    // A quaternion chord bounds the vector rotation by twice the chord.
    const double eps=std::sqrt(d2)/nearM+2.01*std::sqrt(q2*(1+x*x+y*y));
    return eps<1 && scale*(1+std::fmax(x,y))*eps/(1-eps)<.25;
}
}
