"""Exercise real handoff, sampled joints, cutting sweep and tick consumer without a game.
The native character list, attack dispatch and cosmetic feedback are stand-ins.
"""
from pathlib import Path
import argparse
import subprocess

root = Path(__file__).resolve().parents[1]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler', type=Path, required=True)
p.add_argument('--output', type=Path, default=root/'build/blade-contact-check')
a = p.parse_args()
src = root/'mod/src'
game = (src/'gotvr.cpp').read_text(encoding='utf-8')
finish = game[game.index('static void finishBladeContact(){'):].split('\n}',1)[0]+'\n}'
assert game.index('sampleContactSteel(nd,pose,cnt,jobSword') < game.index('bladePose.publish(jobSword.value')
assert game.index('cbt::bladeQuery.publish(sp);') < game.index('fp::swordPublish(k, sp, &ap);')
assert game.count('swd::finishBladeContact();')==1
assert game.index('swd::finishBladeContact();') < game.index('deliverSceneryContacts();')
sig = (src/'blade_contact_game.inc').read_text().split('static int judgeBlade(')[1].split(';')[0]
sig=sig.replace('samplePath=nullptr','samplePath').replace('sampleTime=0','sampleTime')
cpp=r'''
#include "combat_style.h"
#include <atomic>
#include <array>
#include <cassert>
#include <cstdio>
#define NOMINMAX
#include "blade_hitch_intent.h"
#include "blade_contact_pose.h"
#include "wipe_steel.h"
using u8=uint8_t;using u32=uint32_t;using u64=uint64_t;
std::atomic<u64> g_simTicks{8};
std::atomic<u32> g_renderEpoch{1},g_consumedLocalOrigin{3};
std::atomic<int> g_freezeNow{},g_zPhase{},g_mythStandoff{},g_flatRender{};
constexpr float g_nativeUnitsPerM=100;
bool g_playFlat=false;
struct {float unitsPerM=100;int xr=4;} g_cfg;
struct Shared {LONG theaterRecenter=7;LONG poseSeq=0;GvBladePath bladeHistory{};} shared,*S=&shared;
std::atomic<u64> g_ghOn{},g_mythNoHits{},g_onSheathNow{},g_lastSwingBeganAt{},g_lastSwingAt{},
    g_drawnAt{},g_dodgeAt{};
namespace vrin {std::atomic<u64> turnSeq{},jumpAt{};}
namespace ksnd {struct{bool valid=false;u64 epoch=0;melee::V3 primary{};}audioBladeFit;}
grip_relative::Trim handTrimNow(){return {};}
grip_relative::Trim g_gripBase{};
bool g_gripRelative=false;
static void logf(const char*,...){}
namespace vrin {bool manualThird(){return false;}}
namespace sword {enum{S_DRAWN=2};}
namespace prologue_targeting_game{bool exactLesson(){return false;}}
namespace fp {
alignas(float) u8 node[0x150+64]{};
int nJ=655;
avatar_rig::Owner rigOwner(u8* n,int count){return {uintptr_t(n),2,count};}
struct SwordPub {
    blade_contact::Stamp contactStamp{};
    avatar_rig::Owner owner=rigOwner(node,nJ);
    int64_t drawSample=0;
    LONG sourceRecenter=7;
    int state=sword::S_DRAWN;
    bool katOk=true,looseBlade=false;
    float katT[3]{},katAx[3]{0,0,-1};
};
struct SwordPoseInput{int index=0;SwordPub value;struct {int64_t sourceTime=0;} arms;};
bool armSolvedJob[2]={true,true};
int frameCtr(){return 4;}
namespace contacts{
struct {const float*source=nullptr;int sourceFrame=4;
    struct {struct {bool worldHand=false,worldWeapon=false;}contact[2];
    bool crossedUnresolved=false;}accepted;} drawn;
}
#include "blade_contact_job.inc"
}
namespace cbt {
combat_contact::BladePass physicalPass;
atk::Intent intent;atk::Cfg acfg;
bool bladeClaimed(int,u64){return false;}
bool bladeStepActive(){return false;}
bool dodgeProtected(u64){return false;}
bool ordinaryParryProtected(int,u64,u64,const char*){return false;}
namespace gtr {bool phase(int){return false;} bool inCombo(int){return false;}}
namespace eg {bool guardedFollowUp(int,u64){return false;}}
constexpr int NR=2;
const char* enemyLabel(int actor){assert(actor==1 || actor==2);return "test";}
u32 regGen[NR]={3,6}; int reg[NR]={1,2};
bool alive(int actor){return actor>0;} bool hostile(int){return true;}
void readHeldShield(melee::Target&,int){assert(false && "no shield read for an ordinary body");}
bool hitOn=true,strikeOk=true;
float bladeCutCm=70;
std::atomic<u64> physicalStroke{1};
melee::Core core;
namespace wounded_contact {
    int reads=0;
    void scan(u64,melee::V3,melee::V3,melee::V3,bool,const melee::Cfg &rules,const melee::Edge *edge) {
        assert(rules.rigidArc && edge && edge->source!=melee::Edge::Physical);
        ++reads;
    }
}
#include "blade_contact_game.inc"
int calls=0,hits[NR]{},mesh=0;
static int judgeBlade(@SIG@{
    ++calls;
    assert(edge);
    mesh+=edge->source==melee::Edge::Fitted;
    for(int k=0;k<nh;k++){
        int i=0;while(i<nt && tg[i].id!=h[k].target)++i;
        assert(i<nt && h[k].stroke==physicalStroke.load());
        assert(h[k].at.z>=14.99f && h[k].at.z<31.f);
        ++hits[idx[i]];
    }
    return nh;
}
}
namespace swd {
struct {int state=sword::S_DRAWN;float hiltT=26.5f;}sys;
struct {float guardCm=17.5f,gripOff=.3f;bool releaseHome=true;}cfg;
bool intentValid=false;
LONG intentRecenter=7;
float intentBasis[16]{},twoSteerK=.5f;
float gestureLengthCm(){return 32.f;}
bool activityBody(){return false;}
struct {struct{bool beganSwing=true;}action;bool heavy=false;int first=0;u64 now=0;}response;
int swings=0,feedback=0;
template<class... T> void afterSwingContact(T...){++swings;}
template<class... T> void impactCue(T...){++feedback;}
#include "blade_hitch_game.inc"
@FINISH@
}
static fing::Aff translated(float x,float y,float z){
    return {{1,0,0,0,1,0,0,0,1},{x,y,z}};
}
static int run(int hz,int joint,int mode,bool two,int scenario){
    using namespace fp;
    using namespace cbt;
    core={};hits[0]=hits[1]=0;
    const int baseline=calls,before=mesh;
    ++physicalStroke;
    melee::Cfg cfg;
    cfg.bladeSkipCm=15;cfg.minTravelCm=14;cfg.minSpeed=1.8f;cfg.contactCm=1;
    cfg.oneTarget=0;cfg.sweepMs=1;cfg.rigidArc=true;
    melee::Target t[3];int idx[]={0,0,1};
    for(int k=0;k<3;k++){
        t[k].id=k+5;t[k].r=5;t[k].a={0,-9,20};t[k].b={0,9,20};
        t[k].stroke=physicalStroke.load();t[k].swingAt=1000;t[k].swingClockNow=1003;
        t[k].reeval=t[k].reevalPass=true;
    }
    t[1].owner=t[0].id;
    std::array<float,655*16> palette{};
    auto* at=palette.data()+16*joint;
    contacts::drawn.source=palette.data();
    fing::toPose(translated(12,1,0),(float*)(node+0x150));
    const int steps=(hz+4)/5;
    for(int i=0;i<=steps;++i){
        ++g_simTicks;
        const u64 now=1000+(i*1000+hz/2)/hz;
        g_zPhase=(mode==0||mode==3)?0:-1;
        g_freezeNow=0;
        const float x=i*80.f/steps-40;
        const float hand=scenario==1 ? -40 : x;
        const float shown=scenario==2 ? -40 : x;
        const float p[3]={hand,0,17.5f},v[3]={400,0,0};
        SwordPoseInput job;
        auto& sp=job.value;
        sp.katT[0]=hand;sp.katT[2]=p[2];
        job.arms.sourceTime=sp.drawSample=now*1000000;
        bladeQuery.open(sp.owner,sp.drawSample,sp.sourceRecenter,17.5f);
        auto stage=[&]{
            return stageBlade(cfg,t,idx,3,now,{hand,0,17.5f},{hand,0,84.5f},
                {},{},p,v,true,0,two,0,32.f);
        };
        assert(stage() && !stage());
        bladeQuery.publish(sp);
        const auto ticket=sp.contactStamp;
        assert(ticket.valid());
        wipe::SteelAnchor anchor;
        anchor.rig=sp.owner.epoch;anchor.sourceRecenter=7;
        fing::toPose(translated(1,-1,0),at);
        anchor.bind(joint,at,translated(1,-.48f,-8.54f));
        fing::toPose(translated(shown-12,-1,0),at);
        blade_contact::Steel result;
        auto sample=[&]{return sampleContactSteel(node,palette.data(),nJ,job,&anchor,
                                sp.drawSample,g_renderEpoch.load(),result);};
        const int phase=g_zPhase.load();
        g_zPhase=1;assert(!sample());g_zPhase=phase;
        g_freezeNow=1;assert(!sample());g_freezeNow=0;
        ++job.arms.sourceTime;assert(!sample());--job.arms.sourceTime;
        assert(sample() && std::abs(result.guard.x-shown)<.01f && std::abs(result.guard.z)<.01f);
        auto bogus=ticket;++bogus.serial;assert(!bladePose.publish(bogus,result,100));
        if(scenario!=3){
            assert(bladePose.publish(ticket,result,100));
            assert(!bladePose.publish(ticket,result,100));
        }
        if(scenario==4)++regGen[0];
        if(scenario==5)++S->theaterRecenter;
        swd::finishBladeContact();
        if(scenario==5)--S->theaterRecenter;
        if(mode==1)g_freezeNow=1;
        if(mode==0||mode==3)g_zPhase=1;
        swd::finishBladeContact();
        assert(!bladePose.publish(ticket,result,100));
        assert(calls==baseline+(scenario==5?0:i+1));
        assert(swd::swings==calls && swd::feedback==calls);
        assert(wounded_contact::reads==calls);
    }
    assert(mesh==before+((scenario==3||scenario==5)?0:steps+1));
    return hits[0]*10+hits[1];
}
int main(){
    using namespace blade_contact;
    Edge e;Steel steel{{0,0,0},{0,0,76},false};
    Range r{17.5f,0};
    for(float cap:{20.f,36.f,70.f}){
        r.applyLimit(32,cap);
        assert(r.fit({0,0,17.5f+r.originalTrim},{0,0,84.5f},steel,true,e));
        assert(fabsf(e.guard.z-fmaxf(0.f,49.5f-cap))<.001f && fabsf(e.tip.z-84.5f)<.001f);
        assert(fabsf(e.guard.z+e.rail-17.5f-r.originalTrim)<.001f);
    }
    steel.wall=true;
    assert(r.fit({0,0,17.5f},{0,0,84.5f},steel,true,e) && fabsf(e.tip.z-76)<.001f);
    cbt::BladeTraceLog trace{};
    assert(!trace.take(10,900,false,trace.Near));
    assert(trace.take(10,1000,true,0));
    assert(!trace.take(10,1001,false,0));
    assert(trace.take(10,1050,false,trace.Near));
    assert(!trace.take(10,1051,false,trace.Near));
    assert(trace.take(10,1060,false,trace.Overlap));
    assert(trace.take(10,1070,false,trace.Proposal));
    assert(!trace.take(10,1080,false,trace.Proposal));
    assert(!trace.take(10,1351,false,trace.Discard));
    assert(!trace.take(11,1352,false,trace.Proposal));
    assert(trace.take(11,1353,true,trace.Proposal));
    int cases=0;
    for(int hz:{30,36,40,45,49,60,72,80,90,120,144,165})
    for(int joint:{592,637}) for(int mode=0;mode<4;mode++) for(bool two:{true,false})
    for(int scenario=0;scenario<6;scenario++){
        const int contacts=run(hz,joint,mode,two,scenario);
        const int expected=scenario==0||scenario==3?11:scenario==4?1:0;
        if(contacts!=expected){
            fprintf(stderr,"hz=%d joint=%d mode=%d two=%d scenario=%d got %d expected %d\n",
                    hz,joint,mode,two,scenario,contacts,expected);
            return 1;
        }
        ++cases;
    }
    printf("PASS %d blade handoffs: both joints, primary/frozen phases, per-owner hits, stationary hand/mesh, fallback, recycled actors and recenter.\n",cases);
}
'''
a.output.mkdir(exist_ok=True,parents=True)
test,exe=a.output/'actual.cpp',a.output/'actual.exe'
test.write_text(cpp.replace('@SIG@',sig).replace('@FINISH@',finish))
cc=a.compiler/'clang++.exe' if a.compiler.is_dir() else a.compiler
subprocess.run([cc,'-std=c++17','-O2','-static','-I'+str(src),test,'-o',exe],check=True)
subprocess.run([exe],check=True)
