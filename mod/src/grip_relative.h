#pragma once
#include <cmath>
#include <cstring>
namespace grip_relative {
struct Trim { float pitch=0,yaw=0,roll=0,back=0,up=0,side=0; };
// The reference is the rig used to calibrate the shipped item poses. Never
// derive a missing reference from the player's current wrist. That cancels
// the player's entire correction whenever a partial profile is reloaded.
inline constexpr Trim reference{20,10,-10,6,5,-1};
struct Calibration { Trim current,base; bool relative; };
template<class Reader> inline Calibration readCalibration(const Reader &read) {
    auto trim=[&](bool base) {
        return Trim{
            read(base?L"grip_base_pitch_deg":L"fp_hand_pitch_deg",reference.pitch,-180,180),
            read(base?L"grip_base_yaw_deg":L"fp_hand_yaw_deg",reference.yaw,-180,180),
            read(base?L"grip_base_roll_deg":L"fp_hand_roll_deg",reference.roll,-180,180),
            read(base?L"grip_base_back_cm":L"fp_hand_back_cm",reference.back,-15,20),
            read(base?L"grip_base_up_cm":L"fp_hand_up_cm",reference.up,-15,15),
            read(base?L"grip_base_side_cm":L"fp_hand_side_cm",reference.side,-15,15)};
    };
    return {trim(false),trim(true),read(L"grip_relative",1,0,1)!=0};
}

struct Q { float x=0,y=0,z=0,w=1; };
inline Q mul(Q a,Q b) { return {a.w*b.x+a.x*b.w+a.y*b.z-a.z*b.y,a.w*b.y-a.x*b.z+a.y*b.w+a.z*b.x,a.w*b.z+a.x*b.y-a.y*b.x+a.z*b.w,a.w*b.w-a.x*b.x-a.y*b.y-a.z*b.z}; }
inline Q inv(Q a) { return {-a.x,-a.y,-a.z,a.w}; }
inline void rotate(Q q,const float *v,float *out) { Q r=mul(mul(q,{v[0],v[1],v[2],0}),inv(q));out[0]=r.x;out[1]=r.y;out[2]=r.z; }
inline Q axis(float x,float y,float z,float deg) { float a=deg*.00872664626f,s=std::sin(a);return {x*s,y*s,z*s,std::cos(a)}; }
inline Q rotation(const Trim &t,int hand) { const float mirror=hand?-1.f:1.f;return mul(axis(0,0,-1,t.roll*mirror),mul(axis(0,1,0,t.yaw*mirror),axis(-1,0,0,t.pitch))); }
inline void offset(const Trim &t,int hand,float *out) { const float p[3]={(hand?1.f:-1.f)*t.up*.01f,-t.side*.01f,t.back*.01f};rotate(rotation(t,hand),p,out); }
// Changes to the bare wrist transform are composed on top of every existing
// item calibration. Equal trims are an exact no-op, preserving migration poses.
template<class Hand> inline void adjust(Hand &h,int side,const Trim &base,const Trim &current) {
    if(base.pitch==current.pitch&&base.yaw==current.yaw&&base.roll==current.roll&&base.back==current.back&&base.up==current.up&&base.side==current.side)return;
    const Q delta=mul(rotation(current,side),inv(rotation(base,side)));
    float b[3],c[3],rb[3];offset(base,side,b);offset(current,side,c);rotate(delta,b,rb);
    float tr[3];for(int k=0;k<3;++k)tr[k]=c[k]-rb[k];
    Q raw{h.grip.q[0],h.grip.q[1],h.grip.q[2],h.grip.q[3]},world=mul(mul(raw,delta),inv(raw));
    float shift[3],old[3];rotate(raw,tr,shift);std::memcpy(old,h.grip.p,12);
    Q grip=mul(raw,delta),aim=mul(world,{h.aim.q[0],h.aim.q[1],h.aim.q[2],h.aim.q[3]});
    float rel[3],r[3];for(int k=0;k<3;++k)rel[k]=h.aim.p[k]-old[k];rotate(world,rel,r);
    for(int k=0;k<3;++k){h.grip.p[k]=old[k]+shift[k];h.aim.p[k]=h.grip.p[k]+r[k];}
    const float gq[4]={grip.x,grip.y,grip.z,grip.w},aq[4]={aim.x,aim.y,aim.z,aim.w};std::memcpy(h.grip.q,gq,16);std::memcpy(h.aim.q,aq,16);
}
}
