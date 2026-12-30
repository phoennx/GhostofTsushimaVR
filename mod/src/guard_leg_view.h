#pragma once
#include "fragment_data.h"
#include "impact_guard.h"

namespace guard_leg_view {
using death_fx::Address;
using death_fx::Memory;
using death_fx::Hash;
using death_fx::name;
using impact_guard::Feet;
using namespace melee;

// Only joint indices are cached. A different body, name table or reused
// allocation must still prove the binding on the current palette.
struct Table {
    struct Item { Address rig=0,names=0; int count=0,base[2]{}; };
    Item entries[8]{};
    unsigned cursor=0;
    static constexpr Hash chain[2][4]={
        {name("l_upleg"),name("l_leg"),name("l_foot"),name("l_ball")},
        {name("r_upleg"),name("r_leg"),name("r_foot"),name("r_ball")}
    };
    Item resolve(const Memory& m,Address def,Address model,Address pose,int count){
        if(!def)return {};
        const auto sk=m.pointer(def+0x190);
        const auto rig=sk?m.pointer(sk+0x18):0;
        const auto names=rig?m.pointer(rig+0x20):0;
        if(!names || m.number(rig+0x18)!=count)return {};
        for(auto& item:entries)if(item.rig==rig && item.names==names && item.count==count){
            for(int j=0;j<2;++j){
                Hash data[4]{};
                if(!m.read(names+8*item.base[j],data,sizeof(data)))return {};
                for(int n=0;n<4;++n)if(chain[j][n]!=data[n]){item={};return {};}
            }
            return item;
        }
        death_fx::Rig test;
        if(!test.load(m,def,model) || test.pose!=pose || test.count!=count ||
           m.pointer(def+0x190)!=sk || m.pointer(sk+0x18)!=rig || m.pointer(rig+0x20)!=names)return {};
        Item result{rig,names,count};
        for(int side=0;side<2;++side){
            const int j=test.find(chain[side][0]);
            if(j<=0 || j+3>=count)return {};
            for(int n=0;n<4;++n){
                if(test.hashes[j+n]!=chain[side][n])return {};
                for(int k=0;k<count;++k)if(k!=j+n && test.hashes[k]==chain[side][n])return {};
            }
            result.base[side]=j;
        }
        entries[cursor++%8]=result;
        return result;
    }
    Feet sample(const Memory& m,Address def,Address model,V3 root,float units){
        if(!def || !model || !(units>0))return {};
        const Address pose=m.pointer(model+0x278);
        const int count=m.number(model+0x280);
        if(!pose || count<65 || count>1025 || !blade_contact::sane(root))return {};
        const auto binding=resolve(m,def,model,pose,count-1);
        if(!binding.rig)return {};
        Feet out{model,binding.names};
        for(int side=0;side<2;++side){
            // Native pose includes a root transform before joint zero.
            float xyz[16*3+3];
            if(!m.read(pose+(binding.base[side]+1)*64+48,xyz,sizeof(xyz)))return {};
            V3 v[4]{};
            for(int n=0;n<4;++n){
                const auto a=xyz+16*n;
                v[n]={a[0],a[1],a[2]};
                if(!blade_contact::sane(v[n]) || !(len(sub(v[n],root))<2.25f*units))return {};
            }
            const float thigh=len(sub(v[0],v[1])),shin=len(sub(v[1],v[2])),boot=len(sub(v[2],v[3]));
            if(!(thigh>.22f*units && thigh<.75f*units && shin>.21f*units && shin<.75f*units &&
                 boot>.035f*units && boot<.40f*units))return {};
            out.leg[side]={v[0],v[1],v[2],v[3]};
        }
        // Reject a streaming swap during a guarded read, even if the new
        // skeleton happens to use the same count and world buffer.
        const auto skeleton=m.pointer(def+0x190);
        return skeleton && m.pointer(skeleton+0x18)==binding.rig &&
            m.pointer(binding.rig+0x20)==binding.names &&
            m.pointer(model+0x278)==pose && m.number(model+0x280)==count?out:Feet{};
    }
};
} // namespace guard_leg_view
