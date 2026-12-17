#pragma once
#include "contact_constraints.h"

// Continuous volume tests, in metres. These are independent of the native
// scene adapter: a passing fixture is not evidence that game geometry was found.
namespace contact_geometry {
using namespace contact_constraints;
enum class Status { Miss,Hit,Invalid };
struct Touch { float fraction=1;V point{},normal{}; unsigned triangleIndex=~0u,sourcePlane=~0u; };
inline V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline double preciseDot(V a,V b){return double(a.x)*b.x+double(a.y)*b.y+double(a.z)*b.z;}
inline V closestSegment(V p,V a,V b){
    const auto ba=sub(b,a);const float q=dot(ba,ba);
    return q>1e-12f?add(a,mul(ba,std::clamp(dot(sub(p,a),ba)/q,0.f,1.f))):a;
}
inline bool normal(V d,V &out){const float q=dot(d,d);if(!finite(d)||!std::isfinite(q)||q<1e-12f)return false;out=mul(d,1/std::sqrt(q));return true;}
inline bool root(double a,double b,double c,float &t){
    // a*t*t + 2*b*t + c; first entry only, within this one segment.
    if(!(a>1e-14f))return false;
    const double disc=b*b-a*c;if(disc<0)return false;
    const double value=(-b-std::sqrt(disc))/a;
    if(value<0||value>1)return false;t=float(value);return true;
}
inline Status sphere(V from,V to,float radius,V center,float obstacleRadius,Touch &out){
    out={};
    if(!finite(from)||!finite(to)||!finite(center)||!std::isfinite(radius)||!std::isfinite(obstacleRadius)||radius<=0||obstacleRadius<0)return Status::Invalid;
    const double r=double(radius)+obstacleRadius;const V o=sub(from,center),d=sub(to,from);float t=0;
    if(preciseDot(o,o)>r*r&&!root(preciseDot(d,d),preciseDot(o,d),preciseDot(o,o)-r*r,t))return Status::Miss;
    const V at=add(from,mul(d,t));V n;
    if(!normal(sub(at,center),n)&&!normal(mul(d,-1),n))return Status::Invalid;
    out={t,add(center,mul(n,obstacleRadius)),n};return Status::Hit;
}
// Conservative reject for two complete swept segments. The extra margin
// covers sub-millimetre contact tolerances and roundoff at world coordinates.
// All comparisons here can only return a miss. Never skip validation of
// invalid data, uncertain contact, or any part of the moving interval.
inline bool separatedAxis(float a,float b,float c,float d,float pad) {
    return std::max(a,b)+pad<std::min(c,d) || std::max(c,d)+pad<std::min(a,b);
}
inline bool apart(V from,V to,V a,V b,float pad,V width={}) {
    return separatedAxis(from.x,to.x,a.x,b.x,pad+std::fabs(width.x)) ||
           separatedAxis(from.y,to.y,a.y,b.y,pad+std::fabs(width.y)) ||
           separatedAxis(from.z,to.z,a.z,b.z,pad+std::fabs(width.z));
}
inline Status capsule(V from,V to,float radius,V a,V b,float obstacleRadius,Touch &out){
    out={};
    if(!finite(from)||!finite(to)||!finite(a)||!finite(b)||!std::isfinite(radius)||!std::isfinite(obstacleRadius)||radius<=0||obstacleRadius<0)return Status::Invalid;
    if(apart(from,to,a,b,radius+obstacleRadius+.001f) &&
       dot(from,from)+dot(to,to)+dot(a,a)+dot(b,b)<4096.f)return Status::Miss;
    const V ba=sub(b,a),oa=sub(from,a),d=sub(to,from);const double bb=preciseDot(ba,ba),r=double(radius)+obstacleRadius;
    if(bb<1e-12f)return sphere(from,to,radius,a,obstacleRadius,out);
    const auto nearest=closestSegment(from,a,b);V n;
    if(dot(sub(from,nearest),sub(from,nearest))<=r*r){
        if(!normal(sub(from,nearest),n)&&!normal(mul(d,-1),n))return Status::Invalid;
        out={0,add(nearest,mul(n,obstacleRadius)),n};return Status::Hit;
    }
    bool hit=false;Touch best{};
    const double bd=preciseDot(ba,d),bo=preciseDot(ba,oa);
    float t;
    if(root(bb*preciseDot(d,d)-bd*bd,bb*preciseDot(oa,d)-bo*bd,bb*preciseDot(oa,oa)-bo*bo-r*r*bb,t)){
        const double y=bo+t*bd;
        if(y>=0&&y<=bb){const auto at=add(from,mul(d,t)),axis=add(a,mul(ba,y/bb));
            if(!normal(sub(at,axis),n))return Status::Invalid;
            best={t,add(axis,mul(n,obstacleRadius)),n};hit=true;}
    }
    for(const auto end:{a,b}){
        Touch cap;const auto status=sphere(from,to,radius,end,obstacleRadius,cap);
        if(status==Status::Invalid)return status;
        if(status==Status::Hit&&(!hit||cap.fraction<best.fraction)){best=cap;hit=true;}
    }
    if(hit){out=best;return Status::Hit;}return Status::Miss;
}
inline V closestTriangle(V p,V a,V b,V c){
    // Long, narrow native wall faces lose their barycentric denominator in
    // float precision. Compute the region tests/weights in double; widening a
    // hit tolerance instead would turn near-edge misses into false impacts.
    const V ab=sub(b,a),ac=sub(c,a),ap=sub(p,a);const double d1=preciseDot(ab,ap),d2=preciseDot(ac,ap);
    if(d1<=0&&d2<=0)return a;
    const V bp=sub(p,b);const double d3=preciseDot(ab,bp),d4=preciseDot(ac,bp);
    if(d3>=0&&d4<=d3)return b;
    const double vc=d1*d4-d3*d2;
    if(vc<=0&&d1>=0&&d3<=0)return add(a,mul(ab,d1/(d1-d3)));
    const V cp=sub(p,c);const double d5=preciseDot(ab,cp),d6=preciseDot(ac,cp);
    if(d6>=0&&d5<=d6)return c;
    const double vb=d5*d2-d1*d6;
    if(vb<=0&&d2>=0&&d6<=0)return add(a,mul(ac,d2/(d2-d6)));
    const double va=d3*d6-d5*d4;
    if(va<=0&&d4-d3>=0&&d5-d6>=0)return add(b,mul(sub(c,b),(d4-d3)/((d4-d3)+(d5-d6))));
    const double inv=1/(va+vb+vc);return add(a,add(mul(ab,float(vb*inv)),mul(ac,float(vc*inv))));
}
inline Status triangleLocal(V from,V to,float radius,V a,V b,V c,Touch &out){
    out={};
    if(!finite(from)||!finite(to)||!finite(a)||!finite(b)||!finite(c)||!std::isfinite(radius)||radius<=0)return Status::Invalid;
    V face;const bool hasFace=normal(cross(sub(b,a),sub(c,a)),face);const V d=sub(to,from);
    bool hit=false;Touch best{};
    if(hasFace){
        const V nearest=closestTriangle(from,a,b,c);V n;
        if(dot(sub(from,nearest),sub(from,nearest))<=radius*radius){
            if(!normal(sub(from,nearest),n))n=dot(d,face)>0?mul(face,-1):face;
            out={0,nearest,n};return Status::Hit;
        }
        const float dist=dot(sub(from,a),face),speed=dot(d,face);
        if(std::fabs(speed)>1e-10f)for(float side:{-1.f,1.f}){
            const float t=(side*radius-dist)/speed;
            if(t<0||t>1||side*speed>=0)continue;
            const V n=mul(face,side),point=sub(add(from,mul(d,t)),mul(n,radius));
            const V q=closestTriangle(point,a,b,c);
            if(dot(sub(q,point),sub(q,point))<1e-10f&&(!hit||t<best.fraction)){best={t,point,n};hit=true;}
        }
    }
    const V vertices[]={a,b,c};
    for(unsigned i=0;i<3;++i){
        Touch edge;const auto status=capsule(from,to,radius,vertices[i],vertices[(i+1)%3],0,edge);
        if(status==Status::Invalid)return status;
        if(status==Status::Hit&&(!hit||edge.fraction<best.fraction)){best=edge;hit=true;}
    }
    if(hit){out=best;return Status::Hit;}return Status::Miss;
}
inline Status triangle(V from,V to,float radius,V a,V b,V c,Touch &out){
    // Keep the face/barycentric calculations near zero. Reconstructing the
    // intermediate projected point at a distant world origin can round it off
    // the triangle plane and turn a face hit into a false miss.
    const auto status=triangleLocal({},sub(to,from),radius,sub(a,from),sub(b,from),sub(c,from),out);
    if(status==Status::Hit)out.point=add(out.point,from);
    return status;
}
inline Status roundedPanel(V from,V to,float radius,V a,V b,V halfWidth,float skin,Touch &out){
    if(dot(halfWidth,halfWidth)==0)return capsule(from,to,radius,a,b,skin,out);
    // Fast path only for conventional, finite local coordinates. Include
    // the absolute projection of both panel edges on each axis.
    const float reach=radius+skin;
    if(reach>0 && apart(from,to,a,b,reach+.001f,halfWidth) &&
       dot(from,from)+dot(to,to)+dot(a,a)+dot(b,b)+dot(halfWidth,halfWidth)<4096.f)
        return Status::Miss;
    const V p=sub(a,halfWidth),q=add(a,halfWidth),r=add(b,halfWidth),s=sub(b,halfWidth);
    Touch first,second;
    const auto one=triangle(from,to,radius+skin,p,q,r,first),two=triangle(from,to,radius+skin,p,r,s,second);
    if(one==Status::Invalid||two==Status::Invalid)return Status::Invalid;
    if(one!=Status::Hit && two!=Status::Hit)return Status::Miss;
    out=(two!=Status::Hit||(one==Status::Hit&&first.fraction<=second.fraction))?first:second;
    out.point=add(out.point,mul(out.normal,skin));return Status::Hit;
}
}
