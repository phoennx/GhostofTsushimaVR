// Synthetic upper-body validation, plus the production melee sweep and
// ordinary hit gates. No game or headset.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "lean_contact.h"
using namespace melee;
using death_fx::name;
using death_fx::Address;
static int tests=0;
static void check(bool ok,const char* label){
    if(!ok){std::fprintf(stderr,"FAIL %s (%d)\n",label,tests);std::exit(1);}
    ++tests;
}
using Byte=unsigned char;
static unsigned layoutReads=0;
static bool copy(void* dst,const void* src,size_t n){
    if(n>4096)++layoutReads;
    std::memcpy(dst,src,n);return true;
}
struct Rig {
    alignas(8) Byte model[0x300]{},def[0x200]{},skeleton[0x50]{},rig[0x50]{};
    uint64_t names[1024]{};
    float bones[1025][16]{};
    lean_contact::Binding cache{};
    static constexpr V3 root{180,0,0};
    int id[4]={2,5,9,14};
    template<class T> static void set(Byte* b,T t){std::memcpy(b,&t,sizeof t);}
    void point(int which,V3 position){std::memcpy(bones[id[which]+1]+12,&position,sizeof position);}
    void init(int count,int shift=0){
        set(model+0x278,&bones);set(model+0x280,count+1);
        set(def+0x190,&skeleton);set(skeleton+0x18,&rig);
        set(rig+0x18,count);set(rig+0x20,&names);
        for(int i=0;i<4;++i){
            id[i]+=shift;names[id[i]]=lean_contact::Binding::keys[i];
        }
        point(0,{180,0,94});
        point(1,{153,0,116});point(2,{124,0,124});point(3,{106,0,124});
    }
    void arm(int which,V3 position){
        names[34+which]=which?name("r_arm"):name("l_arm");
        std::memcpy(bones[35+which]+12,&position,sizeof position);
    }
    void turn(){
        point(0,{144,0,94});point(1,{135,0,122});
        point(2,{135,0,154});point(3,{135,0,171});
        arm(0,{112,0,145});arm(1,{158,0,145});
    }
    Lean get(){
        return lean_contact::sample(cache,{copy,nullptr},Address(def),Address(model),root,100);
    }
};
static MotionReview ready(const Target&,MotionRetry&,uint64_t,float){return MotionReview::Wait;}
static Target leanTarget(){
    // Axis is 29 cm towards Jin. The measured head is further bent over.
    Target t{};t.a={151,0,25};t.b={151,0,170};t.id=bodyOwnerId(8,2);t.r=26;
    t.reeval=t.reevalPass=true;t.stroke=1000;t.swingAt=1000;t.review=ready;
    t.lean={{153,0,116},{124,0,124},{106,0,124},1234,1};
    return t;
}
static Cfg rules(){
    Cfg c{};c.rigidArc=true;c.sweepMs=1;c.sweepStepCm=15;
    c.minSpeed=1.8f;c.minTravelCm=14;c.measuredPass=1000;c.oneTarget=0;
    return c;
}
static void binding(){
    for(int n:{650,651,652,653,654,656}){
        Rig r{};r.init(n,n%5);
        auto l=r.get();check(l.token && l.head.x==106,"named validated lean");
        const unsigned lookups=layoutReads;
        for(int k=0;k<50;++k)check(r.get().token!=0,"same rig");
        check(layoutReads==lookups,"binding cache avoids full rig re-read");
        r.point(3,{108,0,123});
        check(r.get().head.x==108,"no cached poses");
        r.names[r.id[3]]=name("c_neck");
        check(!r.get().token,"stale head index");
        r.names[r.id[3]]=name("c_head");
        r.names[28]=name("c_head");
        check(!r.get().token,"ambiguous head hash");
    }
    Rig r{};r.init(656);
    r.point(2,{180,0,145});r.point(3,{180,0,165});check(!r.get().token,"upright");
    r.point(2,{124,0,124});r.point(3,{60,0,124});check(!r.get().token,"long head stretch");
    r.point(3,{NAN,0,124});check(!r.get().token,"invalid pose");
    r.point(3,{106,0,6});check(!r.get().token,"low pose");
    r.point(3,{106,0,124});r.set(r.model+0x280,int(656));check(!r.get().token,"different bone count");
}
static void shoulders(){
    Rig r{};r.init(652);r.turn();
    const auto pose=r.get();
    check(pose.model && pose.upright && pose.sockets,"twisted shoulders from named sockets");
    r.names[34]=name("l_forearm");
    check(!r.get().token,"forearm cannot become a shoulder");
    r.arm(0,{75,0,154});
    check(!r.get().token,"stretched anatomy");
    r.arm(0,{NAN,0,140});
    check(!r.get().token,"invalid shoulder");
    r.turn();r.cache={};r.names[81]=name("r_arm");
    check(!r.get().token,"ambiguous shoulder index");
    const auto c=rules();
    Edge p{{29.16f,-14,145},{105.16f,-14,145},0,Edge::Fitted,2000000000,false};
    Edge q{{29.16f,14,145},{105.16f,14,145},0,Edge::Fitted,2016600000,false};
    LeanTouch hit{};
    check(!leanContact(p,q,{},pose,c,16,hit,true),"first entry requires prior anatomy");
    check(!leanContact(p,q,pose,pose,c,16,hit),"no retry or overlap authorization");
    auto changed=pose;++changed.model;
    check(!leanContact(p,q,changed,pose,c,16,hit,true),"no cross-model bridge");
    changed=pose;changed.left.x+=40.f;
    check(!leanContact(p,q,changed,pose,c,16,hit,true),"no jumping socket");
    check(leanContact(p,q,pose,pose,c,16,hit,true) && !hit.ended && hit.radius==8.f,
          "blade crosses only the shoulder between samples");
    p.guard.y=p.tip.y=0.f;
    hit={};
    check(!leanContact(p,q,pose,pose,c,16,hit,true),"no contact on withdrawal");
}
enum class Reject { None, Disabled, Classic, Slow, Stationary, Walk, PoseOnly, Shield, Pending, WrongPose, Limited,
                    RootChanged, NoStroke, Cold, Defensive, Exit, WrongEpoch, Follow, Held, NoSweep, Gesture, PoseGap, NoCut, OldCut, Changed, Unavailable, Offer };
static void cases(int hz,Reject kind,float dist=100,float z=124,bool expect=true,bool turned=false){
    auto t=leanTarget();
    if(turned){
        // Synthetic cut with the +54.781 measured 6.84 cm near miss,
        // 36 cm root offset and a 16.9 m/s stroke. No proxy enlargement.
        Rig r{};r.init(652);r.turn();
        t.a.x=t.b.x=144;t.lean=r.get();t.firstUpper=true;
        // Wind-up can still admit a new measured contact. The adapter
        // leaves review off, so existing defense is decided downstream.
        t.review=nullptr;t.reeval=false;
    }
    auto c=rules();Core game;Hit h[2]{};int hits=0;
    const float x=dist;
    const bool held=kind==Reject::Stationary || kind==Reject::Walk || kind==Reject::PoseOnly;
    if(kind==Reject::NoStroke)c.measuredPass=0;
    if(kind==Reject::Defensive){t.review=nullptr;t.firstUpper=false;}
    if(kind==Reject::Gesture)t.awaitMotion=true;
    if(kind==Reject::Pending)t.shieldPending=true;
    if(kind==Reject::Classic || kind==Reject::Disabled)t.lean={};
    if(kind==Reject::Shield){
        t.shield.item=11;t.shield.definition=123;t.shield.slot=56;
        t.shield.center={350,0,120}; t.shield.radius={3,20,25};
        t.shield.axis[0]={1,0,0};t.shield.axis[1]={0,1,0};t.shield.axis[2]={0,0,1};
    }
    if(kind==Reject::NoSweep)c.sweepMs=0;
    if(kind==Reject::Exit)game.markStruck(t.id,1900,t.swingAt);
    if(kind==Reject::Cold || kind==Reject::Offer)t.reeval=t.reevalPass=false;
    if(kind==Reject::Offer)t.upperOffer=true;
    if(kind==Reject::Held)t.owner=33;
    for(int k=-hz/6;k<=hz/8;++k){
        const float sec=float(k)/hz;
        const float y=(kind==Reject::Slow?100.f:turned?1690.f:500.f)*sec;
        const auto now=2000+llround(sec*1000);
        long long stamp=2000000000LL+llround(sec*1e9);
        const auto bladeY=held && kind!=Reject::Walk?0.f:y;
        V3 g={x-76,bladeY,z},tip={x,bladeY,z},body={0,kind==Reject::Walk?y:0,0};
        if(kind==Reject::Stationary){t.lean.head.y=t.lean.neck.y=t.lean.spine.y=-y;}
        Edge edge{{x-76,y,z},{x,y,z},0,Edge::Fitted,stamp,false};
        if(kind==Reject::Stationary || kind==Reject::Walk){edge.guard=g;edge.tip=tip;}
        if(kind==Reject::WrongPose)edge.poseNs=2000000000;
        if(kind==Reject::Limited)edge.limited=true;
        if(kind==Reject::RootChanged)t.lean.token++;
        if(kind==Reject::WrongEpoch)edge.source=(k&1)?Edge::Published:Edge::Fitted;
        if(kind==Reject::PoseGap)edge.poseNs=4000000000LL+k*61000000LL;
        if(kind==Reject::Follow)t.stroke=900;
        if(turned){
            c.cutPass=t.stroke;c.cutFrom=now-60;
            if(kind==Reject::NoCut)c.cutPass=0;
            if(kind==Reject::OldCut)c.cutFrom=now-121;
            if(kind==Reject::Changed)++t.lean.model;
            if(kind==Reject::Unavailable)t.lean.sockets=false;
            if(kind==Reject::Stationary)t.lean.left.y=t.lean.right.y=-y;
        }
        const int n=game.step(now,g,tip,&t,1,c,h,2,{},&body,0,&edge);
        if(n){
            check(h[0].target==t.id && h[0].stroke==t.stroke,"owner and pass preserved");
            check(h[0].leanContact && h[0].shieldSlot==0,"physical upper only");
            check(h[0].at.x>=96.f && h[0].at.x<=x && fabsf(h[0].at.y)<=10.f,"actual upper contact");
        }
        hits+=n;
    }
    if(hits!=int(expect))std::fprintf(stderr,"mode %d hz %d dist %.3f z %.3f hit %d expected %d\n",int(kind),hz,dist,z,hits,int(expect));
    check(hits==int(expect),"only intended measured strike");
}
static void segments(){
    auto c=rules();
    for(int hz:{20,24,30,36,45,60,63,67,72,80,90,100,120,144,165,240}){
        auto t=leanTarget();
        LeanTouch hit{};
        const float dt=1000.f/hz;
        Edge first{{24,-15,124},{100,-15,124},0,Edge::Fitted,2000000000,false};
        Edge second{{24,15,124},{100,15,124},0,Edge::Fitted,2000000000+int64_t(dt*1e6f),false};
        check(leanContact(first,second,t.lean,t.lean,c,dt,hit) && !hit.ended,"sweep crossed between poses only");
        hit={};
        check(!leanContact(first,second,{},t.lean,c,dt,hit),"no interpolation from missing skeleton");
        second.guard.y=second.tip.y=0;
        check(leanContact(first,second,{},t.lean,c,dt,hit) && hit.ended,"sampled endpoint on first pose");
        first.guard.x=second.guard.x=40;
        first.tip.x=second.tip.x=116;
        first.guard.z=first.tip.z=second.guard.z=second.tip.z=114;
        hit={};
        check(leanContact(first,second,t.lean,t.lean,c,dt,hit) && hit.ended &&
              hit.radius==14 && hit.point.x==116,"upper spine outside ordinary capsule");
        t.lean.neck.z+=58;
        hit={};
        check(!leanContact(first,second,leanTarget().lean,t.lean,c,dt,hit),"no teleport sweep");
    }
    Rig a{},b{};a.init(652);b.init(656,6);
    lean_contact::Table table{};
    const auto fresh=layoutReads;
    for(int i=0;i<150;++i){
        auto& rig=i%2?a:b;
        const auto def=Address(rig.def);
        const auto info=lean_contact::sample(table.get(def),{copy,nullptr},def,Address(rig.model),rig.root,100);
        check(info.token!=0,"both definitions bound");
    }
    check(layoutReads==fresh+2,"no per-target rig scan with multiple actors");
}
static void sweep(){
    for(int hz:{20,24,30,36,45,60,63,67,72,80,90,100,120,144,165,240}){
        cases(hz,Reject::None);
        cases(hz,Reject::None,105.16f,145,true,true);
        cases(hz,Reject::Offer,105.16f,145,true,true);
        cases(hz,Reject::None,103.95f,145,false,true);
        cases(hz,Reject::None,105.16f,151,false,true);
        for(auto r:{Reject::Disabled,Reject::Classic,Reject::Slow,Reject::Stationary,Reject::Walk,
                    Reject::PoseOnly,Reject::Shield,Reject::Pending,Reject::WrongPose,Reject::Limited,Reject::RootChanged,
                    Reject::NoStroke,Reject::Cold,Reject::Defensive,Reject::Exit,Reject::WrongEpoch,Reject::Follow,
                    Reject::Held,Reject::NoSweep,Reject::Gesture,Reject::PoseGap,Reject::NoCut,Reject::OldCut,
                    Reject::Changed,Reject::Unavailable})
            cases(hz,r,105.16f,145,false,true);
        cases(hz,Reject::None,95.95f,124,false);
        cases(hz,Reject::None,100,138.1f,false);
        for(auto r:{Reject::Disabled,Reject::Classic,Reject::Slow,Reject::Stationary,Reject::Walk,
                    Reject::PoseOnly,Reject::Shield,Reject::Pending,Reject::WrongPose,Reject::Limited,Reject::RootChanged,
                    Reject::NoStroke,Reject::Cold,Reject::Defensive,Reject::Exit,Reject::WrongEpoch,Reject::Follow,
                    Reject::Held,Reject::NoSweep,Reject::Gesture,Reject::PoseGap})
            cases(hz,r,100,124,false);
    }
}
int main(){
    binding();segments();shoulders();sweep();
    std::printf("PASS %d named-rig and bent-body checks from 20 to 240 Hz.\n",tests);
}
