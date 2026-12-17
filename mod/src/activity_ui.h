#pragma once
#include "afwmotion.h"
#include "haiku_gaze.h"
#include <cmath>
#include <cstdint>

// Keep the marker drawing, focus calculation and image pose together.
// The original camera projection is only a compatibility fallback.
namespace activity_ui {
enum Kind : uint32_t { Off, Haiku, Spring };
struct Canvas {
    afwm::Pose pose{};
    float width=0, height=0;
};
struct View {
    float forward[3]{}, up[3]{};
    float vertical=0; // original vertical FOV in radians, before VR coverage
    Canvas fixed{};
};
struct Context {
    uint32_t frame=0, epoch=0, origin=0, recenter=0;
    Kind kind=Off;
};
inline bool current(uint32_t image,uint32_t scene) {
    return image-scene<=3 || scene-image<=3;
}
inline bool question(uint64_t mark,uint32_t frame,uint32_t now) {
    return mark && frame-uint32_t(mark)<=2 && now-uint32_t(mark>>32)<=120;
}
inline Kind choose(bool enabled,bool haiku,bool spring) {
    return !enabled ? Off : haiku ? Haiku : spring ? Spring : Off;
}
inline bool usable(const afwm::Pose& p) {
    float n=0;
    for(float v:p.q)n+=v*v;
    for(float v:p.p)if(!std::isfinite(v))return false;
    return n>.995f && n<1.005f;
}
inline bool unit(float v[3]) {
    const float n=std::sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);
    if(!(n>1e-6f && std::isfinite(n)))return false;
    for(int i=0;i<3;i++)v[i]/=n;
    return true;
}
inline void cross(const float a[3],const float b[3],float v[3]){
    for(int i=0;i<3;i++)v[i]=a[(i+1)%3]*b[(i+2)%3]-a[(i+2)%3]*b[(i+1)%3];
}
inline bool project(const View& v,const afwm::Anc& a,const float origin[3],float aspect,Canvas& out) {
    float inverse[9];
    if(!a.ok || afwm::basisDeg(a)>75.f || !afwm::inv3(a.L,inverse) ||
       !(v.vertical>.15f && v.vertical<2.5f && aspect>.2f && aspect<5.f))return false;
    float dir[3]{},up[3]{},right[3];
    for(int i=0;i<3;i++)for(int j=0;j<3;j++){
        dir[i]+=inverse[i*3+j]*v.forward[j];
        up[i]+=inverse[i*3+j]*v.up[j];
    }
    if(!unit(dir)||!unit(up))return false;
    cross(dir,up,right);if(!unit(right))return false;
    cross(right,dir,up);
    // At scenery distance, keep the full native projection and its layout
    // aspect (even when the UI texture is square or anamorphic).
    constexpr float distance=8.f;
    float rotation[3][3];
    for(int i=0;i<3;i++){
        rotation[i][0]=right[i]; rotation[i][1]=up[i]; rotation[i][2]=-dir[i];
        out.pose.p[i]=origin[i]+distance*dir[i];
    }
    afwm::matq(rotation,out.pose.q);
    out.height=2.f*distance*std::tan(.5f*v.vertical);
    out.width=out.height*aspect;
    return usable(out.pose);
}
// The spring's question is a list, not a moving landscape reticle. Place
// it once at entry, level with the user. Never follow subsequent head turns.
inline bool place(const afwm::Pose& head,float distance,float width,float down,float aspect,Canvas& out){
    if(!usable(head) || !(distance>.3f && width>5 && width<170 && aspect>.2f && aspect<5.f))return false;
    float r[3][3];afwm::qmat(head.q,r);
    float z[3]={r[0][2],0,r[2][2]};
    if(z[0]*z[0]+z[2]*z[2]<.005f){z[0]=-r[2][0];z[2]=r[0][0];}
    if(!unit(z))return false;
    const float level[3][3]={{z[2],0,z[0]},{0,1,0},{-z[0],0,z[2]}};
    afwm::matq(level,out.pose.q);
    for(int i=0;i<3;i++)out.pose.p[i]=head.p[i]-distance*z[i];
    out.pose.p[1]-=distance*std::tan(down*.01745329252f);
    out.width=2.f*distance*std::tan(width*.00872664626f);
    out.height=out.width/aspect;
    return usable(out.pose);
}
// A stage keeps its first binocular LOCAL pose, even when the game
// changes its own camera for focusing or recomputes the HUD on the other eye.
// The script's 3D marker directions are chart coordinates with +X to the
// right. Level the view at entry (the user still supplies pitch and roll).
inline bool chart(const haiku_gaze::Stage& s,const afwm::Pose& head,Canvas& out) {
    if(!usable(head) || !(s.tanY>0 && s.tanX>0))return false;
    float r[3][3]; afwm::qmat(head.q,r);
    float back[3]={r[0][2],0,r[2][2]};
    if(back[0]*back[0]+back[2]*back[2]<.005f){back[0]=-r[2][0];back[2]=r[0][0];}
    if(!unit(back))return false;
    const float h=std::hypot(s.forward[0],s.forward[1]),e=s.forward[2];
    if(!(h>1e-5f))return false;
    const float m[3][3]={{back[2],back[0]*e,back[0]*h},{0,h,-e},{-back[0],back[2]*e,back[2]*h}};
    afwm::matq(m,out.pose.q);
    for(int j=0;j<3;j++)out.pose.p[j]=head.p[j]-haiku_gaze::planeM*m[j][2];
    out.width=2.f*haiku_gaze::planeM*s.tanX;
    out.height=2.f*haiku_gaze::planeM*s.tanY;
    return usable(out.pose);
}
struct Lock {
    Context last{};
    afwm::Anc start{};
    afwm::Pose entry{};
    Canvas lastCanvas{};
    bool haveCanvas=false;
    void clear(){last={};}
    bool canvas(Context id,const afwm::Pose& head,const afwm::Anc& map,const View& camera,
                float aspect,float distance,float width,float down,Canvas& out) {
        if(!id.kind || !usable(head) || id.origin==UINT32_MAX){clear();return false;}
        bool fresh=last.kind!=id.kind || last.epoch!=id.epoch || last.origin!=id.origin ||
                   last.recenter!=id.recenter || id.frame-last.frame>4;
        if(id.kind==Spring){
            // The question belongs to the room, even as the bath camera moves.
            if((fresh||!haveCanvas) && !place(head,distance,width,down,aspect,lastCanvas))return false;
            last=id; haveCanvas=true; out=lastCanvas; return true;
        }
        if(id.kind==Haiku && camera.fixed.width>0 && camera.fixed.height>0 && usable(camera.fixed.pose)){
            last=id; lastCanvas=out=camera.fixed; haveCanvas=true;
            entry=head; start={}; return true;
        }
        const bool canMap=map.ok && afwm::basisDeg(map)<=75.f;
        afwm::Pose base=entry;
        if(!fresh && canMap && start.ok){
            float c[3][3];
            if(!afwm::rebase(entry,start,map,base,c)) fresh=true;
            // A new authored shot can cut between locations with no menu.
            float d2=0;for(int i=0;i<3;i++){float t=base.p[i]-entry.p[i];d2+=t*t;}
            if(!std::isfinite(d2)||d2>1.0f)fresh=true;
        }
        if(fresh){entry=base=head;start=canMap?map:afwm::Anc{};haveCanvas=false;}
        last=id;
        // Do not jump back to the entry pose or HUD scale on a missing
        // camera packet. Never preserve a placement through a hard reset.
        if(!canMap && haveCanvas){out=lastCanvas;return true;}
        if(!start.ok && canMap)start=map;
        if(id.kind==Haiku && !project(camera,map,base.p,aspect,out)) {
            if(haveCanvas){out=lastCanvas;return true;}
            if(!place(base,distance,width,down,aspect,out))return false;
        } else if(id.kind!=Haiku && !place(base,distance,width,down,aspect,out))return false;
        lastCanvas=out;haveCanvas=true;
        return true;
    }
};
// The chosen scene may be a delayed native pair, or an AFW image whose
// published pose was rebased after capture. Carry the plane's axes AND
// its center through the same transformation. Never use live head yaw.
inline bool toScene(const Canvas &source,const afwm::Anc& a,const afwm::Anc& b,
                    const afwm::Pose &raw,const afwm::Pose &published,afwm::Pose& pose) {
    if(!usable(source.pose)||!usable(raw)||!usable(published)||
       !a.ok||!b.ok||afwm::basisDeg(a)>75.f||afwm::basisDeg(b)>75.f)return false;
    float c[3][3];
    afwm::Pose mapped{};
    if(!afwm::rebase(source.pose,a,b,mapped,c))return false;
    float from[3][3],to[3][3],panel[3][3],rotation[3][3]{};
    afwm::qmat(raw.q,from);afwm::qmat(published.q,to);afwm::qmat(mapped.q,panel);
    for(int i=0;i<3;i++){
        pose.p[i]=published.p[i];
        for(int j=0;j<3;j++){
            float v=0;for(int k=0;k<3;k++)v+=to[i][k]*from[j][k];
            pose.p[i]+=v*(mapped.p[j]-raw.p[j]);
            for(int k=0;k<3;k++)rotation[i][k]+=v*panel[j][k];
        }
    }
    afwm::matq(rotation,pose.q);
    return usable(pose);
}
}
