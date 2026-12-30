// Controlled world snapshots and actual fragment motion, outside the game.
#include "../mod/src/fragment_support.h"
#include <cassert>
#include <chrono>
#include <cstdio>

using namespace part_view;
using contact_service::Service;
using contact_service::Request;
using contact_constraints::V;
using T=contact_mesh::Triangle;
namespace {
constexpr float x0=-59345,y0=243501,z0=23804;
V3 base(float x,float y,float z){return {x+x0,y+y0,z+z0};}
struct Case {
    Service::Snapshot shot;
    std::shared_ptr<contact_scene::Scene> scene;
    Marker mark;
    Landing room;
    Flight motion;
    float scale;
    Case(float units=100):scale(units){
        shot.request={19,380000000,17,0x3100,0x1280,units,{x0,y0,z0},{x0-180,y0-160,z0-100},{x0+250,y0+180,z0+260}};
        scene=std::make_shared<contact_scene::Scene>();
        scene->epoch=19;scene->time=shot.request.time;scene->complete=true;
        scene->origin={x0/units,y0/units,z0/units};shot.scene=scene;
        mark.at=base(0,0,100);mark.bend=mark.at;mark.tip=base(0,0,106);
        mark.direction={1,0,0};mark.speed=12;mark.ground=z0;mark.part=Part::Head;
    }
    std::shared_ptr<contact_scene::Surface> panel(V a,V b,V c,V d){
        auto s=std::make_shared<contact_scene::Surface>();
        const auto m=[&](V v){return contact_constraints::mul(v,1.f/scale);};
        T tri[2]={{m(a),m(b),m(c)},{m(c),m(d),m(a)}};
        assert(s->mesh.build(tri,2));
        s->id=1+scene->surfaces.size();scene->surfaces.push_back(s);
        scene->motion.push_back(contact_motion::Sample::stationary());
        return s;
    }
    void floor(float height=0,float slope=0){
        panel({-200,-200,height-200*slope},{200,-200,height+200*slope},
              {200,200,height+200*slope},{-200,200,height-200*slope});
    }
    void wall(float x=43){
        panel({x,-50,-20},{x,-50,200},{x,50,200},{x,50,-20});
    }
    V3 run(bool touch=true,bool trace=false){
        landingGeometry(room,mark,shot);
        assert(motion.init(mark.at,mark.tip,mark.bend,mark.direction,mark.speed,mark.ground,mark.part,&room));
        auto pos=add(motion.path[motion.steps].center,sub(mark.at,base(0,0,0)));
        if(trace)printf("surfaces %u, touches %u, end %.2f %.2f %.2f\n",room.count,motion.contacts,pos.x,pos.y,pos.z);
        if(touch)assert(motion.contacts);
        for(int i=1;i<=motion.steps;++i) {
            const auto& p=motion.path[i];const auto& q=motion.path[i-1];
            assert(valid(p.center)&&len(sub(p.center,q.center))<7.5f);
            assert(fabsf(dot(p.turn.q,p.turn.q)+p.turn.w*p.turn.w-1)<.0002f);
        }
        return pos;
    }
};
void simple(float scale){
    Case empty(scale);
    auto b=empty.run(false);assert(!empty.room.count&&!empty.motion.contacts);
    assert(b.z>=10 && b.z<14 && b.x>68 && b.x<=198);
    Case held(scale);held.floor(9);auto p=held.run();assert(p.z>=18.9f && p.z<22.2f);
    Case wall(scale);wall.wall();wall.floor();p=wall.run();
    assert(p.x<35 && p.z<14);
    for(const auto& q:wall.motion.path)for(const auto& a:wall.motion.arm)
        assert(q.center.x+q.turn.relative(a).x<=33.05f);
    Case off(scale);off.panel({43,20,-10},{43,20,200},{43,80,200},{43,80,-10});
    assert(len(sub(off.run(false),b))<.02f);
    Case stair(scale);stair.panel({-190,-125,0},{38,-125,0},{38,125,0},{-190,125,0});
    stair.panel({38,-125,-23},{220,-125,-23},{220,125,-23},{38,125,-23});
    p=stair.run();assert(p.z>-13.2f && p.z<-9.9f);
    Case ramp(scale);ramp.floor(0,.18f);p=ramp.run();
    assert(p.z>11.f && p.z-.18f*p.x>=10.f && p.z-.18f*p.x<14.f);
    for(const auto& q:ramp.motion.path)for(const auto& a:ramp.motion.arm){
        const V3 v=add(q.center,q.turn.relative(a));
        assert(v.z+100.f-v.x*.18f>10.10f);
    }
    Case down(scale);down.floor(0,-.15f);p=down.run();
    assert(p.z<5 && p.z+.15f*p.x>=10.f);
}
void eligibility(){
    Case c;auto w=c.panel({0,-30,23},{120,-30,23},{120,30,23},{0,30,23});
    auto skip=[&](){c.run(false);assert(!c.room.count&&!c.motion.contacts);};
    for(auto kind:{contact_constraints::Kind::Living,contact_constraints::Kind::Player,
        contact_constraints::Kind::ActorAttachment,contact_constraints::Kind::Other}){
        w->kind=kind;skip();
    }
    w->kind=contact_constraints::Kind::World;
    w->moving=true;skip();w->moving=false;w->bodyHistory=true;skip();w->bodyHistory=false;
    auto& m=c.scene->motion[0];m=contact_motion::Sample::firstObservation();skip();
    m=contact_motion::Sample::stationary();m.translates=true;m.translation.z=.015f;skip();
    m=contact_motion::Sample::stationary();m.atOrigin.y=-1.f;skip();
    m=contact_motion::Sample::stationary();m.gradient[0].x=.1f;skip();
    m={};m.stationaryFaces=std::make_shared<std::vector<unsigned char>>(2,0);skip();
    m=contact_motion::Sample::stationary();c.scene->complete=false;skip();
    c.scene->complete=true;c.scene->time-=1;skip();++c.scene->time;
    c.scene->playerOnly=true;skip();c.scene->playerOnly=false;
    c.scene->epoch=20;skip();c.scene->epoch=19;
    c.run();assert(c.room.count==2);
}
void borrowed(){
    Service svc;Case c;Request r=c.shot.request,tmp;
    assert(!svc.effectSnapshot(r.player,r.model,r.units,r.time).scene);
    assert(svc.submit(r) && svc.begin(r.time,tmp));
    auto batch=std::make_shared<contact_capture::Batch>();
    batch->units=r.units;batch->originNative=r.origin;
    batch->minimumNative=r.minimum;batch->maximumNative=r.maximum;
    batch->complete=true;batch->status=contact_capture::Status::Ok;
    assert(svc.finish(tmp,r.time,batch)&&svc.prepare());
    const auto snapshot=[&](Request q){return svc.effectSnapshot(q.player,q.model,q.units,q.time);};
    auto s=snapshot(r);assert(s.scene && svc.valid(s,s.request));
    auto wrong=r;wrong.model=0x84;assert(!snapshot(wrong).scene);
    wrong=r;wrong.player=32;assert(!snapshot(wrong).scene);
    wrong=r;wrong.units=87;assert(!snapshot(wrong).scene);
    wrong=r;wrong.time+=100000001;assert(!snapshot(wrong).scene);
    --r.time;assert(!snapshot(r).scene);
    assert(svc.valid(s,s.request));assert(!svc.submit({}));assert(!svc.valid(s,s.request));
    assert(!snapshot(tmp).scene);
}
void cost(){
    using clk=std::chrono::steady_clock;
    Case a;a.floor(0,.16f);a.wall(135);
    for(int i=0;i<64;++i)a.floor(-30.f-i*.3f);
    const auto t=clk::now();float out=0;
    for(int n=0;n<1024;++n){
        a.mark.speed=7+(n%180)*.06f;
        out+=a.run(false).x;
    }
    assert(out>0 && a.room.count==Landing::capacity);
    printf("1024 dense patches, prepare+flight+assertions mean %.1f us, checksum %.1f\n",
           std::chrono::duration<double,std::micro>(clk::now()-t).count()/1024,out);
}
}
int main(){
    for(float scale:{65.f,87.f,100.f,115.f,140.f,180.f})simple(scale);
    eligibility();borrowed();cost();
    puts("PASS ground, step, ramp, wall, openings, units, ownership and scene expiry");
}
