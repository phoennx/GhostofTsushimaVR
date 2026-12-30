#pragma once
#include "afw_frame.h"
#include "afw_material.h"
#include "afwmotion.h"

// Per-image observations in rendered pose space. No controller input,
// collision, simulation, camera or mesh changes.
namespace afw_surface {
// Renderer-owned traversal surfaces must never pair with a solved VR arm,
// even when the skeleton, anchor and render epoch happen to be unchanged.
inline constexpr unsigned NativePose=1u<<6;
// Slot three can describe a sheathed grip instead of a drawn blade. Keep
// bit 3 clear in that case so older readers ignore it. root then identifies
// one continuous attachment, never an address or a joint number.
inline constexpr unsigned SheathedHilt=1u<<7;
struct HiltHistory {
    uintptr_t entity=0;
    unsigned serial=0,mount=0,lastFrame=0;
    unsigned observe(uintptr_t current,unsigned joint,unsigned frame) {
        if(current!=entity || joint!=mount || frame-lastFrame>1u) {
            entity=current;mount=joint;
            if(!++serial)++serial;
        }
        lastFrame=frame;
        return current?serial:0;
    }
};
inline float dot(const float* a, const float* b) {
    return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
}
inline bool normal(float* v) {
    const float d=dot(v,v);
    if(!(d>1e-10f && d<1e10f))return false;
    const float k=1.0f/sqrtf(d);
    for(int i=0;i<3;i++)v[i]*=k;
    return true;
}
inline bool rotation(float* q) {
    const float d=dot(q,q)+q[3]*q[3];
    if(!(d>0.95f && d<1.05f))return false;
    const float k=1.0f/sqrtf(d);
    for(int i=0;i<4;i++)q[i]*=k;
    return true;
}
inline void mul(const float* m,const float* v,float* p) {
    for(int i=0;i<3;i++)p[i]=dot(m+3*i,v);
}
inline bool basis(const float* x,const float* y,float* q) {
    float a[3]={x[0],x[1],x[2]},b[3]={y[0],y[1],y[2]};
    if(!normal(a)||!normal(b))return false;
    const float d=dot(a,b);
    if(!(fabsf(d)<0.35f))return false;
    for(int i=0;i<3;i++)b[i]-=a[i]*d;
    if(!normal(b))return false;
    float r[3][3];
    for(int i=0;i<3;i++) {
        const int j=(i+1)%3,k=(i+2)%3;
        r[i][0]=a[i];r[i][1]=b[i];r[i][2]=a[j]*b[k]-a[k]*b[j];
    }
    afwm::matq(r,q);
    return rotation(q);
}
// Pose matrices are row vectors. Keep the first two axes, discard scale,
// and recreate the third with the same handedness on both images.
inline void sample(GvSurface& out,int slot,const float* W,int n,int id,const float* origin=nullptr) {
    if(id<0||id>=n||unsigned(slot)>=6u)return;
    const float* m=W+(id+1)*16;
    GvPose& p=out.pose[slot];
    if(!basis(m,m+4,p.q))return;
    for(int i=0;i<3;i++)p.p[i]=(origin?origin:m+12)[i];
    out.mask|=1u<<slot;
}
template<class T> inline int trunk(const T* parents,int n,int a,int b) {
    if(a==b)return -1;
    int left[24],count=0;
    while(a>=0 && a<n && count<24){left[count++]=a;a=parents[a];}
    for(int j=0;j<24 && b>=0 && b<n;j++,b=parents[b])
        for(int i=0;i<count;i++)if(left[i]==b)return b;
    return -1;
}
template<class Anchor> inline GvSurface local(const GvSurface& in,const Anchor& a) {
    GvSurface out{};
    float inv[9];
    if(!in.mask||!in.rig||!a.ok||a.frame!=in.frame||!afwm::inv3(a.L,inv))return out;
    auto point=[&](const float* p,float* result) {
        // Subtract in game coordinates before inverting the linear map.
        const float v[3]={p[0]-a.o[0],p[1]-a.o[1],p[2]-a.o[2]};
        mul(inv,v,result);
        return dot(result,result)<10000.0f;
    };
    out.frame=in.frame;out.epoch=in.epoch;out.rig=in.rig;
    for(int i=0;i<6;i++) {
        const bool hilt=i==3 && (in.mask&SheathedHilt);
        if(hilt && (!in.root || (in.mask&(NativePose|8u))))continue;
        if(!hilt && !(in.mask&(1u<<i)))continue;
        const GvPose& p=in.pose[i];
        GvPose v{};
        if(!point(p.p,v.p))continue;
        float r[3][3];afwm::qmat(p.q,r);
        float x[3]={r[0][0],r[1][0],r[2][0]},y[3]={r[0][1],r[1][1],r[2][1]},u[3],w[3];
        mul(inv,x,u);mul(inv,y,w);
        if(!basis(u,w,v.q))continue;
        if(i==3) {
            float tip[3];if(!point(in.tip,tip))continue;
            const float d[3]={tip[0]-v.p[0],tip[1]-v.p[1],tip[2]-v.p[2]};
            if(!(dot(d,d)>.01f && dot(d,d)<4.0f))continue;
            for(int k=0;k<3;k++)out.tip[k]=tip[k];
            out.root=in.root;
        }
        out.pose[i]=v;out.mask|=hilt?SheathedHilt:(1u<<i);
    }
    if(out.mask)out.mask|=in.mask&NativePose;
    return out;
}
template<class Image> inline unsigned common(const Image& a,const Image& b) {
    const auto& f=a.surface;const auto& h=b.surface;
    const unsigned age=f.frame-h.frame;
    if(((f.mask^h.mask)&NativePose)||!(a.imgFlags&b.imgFlags&GV_SLOT_CUT_VALID)||a.guideCutSerial!=b.guideCutSerial||
       !a.ancOk||!b.ancOk||a.localOrigin!=b.localOrigin||a.localOrigin==UINT32_MAX||
       !f.rig||f.rig!=h.rig||f.epoch!=a.epoch||h.epoch!=b.epoch||a.epoch!=b.epoch||
       f.frame!=afw_frame::actual(a.imgFrame,a.imgFlags)||
       h.frame!=afw_frame::actual(b.imgFrame,b.imgFlags)||age==0||age>3)return 0;
    const unsigned both=f.mask&h.mask,either=f.mask|h.mask;
    unsigned mask=both&55u;
    if(f.root==h.root) {
        if(!(either&SheathedHilt))mask|=both&8u;
        else if(f.root && (both&SheathedHilt) && (both&7u)==7u && !(either&(NativePose|8u)))
            mask|=SheathedHilt;
    }
    return mask;
}
inline bool valid(const Joint& v){
    float d[3];
    for(int i=0;i<3;i++)d[i]=v.f[i]-v.h[i];
    // Absolute ceiling. A much softer falloff for lighting is applied at
    // the projected surface, with the actual eye separation accounted for.
    return dot(d,d)<.25f*.25f && fabsf(v.q[3])>.995f;
}
} // namespace afw_surface
