// Read named enemy joints only. A missing model, replacement rig or bad
// current pose leaves the usual upright or downed target unchanged.
#pragma once
#include "fragment_data.h"

namespace lean_contact {
using death_fx::Address;
using death_fx::Hash;
using death_fx::Memory;
using death_fx::name;
using melee::V3;
using melee::sub;
using melee::len;

struct Binding {
    static constexpr Hash keys[]={name("c_hips"),name("c_spine2"),name("c_neck"),name("c_head")};
    Address skeleton=0,rig=0,names=0;
    int count=0;
    int index[4]{};
    // The upper-arm origins are the shoulder sockets. The moving elbow,
    // hand, weapon and clothing are deliberately not hurt surfaces.
    static constexpr Hash sockets[]={name("l_arm"),name("r_arm")};
    int shoulder[2]{};
    bool ready=false;

    // A model can share a layout with another actor. Cache only the name
    // lookup on this thread. Bone positions and actor pointers never persist.
    bool bind(const Memory& m,Address def,Address model,Address pose,int size){
        const auto s=m.pointer(def+0x190);
        const auto r=s?m.pointer(s+0x18):0;
        const auto n=r?m.pointer(r+0x20):0;
        if(!n || size<64 || size>1024 || m.number(r+0x18)!=size)return false;
        if(skeleton==s && rig==r && names==n && count==size){
            if(!ready)return false;
            for(int i=0;i<4;++i)
                if(m.get<Hash>(n+8*index[i])!=keys[i]){*this={};return false;}
            return true;
        }
        death_fx::Rig layout;
        if(!layout.load(m,def,model) || layout.pose!=pose || layout.count!=size ||
           m.pointer(r+0x20)!=n || m.pointer(s+0x18)!=r || m.pointer(def+0x190)!=s)return false;
        skeleton=s;rig=r;names=n;count=size;
        ready=false;
        for(int i=0;i<4;++i){
            const int joint=layout.find(keys[i]);
            if(joint<1 || (i && joint<=index[i-1]))return false;
            for(int k=joint+1;k<count;++k)if(layout.hashes[k]==keys[i])return false;
            index[i]=joint;
        }
        for(int side=0;side<2;++side){
            const int joint=layout.find(sockets[side]);
            shoulder[side]=joint>0?joint:0;
            for(int k=joint+1;joint>0 && k<count;++k)
                if(layout.hashes[k]==sockets[side]){shoulder[side]=0;break;}
        }
        ready=true;
        return true;
    }
};

// Model allocations may all have identical low address bits. An
// associative layout table avoids re-scanning the same two rigs on
// every tick of a group fight, without storing any native pose.
struct Table {
    struct Item { Address definition=0;Binding binding{}; };
    Item entries[melee::shapeLimit]{};
    unsigned next=0;
    Binding& get(Address def){
        for(auto& e:entries)if(def==e.definition)return e.binding;
        auto& e=entries[next++%melee::shapeLimit];
        e={};e.definition=def;return e.binding;
    }
};

inline melee::Lean sample(Binding& cache,const Memory& m,Address def,Address model,
                          V3 root,float units){
    if(!def || !model || !(units>0))return {};
    const auto pose=m.pointer(model+0x278);
    const auto count=m.number(model+0x280);
    if(!pose || count<=64 || count>1025 || !cache.bind(m,def,model,pose,count-1))return {};
    V3 point[4];
    const float cm=.01f*units;
    for(int i=0;i<4;++i){
        if(!m.read(pose+64*(cache.index[i]+1)+48,&point[i],sizeof(V3)))return {};
        const auto p=sub(point[i],root);
        if(!(p.z>=42*cm && p.z<=207*cm && p.x*p.x+p.y*p.y<=14400*cm*cm))return {};
    }
    const auto delta=sub(point[3],point[0]);
    const auto bend=sub(point[2],point[0]);
    const float base=len(sub(point[1],point[0])),torso=len(sub(point[2],point[1]));
    const float neck=len(sub(point[3],point[2]));
    if(!(base>=8*cm && base<=55*cm && torso>=8*cm && torso<=54*cm &&
         neck>=5*cm && neck<=32*cm && len(bend)>=28*cm && len(bend)<=84*cm &&
         len(delta)<=106*cm && melee::dot(bend,delta)>0))return {};
    melee::Lean out{point[1],point[2],point[3],cache.names,cm};
    out.model=model;
    out.upright=bend.x*bend.x+bend.y*bend.y<25*25*cm*cm ||
                delta.x*delta.x+delta.y*delta.y<35*35*cm*cm;
    V3 socket[2]{};
    auto locate=[&](int side){
        const int i=cache.shoulder[side];
        if(!i || m.get<Hash>(cache.names+8*i)!=Binding::sockets[side] ||
           !m.read(pose+64*(i+1)+48,&socket[side],sizeof(V3)))return false;
        const auto r=sub(socket[side],root);
        const auto size=len(sub(socket[side],point[2]));
        return r.z>=65*cm && r.z<=195*cm && r.x*r.x+r.y*r.y<=14400*cm*cm &&
               size>=10*cm && size<=40*cm;
    };
    if(locate(0) && locate(1)){
        const float span=len(sub(socket[0],socket[1]));
        const auto center=melee::mul(melee::add(socket[0],socket[1]),.5f);
        if(span>=24*cm && span<=66*cm && len(sub(center,point[2]))<=22*cm){
            out.left=socket[0];out.right=socket[1];out.sockets=true;
        }
    }
    if(m.pointer(model+0x278)!=pose || m.number(model+0x280)!=count ||
       (out.upright && !out.sockets))return {};
    return out;
}
} // namespace lean_contact
