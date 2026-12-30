// Exercise the shipping contact adapter. Only game-owned objects and calls are doubles.
#include <atomic>
#include <cassert>
#include <cfloat>
#include <cstdio>
#include <cstring>
#include "../mod/src/melee.h"
#include "../mod/src/sword_rhythm.h"
#include "../mod/src/combat_contact_identity.h"
#include "../mod/src/fragment_runtime.h"
using u64=uint64_t;using u32=uint32_t;using u8=uint8_t;
static u64 tick=2000, nStrikes=0,nKills=0,g_ourHitAt=0,receipt=0,delivery=0;
static u64 GetTickCount64(){return tick;}
static int GetCurrentThreadId(){return 19;}
static std::atomic<int> t_tick{19},nOffTick{0},g_vrKatanaDrawn{1},g_mythStandoff{0},g_mythNoHits{0};
static std::atomic<u64> physicalStroke{1200},g_lastSwingAt{2000};
static bool hitOn=true,strikeOk=true,deliverOn=true,injecting=false,g_playFlat=false;
static bool badAxis=false,failPool=false,nativeReject=false,retain=false,expectReaction=false;
static unsigned reactions=0,tagCopies=0,sounds=0,positionReads=0,observations=0;
static bool activity=false,third=false,low=true,modeOk=true,defending=false,unload=false;
static int cls=14,attitudeCode=2,reachCm=450,rumbleMs=70,events=0,contacts=0,cues=0,releases=0;
static float rumble=.9f;
alignas(16) static u8 hero[0x4000]{},npc[0x4000]{},memory[0x210]{};
static bool safeCopy(void *out,const void *p,size_t bytes){
    if(!p || (badAxis && p==npc+0x150))return false;
    memcpy(out,p,bytes);return true;
}
static constexpr int NR=1;static u8 *reg[]={npc};static u32 regGen[]={7};static int regHostile[]={0},ctTab[8]{};
static int &state=*(int *)(npc+0x3DFC);
static float &hp=*(float *)(npc+0x1974);
static float rdF(u8 *p){return *(float *)p;}
static bool rdF3(u8*,float *p){++positionReads;p[0]=100;p[1]=p[2]=0;return true;}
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
static void logf(const char *line,...){
    if(strstr(line,"max joint"))++observations;
}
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
namespace ksnd {static void hitPlay(const float *){++sounds;}}
static melee::Core core;static melee::Cfg mcfg;
static combat_contact::BladePass physicalPass;
static struct { strike_motion::SwordRhythm rhythm; } contactSamples;
static std::atomic<u64> g_lastSwingBeganAt{1200};
static struct {u64 motionAt=0,lastNow=0;int n=0;} intent;
static void release(u8 *msg,u64){assert(msg==memory);++releases;}
static u8 *allocate(){return failPool?nullptr:memory;}
static void copyTags(u8 *dst,const void *span){
    assert(dst==memory+0x58 && *(int*)(memory+0x28)==0);
    const u64 *ptr=nullptr;
    int n=0;
    memcpy(&ptr,span,sizeof ptr);
    memcpy(&n,(const u8*)span+8,sizeof n);
    assert(ptr && n==1 && *ptr==0xC4D8AF20A0D3B3AAull);
    memcpy(dst,ptr,sizeof *ptr);
    ++tagCopies;
}
static auto pTags=&copyTags;
static void construct(u8 *msg,u8 *target){
    static u8 *vt[3]={nullptr,nullptr,(u8*)release};
    memset(msg,0,sizeof memory);*(u8***)msg=vt;*(u8**)(msg+0x30)=target;
}
static void setHandle(u8 **slot,u8 *actor){*slot=actor;}
static void send(u8 *msg){
    assert(injecting && receipt==physicalStroke && delivery==receipt);
    assert(*(u8**)(msg+0x30)==npc && *(u8**)(msg+0x48)==hero);
    const u32 flags=*(u32*)(msg+0x90);
    assert(flags==(expectReaction?0x00401001u:0x00400001u) && *(float*)(msg+0x94)==-FLT_MAX);
    assert(*(u64*)(msg+0x38)==0x07222524ull && !*(u64*)(msg+0x1C0));
    // Life state and the NPC reaction are independent. An HP-only
    // message would pass the old test while leaving the crawl active.
    if(flags&0x1000u){
        assert(*(u64*)(msg+0x58)==0xC4D8AF20A0D3B3AAull);
        assert(!memcmp(msg+0xD0,npc+0x150,16));
        if(!nativeReject && !unload)++reactions;
    }else assert(!*(u64*)(msg+0x58) && !*(u64*)(msg+0xD0));
    assert(*(int*)(msg+8)==1 && *(int*)(msg+0x28)==2 && state==2);
    if(nativeReject)return;
    if(retain)++*(int*)(msg+8);
    ++events;if(unload)reg[0]=nullptr;else state=3;
}
static auto pPool=&allocate;static auto pCtor=&construct;static auto pSetH=&setHandle;static auto pDeliver=&send;
// The native effects and pose matcher are exercised in dismemberment_test.
// Here verify the adapter carries the measured point through the receipt,
// issuing its presentation once, outside the delivery callback.
namespace fragments {
static unsigned shown=0;
static death_fx::WoundMark woundMark(int i,const melee::Hit& hit,const melee::Core& probe,float limit) {
    assert(i==0 && reg[i]==npc && state==2 && hp==0 && probe.hn>=2);
    assert(hit.stroke==physicalStroke && hit.at.y==0 && limit==45.f+mcfg.contactCm);
    death_fx::WoundMark mark{};
    mark.site=death_fx::name("c_spine");
    mark.victim.generation=regGen[i];
    return mark;
}
static void showWound(int i,const death_fx::WoundMark& mark) {
    assert(i==0 && reg[i]==npc && state==3 && hp==0 && !injecting && !delivery);
    assert(mark.site==death_fx::name("c_spine") && mark.victim.generation==regGen[i]);
    ++shown;
}
}
#include "../mod/src/low_target.inc"
static u64 protectedDodge=0,protectedParry=0;
static bool dodgeProtected(u64 t){return protectedDodge && (t==protectedDodge || tick==protectedDodge);}
static bool ordinaryParryProtected(int,u64 t,u64,const char*){return protectedParry && t==protectedParry;}
#include "../mod/src/wounded_contact.inc"
int main(){
    using namespace wounded_contact;
    *(float*)(npc+0x1970)=200;state=2;hp=0;
    const float axis[]={0.60f,-0.72f,0.35f,0.125f};
    memcpy(npc+0x150,axis,sizeof axis);
    expectReaction=true;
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
    // No unsafe or incomplete message, no receipt and no effects on failure.
    for(bool *f:{&badAxis,&failPool}){
        *f=true;attempt(90,7,0);drain();*f=false;
        assert(!count && !events && !receipt && !tagCopies && !sounds);
    }
    pTags=nullptr;attempt(90,7,0);drain();pTags=&copyTags;
    assert(!events && !receipt && !tagCopies);
    *(float*)(npc+0x150)=NAN;attempt(90,7,0);drain();
    assert(!events && !receipt && !tagCopies && !cues && !sounds);
    memcpy(npc+0x150,axis,sizeof axis);
    nativeReject=true;attempt(90,7,0);drain();nativeReject=false;
    assert(!nf && !reactions && state==2 && releases==1 && !cues && !sounds && !nKills);
    assert(!fragments::shown);
    receipt=releases=tagCopies=0;
    for(int invalid:{0,1,3,4}){state=invalid;attempt(90,7,0);assert(!count);}
    state=2;hp=25;attempt(90,7,0);assert(!count);hp=0;
    cls=16;attempt(90,7,0);assert(!count);cls=14;
    attitudeCode=1;attempt(90,7,0);assert(!count);attitudeCode=2;
    low=false;attempt(90,7,0);assert(!count);low=true;
    defending=true;attempt(90,7,0);assert(!count);defending=false;
    protectedDodge=tick;attempt(90,7,0);assert(!count);protectedDodge=0;
    protectedParry=tick;attempt(90,7,0);assert(!count);protectedParry=0;
    for(int hz:{30,36,45,60,72,80,90,120,144}){
        clear();const auto previous=reactions;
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
        attempt(hz,7,0);assert(count==1);protectedDodge=tick;tick+=50;drain();tick-=50;assert(!events);protectedDodge=0;
        attempt(hz,7,0);assert(count==1);protectedDodge=++tick;drain();--tick;assert(!events);protectedDodge=0;
        attempt(hz,7,0);assert(count==1);protectedParry=tick;tick+=50;drain();tick-=50;assert(!events);protectedParry=0;
        attempt(hz,7,0);attempt(hz,7,0);assert(count==1);
        assert(touched(1200) && !touched(1201));drain();assert(!touched(1200));
        assert(events==1 && releases==1 && !injecting && state==3 && cues==2);
        assert(reactions==previous+1 && sounds==reactions && tagCopies==reactions && nf==1);
        const unsigned before=observations;
        tick+=349;drain();assert(observations==before);
        ++tick;drain();assert(observations==before+1 && nf==1);
        tick+=900;drain();tick-=1250;
        assert(observations==before+2 && !nf && events==1 && sounds==reactions && cues==2);
        assert(fragments::shown==reactions);
        state=2;attempt(hz,7,0);assert(!count);receipt=events=releases=cues=0;
    }
    // Physical rail at y=180 misses. Visible steel passes through the model,
    // and the opposite case must neither kill through a wall nor slide Jin.
    mcfg.rigidArc=true;
    for(int hz:{20,24,30,36,45,60,72,80,90,120,144})for(bool two:{false,true}){
        auto path=[&](float tracked,float shown,float speed){
            const auto zero=melee::v3(0,0,0);
            core.reset();const u64 dt=(1000+hz/2)/hz;
            for(int j=6;j>0;--j){
                const float z=45.f+speed*j*dt*.1f;
                core.seed(1600-j*dt,{30,tracked,z},{100,tracked,z},mcfg,&zero);
                core.edges[core.hn-1]={{30,shown,z},{100,shown,z},0,melee::Edge::Fitted};
            }
            melee::Edge edge={{30,shown,45},{100,shown,45},0,melee::Edge::Fitted};
            scan(1600,zero,{30,tracked,45},{100,tracked,45},two,mcfg,&edge);
            assert(core.hn==6 && !core.nt && !core.hits);
        };
        path(0,180,7);assert(!count);
        path(180,0,0);assert(!count);
        contactSamples.rhythm.tick=1600;contactSamples.rhythm.reason=2;
        path(180,0,7);assert(!count && !ne);
        contactSamples.rhythm.reason=0;
        contactSamples.rhythm.refuse(physicalStroke.load());
        path(180,0,7);assert(!count && !ne);
        contactSamples.rhythm={};
        path(180,0,7);assert(count==1 && pending[0].at.y==0);
        drain();assert(state==3 && events==1 && cues==(two?2:1));
        assert(fragments::shown==reactions);
        state=2;receipt=events=releases=cues=0;
    }
    for(int hz:{20,24,30,36,45,60,72,80,90,120,144,165})for(bool two:{false,true})for(int mode=0;mode<11;++mode){
        clear();core.reset();state=2;
        const u64 dt=(1000+hz/2)/hz,t0=1200+dt;
        const melee::V3 zero{};
        physicalStroke=physicalPass.id=g_lastSwingBeganAt=1200;
        physicalPass.recognizedPass=false;intent={1200,t0,2};
        melee::Edge edge={{30,0,42},{100,0,42},0,melee::Edge::Fitted};
        core.seed(1200,{30,0,92},{100,0,92},mcfg,&zero);
        core.edges[0]={{30,0,92},{100,0,92},0,melee::Edge::Fitted};
        if(mode==1)state=1;
        if(mode==2)edge.limited=true;
        if(mode==3)defending=true;
        scan(t0,zero,edge.guard,edge.tip,two,mcfg,&edge);
        assert(!count&&!events);drain();assert(!events);
        if(mode==0)assert(ne==1);
        core.seed(t0,edge.guard,edge.tip,mcfg,&zero);
        core.edges[1]=edge;
        edge.guard.z=edge.tip.z=-210.f;
        // Both endpoints of the current pass are now outside the body.
        // Move the history forward without another hit so only the earlier
        // contact can authorize the callback.
        const u64 tm=t0+dt;
        if(mode==0||mode>=4){
            intent.lastNow=tm;
            scan(tm,zero,edge.guard,edge.tip,two,mcfg,&edge);assert(!count&&!events);
        }
        core.seed(tm,edge.guard,edge.tip,mcfg,&zero);core.edges[2]=edge;
        state=2;defending=false;edge.limited=false;
        u64 now=tm+dt;if(mode==4)now+=101;
        if(mode==5)++regGen[0];
        if(mode==6)++fp::rigEpoch;
        if(mode==7)core.breakPath();
        if(mode==8)edge.source=melee::Edge::Published;
        if(mode==9)intent.motionAt=physicalStroke=physicalPass.id=t0;
        if(mode==10)defending=true;
        physicalPass.recognizedPass=true;intent.lastNow=now;
        scan(now,zero,edge.guard,edge.tip,two,mcfg,&edge);
        drain();assert(events==(mode==0)&&ne==0);
        assert(fragments::shown==reactions);
        state=2;receipt=events=releases=cues=0;defending=false;
    }
    physicalStroke=physicalPass.id=1200;intent={};
    // A native action may keep the message. Only release our own reference.
    clear();retain=true;attempt(90,7,0);drain();retain=false;
    assert(nf==1 && events==1 && !releases && *(int*)(memory+8)==1);
    --*(int*)(memory+8);release(memory,1);
    ++regGen[0];tick+=500;const auto reads=positionReads;drain();tick-=500;
    assert(!nf && reads==positionReads && releases==1 && sounds==reactions);
    state=2;receipt=events=releases=cues=0;
    const auto beforeReactions=reactions,beforeCopies=tagCopies;
    expectReaction=false;
    // The separate counter path requires an already settled physical
    // stroke, a stable wounded hostile and the original hero on this tick.
    assert(!events && !cues && !releases);
    const auto gen=regGen[0];const auto epoch=fp::rigEpoch.load();
    const auto beforeKills=nKills,beforeHits=nStrikes;
    auto finish=[&](){return finishCounter(0,gen,npc,hero,epoch,physicalStroke.load());};
    assert(finish()==-2);
    receipt=physicalStroke.load();
    for(const int life:{0,1,3}){state=life;assert(finish()==-2);}
    state=2;hp=1;assert(finish()==-2);hp=0;
    ++regGen[0];assert(finish()==-2);regGen[0]=gen;
    ++fp::rigEpoch;assert(finish()==-2);fp::rigEpoch=epoch;
    attitudeCode=1;assert(finish()==-2);attitudeCode=2;
    cls=16;assert(finish()==-2);cls=14;
    nOffTick=1;assert(finish()==-2);nOffTick=0;
    modeOk=false;assert(finish()==-2);modeOk=true;
    for(auto sw:{&activity,&g_playFlat,&third,&injecting}){*sw=true;assert(finish()==-2);*sw=false;}
    assert(!events && !cues && !releases);
    assert(finish()==3 && events==1 && releases==1 && !cues);
    assert(finish()==-2 && events==1 && nKills==beforeKills && nStrikes==beforeHits);
    state=2;receipt=events=releases=cues=0;
    assert(reactions==beforeReactions && tagCopies==beforeCopies && sounds==beforeReactions && !nf);
    expectReaction=true;
    unload=true;attempt(90,7,0);drain();assert(events==1 && releases==1 && !cues);
    assert(!nf && reactions==beforeReactions && sounds==beforeReactions);
    assert(fragments::shown==beforeReactions);
    puts("PASS one blood presentation after confirmed physical contact only, including early and fitted contacts");
    puts("PASS wounded reaction, full direction and tag, retained reference, later motion samples, cue and counter isolation");
    puts("PASS wounded NPC contact, live/corpse exclusion, stroke, motion, low pose, ownership, defense, release and callback invalidation at 30-144 Hz");
}
