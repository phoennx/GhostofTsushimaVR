#pragma once
#include "avatar_rig.h"
#include "contact_constraints.h"
#include <cstdint>
#include <cstring>

// The fall/landing transition can publish an impossible skin palette for
// one simulation sample. Preserve a MODEL pose only, never an actor transform,
// a camera, a physics query or an attack. A real teleport severs continuity.
namespace pose_discontinuity {
using namespace contact_constraints;
struct Sample {
    avatar_rig::Owner owner{};
    unsigned scene=0,origin=0;
    uint64_t sample=0;
    bool support=false;
    V node{},input{},target{},hand{};  // cm, last two relative to the rig
    float yaw=0;
    int mode=-1;
};
struct History {
    static constexpr int joints=655;
    Sample prev{};
    uint64_t held=0;
    float palette[joints*16]{};
    void clear(){prev={};held=0;}
    bool repair(const Sample& p,float* pose,float& correction){
        correction=0;
        if(!pose || !p.owner.valid() || p.owner.joints!=joints || !p.sample ||
           !finite(p.node)||!finite(p.input)||!finite(p.target)||!finite(p.hand)||!std::isfinite(p.yaw)){
            clear();return false;
        }
        const bool same=prev.owner.matches(p.owner)&&prev.scene==p.scene&&prev.origin==p.origin&&
            p.support==prev.support&&p.sample>=prev.sample&&p.sample-prev.sample<=100000000ull&&
            length(sub(p.node,prev.node))<=150.f;
        const float error=length(sub(p.hand,p.target));
        // A new owner or a second bad sample cannot inherit this frame.
        // Repeated jobs for the same display pair may reuse the same repair.
        if(same && (p.mode==2||p.mode==3) && (!held||held==p.sample) &&
           error>150.f && length(sub(p.hand,prev.hand))>150.f &&
           length(sub(p.input,prev.input))<15.f && length(sub(p.target,prev.target))<30.f) {
            std::memcpy(pose,palette,sizeof palette);
            correction=prev.yaw-p.yaw;held=p.sample;return true;
        }
        if(error>45.f || length(p.target)>300.f || length(p.hand)>300.f ||
           (p.mode!=0 && p.mode!=1 && p.mode!=2 && p.mode!=3 && p.mode!=16)){
            clear();return false;
        }
        prev=p;held=0;
        std::memcpy(palette,pose,sizeof palette);
        return false;
    }
};
}
