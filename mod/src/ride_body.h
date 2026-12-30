#pragma once
#include "ride_upright.h"
#include "spine_follow.h"

// Only the presented upper body follows the mounted eye. The game rides the
// pelvis, the camera rides the filtered anatomical neck, and the hands use
// their own tracking. None of those inputs comes from this correction.
namespace ride_body {
struct Fit {
    bool valid=false;
    float forward=0,left=0,drawForward=0,drawLeft=0;
};
struct Vec {
    float x,y,z;
    explicit Vec(const float *p):x(p[0]),y(p[1]),z(p[2]){}
    Vec(float a,float b,float c):x(a),y(b),z(c){}
    Vec operator+(Vec b)const{return {x+b.x,y+b.y,z+b.z};}
    Vec operator-(Vec b)const{return {x-b.x,y-b.y,z-b.z};}
    Vec operator*(float k)const{return {x*k,y*k,z*k};}
    float dot(Vec b)const{return x*b.x+y*b.y+z*b.z;}
    Vec cross(Vec b)const{return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x};}
    float length()const{return std::sqrt(dot(*this));}
    bool normalize(){
        const float l=length();
        if(!std::isfinite(l)||l<1.e-5f)return false;
        *this=*this*(1.f/l);
        return true;
    }
};

// Pivot the spine above the seat so the midpoint of the shoulders is behind
// the tracked eye by the rig's neutral head depth. Work in a horizontal plane
// normal to world up, expressed in the same model frame as the actual eye.
// A roll of the horse must not turn a change of eye height into a lateral move.
inline bool align(float *pose,const int16_t *parents,int count,int base,int shL,int shR,
                  int clavL,int clavR,const float *eye,const float *upAxis,float cm,
                  float behind,float weight,uint8_t *scratch,Fit &fit) {
    fit={};
    if(!pose||!parents||!eye||!upAxis||!scratch||base<0||base>=count||shL==shR||clavL==clavR||
       !(cm>0.f)||!std::isfinite(cm)||!(behind>0.f && behind<40.f*cm)||!(weight>0.f && weight<=1.f))
        return false;
    const int ids[]={shL,shR,clavL,clavR};
    for(int j:ids)if(j==base||!spine_follow::below(parents,count,base,j))return false;
    auto joint=[&](int j){return Vec(pose+16*j+12);};
    const Vec pivot=joint(base),mid=(joint(shL)+joint(shR))*.5f,center(eye);
    const float span=(joint(shL)-joint(shR)).length();
    Vec up(upAxis),line=joint(clavL)-joint(clavR);
    if(!(span>=10.f*cm && span<=65.f*cm)||!up.normalize()||up.z<.7f||!line.normalize())return false;
    Vec fwd=line.cross(up);
    if(!fwd.normalize())return false;
    const Vec side=up.cross(fwd);
    Vec from=mid-pivot;
    const float len=from.length();
    if(!(len>=20.f*cm && len<=85.f*cm)||!from.normalize()||from.dot(up)<.6f)return false;
    const Vec rel=mid-center;
    fit.forward=fit.drawForward=rel.dot(fwd);
    fit.left=fit.drawLeft=rel.dot(side);
    if(!(std::hypot(fit.forward,fit.left)<70.f*cm))return false;
    fit.valid=true;

    // A lean moves the shoulders about the seated waist. Limit both the
    // correction and the total incline so an extreme lean cannot fold the
    // rider or pull the lower torso off the horse. Keep full tracked motion.
    Vec move=(fwd*(-behind-fit.forward)-side*fit.left)*weight;
    const float dist=move.length();
    if(!(dist>.01f*cm))return false;
    if(dist>len*.5f)move=move*(len*.5f/dist);
    Vec flat=from-up*from.dot(up)+move*(1.f/len);
    const float reach=flat.length();
    if(reach>.70710678f)flat=flat*(.70710678f/reach);
    const Vec to=flat+up*std::sqrt(1.f-flat.dot(flat));

    // Rebuild the same left/right bearing about the new spine. Preserving
    // the angle between the spine and the clavicle line makes this one
    // rigid rotation, without undoing any part of the rider's yaw.
    const float along=from.dot(line),across=to.dot(side),height=to.dot(up);
    const float radius=std::hypot(across,height);
    if(!(std::fabs(along)<radius && radius>.5f))return false;
    const float roll=std::asin(along/radius)-std::atan2(across,height);
    if(!(std::fabs(roll)<1.3f))return false;
    const Vec newLine=side*std::cos(roll)+up*std::sin(roll);
    Vec x=from.cross(line),y=to.cross(newLine);
    if(!x.normalize()||!y.normalize())return false;
    const Vec oldSide=x.cross(from),newSide=y.cross(to);
    auto turn=[&](Vec v){return to*from.dot(v)+y*x.dot(v)+newSide*oldSide.dot(v);};
    const Vec a=turn({1,0,0}),b=turn({0,1,0}),c=turn({0,0,1});
    const float matrix[9]={a.x,b.x,c.x,a.y,b.y,c.y,a.z,b.z,c.z};
    const float origin[3]={pivot.x,pivot.y,pivot.z};
    if(!ride_upright::rotate(pose,parents,count,base,origin,matrix,scratch))return false;
    const Vec result=(joint(shL)+joint(shR))*.5f-center;
    fit.drawForward=result.dot(fwd);
    fit.drawLeft=result.dot(side);
    return true;
}
}
