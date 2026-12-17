#pragma once
#include <cstdio>
#include "contact_items.h"

// The visual blade has already been placed for this animation job.
// Target the measured handle on that exact model, before the existing rigid
// grasp goes through scenery contact, recoil, and the stereo copy.
namespace support_pose {
using contact_constraints::V;
using contact_constraints::add;
using contact_constraints::sub;
using contact_constraints::mul;
using contact_constraints::dot;
using contact_constraints::length;
using contact_constraints::finite;
inline V vec(const float *p){return {p[0],p[1],p[2]};}
inline V point(const fing::Aff& model,V p){
    return {model.t[0]+model.R[0]*p.x+model.R[1]*p.y+model.R[2]*p.z,
            model.t[1]+model.R[3]*p.x+model.R[4]*p.y+model.R[5]*p.z,
            model.t[2]+model.R[6]*p.x+model.R[7]*p.y+model.R[8]*p.z};
}
struct Seat {
    V center{},axis{};
    float gap=0;
    // While returning, the final mesh already includes the entry pivot,
    // return ease and this job's moving socket. Keep the configured fist
    // distance from its guard. Only the wrist is corrected, never the rail.
    bool primary(const fing::Aff& model,float fromGuardCm,float cm) {
        const V a=point(model,contact_items::adultGripStart),b=point(model,contact_items::adultGripEnd);
        const V guard=point(model,contact_items::adultSteelGuard),span=sub(b,a);
        const float size=length(span);
        if(!(size>.001f && cm>0.f && std::isfinite(size) && std::isfinite(cm) &&
             std::isfinite(fromGuardCm) && fromGuardCm>0.f && finite(guard)))return false;
        axis=mul(span,1.f/size);
        gap=dot(sub(guard,a),axis)+fromGuardCm*cm;
        if(!(gap>=0.f && gap<=size))return false;
        center=add(a,mul(axis,gap));
        return finite(center);
    }
    bool set(const fing::Aff& model,V primary,float gapCm,float cm) {
        const V a=point(model,contact_items::adultGripStart),b=point(model,contact_items::adultGripEnd);
        const V span=sub(b,a);
        const float size=length(span);
        if(!(size>0 && cm>0 && std::isfinite(size) && std::isfinite(cm) &&
             std::isfinite(gapCm) && finite(primary)))return false;
        axis=mul(span,1.f/size);
        const float owner=dot(sub(primary,a),axis);
        // Calibration is independent of mesh dimensions. Stay on the mesh at
        // different world scales without moving the primary hand or the item.
        if(owner < -.12f*size || owner > .82f*size ||
           length(sub(primary,add(a,mul(axis,owner))))>.26f*size)return false;
        gap=std::min(std::clamp(gapCm,8.f,14.f)*cm,.92f*size-owner);
        center=add(a,mul(axis,owner+gap));
        return finite(center) && gap>0;
    }
};

// Fix residual error with a second IK pass for this arm only. Keep the already
// posed fingers and authored wrist roll. Never move the sword, root, other arm,
// camera or tracked input. The elbow remains connected through the whole fit.
inline bool seatArm(float *pose,int count,const fbik::Arm& arm,const Seat& seat,
                    float *fist,float *channel,float bodyYaw,float blend,int side=0) {
    if(side<0 || side>1 || !pose || !arm.frame || arm.hand<0 || arm.hand>=count || arm.el<0 || arm.el>=count ||
       arm.sh<0 || arm.sh>=count || arm.clav<0 || arm.clav>=count || !(blend>0.f) ||
       !std::isfinite(bodyYaw) || !std::isfinite(blend))return false;
    const V hand=vec(fist),dir=vec(channel),shift=sub(seat.center,hand);
    const float err=length(shift), cos=dot(dir,seat.axis);
    if(!finite(shift)||!std::isfinite(cos)||!finite(dir)||!(std::fabs(dot(dir,dir)-1.f)<.001f) ||
       !(std::fabs(dot(seat.axis,seat.axis)-1.f)<.001f) ||
       (err<.06f && std::fabs(cos)>.99995f))return false;
    const float *p=pose+16*size_t(arm.hand);
    const V wrist=vec(p+12),elbow=vec(fbik::P(pose,arm.el)),shoulder=vec(fbik::P(pose,arm.sh));
    const float reach=length(sub(shoulder,elbow))+length(sub(elbow,wrist));
    if(!(reach>0 && std::isfinite(reach)) || err>(side==1?.99f:.68f)*reach ||
       length(sub(hand,wrist))>.38f*reach)return false;
    const float w=std::min(1.f,blend);
    const V axis=mul(seat.axis,cos<0.f?-1.f:1.f);
    const float to[3]={axis.x,axis.y,axis.z};
    auto turn=fbik::arc(channel,to);
    if(w<1.f)turn=fbik::scaled(turn,w);
    const auto rotate=[&](V v){
        float in[]={v.x,v.y,v.z},out[3];fbik::rotv(turn,in,out);return vec(out);
    };
    const V goal=add(add(hand,mul(shift,w)),rotate(sub(wrist,hand)));
    if(!finite(goal))return false;
    fbik::Target target{};target.orient=true;
    const auto before=fing::fromPose(p);
    const auto frame=[&](const float* local){
        return rotate(sub(point(before,vec(local)),wrist));
    };
    const V fingers=frame(arm.fl),thumb=frame(arm.tl);
    if(!finite(fingers)||!finite(thumb)||length(fingers)<.1f||length(thumb)<.1f)return false;
    for(int k=0;k<3;k++){target.pos[k]=goal[k];target.fing[k]=fingers[k];target.thumb[k]=thumb[k];}
    fbik::Params params;
    params.bodyYaw=bodyYaw;params.clavMaxDeg=0;params.twist=0;
    // The original arm has already shrugged and stretched. Allow just the
    // remaining bounded distance to this held socket on a cross-body swing.
    params.stretch=.35f;
    const float oldStretch=fbik::lastStretchCm[side];
    fbik::solveArm(pose,arm,side,target,1.f,params);
    fbik::lastStretchCm[side]+=oldStretch;
    // Update diagnostics from the result actually reached, including any
    // remaining reach limit. Do not feed the socket back as controller input.
    fing::Aff inv;
    if(fing::inv(before,inv)){
        const auto delta=fing::mul(fing::fromPose(p),inv);
        const V center=point(delta,hand),direction=sub(point(delta,dir),vec(delta.t));
        for(int k=0;k<3;k++){fist[k]=center[k];channel[k]=direction[k];}
        fbik::norm3(channel);
    }
    return true;
}
}
