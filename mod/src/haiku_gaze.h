#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

// The three native line markers and the script’s distance test share a single
// fixed, binocular chart. Positive X is canvas right, positive Y is up. The
// game is Z up with a *left* second axis. XR head roll never steers the chart.
namespace haiku_gaze {
struct Stage {
    float center[3]{},forward[3]{},left[3]{},up[3]{},tanX=0,tanY=0;
    float units=100.f, outerTangent=.1574034136f;
};
constexpr float planeM=8.f;
inline float dot(const float* a,const float* b){
    return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
}
inline bool unit(float* v){
    float l2=dot(v,v);
    if(!(l2>1e-10f && std::isfinite(l2)))return false;
    float k=1.f/std::sqrt(l2);
    for(int i=0;i<3;i++)v[i]*=k;
    return true;
}
inline bool finitePoint(const float* a){
    return std::isfinite(a[0]) && std::isfinite(a[1]) && std::isfinite(a[2]);
}
inline bool samePoint(const float* a,const float* b){
    for(int i=0;i<3;i++)if(!(std::fabs(a[i]-b[i])<.25f))return false;
    return true;
}
inline bool marker(const Stage& s,const float* point,float& x,float& y){
    float r[3];for(int j=0;j<3;++j)r[j]=point[j]-s.center[j];
    const float depth=dot(s.forward,r);
    if(!(depth>.01f && s.tanX>0 && s.tanY>0))return false;
    x=-dot(s.left,r)/(s.tanX*depth);
    y=dot(s.up,r)/(s.tanY*depth);
    return std::isfinite(x)&&std::isfinite(y);
}
inline bool frame(const float* origin,const float points[3][3],float aspect,Stage& out){
    if(!(aspect>.2f && aspect<5.f))return false;
    Stage s{};
    for(int i=0;i<3;i++){
        float r[3];
        for(int j=0;j<3;j++){
            s.center[j]=origin[j];
            r[j]=points[i][j]-origin[j];
        }
        if(!(dot(r,r)>1.f) || !unit(r))return false;
        for(int j=0;j<3;j++)s.forward[j]+=r[j];
        for(int j=0;j<i;j++)if(samePoint(points[i],points[j]))return false;
    }
    if(!unit(s.forward))return false;
    s.left[0]=-s.forward[1];s.left[1]=s.forward[0];
    if(!unit(s.left))return false;
    for(int j=0;j<3;j++){
        int a=(j+1)%3,b=(j+2)%3;
        s.up[j]=s.forward[a]*s.left[b]-s.forward[b]*s.left[a];
    }
    // The flat game can pan over options initially outside its narrow lens.
    // Fit the actual rays, including those options, with text-safe margins.
    s.tanX=s.tanY=1.f;
    float halfY=.242f;
    for(const auto i:{0,1,2}){
        float x,y;
        float delta[3];for(int j=0;j<3;j++)delta[j]=points[i][j]-origin[j];
        // The closest Iki choices have up to 5.38 degrees of parallax when
        // leaning 20 cm. Use one angle for all three, preserving their order.
        if(dot(delta,delta)<300.f*300.f)s.outerTangent=.19434f;
        if(!marker(s,points[i],x,y))return false;
        halfY=std::max({halfY,std::fabs(x)/(.72f*aspect),std::fabs(y)/.78f});
    }
    if(!(halfY<3.f))return false;
    s.tanY=halfY;s.tanX=aspect*halfY;
    out=s;return true;
}
// Native SDistPosXY compares the three distances to (0,0), chooses the
// minimum, then maps .60 -> 0, .30 -> 1 for focus. Give it angular error
// measured to the visible glyph, never a stick delta or a one-eye pixel.
// A ray behind the viewer must not alias the center on perspective divide.
// The label is above the glyph, and its width on the panel varies by verse.
// Make a deliberate look at either easier. Retain the native fade boundary
// and strictly rank even tightly spaced neighbours by their visible angle.
constexpr float innerTangent=.105104235f; // tan(6 degrees)
inline float distanceScore(float tangent,float outerTangent){
    if(tangent<=innerTangent)return .30f*(tangent/innerTangent);
    return .30f+.30f*((tangent-innerTangent)/(outerTangent-innerTangent));
}
struct Offset {float right=0,up=0;};
inline bool pick(const Stage& s,const float* point,const float* head,const float* forward,float& x,float& y,Offset* error=nullptr){
    x=y=2.f;
    float u,v;
    if(!(s.units>0) || !marker(s,point,u,v))return false;
    float ray[3],look[3];
    for(int j=0;j<3;j++){
        ray[j]=s.center[j]-head[j]+planeM*s.units*(s.forward[j]-s.left[j]*s.tanX*u+s.up[j]*s.tanY*v);
        look[j]=forward[j];
    }
    if(!unit(ray) || !unit(look))return false;
    const float z=dot(ray,look);
    if(!(z>.01f))return false;
    float sideways[3];for(int j=0;j<3;j++)sideways[j]=ray[j]-z*look[j];
    x=distanceScore(std::sqrt(dot(sideways,sideways))/z,s.outerTangent);
    if(error){
        // Where the glyph lies relative to the gaze, in level head axes.
        float right[3]={look[1],-look[0],0.f};
        if(!unit(right))for(int i=0;i<3;++i)right[i]=-s.left[i];
        const float up[3]={look[2]*right[1],-look[2]*right[0],look[1]*right[0]-look[0]*right[1]};
        error->right=dot(sideways,right)/z;
        error->up=dot(sideways,up)/z;
    }
    y=0;
    return std::isfinite(x);
}
} // namespace haiku_gaze
