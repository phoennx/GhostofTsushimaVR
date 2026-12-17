#pragma once
#include <cstdio>
#include "first_steps.h"
#include "fbik.h"
#include <array>

namespace first_steps_props {
using namespace first_steps;
enum class Mesh { Round, Oval, Blade, Point, Gourd, Count };
enum class Finish { Wrap=1, Steel, Brass, Lacquer, Wood, Cord, Fletching, Pottery, Cue, Fire };
struct Instance {Mesh mesh;Finish material;Point a,b;float width,depth;Point side;};
struct Scene {
    std::array<Instance,32> items{};unsigned count=0;
    void segment(Mesh mesh,Finish material,Point a,Point b,float width,float depth,Point side={1,0,0}){
        if(count<items.size()&&distance(a,b)>.0001f)items[count++]={mesh,material,a,b,width,depth,side};
    }
};
inline void katana(Scene &out,const State &state,const Sample &sample){
    const auto &g=state.gear;const auto &right=sample.h[1];
    const auto rail=g.rail();const Point sheath=g.guard();
    // A moved pickup is separate from the visible sheath. Mark only its
    // center, and only in exercises where a belt draw is the requested step.
    if(g.katana.hiltZone.enabled() && !g.blade.onHilt && g.blade.state==sword::S_SHEATHED &&
       (state.lesson==Lesson::Draw || state.lesson==Lesson::Dance || state.lesson==Lesson::Heavenly ||
        (state.lesson==Lesson::Standoff && state.phase==1))){
        const Point p=g.hiltPickup();
        const float d=std::min(.035f,g.katana.hiltZone.radiusM()*.7f);
        for(Point v:{Point{d,0,0},Point{0,d,0},Point{0,0,d}})
            out.segment(Mesh::Round,Finish::Cue,subtract(p,v),add(p,v),.004f,.004f);
    }
    const float blade=g.metres(g.katana.bladeCm),hilt=g.metres(g.katana.hiltCm);
    out.segment(Mesh::Oval,Finish::Lacquer,add(sheath,mul(rail,-blade)),sheath,.020f,.011f,g.sheathSide());
    out.segment(Mesh::Oval,Finish::Brass,add(sheath,mul(rail,-.012f)),sheath,.022f,.013f,g.sheathSide());
    const bool drawn=g.blade.state==sword::S_DRAWN;
    if(drawn&&!right.valid)return;
    const float exposed=g.metres(g.blade.s);
    Point handle=drawn ? g.heldHandle(right) : rail;
    const Point guard=drawn?g.heldGuard(right):add(sheath,mul(rail,exposed));
    const Point side=drawn?g.heldSide(right):g.sheathSide();
    const auto at=[&](float m){return add(guard,mul(handle,m));};
    out.segment(Mesh::Blade,g.lit?Finish::Fire:Finish::Steel,at(0),at(-std::min(blade,drawn?blade:exposed)),.016f,.003f,side);
    out.segment(Mesh::Oval,Finish::Brass,at(-.004f),at(.004f),.040f,.034f,side);
    out.segment(Mesh::Oval,Finish::Wrap,at(.004f),at(hilt),.015f,.013f,side);
    for(float offset=.026f;offset<hilt;offset+=.043f)out.segment(Mesh::Oval,Finish::Lacquer,at(offset-.003f),at(offset+.003f),.016f,.014f,side);
    out.segment(Mesh::Oval,Finish::Brass,at(hilt-.007f),at(hilt),.016f,.014f,side);
}
inline void arrow(Scene &out,Point tail,Point dir){
    dir=unit(dir);const auto at=[&](float m){return add(tail,mul(dir,m));};
    out.segment(Mesh::Round,Finish::Wood,tail,at(.65f),.004f,.004f);
    const Point side=std::fabs(dir.y)<.95f?unit(cross(dir,{0,1,0})):Point{1,0,0};
    out.segment(Mesh::Point,Finish::Steel,at(.65f),at(.709f),.014f,.006f,side);
    out.segment(Mesh::Blade,Finish::Fletching,at(.014f),at(.085f),.016f,.004f,side);
}
inline void bow(Scene &out,const State &state,const Sample &s){
    const auto &g=state.gear;const auto &left=s.h[0],&right=s.h[1];const bool held=g.archery.bowSt==bow::B_HELD;
    if(held&&!left.valid)return;
    bowprop::A pose{};
    if(held){
        if(!g.heldBowModel(left,pose))return;
    }else{
        // Hang the same practice bow over the left shoulder, with its tips upright.
        const Point shoulder=g.shoulder(0);
        const Point up=unit({.24f,.96f,.12f}),side=unit(cross(up,{0,0,-1})),front=cross(side,up);
        float x[3],y[3],z[3];copy(x,front);copy(y,side);copy(z,up);
        for(int i=0;i<3;++i){pose.R[3*i]=.01f*x[i];pose.R[3*i+1]=.01f*y[i];pose.R[3*i+2]=.01f*z[i];}
        copy(pose.t,shoulder);
    }
    auto transform=[&](Point cm){
        float local[3];copy(local,cm);Point placed=point(pose.t);
        return add(placed,{bowprop::dot(pose.R,local),bowprop::dot(pose.R+3,local),bowprop::dot(pose.R+6,local)});
    };
    // The half-bow mesh (native rest/full draw joints 1–8) spans local Z.
    // The axis used for the tall nocking tolerance is a different quantity.
    const Point rest[2][3]={{{.57f,0,-8},{-2.76f,0,-36.85f},{-22.27f,-.04f,-73.42f}},
                             {{.57f,0,8},{-.45f,0,36.85f},{-22.28f,-.04f,73.42f}}};
    const Point full[2][3]={{{.16f,.01f,-8.02f},{-14.76f,-.27f,-32.93f},{-44.65f,-.84f,-61.65f}},
                             {{.97f,.01f,7.96f},{-9.87f,-.25f,34.71f},{-38.62f,-.86f,66.13f}}};
    const bool nocked=held&&g.archery.arrow==bow::A_NOCKED&&right.valid;
    Point string=transform({-22.71f,-.04f,0}),shoot=unit({pose.R[0],pose.R[3],pose.R[6]});
    float bend=0;
    if(nocked){
        float hand[3];copy(hand,right.p);
        const float seat[2]={-1.6f,3.5f};bowprop::A arrowPose{};
        if(bowprop::arrowOnBow(pose,hand,seat,-12,1,1,arrowPose,22.71f+100.f*g.bowConfig.drawM/g.worldScale)){
            string=point(arrowPose.t);
            const float back=dot(subtract(string,transform({-22.71f,-.04f,0})),mul(shoot,-1));
            bend=std::clamp(back/(.551638f*g.worldScale),0.f,1.f);
        }
    }
    Point gripEnds[2];
    for(unsigned i=0;i<2;++i){
        const auto joint=[&](int j){return transform(add(rest[i][j],mul(subtract(full[i][j],rest[i][j]),bend)));};
        const Point root=joint(0),mid=joint(1),tip=joint(2),limb=add(mid,mul(subtract(tip,mid),.6f));
        gripEnds[i]=root;
        out.segment(Mesh::Oval,Finish::Wood,root,mid,.019f,.014f);out.segment(Mesh::Oval,Finish::Wood,mid,limb,.015f,.010f);
        out.segment(Mesh::Oval,Finish::Wood,limb,tip,.012f,.007f);out.segment(Mesh::Round,Finish::Cord,tip,string,.0025f,.0025f);
    }
    out.segment(Mesh::Oval,Finish::Wrap,gripEnds[0],gripEnds[1],.022f,.020f);
    if(state.lesson!=Lesson::Arrow)return;
    if(g.archery.arrow==bow::A_HAND&&right.valid)arrow(out,g.arrowTail(right),rotate(right.aim(),{0,0,-1}));
    else if(nocked)arrow(out,string,shoot);
    else if(g.flight.item!=Item::Arrow)arrow(out,g.shoulder(1),{.10f,-.95f,.30f});
}
inline void thrown(Scene &out,Item item,Point p,Point dir,Point side={1,0,0}){
    dir=unit(dir);const auto at=[&](float d){return add(p,mul(dir,d));};
    if(item==Item::Kunai){
        out.segment(Mesh::Round,Finish::Wrap,at(-.075f),at(.030f),.010f,.010f);
        out.segment(Mesh::Blade,Finish::Steel,at(.030f),at(.195f),.027f,.008f,side);
        out.segment(Mesh::Oval,Finish::Brass,at(.026f),at(.032f),.023f,.013f);
    }else{
        out.segment(Mesh::Gourd,Finish::Pottery,at(-.048f),at(.044f),.043f,.043f);
        out.segment(Mesh::Round,Finish::Cord,at(.037f),at(.074f),.008f,.008f);
    }
}
inline void opponent(Scene& out,const State& st,const Sample& s,std::uint64_t now){
    const float secs=now>=st.phaseAt?.001f*float(now-st.phaseAt):0.f;
    const float attack=st.phase==3?std::clamp(secs/.24f,0.f,1.f):0.f;
    const float feint=st.phase==2?std::sin(std::min(secs/.5f,1.f)*3.14159f):0.f;
    const Point root=add(subtract(st.foeAnchor,s.head),{.03f,-.61f,-2.08f+.38f*attack});
    const auto at=[&](float x,float y,float z){return add(root,{x,y,z});};
    out.segment(Mesh::Gourd,Finish::Wood,at(0,.39f,0),at(0,.68f,0),.115f,.10f);
    out.segment(Mesh::Oval,Finish::Lacquer,at(0,-.10f,0),at(0,.40f,0),.205f,.12f);
    for(float sign:{-1.f,1.f})out.segment(Mesh::Round,Finish::Wood,at(sign*.105f,-.1f,0),at(sign*.19f,-.85f,sign*.10f),.061f,.066f);
    const Point wrist=at(.26f-.23f*attack,.18f+.21f*feint-.28f*attack,.15f+.42f*attack);
    out.segment(Mesh::Round,Finish::Wood,at(.185f,.31f,0),wrist,.042f,.042f);
    out.segment(Mesh::Round,Finish::Wood,at(-.18f,.31f,0),at(-.25f,.02f,.13f),.041f,.041f);
    const Point point=add(wrist,{.17f-.50f*attack,.62f+.14f*feint-.82f*attack,.12f+.45f*attack});
    out.segment(Mesh::Blade,Finish::Steel,wrist,point,.024f,.005f);
}
inline Scene build(const State& state,const Sample &s,std::uint64_t now){
    Scene out{};const auto &g=state.gear;
    switch(state.lesson){
    case Lesson::Scabbard:case Lesson::BloodWipe:case Lesson::Draw:case Lesson::Swing:case Lesson::Heavy:case Lesson::Thrust:
    case Lesson::Heavenly:case Lesson::Dance:case Lesson::Flame:katana(out,state,s);break;
    case Lesson::Standoff:katana(out,state,s);if(state.challengeAt)opponent(out,state,s,now);break;
    case Lesson::Defense:
        katana(out,state,s);
        if(!state.phase)out.segment(Mesh::Round,Finish::Cue,g.markerTop(),g.markerBottom(),.009f,.009f);
        break;
    case Lesson::Bow:case Lesson::Arrow:case Lesson::Ammo:bow(out,state,s);break;
    case Lesson::SidePouch:case Lesson::BackPouch:{
        const bool back=state.lesson==Lesson::BackPouch;const Item item=back?Item::Bomb:Item::Kunai;
        if(g.flight.item==item)break;
        const int hand=g.pouch.h[0].held!=thr::NONE?0:g.pouch.h[1].held!=thr::NONE?1:-1;
        if(hand<0)thrown(out,item,g.pouchLocation(back),{0,.96f,-.28f});
        else if(s.h[hand].valid){
            Point p,axis,side;g.thrownPose(s.h[hand],hand,back,p,axis,side);thrown(out,item,p,axis,side);
        }
        break;
    }
    default:break;
    }
    auto f=g.flight;
    if(f.item!=Item::None&&now>=f.time&&now-f.time<800){
        const float t=.001f*float(now-f.time);
        const auto p=add(add(subtract(f.from,s.head),mul(f.velocity,t)),{0,-4.905f*t*t,0});
        const auto dir=unit(add(f.velocity,{0,-9.81f*t,0}));
        if(f.item==Item::Arrow)arrow(out,p,dir);else thrown(out,f.item,p,dir);
    }
    return out;
}

// Project-authored, closed grip-space meshes. Each profile is lathed along Z;
// arbitrary world orientation and object dimensions are applied by the renderer.
struct Vertex {std::int8_t x,y,z,part;};
struct Range {unsigned first,count;};
struct Geometry {
    std::array<Vertex,2048> vertices{};std::array<Range,unsigned(Mesh::Count)> range{};unsigned count=0;
    Geometry(){
        const float circle[]={0,1,1,0};const float cap[]={0,.70f,.98f,1,.94f,.66f,0};
        const float blade[]={0,.93f,1,.87f,.72f,.53f,.29f,0};const float point[]={0,1,.65f,.32f,0};
        auto mesh=[&](Mesh id,const float* radius,unsigned rings,unsigned sides,bool tip){
            Range &r=range[unsigned(id)];r.first=count;
            auto vertex=[&](unsigned i,unsigned j){
                const float a=6.2831853f*float(j%sides)/sides;float z=float(i)/float(rings-1);
                if(id==Mesh::Round||id==Mesh::Oval)z=i<2?0:1;
                else if(tip&&i==1)z=.014f;
                const float bend=id==Mesh::Blade?.30f*z*z:0;
                return Vertex{(int8_t)std::round(90*(radius[i]*std::cos(a)+bend)),(int8_t)std::round(90*radius[i]*std::sin(a)),(int8_t)std::round(100*z),0};
            };
            for(unsigned i=0;i+1<rings;i++)for(unsigned j=0;j<sides;j++){
                auto a=vertex(i,j),b=vertex(i,j+1),c=vertex(i+1,j),d=vertex(i+1,j+1);
                for(auto v:{a,b,c,c,b,d})vertices[count++]=v;
            }
            r.count=count-r.first;
        };
        mesh(Mesh::Round,circle,4,8,false);mesh(Mesh::Oval,circle,4,12,false);
        mesh(Mesh::Blade,blade,8,4,true);mesh(Mesh::Point,point,5,4,true);mesh(Mesh::Gourd,cap,7,12,false);
    }
};
}
