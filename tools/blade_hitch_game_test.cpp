// Shim game globals only. Exercise the actual hitch bridge, geometry, strike
// recognition, replay and ownership transfer without a graphics device.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include "blade_hitch_intent.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
// Standalone probe driven by the production replay and bridge source.
#include "blade_contact_pose.h"
#include "sword_whoosh_motion.h"
#include <atomic>
using u64=uint64_t;using u32=uint32_t;
GvShared shared{};GvShared *S=&shared;
std::atomic<u64> g_lastSwingAt{},g_lastSwingBeganAt{},g_drawnAt{},g_dodgeAt{};
std::atomic<int> g_ghOn{},g_mythNoHits{},g_onSheathNow{};
struct Game { int xr=4; float unitsPerM=100; }g_cfg;
struct Gates { bool classic=false,phase=false,combo=false,claimed=false,dodge=false,parry=false,step=false,guard=false; } gate;
namespace combat_style {bool classic(){return gate.classic;} int hitLimit(int a){return a;}}
namespace vrin {std::atomic<u64> turnSeq{},jumpAt{};}
namespace ksnd {sword_whoosh_motion::BladeFit audioBladeFit;}
namespace cbt {
struct BladeQuery {
    blade_contact::Stamp stamp{};
    melee::Target targets[melee::shapeLimit]{};
    int index[melee::shapeLimit]{};
    u32 generation[melee::shapeLimit]{};
    int count=0,kind=0;
    bool staged=false,posted=false,two=false,velocityOk=false;
    u64 time=0,charged=0,stroke=0;
    float guard[3]{},velocity[3]{};
    melee::V3 datum{},tip{},body{},speed{};
    melee::Cfg rules{};
    blade_contact::Range range{};
    blade_contact::Steel published{};
};
atk::Intent intent{};
atk::Cfg acfg{};
combat_contact::BladePass physicalPass{};
melee::Core core{};
int reg[32]{};
namespace gtr {bool phase(int){return gate.phase;} bool inCombo(int){return gate.combo;}}
namespace eg {bool guardedFollowUp(int,u64){return gate.guard;}}
bool bladeClaimed(int,u64){return gate.claimed;}
bool dodgeProtected(u64){return gate.dodge;}
bool ordinaryParryProtected(int,u64,u64,const char*){return gate.parry;}
bool bladeStepActive(){return gate.step;}
}
namespace swd {
bool intentValid=true;
int intentRecenter=3;
float intentBasis[16]{},twoSteerK=.5f;
struct System { float hiltT=26.5f; } sys;
struct Control { float guardCm=17.5f;bool releaseHome=true;float gripOff=.3f; } cfg;
grip_relative::Trim handTrimNow(){return {};}
grip_relative::Trim g_gripBase{};
bool g_gripRelative=false;
float gestureLengthCm(){return 32.f;}
struct Response {struct Action {bool beganSwing=false;} action;} response;
void logf(const char*,...){}
#include "blade_hitch_game.inc"
}
namespace replay_check {

using namespace melee;
constexpr int64_t P0=612734556677889ll;
constexpr uint64_t Q0=508113019, U0=508105984, STROKE=Q0-88;
unsigned cases=0,groups=0,errors=0;
constexpr float setback=17.5f,grip=9.f,gesture=32.f,extension=35.f,reach=84.5f;
struct Fixture {
    int hz,dir;bool dual;
    const char* trajectory;
    int n;
    GvBladePath ring{};
    Cfg cfg{};
    Target tgt{};
    struct Frame { Edge edge{}; V3 datum{},tip{}; };
    Frame frm[64]{};
    const Frame& first()const{return frm[0];}
    const Frame& last()const{return frm[n-1];}
    GvBladeSample& at(int i){return ring.poses[(ring.sequence-ring.count+i)%GV_BLADE_HISTORY];}
    uint64_t elapsed(int i)const{return uint64_t((175*i+(n-1)/2)/(n-1));}
    void test(bool pass,const char* why,int i=0,float v=0)const {
        ++cases;
        if(pass)return;
        ++errors;
        if(errors<=12)std::printf("FAIL %s hz=%d side=%d hands=%d %s i=%d v=%f\n",why,hz,dir,dual?2:1,trajectory,i,v);
    }
    Fixture(int rate,int sign,bool both,const char* scenario,float x):hz(rate),dir(sign),dual(both),trajectory(scenario) {
        n=1+int(std::round(hz*.175));
        cfg.sweepMs=1;cfg.sweepStepCm=15;cfg.rigidArc=true;cfg.bladeSkipCm=15;
        cfg.measuredPass=STROKE;cfg.oneTarget=0;cfg.contactCm=10;cfg.minSpeed=1.8f;cfg.minTravelCm=14;
        tgt.a={x,0,25};tgt.b={x,0,170};tgt.id=bodyOwnerId(8,2);tgt.r=26;
        tgt.reeval=tgt.reevalPass=true;tgt.stroke=STROKE;tgt.swingAt=U0;
        tgt.review=[](const Target&,MotionRetry&,uint64_t,float){return MotionReview::Wait;};
        GvShared host{};
        host.poseValid=host.inActive=1;host.hostRecenterSeq=19;host.renderEpoch=51;host.theaterRecenter=3;
        host.head.q[3]=1;host.head.p[1]=1.71f;
        blade_contact::Range range{};range.setback=setback;range.applyLimit(gesture,70.f);
        const bool away=!std::strcmp(scenario,"away"),pause=!std::strcmp(scenario,"brake");
        for(int i=0;i<n;i++){
            float f=float(i)/float(n-1);
            // Synthetic path. Missing samples are not inferred from the
            // reported +27.23cm start and +13cm end gaps.
            const float dy=sqrtf(63.23f*63.23f-100.f);
            const float y=pause?dir*(-50.f+88.f*fmaxf(0.f,(f-.43f)/.57f)):
                       dir*(f*sqrtf(49.f*49.f-100.f)-(1.f-f)*dy);
            const float wrist=54.f-(away?fminf(29.f,fminf(73.5f*f,73.5f*(1-f))):0.f);
            host.inTime=host.displayTime=P0+(175000000ll*i+(n-1)/2)/(n-1);
            for(int k=0;k<2;k++){
                auto& h=host.hand[k];h.poseValid=21;h.squeeze=(k||dual)?.88f:.01f;h.trigger=.02f;
                h.grip.q[3]=1;h.grip.p[0]=-.01f*y;h.grip.p[1]=1.23f;h.grip.p[2]=-.01f*(wrist-(1-k)*16.f);
            }
            gvPublishBladeSample(host,true,51,3);
            const V3 g={wrist+grip,y,123};
            auto& q=frm[i];q.datum=add(g,{setback,0,0});q.tip=add(q.datum,{gesture+extension,0,0});
            const blade_contact::Steel steel{g,add(g,{76.f,0,0}),false};
            test(range.fit(q.datum,q.tip,steel,true,q.edge),"fitted");
            q.edge.poseNs=host.inTime;
            test(fabsf(q.edge.rail-setback)<.001f && fabsf(len(sub(q.edge.tip,g))-reach)<.001f &&
                 fabsf(len(sub(q.datum,q.edge.guard))-setback)<.001f,"calibration");
        }
        ring=host.bladeHistory;
    }
    uint32_t input(atk::Intent& attack,combat_contact::BladePass& pass,int i,int ms,float extra) {
        auto& s=at(i);atk::V3 hands[2]{};
        for(int h=0;h<2;h++){hands[h]=atk::relativeGrip(s.grip[h].p,s.head.p);hands[h].x+=extra;}
        auto tip=atk::relativeTip(s.grip[1].p,s.grip[1].q,s.head.p,gesture);
        tip.x+=extra;
        const auto now=Q0+ms;
        const auto e=attack.step(now,tip,hands,dual,s.trigger,cbt::acfg,true,false,true);
        pass.sample(now,attack.motionAt,attack.swingBeganAt,e&atk::E_SWING,attack.armed,
                    attack.lastSpeed<cbt::acfg.rearmSpeed,attack.turns,cfg.rearmMs);
        return e;
    }
    int uninterrupted(Hit& out, uint64_t& when)const {
        Core m{};V3 body{};
        for(int i=0;i<n;i++){
            auto& p=frm[i];auto target=tgt;target.swingClockNow=U0+elapsed(i);
            auto now=Q0+elapsed(i);
            if(m.step(now,p.datum,p.tip,&target,1,cfg,&out,1,{},&body,0,&p.edge)){
                when=now;
                return i;
            }
        }
        return -1;
    }
};

void bridge(int hz,int dir,bool two,const char* scenario,float x=157.5f){
    bool valid=!std::strcmp(scenario,"hit")||!std::strcmp(scenario,"two");
    const bool distraction=!std::strcmp(scenario,"two");
    const bool obstacle=!std::strcmp(scenario,"obstacle");
    const bool shield=!std::strcmp(scenario,"shield");
    const bool interrupt=!std::strcmp(scenario,"brake");
    Fixture f(hz,dir,two,scenario,x);
    f.trajectory=scenario;
    cbt::acfg={}; cbt::acfg.minSpeed=f.cfg.minSpeed; cbt::acfg.minTravelCm=f.cfg.minTravelCm;
    auto &intent=cbt::intent;auto &pass=cbt::physicalPass;auto& core=cbt::core;
    intent={};pass={};core={};gate={};g_cfg.xr=4;
    g_ghOn=g_mythNoHits=g_onSheathNow=0;
    swd::intentBasis[0]=swd::intentBasis[5]=swd::intentBasis[10]=swd::intentBasis[15]=1;
    ksnd::audioBladeFit.valid=true;ksnd::audioBladeFit.epoch=5;ksnd::audioBladeFit.primary={0,0,-1};ksnd::audioBladeFit.supported=two;
    g_lastSwingAt=U0;g_lastSwingBeganAt=STROKE;
    int hero=!std::strcmp(scenario,"young")?634:655;
    auto stamp=blade_contact::Stamp{{1234,5,hero},16130,2,P0,51,19,3};
    swd::BladeHitch b{};
    cbt::BladeQuery w{};
    w.time=Q0; w.range.setback=setback;w.range.applyLimit(gesture,70);w.datum=f.first().datum;w.tip=f.first().edge.tip;
    w.rules=f.cfg;w.count=1;w.stroke=STROKE;w.two=two;w.targets[0]=f.tgt;w.targets[0].swingClockNow=U0;
    w.index[0]=8;w.generation[0]=2;
    if(distraction||obstacle||shield){
        w.count=2;w.targets[1]=w.targets[0];w.targets[1].id=bodyOwnerId(7,2);
        w.index[1]=7;w.generation[1]=2;
        if(distraction)w.targets[1].a.y=w.targets[1].b.y=120.f;
        if(shield){w.targets[1].shieldPending=true;w.targets[1].a.y=w.targets[1].b.y=80.f;}
    }
    gate.classic=!std::strcmp(scenario,"classic");
    S->bladeHistory=f.ring;
    f.input(intent,pass,0,-88,dir*18.45f);
    f.input(intent,pass,0,0,0.f);
    if(interrupt){
        // A pause can be too short to re-arm at low rates. Ask the real
        // uninterrupted detector whether this is still the same cut.
        Hit preview{};uint64_t when=0;
        if(f.uninterrupted(preview,when)>0){
            auto virtualIntent=intent;auto virtualPass=pass;
            valid=true;
            for(unsigned k=1;k<f.n && Q0+f.elapsed(k)<=when;k++){
                if(f.input(virtualIntent,virtualPass,k,int(f.elapsed(k)),0.f)&atk::E_SWING)valid=false;
                if(virtualPass.rearmed || virtualPass.id!=pass.id || virtualPass.turns!=pass.turns)valid=false;
            }
        }
    }
    swd::response.action.beganSwing=true;
    Hit hits[shapeLimit]{};
    if(hero==634)w.rules.rigidArc=false;
    f.test(!b.step(w,stamp,f.first().edge,w.count,hits,nullptr),"initial hit");
    f.test(b.selected==-1,"initial selected");
    if(valid)f.test(b.count==w.count,"tracker armed");
    if(valid)f.test(fabsf(b.previous.gripCm-9)<.001f&&fabsf(b.previous.tipCm-32)<.001f,"matched blade settings");
    f.input(intent,pass,f.n-1,175,0.f);
    swd::response.action.beganSwing=false;
    stamp.sample=f.last().edge.poseNs;++stamp.tick;++stamp.serial;
    w.time=Q0+175;w.datum=f.last().datum;w.tip=f.last().edge.tip;w.rules.measuredPass=0;
    w.targets[0].swingClockNow=U0+175;w.targets[1].swingClockNow=U0+175;
    auto e=f.last().edge;
    if(!std::strcmp(scenario,"tick"))++stamp.tick;
    if(!std::strcmp(scenario,"origin"))++stamp.origin;
    if(!std::strcmp(scenario,"epoch"))++stamp.epoch;
    if(!std::strcmp(scenario,"rig"))++stamp.actor.epoch;
    if(!std::strcmp(scenario,"wall"))e.limited=true;
    if(!std::strcmp(scenario,"turn"))++vrin::turnSeq;
    if(!std::strcmp(scenario,"dodge"))++g_dodgeAt;
    if(!std::strcmp(scenario,"jump"))++vrin::jumpAt;
    if(!std::strcmp(scenario,"redraw"))++g_drawnAt;
    if(!std::strcmp(scenario,"sheathe"))g_onSheathNow=1;
    if(!std::strcmp(scenario,"ghost"))g_ghOn=1;
    if(!std::strcmp(scenario,"ability"))g_mythNoHits=1;
    if(!std::strcmp(scenario,"new"))swd::response.action.beganSwing=true;
    if(!std::strcmp(scenario,"lost"))S->bladeHistory.count=0;
    if(!std::strcmp(scenario,"recycled"))++w.targets[0].id;
    if(!std::strcmp(scenario,"hand"))w.two=!w.two;
    if(!std::strcmp(scenario,"claimed"))gate.claimed=true;
    if(!std::strcmp(scenario,"combo"))gate.combo=true;
    if(!std::strcmp(scenario,"phase"))gate.phase=true;
    if(!std::strcmp(scenario,"step"))gate.step=true;
    if(!std::strcmp(scenario,"parry"))gate.parry=true;
    if(!std::strcmp(scenario,"guard"))gate.guard=true;
    if(!std::strcmp(scenario,"charge"))w.charged=Q0;
    if(!std::strcmp(scenario,"heavy"))w.kind=1;
    if(!std::strcmp(scenario,"dodgeProtected"))gate.dodge=true;
    auto count=b.step(w,stamp,e,w.count,hits,nullptr);
    f.test(int(valid)==count,"bridge result",int(x),count);
    f.test(b.selected==int(valid)-1,"selection",b.selected,count);
    if(count){
        Hit reference{};uint64_t when=0;
        f.test(f.uninterrupted(reference,when)>0,"uninterrupted contact");
        f.test(when==hits[0].reviewedAt,"matched full-rate contact time",0,float(int64_t(when)-int64_t(hits[0].reviewedAt)));
        f.test(melee::len(melee::sub(hits[0].at,reference.at))<.02f,"world contact",int(x),melee::len(melee::sub(hits[0].at,reference.at)));
        f.test(fabsf(hits[0].travel-reference.travel)<.02f,"motion travel",int(x),hits[0].travel-reference.travel);
        f.test(fabsf(hits[0].speed-reference.speed)<.02f,"matched speed",int(x),hits[0].speed-reference.speed);
        f.test(fabsf(hits[0].stationSpeed-reference.stationSpeed)<.02f,"matched station",int(x),hits[0].stationSpeed-reference.stationSpeed);
        f.test(fabsf(hits[0].railDistance-reference.railDistance)<.02f,"matched rail",int(x),hits[0].railDistance-reference.railDistance);
        f.test(hits[0].target==f.tgt.id&&hits[0].stroke==STROKE,"claimed right stroke");
        f.test(core.hms[core.hn-1]==w.time&&core.hn==1,"live stays current");
        f.test(core.lastHit==w.time&&core.ownerAt[0]==w.time&&core.ownerStroke[0]==STROKE,"delivery claimed");
        f.test(core.hits==1&&core.needExit[0],"one hit claimed");
        f.test(b.at==U0+(hits[0].reviewedAt-Q0)&&b.at>U0&&b.at<U0+175,"paired clocks");
        f.test(!blade_hitch::claim(core,b.trial,hits[0],w.time,U0+175),"duplicate claim");
        if(distraction)f.test(core.tms[1]==w.time&&!core.ownerAt[1]&&!core.needExit[1],"no change to other actor");
    }else f.test(core.hits==0,"no ghost hit");
    ++groups;
}
}
int main(){
using namespace replay_check;
for(int hz:{20,24,30,36,40,45,48,50,60,64,67,72,75,80,85,90,100,120,144,165,180,200,240})
for(int dir:{-1,1})for(bool two:{false,true})
for(auto s:{"hit","two","obstacle","shield","brake","away","wall","tick","origin","epoch","rig","turn","dodge","jump","redraw","sheathe","ghost","ability","new","lost","recycled","hand","claimed","combo","phase","step","parry","guard","charge","heavy","dodgeProtected","classic","young"}){bridge(hz,dir,two,s); if(!std::strcmp(s,"hit")){bridge(hz,dir,two,s,111.f);bridge(hz,dir,two,s,87.f);}}
printf("groups=%u checks=%u failed=%u\n",groups,cases,errors);
return errors?1:0;
}
