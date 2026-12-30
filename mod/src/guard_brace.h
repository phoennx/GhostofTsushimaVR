#pragma once
#include "fbik.h"
#include "blade_clash_policy.h"
#include "fragment_data.h"

// A blocked hit can be confirmed while the defender is still winding up.
// Never replace that action or move a weapon socket to display the contact.
// The elbow can swivel about the shoulder-to-wrist axis with both endpoints
// pinned. Only skin joints between those endpoints are changed.
namespace guard_brace {
using blade_clash::Time;
using death_fx::Address;
using death_fx::Memory;
constexpr unsigned maxArm=48, maxRig=1024;
struct Arm {
    int shoulder=-1,elbow=-1,hand=-1;
    uint16_t joints[maxArm]{};
    unsigned n=0;
    bool bind(const death_fx::Rig& rig,const int16_t *parent,bool left) {
        using namespace death_fx;
        shoulder=rig.find(jointName(left?Part::LeftArm:Part::RightArm));
        elbow=rig.find(jointName(left?Part::Left:Part::Right));
        hand=rig.find(jointName(left?Part::LeftHand:Part::RightHand));
        if(shoulder<=0||elbow<=shoulder||hand<=elbow)return false;
        // Local scratch only. fbik::subtree's scratch belongs to Jin.
        uint8_t chain[maxRig]{};
        for(int j=shoulder;j<rig.count;++j){
            const int p=parent[j];
            if(j==elbow && chain[p]!=1)return false;
            if(j==hand && chain[p]!=2)return false;
            chain[j]=j==shoulder?1:j==elbow?2:j==hand?0:chain[p];
            if(!chain[j])continue;
            if(n==maxArm)return false;
            joints[n++]=uint16_t(j);
        }
        return true;
    }
    float swivel(float *pose,bool left,float amount,int &sign) const {
        const auto s=fbik::P(pose,shoulder),e=fbik::P(pose,elbow),w=fbik::P(pose,hand);
        float axis[3],upper[3],tangent[3];
        for(int k=0;k<3;++k){axis[k]=w[k]-s[k];upper[k]=e[k]-s[k];}
        const float reach=fbik::len3f(axis),arm=fbik::len3f(upper);
        if(!(reach>8.f && reach<105.f && arm>10.f && arm<65.f && amount>0.f && amount<=1.f))return 0;
        fbik::norm3(axis);fbik::cross3(axis,upper,tangent);
        const float radius=fbik::len3f(tangent);
        if(!(radius>2.f && radius<60.f))return 0;
        // Model +Y is left. Prefer an outward, upward brace. Use the
        // shoulder's actual position and never rotate a weapon or fingers.
        const float dir=(left?tangent[1]:-tangent[1])+.75f*tangent[2];
        if(!sign)sign=dir<0?-1:1;
        const float angle=float(sign)*amount*fminf(.46f,8.f/radius);
        const float pivot[]={s[0],s[1],s[2]};
        fbik::moveSet(pose,joints,int(n),fbik::axisAngle(axis,angle),pivot);
        return 2.f*radius*sinf(.5f*fabsf(angle));
    }
};
struct Rig {
    Arm arms[2]{};
    int count=0;
    Address definition=0,world=0;
    bool bind(const Memory& m,Address model,Address def) {
        death_fx::Rig rig{};
        int16_t parents[maxRig];
        const auto skeleton=m.pointer(def+0x190);
        if(!skeleton||!rig.load(m,def,model)||m.get<uint16_t>(skeleton+0xea)!=rig.count||
            !m.read(m.pointer(skeleton+0x48,2),parents,rig.count*sizeof(*parents))||parents[0]!=-1)return false;
        for(int j=1;j<rig.count;++j)if(parents[j]<0||parents[j]>=j)return false;
        arms[0]=Arm{};arms[1]=Arm{};
        if(!arms[0].bind(rig,parents,true)||!arms[1].bind(rig,parents,false))return false;
        for(unsigned a=0;a<arms[0].n;++a)for(unsigned b=0;b<arms[1].n;++b)
            if(arms[0].joints[a]==arms[1].joints[b])return false;
        definition=m.pointer(model+0x28);
        world=rig.pose;count=rig.count;
        return definition && world;
    }
};

enum class Intent { Windup, Missing, Monitor, Passive };
constexpr Time probeMs=52, riseMs=46, fallMs=100;
struct Motion {
    // Positions relative to the shoulders reject root translation.
    float from[12]{};
    bool sampled=false;
    bool read(const Rig& rig,const float* pose,float &distance) {
        for(int i=0;i<2;++i){
            auto &a=rig.arms[i];
            const auto s=fbik::P(pose,a.shoulder);
            for(int q=0;q<2;++q){
                const auto p=fbik::P(pose,q?a.hand:a.elbow);
                float ds=0;
                for(int k=0;k<3;++k){
                    auto &start=from[6*i+3*q+k];
                    const auto v=p[k]-s[k];
                    if(!std::isfinite(v)||fabsf(v)>120.f)return false;
                    if(!sampled)start=v;
                    ds+=(v-start)*(v-start);
                }
                distance=fmaxf(distance,sqrtf(ds));
            }
        }
        sampled=true;
        return true;
    }
};
// A frozen job may return a result from the preceding render, including
// our overlay. Rebase only if ALL affected rows are byte-identical. Never
// derive a new offset by integrating a previously edited elbow.
struct Palette {
    const float *buffer=nullptr;
    struct Pair {float raw[16],drawn[16];};
    Pair row[2][maxArm]{};
    void begin(const Rig &rig,float *pose){
        bool same=buffer==pose;
        for(int i=0;same&&i<2;++i){
            const auto &a=rig.arms[i];
            for(unsigned j=0;j<a.n;++j){
                if(memcmp(pose+16*a.joints[j],row[i][j].drawn,64)){same=false;break;}
            }
        }
        for(int i=0;i<2;++i){
            const auto &a=rig.arms[i];
            for(unsigned j=0;j<a.n;++j){
                float *p=pose+16*a.joints[j];
                if(same)memcpy(p,row[i][j].raw,64);
                else memcpy(row[i][j].raw,p,64);
            }
        }
        buffer=nullptr;
    }
    void end(const Rig &rig,const float *pose){
        for(int i=0;i<2;++i){
            const auto &a=rig.arms[i];
            for(unsigned j=0;j<a.n;++j)memcpy(row[i][j].drawn,pose+16*a.joints[j],64);
        }
        buffer=pose;
    }
};
inline float curve(Time age){
    if(age>=riseMs+fallMs)return 0;
    const float x=age<riseMs?float(age)/riseMs:1.f-float(age-riseMs)/fallMs;
    return x*x*(3.f-2.f*x);
}
}
