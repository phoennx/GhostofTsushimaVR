#pragma once
#include "world_sparks_math.h"
#include "world_spark_event.h"

// A short fan of liquid from the cut surface. All motion is evaluated from
// one simulation receipt and the same instant for both eyes, never the HMD.
namespace combat_blood {
using world_sparks::Burst;
using world_sparks::Camera;
using world_sparks::Shown;
using world_sparks::Random;
inline constexpr int count=28;
static_assert(count<=world_sparks::kMaxStreaks && count%4==0);
inline constexpr float reach=2.f; // full antialias fringe, no spark halo
struct Depth { float head[count]{},tail[count]{}; };
struct Drop {
    float head[3]{},tail[3]{};
    float radius=0,opacity=0;
};

// Short pressure pulses, followed by a spreading fan of finer drops. Use
// the closed form for gravity with linear drag so speed is frame-independent.
inline Drop sample(const Burst& b,int i,float age){
    Drop out{};
    const bool core=i<4,fine=i>=16;
    const float delay=(i==0)?0.f:(core?.016f:fine?.074f:.045f)*Random(b.seed,i,6);
    const float t=age-delay;
    const float life=(core?.280f:fine?.110f:.155f)+Random(b.seed,i,4)*(core?.077f:.154f);
    if(t<0 || t>=life || !(b.power>0 && b.power<=1))return out;
    float velocity[3];
    // Fluid leaves both cut faces. A forward-only cone can disappear
    // entirely inside a sleeve on a stroke directed away from the player.
    // The smaller prone wound has only its exposed upper surface.
    const bool returnFan=b.power>.9f && ((i>=12 && i<16) || i>=24);
    const float spread=(core?1.04f:fine?2.65f:2.05f)*b.power;
    const float forward=returnFan?-(1.35f+1.25f*Random(b.seed,i,3)):
                        (core?1.92f:fine?.64f:.95f)+(core?1.72f:2.48f)*Random(b.seed,i,3);
    if(returnFan && !fine){
        // Stagger the four secondary jets around the cut axis. Independent
        // random headings can all land in the same quarter of the sleeve.
        const auto& n=b.away;
        const bool vertical=std::fabs(n[2])>.8f;
        const float x=vertical?n[2]:-n[1],y=vertical?0.f:n[0],z=vertical?-n[0]:0.f;
        const float inv=1.f/std::sqrt(x*x+y*y+z*z);
        const float u[]={x*inv,y*inv,z*inv};
        const float v[]={n[1]*u[2]-n[2]*u[1],n[2]*u[0]-n[0]*u[2],n[0]*u[1]-n[1]*u[0]};
        const float angle=6.2831853f*Random(b.seed,12,9)+1.5707963f*(i-12)+.46f*Random(b.seed,i,10);
        const float a=std::cos(angle),bent=std::sin(angle);
        for(int k=0;k<3;++k)velocity[k]=forward*n[k]+spread*(u[k]*a+v[k]*bent);
    }else{
        float along=0;
        for(int k=0;k<3;++k){
            velocity[k]=Random(b.seed,i,k)*2.f-1.f;
            along+=velocity[k]*b.away[k];
        }
        for(int k=0;k<3;++k){
            const float side=velocity[k]-along*b.away[k];
            velocity[k]=b.power*forward*b.away[k]+spread*side;
        }
    }
    // A severed surface releases some pressure upward even on a low stroke.
    velocity[2]+=(.4f+.7f*Random(b.seed,i,8))*b.power;
    const float drag=core?1.6f:3.4f;
    const auto travel=[&](float dt,float *pos){
        const float u=(1.f-std::exp(-drag*dt))/drag;
        for(int k=0;k<3;++k)pos[k]=b.at[k]+u*velocity[k];
        pos[2]-=world_sparks::kGravity*(dt-u)/drag;
    };
    // Long rigid jets are conspicuous over a dark background. Let the
    // early leading drops break into beads instead of stretching all the
    // way along their trajectories for the lifetime of the event.
    const float tail=(core?.013f:fine?.0017f:.005f)+
        Random(b.seed,i,7)*(core?.015f:fine?.0045f:.010f);
    const float stream=tail*(1.f-.67f*std::fmin(1.f,t/.17f));
    travel(t,out.head);
    travel(std::fmax(0.f,t-stream),out.tail);
    out.radius=(core?.0087f:fine?.0027f:.0042f)+(core?.0060f:fine?.0038f:.0062f)*Random(b.seed,i,5);
    if(returnFan && !fine)out.radius+=.0022f;
    out.radius*=(.55f+.45f*b.power)*(1.f-.32f*t/life);
    out.opacity=(core?.98f:fine?.79f:.91f)*std::fmin(1.f,(life-t)/.065f);
    return out;
}

inline bool project(const Burst& b,float age,const Camera& camera,float tanH,float tanV,
                    Shown& out,Depth& depth){
    out={};depth={};
    if(!(age>=0 && age<world_spark_event::bloodDurationMs*.001f &&
         tanH>.01f && tanV>.01f && std::isfinite(tanH+tanV)))return false;
    const float n=b.away[0]*b.away[0]+b.away[1]*b.away[1]+b.away[2]*b.away[2];
    if(!(n>.98f && n<1.02f))return false;
    out.aspect=tanH/tanV;
    for(int i=0;i<count;++i){
        const auto d=sample(b,i,age);
        if(!(d.opacity>0))continue;
        float a=0,h=0;
        auto& line=out.streak[i];
        if(!world_sparks::ToImage(d.tail,camera,tanV,line,line+1,&a,&depth.tail[i]) ||
           !world_sparks::ToImage(d.head,camera,tanV,line+2,line+3,&h,&depth.head[i]))continue;
        // Fade before a particle could cross the player's eyes. Never turn a
        // near-camera trajectory into a full-screen overlay.
        const float closest=std::fmin(depth.head[i],depth.tail[i]);
        if(!(closest>.20f))continue;
        out.look[i][0]=std::fmin(.022f,d.radius*h);
        out.look[i][1]=d.opacity*std::fmin(1.f,(closest-.20f)/.14f);
        out.strength=1.f;
    }
    return out.strength>0;
}
} // namespace combat_blood
