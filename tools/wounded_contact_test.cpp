// Exercise the shipping contact adapter. Only game-owned objects and calls are doubles.
#include <atomic>
#include <cassert>
#include <cfloat>
#include <cstdio>
#include "../mod/src/melee.h"
#include "../mod/src/combat_contact_identity.h"
using u64=uint64_t;using u32=uint32_t;using u8=uint8_t;
static u64 tick=2000, nStrikes=0,nKills=0,g_ourHitAt=0,receipt=0,delivery=0;
static u64 GetTickCount64(){return tick;}
static int GetCurrentThreadId(){return 19;}
static std::atomic<int> t_tick{19},nOffTick{0},g_vrKatanaDrawn{1},g_mythStandoff{0},g_mythNoHits{0};
static std::atomic<u64> physicalStroke{1200},g_lastSwingAt{2000};
static bool hitOn=true,strikeOk=true,deliverOn=true,injecting=false,g_playFlat=false;
static bool activity=false,third=false,low=true,modeOk=true,defending=false,unload=false;
static int cls=14,attitudeCode=2,reachCm=450,rumbleMs=70,events=0,contacts=0,cues=0,releases=0;
static float rumble=.9f;
alignas(16) static u8 hero[0x4000]{},npc[0x4000]{},memory[0x210]{};
static u8 *reg[]={npc};static u32 regGen[]={7};static int regHostile[]={0},ctTab[8]{};
static int &state=*(int *)(npc+0x3DFC);
static float &hp=*(float *)(npc+0x1974);
static float rdF(u8 *p){return *(float *)p;}
static bool rdF3(u8*,float *p){p[0]=100;p[1]=p[2]=0;return true;}
static bool readable(u8 *p,int){return p!=nullptr;}
static bool hasHandleHit(u8 *){return modeOk;}
static int clsOf(u8 *){return cls;}
static int attitude(u8 *,u8 *){return attitudeCode;}
static bool readable(const float *p,size_t){return p!=nullptr;}
static struct {float unitsPerM=100;} g_cfg;
static bool activityBody(){return activity;}
static int deflectDrop(u64,u8*,int*,int,u64){return defending;}
static bool bladeClaimed(int,u64 stroke){return receipt==stroke;}
struct BladeDelivery {explicit BladeDelivery(u64 s){delivery=s;}~BladeDelivery(){delivery=0;}};
static void settleBlade(int){receipt=delivery;}
static void noteBladeContact(u64,u64,int){++contacts;}
static void logf(const char *,...){}
namespace sword {enum{S_DRAWN=2};}
namespace fp {
static constexpr int JOINT_CAP=1024;
static int raised=1;
static u8 *modelOf(u8*){
    alignas(16) static u8 node[0x300]{};
    static float joint[33][16]{};
    for(int i=1;i<=32;i++){
        joint[i][12]=95;joint[i][13]=(i&1)?-70.f:70.f;
        joint[i][14]=!low || i<=raised ? 160.f:30.f;
    }
    *(float **)(node+0x278)=joint[0];*(int *)(node+0x280)=33;
    return node;
}
static std::atomic<int> rigKind{655};
static std::atomic<u64> rigEpoch{4};
static u8 *heroPtr(){return hero;}
struct SwordPub{int state=2;};
static int swordSnapshot(SwordPub&){return 0;}
}
namespace shade {static bool gameplayNow(){return true;}}
namespace vrin {
static bool manualThird(){return third;}
static void pulseHeld(int,float,u32){++cues;}
}
namespace ksnd {static void hitPlay(const float *){}}
static melee::Core core;static melee::Cfg mcfg;
static combat_contact::BladePass physicalPass;
static void release(u8 *msg,u64){assert(msg==memory);++releases;}
static u8 *allocate(){return memory;}
static void construct(u8 *msg,u8 *target){
    static u8 *vt[3]={nullptr,nullptr,(u8*)release};
    memset(msg,0,sizeof memory);*(u8***)msg=vt;*(u8**)(msg+0x30)=target;
}
static void setHandle(u8 **slot,u8 *actor){*slot=actor;}
static void send(u8 *msg){
    assert(injecting && receipt==physicalStroke && delivery==receipt);
    assert(*(u8**)(msg+0x30)==npc && *(u8**)(msg+0x48)==hero);
    assert(*(u32*)(msg+0x90)==0x00400001 && *(float*)(msg+0x94)==-FLT_MAX);
    assert(*(int*)(msg+8)==1 && *(int*)(msg+0x28)==2 && state==2);
    ++events;if(unload)reg[0]=nullptr;else state=3;
}
static auto pPool=&allocate;static auto pCtor=&construct;static auto pSetH=&setHandle;static auto pDeliver=&send;
#include "../mod/src/low_target.inc"
#include "../mod/src/wounded_contact.inc"
int main(){
    using namespace wounded_contact;
    *(float*)(npc+0x1970)=200;state=2;hp=0;
    float root[]={100,0,0},a[3]{},b[3]{};
    assert(!bodyLow(npc,root,a,b)); // original living check
    assert(bodyLow(npc,root,a,b,nullptr,true) && a[2]==30 && b[2]==30);
    fp::raised=10;assert(!bodyLow(npc,root,a,b,nullptr,true));
    fp::raised=0;assert(bodyLow(npc,root,a,b));fp::raised=1;
    mcfg.sweepMs=1;physicalPass.id=1200;physicalPass.recognizedPass=true;
    assert(!begin(true).stroke);
    for(bool* sw:{&g_playFlat,&third,&activity}){*sw=true;assert(!begin(false).stroke);*sw=false;}
    fp::rigKind=634;assert(!begin(false).stroke);fp::rigKind=655;
    g_mythStandoff=1;assert(!begin(false).stroke);g_mythStandoff=0;
    g_mythNoHits=1;assert(!begin(false).stroke);g_mythNoHits=0;
    g_vrKatanaDrawn=0;assert(!begin(false).stroke);g_vrKatanaDrawn=1;
    physicalPass.recognizedPass=false;assert(!begin(false).stroke);physicalPass.recognizedPass=true;
    auto attempt=[](int hz,float speed,float bodyStep,float y=0.f) {
        const auto pass=begin(false);assert(pass.stroke);
        const float xyz[]={bodyStep,0,0};const auto origin=melee::v3(0,0,0);
        core.reset();const u64 dt=(1000+hz/2)/hz;
        for(int j=6;j>0;--j) {
            const float z=45.f+speed*j*dt*.1f;
            core.seed(1400-j*dt,{30,y,z},{100,y,z},mcfg,&origin);
        }
        sample(pass,0,1400,xyz,{30+bodyStep,y,45},{100+bodyStep,y,45},true);
        assert(core.hn==6 && core.nt==0 && core.hits==0);
    };
    for(int invalid:{0,1,3,4}){state=invalid;attempt(90,7,0);assert(!count);}
    state=2;hp=25;attempt(90,7,0);assert(!count);hp=0;
    cls=16;attempt(90,7,0);assert(!count);cls=14;
    attitudeCode=1;attempt(90,7,0);assert(!count);attitudeCode=2;
    low=false;attempt(90,7,0);assert(!count);low=true;
    defending=true;attempt(90,7,0);assert(!count);defending=false;
    for(int hz:{30,36,45,60,72,80,90,120,144}){
        attempt(hz,0,30);assert(!count);attempt(hz,.2f,0);assert(!count);
        attempt(hz,7,0,160);assert(!count);
        attempt(hz,7,0);assert(count==1);++regGen[0];drain();assert(!count && !events);
        attempt(hz,7,0);++fp::rigEpoch;drain();assert(!events);
        attempt(hz,7,0);state=3;drain();assert(!events);state=2;
        attempt(hz,7,0);g_vrKatanaDrawn=0;drain();assert(!events);g_vrKatanaDrawn=1;
        attempt(hz,7,0);g_mythNoHits=1;drain();assert(!events);g_mythNoHits=0;
        attempt(hz,7,0);nOffTick=1;drain();assert(!events);nOffTick=0;
        attempt(hz,7,0);modeOk=false;drain();assert(!events);modeOk=true;
        attempt(hz,7,0);hp=100;drain();assert(!events);hp=0;
        attempt(hz,7,0);defending=true;drain();assert(!events);defending=false;
        attempt(hz,7,0);tick+=201;drain();tick-=201;assert(!events);
        attempt(hz,7,0);attempt(hz,7,0);assert(count==1);
        assert(touched(1200) && !touched(1201));drain();assert(!touched(1200));
        assert(events==1 && releases==1 && !injecting && state==3 && cues==2);
        state=2;attempt(hz,7,0);assert(!count);receipt=events=releases=cues=0;
    }
    unload=true;attempt(90,7,0);drain();assert(events==1 && releases==1 && !cues);
    puts("PASS wounded NPC contact, live/corpse exclusion, stroke, motion, low pose, ownership, defense, release and callback invalidation at 30-144 Hz");
}
