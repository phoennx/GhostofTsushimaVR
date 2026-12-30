"""Inject the native particle sink into the actual outgoing guard presentation call path."""
import argparse
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--compiler", type=Path, required=True)
parser.add_argument("--output", type=Path, default=root / "build" / "guard-effect-sink")
args = parser.parse_args()
work = args.output
work.mkdir(parents=True, exist_ok=True)
source = (root / "mod/src/gotvr.cpp").read_text(encoding="utf-8")


def section(a, b):
    start = source.index(a)
    return source[start:source.index(b, start)]


fixture = r"""
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "blade_clash_policy.h"
#include "shield_impact.h"
#include <mutex>
using u8=unsigned char;using u32=uint32_t;using u64=uint64_t;
static u64 now=10000;
#define GetTickCount64() ::now
#define GV_RVA(x) (x)
static bool g_playFlat=false,g_parryImpact=true,g_bfxOn=true,nullableScriptFx=true;
static const u64 g_bfxGuardId=42,g_bfxParryId=75;
static const int NR=3;
alignas(16) static u8 actor[4][0x400]{},fx[3][0x140]{},def[3][0x100]{},weap[2][0x400]{};
static u8 *reg[NR]={actor[1],actor[2],actor[3]};static unsigned regGen[NR]={7,8,9};
static u8 *g_bfxTpl=fx[0],*g_base=(u8*)0x10000000;
static std::atomic<u64> g_defFirst{0},g_bfxOursAt{0},g_bfxGameAt{0},g_bfxNativeParryAt{0},nBfxLog{0};
static std::atomic<u32> g_bfxOurTid{0};
namespace fp {static std::atomic<u64> rigEpoch{15};static u8 *heroPtr(){return actor[0];}}
static unsigned callbacks=0,requests=0;static const void *effectActor[8]{};
static bool engineAccept=true,createVisual=true,tickDuringNative=false;
static void guardedFxTick(u64);
static u8 *oInstVr(u8*,int){++callbacks;if(tickDuringNative)guardedFxTick(now);return engineAccept?actor[0]:nullptr;}
static void logf(const char *,...){}
static bool bfxLogOn(){return false;}static void bfxCtx(char *,size_t,u8*){}
static struct{float unitsPerM=100;int xr=4;}g_cfg;static bool bfxWorldPoint(u8*,float*){return false;}
static bool bfxIsTpl(u8 *p,u64 id){for(auto &v:fx)if(v==p)return !id||*(u64*)(*(u8**)(p+0x28)+0x18)==id;return false;}
static bool bfxEntity(u8 *p){for(auto &a:actor)if(a==p)return true;for(auto &w:weap)if(w==p)return true;return false;}
static bool bfxOwned(u8 *t,u8 *owner){if(!bfxIsTpl(t,0))return false;auto *o=*(u8**)(t+0x38);return o==owner||(bfxEntity(o)&&*(u8**)(o+0x38)==owner);}
static blade_clash::GuardKey plan{};
static blade_clash::GuardKey plannedGuardKey(u64){return plan;}
static bool alreadyPresented(u8 *,const void*){return false;}
"""
fixture += section("static blade_clash::GuardContacts guardEffects;", "static void bfxWPosSet(")
fixture += r"""
// Drive the real receipt, plate and audio adapters. A scripted try_lock
// refusal simulates contention without a nondeterministic worker.
namespace fp {
static std::atomic<int> rigKind{655};
namespace contacts {
static struct Lock {bool busy=false;bool try_lock(){return !busy;}void unlock(){}}worldSparkMutex;
static bool worldSparkPosted;
}}
static std::atomic<u32> g_renderEpoch{3},g_consumedLocalOrigin{4};
namespace vrin{static bool manualThird(){return false;}}
static bool activityBody(){return false;}
struct Out {u64 hostFrames=1;world_spark_event::Event worldSpark{};} output;
static auto *S=&output;
static unsigned sparks=0,clangs=0,attempts=0;
static bool acceptPost=true;
static void gvPublishWorldSpark(Out* out,const world_spark_event::Event& e,u32){
    ++sparks;out->worldSpark=e;
}
namespace cbt {namespace eg {static float vol=.6f;} namespace sfx{static float vol=1.f;}}
namespace ksnd {
static void confirmSteelSound(u64 at,int kind){assert(at && kind==9);}
static bool on=true,ok=true,oPost=true;
static std::atomic<u64> g_muteJinUntil{0};
static constexpr u64 OBJ_SHIELD=149;
static auto pReg=+[](u64,const char*){return 1;};
static auto pVol=+[](u64,u64,float){return 1;};
static float positions[shield_impact::emitterCount]{};
static bool place(u64 obj,const float *where){
    assert(shield_impact::emitter(obj,OBJ_SHIELD));
    positions[obj-OBJ_SHIELD]=where[0];return true;
}
static u32 postRaw(u32 event,u64){++attempts;if(!acceptPost)return 0;assert(event==0xe0c92435);return ++clangs;}
static u64 jinWeaponObj(){return 0;}
static bool ourSndAudible(u64,u64){return false;}
"""
assert "queueSilentClash" not in source and "gotvr_sword_contact" not in source
fixture += r"""
#include "shield_audio_game.inc"
}
#include "shield_feedback_game.inc"
struct ClashFx {bool visible,made;};static bool restarted=false;
static ClashFx contactFx(u64,const char*,bool learned,bool owned){
    assert(learned&&owned);assert(requests<8);effectActor[requests++]=spawningGuard.actor;return {createVisual||restarted,createVisual};}
"""
fixture += section("static blade_clash::GuardKey nativeGuardIdentity(", "static void bfxTick() {")
fixture += r"""
static float point[3]={-53,30,92};
static void reset(){
    sparks=clangs=attempts=0;acceptPost=true;output={};deferredShield={};g_renderEpoch=3;g_consumedLocalOrigin=4;fp::rigKind=655;
    fp::contacts::worldSparkMutex.busy=false;
    guardEffects={};guardWatchUntil=0;g_defFirst=0;g_bfxOurTid=0;engineAccept=createVisual=true;tickDuringNative=false;
    now+=1000;requests=callbacks=0;plan={};spawningGuard={};fp::rigEpoch=15;
    regGen[0]=7;regGen[1]=8;g_playFlat=false;g_parryImpact=g_bfxOn=nullableScriptFx=true;
    for(int i=0;i<3;++i){*(u8**)(fx[i]+0x28)=def[i];*(u64*)(def[i]+0x18)=g_bfxGuardId;*(u8**)(fx[i]+0x38)=actor[i];}
    for(int i=0;i<2;++i)*(u8**)(weap[i]+0x38)=actor[i+1];nativeCallMade=false;
}
static blade_clash::GuardKey key(int slot,u64 stroke){return {reg[slot],fp::rigEpoch.load(),stroke,now,regGen[slot]};}
int main(){
    reset();
    // A confirmed game-plan/learned block animation is not the particle sink.
    // This is the +16 decision in the retained adult capture. The fallback uses
    // that contact and its recorded world point once; no actor-global timestamp.
    bool firstBlock=false;
    auto k=key(0,4);touchedGuard(k,3);now+=16;
    assert(confirmGuard(k,now,true,point,false,&firstBlock)==0&&firstBlock);
    assert(confirmGuard(k,now,true,point,false,&firstBlock)==0&&!firstBlock);
    assert(!guardEffects.find(k)->native&&guardedWeaponPass(0,4));
    now=k.at+31;guardedFxTick(now);assert(requests==0);
    now=k.at+40;guardedFxTick(now);assert(requests==1&&effectActor[0]==actor[1]&&!clangs);
    now+=5;guardedFxTick(now);assert(requests==1);assert(!repeatGuard(k,fx[1],g_base+GV_RVA(0xced459)));
    assert(!repeatGuard(k,fx[0],g_base+101));assert(repeatGuard(k,fx[0],g_base+GV_RVA(0xced459)));
    assert(!repeatGuard(k,fx[0],g_base+GV_RVA(0xced459)));

    // When a game particle really exists, the matching actor keeps that single
    // effect. This works for both the defender and a child of its weapon actor.
    for(int owned=0;owned<2;++owned){
        reset();k=key(0,8);touchedGuard(k,2);assert(confirmGuard(k,now,true,point)==1);
        if(owned)*(u8**)(fx[1]+0x38)=weap[0];
        now+=18;assert(hInstVr(fx[1],0)&&guardEffects.find(k)->native);
        now+=22;guardedFxTick(now);assert(callbacks==1&&!requests);}
    // Failed instance creation does not count, including when an old handle
    // still points at its pooled object. Successful reuse is accepted.
    reset();k=key(0,7);touchedGuard(k,2);confirmGuard(k,now,true,point);engineAccept=false;
    now+=15;assert(!hInstVr(fx[1],0)&&!guardEffects.find(k)->native);now+=25;guardedFxTick(now);assert(requests==1);
    assert(!blade_clash::instanceStarted(false,actor[0],actor[0]));
    assert(blade_clash::instanceStarted(true,actor[0],actor[0]));
    assert(blade_clash::instanceStarted(false,actor[0],actor[1]));
    assert(!blade_clash::instanceStarted(false,nullptr,nullptr));
    reset();g_bfxOurTid=GetCurrentThreadId();engineAccept=false;assert(!hInstVr(fx[0],0)&&!nativeCallMade);
    engineAccept=true;assert(hInstVr(fx[0],0)&&nativeCallMade);

    // A native emission on actor B cannot mask a missing emission on actor A,
    // even with identical stroke/tick, or with a global guard/parry time.
    reset();k=key(0,9);auto other=key(1,9);touchedGuard(k,3);touchedGuard(other,3);
    confirmGuard(k,now,true,point);confirmGuard(other,now,true,point);now+=15;
    assert(hInstVr(fx[2],0));assert(!guardEffects.find(k)->native&&guardEffects.find(other)->native);
    now+=20;guardedFxTick(now);assert(requests==1&&effectActor[0]==actor[1]);
    // Jin's authored sword effect is attributable to his plan only if a concurrent
    // incoming attack cannot own it. A scoped immediate call carries exact identity.
    reset();k=key(0,9);touchedGuard(k,3);confirmGuard(k,now,true,point);plan=k;now+=10;
    assert(hInstVr(fx[0],0)&&guardEffects.find(k)->native);
    reset();k=key(0,9);touchedGuard(k,3);confirmGuard(k,now,true,point);plan=k;g_defFirst=now;now+=10;
    assert(hInstVr(fx[0],0)&&!guardEffects.find(k)->native);
    {GuardEffectScope scope(k);assert(hInstVr(fx[0],0)&&guardEffects.find(k)->native);}
    // A native factory that crosses a game tick owns only its own contact until
    // the actual factory returns. A positive result suppresses the fallback;
    // a failed result lets the next in-window frame fill it in.
    for(int accept=0;accept<2;++accept){
        reset();k=key(0,2);touchedGuard(k,3);confirmGuard(k,now,true,point);
        now+=38;engineAccept=accept;tickDuringNative=true;hInstVr(fx[1],0);assert(requests==0);
        now+=9;guardedFxTick(now);assert(requests==unsigned(!accept));}
    // A predicted guard and a visible spark must not post any weapon sound.
    reset();k=key(0,9);touchedGuard(k,3);confirmGuard(k,now,true,point,true);
    now+=40;guardedFxTick(now);assert(requests==1&&!clangs&&effectActor[0]==actor[1]);
    now+=109;guardedFxTick(now);assert(requests==1&&!clangs);
    // Posting the contact flecks is independent from making a native
    // blade clash. A single successful plate cue must cover the latter.
    for(int native:{0,1})for(int sound:{0,1}){
        reset();k=key(0,12);touchedGuard(k,3);confirmGuard(k,now,true,point);
        auto *r=guardEffects.find(k);r->plateHandled=r->plateSpark=true;r->plateSound=sound?8192:0;
        now+=16;if(native)assert(hInstVr(fx[1],0)&&r->native);
        now+=16;guardedFxTick(now);guardedFxTick(now+15);
        assert(requests==unsigned(!native) && !clangs);
        assert(!r->visualPending);
    }
    // Unrelated game effects and ambiguous contacts in a crowd are untouched.
    reset();k=key(0,2);touchedGuard(k,3);confirmGuard(k,now,true,point);*(u64*)(def[1]+0x18)=g_bfxParryId;
    assert(hInstVr(fx[1],0)&&!guardEffects.find(k)->native);
    auto otherStroke=key(0,3);touchedGuard(otherStroke,3);*(u64*)(def[1]+0x18)=g_bfxGuardId;
    assert(hInstVr(fx[1],0)&&!guardEffects.find(k)->native&&!guardEffects.find(otherStroke)->native);
    // Two close guard events on the same actor are ambiguous without attribution.
    // A confirmed current call/plan nevertheless owns precisely its own swing.
    {GuardEffectScope scope(otherStroke);assert(hInstVr(fx[1],0)&&guardEffects.find(otherStroke)->native&&!guardEffects.find(k)->native);}
    reset();k=key(0,9);touchedGuard(k,3);confirmGuard(k,now,true,point);now+=20;
    otherStroke=key(0,10);touchedGuard(otherStroke,3);confirmGuard(otherStroke,now,true,point);plan=otherStroke;
    assert(hInstVr(fx[1],0)&&guardEffects.find(otherStroke)->native&&!guardEffects.find(k)->native);
    now+=40;guardedFxTick(now);assert(requests==1&&effectActor[0]==actor[1]);
    // A reused slot/address cannot let its old occupant claim or mask the new
    // guard. An old decision arriving after the new contact cannot revive it.
    reset();k=key(0,5);touchedGuard(k,3);confirmGuard(k,now,true,point);now+=13;
    ++regGen[0];auto replacement=key(0,6);touchedGuard(replacement,3);confirmGuard(replacement,now,true,point);
    assert(!guardEffects.find(k)&&guardEffects.find(replacement));
    firstBlock=true;
    assert(!confirmGuard(k,now,true,point,false,&firstBlock)&&!firstBlock&&!guardEffects.find(k));
    assert(hInstVr(fx[1],0)&&guardEffects.find(replacement)->native);
    now+=40;guardedFxTick(now);assert(!requests);
    reset();k=key(0,10);firstBlock=true;
    confirmGuard(k,now,false,point,false,&firstBlock);assert(!firstBlock);
    now+=90;firstBlock=true;
    assert(!confirmGuard(k,now,true,point,false,&firstBlock)&&!firstBlock);
    // Heavy guard breaks, actor replacement, a scene change, stale historical
    // results or a hitch never transfer a spark to the next position.
    for(int mode=0;mode<6;++mode){reset();k=key(0,6);touchedGuard(k,3);if(mode!=0)confirmGuard(k,now,true,point);
        if(mode==1)++regGen[0];if(mode==2)++fp::rigEpoch;if(mode==3)g_playFlat=true;if(mode==4)g_parryImpact=false;
        now+=mode==5?110:42;guardedFxTick(now);assert(!requests);}
    reset();k=key(0,6);now+=112;assert(!confirmGuard(k,now,true,point));guardedFxTick(now);assert(!requests);
    // When the eligible game template refuses even the fallback, no claimed
    // emission may suppress a future successful engine effect or start audio.
    reset();k=key(0,4);touchedGuard(k,3);confirmGuard(k,now,true,point);createVisual=false;now+=42;guardedFxTick(now);
    assert(requests==1&&!guardEffects.find(k)->made);assert(hInstVr(fx[1],0));
    // In actor-owned mode a verified learned particle restart is ours too.
    // It has no new handle to suppress the engine's later game effects.
    reset();k=key(0,4);confirmGuard(k,now,true,point);createVisual=false;restarted=true;
    now+=42;guardedFxTick(now);guardedFxTick(now+5);restarted=false;
    assert(requests==1&&!clangs&&!guardEffects.find(k)->made);
    // Multi-target, same position is legal. Each actor gets one presentation.
    reset();k=key(0,5);other=key(1,5);touchedGuard(k,3);touchedGuard(other,3);
    confirmGuard(k,now,true,nullptr);confirmGuard(other,now,true,point);now+=38;guardedFxTick(now);
    assert(requests==2 && !clangs && effectActor[0]!=effectActor[1]);
    // One shared world spark. Do not replace the first actor's impact
    // before the next display. Repeated guard callbacks must stay quiet.
    const shield_impact::Witness plate{{60,0,100},{1,0,0},5.f,100,3,4,15,17};
    auto present=[&](const blade_clash::GuardKey& a){
        confirmGuard(a,now,true,point);
        ShieldFeedback feedback{a,&plate,17};
    };
    reset();k=key(0,900);other=key(1,900);
    now+=12;present(k);const auto first=output.worldSpark.id;
    present(other);present(k);present(other);
    assert(sparks==1 && output.worldSpark.id==first && clangs==2);
    now+=24;guardedFxTick(now);guardedFxTick(now+15);
    assert(sparks==2 && output.worldSpark.id!=first && clangs==2 && requests==2);
    assert(guardEffects.find(k)->plateSpark && guardEffects.find(other)->plateSpark);
    for(int mode=0;mode<10;++mode){
        reset();k=key(0,902+mode);
        fp::contacts::worldSparkMutex.busy=true;present(k);present(k);
        assert(!sparks && clangs==1);
        fp::contacts::worldSparkMutex.busy=mode==1;
        now+=38;
        if(mode==2)++regGen[0];
        if(mode==3)++g_consumedLocalOrigin;
        if(mode==4)++g_renderEpoch;
        if(mode==5)++fp::rigEpoch;
        if(mode==6)fp::rigKind=634;
        if(mode==7)now+=60;
        if(mode==8)output.worldSpark=plate.event(now,13);
        if(mode==9)guardEffects.posted(k,fx[0]);
        guardedFxTick(now);fp::contacts::worldSparkMutex.busy=false;guardedFxTick(now+14);
        assert(sparks==unsigned(!mode) && clangs==1);
        if(mode==8)assert(output.worldSpark.id==13);
        if(mode==9)assert(!requests);
    }
    // A native callback can be running while the guard is confirmed.
    // Its return value determines whether the deferred effect is needed.
    for(bool accepted:{true,false}){
        reset();k=key(0,1100+accepted);confirmGuard(k,now,true,point);
        auto *r=guardEffects.find(k);++r->nativeInFlight;
        present(k);now+=38;guardedFxTick(now);
        assert(!sparks && clangs==1 && !requests);
        --r->nativeInFlight;
        if(accepted)guardEffects.posted(k,fx[1]);
        now+=8;guardedFxTick(now);guardedFxTick(now+8);
        assert(sparks==unsigned(!accepted) && requests==unsigned(!accepted) && clangs==1);
    }
    // Two simultaneous lock refusals must not evict one another. The
    // native particle channel and a refused audio post are independent.
    int cases=0;
    for(int hz:{24,30,45,60,72,80,90,100,120,144,165,240})
    for(int count:{1,2,3})for(int lock:{0,1,2})
    for(bool mutedFirst:{false,true})for(bool native:{false,true}){
        reset();const auto start=now;
        const bool contended=lock!=0;
        ++cases;
        fp::contacts::worldSparkMutex.busy=contended;createVisual=false;
        acceptPost=!mutedFirst;
        for(int i=0;i<count;++i){
            const auto who=key(i,2200+cases);
            confirmGuard(who,now,true,point);
            if(native)guardEffects.posted(who,fx[0]);
            present(who);present(who);
        }
        // Worker releases during this batch or remains busy until
        // next tick. The opportunistic pass never retries a sound.
        fp::contacts::worldSparkMutex.busy=lock==2;
        const auto initial=attempts;
        if(deferredShield.batch)finishShieldFeedback(now,true);
        assert(!deferredShield.batch);
        assert(attempts==initial && sparks==unsigned(!native && lock!=2));
        acceptPost=true;fp::contacts::worldSparkMutex.busy=false;
        for(int j=1;j<=30;++j){
            const int ms=(1000*j+hz/2)/hz;
            if(ms>110)break;
            now=start+ms;output.hostFrames=1+unsigned(ms*90/1000);
            guardedFxTick(now);
        }
        // At 24/30 Hz after a locked first frame only two later writes
        // fit the original 85 ms lifetime of a three-actor sweep.
        const int capacity=lock==2 && hz<=30?2:3;
        assert(sparks==unsigned(native?0:std::min(count,capacity)));
        assert(clangs==unsigned(count) && requests==unsigned(native?0:count));
        assert(attempts==unsigned(count*(mutedFirst?2:1)));
    }
    // Never evict an active spark, publish stale or native particles,
    // or make an extra audio attempt when draining the queue.
    for(int mode=0;mode<6;++mode){
        reset();k=key(0,3000+mode);fp::contacts::worldSparkMutex.busy=true;
        acceptPost=false;present(k);fp::contacts::worldSparkMutex.busy=false;
        if(mode==0)output.worldSpark=plate.event(now,99);
        if(mode==1)now+=86;
        if(mode==2)guardEffects.posted(k,fx[1]);
        if(mode==3)++g_renderEpoch;
        if(mode==4)++regGen[0];
        if(mode==5)output.worldSpark=plate.event(now+1,99);
        const auto attemptsBefore=attempts;
        finishShieldFeedback(now,true);
        assert(!sparks && attempts==attemptsBefore);
        if(mode==0||mode==5)assert(output.worldSpark.id==99);
        acceptPost=true;
    }
    // A scoped native post that arrives during the wait owns its cue.
    // Stale identities, disabled sound and real refusals cannot loop.
    for(int mode=0;mode<10;++mode){
        reset();k=key(0,3100+mode);acceptPost=false;
        if(mode==0)ksnd::on=false;
        if(mode==1)g_bfxOn=false;
        createVisual=false;present(k);
        assert(attempts==unsigned(mode?1:0));
        if(mode==2){GuardEffectScope scope(k);noteShieldSound(0xe0c92435,881);}
        if(mode==3)++regGen[0];
        if(mode==4)++fp::rigEpoch;
        if(mode==5)++g_renderEpoch;
        if(mode==6)++g_consumedLocalOrigin;
        if(mode==7)fp::rigKind=634;
        ksnd::on=true;acceptPost=mode!=8;
        now+=31;guardedFxTick(now);assert(!clangs);
        now+=mode==9?60:1;guardedFxTick(now);
        now+=15;acceptPost=true;guardedFxTick(now);
        assert(clangs==unsigned(mode==1));
        assert(attempts==unsigned(mode==0?0:mode==1||mode==8?2:1));
    }
    std::printf("PASS %d combined rate/ownership/receipt cases and 10 refusal controls\n",cases);
    // The same tick can contain contacts held for different passes.
    // Only the matching shield receipt can absorb a native event.
    for(int mode:{0,1,2}){
        reset();k=key(0,4000+mode);other=key(1,4100+mode);
        confirmGuard(k,now,true,point);
        const auto nativePost=[&](){
            GuardEffectScope scope(mode==2?blade_clash::GuardKey{}:k);
            noteShieldSound(0xe0c92435,541u);
        };
        if(mode==0)nativePost();
        acceptPost=false;present(k);acceptPost=true;
        if(mode!=0)nativePost();
        assert(guardEffects.find(k)->plateSound==unsigned(mode==2?0:541));
        const auto first=output.worldSpark.id;assert(first && sparks==1);
        auto right=plate;right.at[0]=78;
        confirmGuard(other,now,true,point);
        {ShieldFeedback feedback{other,&right,17};}
        assert(output.worldSpark.id==first && sparks==1 && fabsf(output.worldSpark.point[0]-.6f)<.001f);
        now+=4;guardedFxTick(now);assert(sparks==1);
        output.hostFrames+=2;now+=36;guardedFxTick(now);
        assert(sparks==2 && output.worldSpark.id!=first && fabsf(output.worldSpark.point[0]-.78f)<.001f);
        assert(clangs==unsigned(mode==2?2:1));
    }
    // A retry of the second actor must not reposition the first one's
    // successful sound. Check every failed actor in a multi-target sweep.
    for(int count:{2,3})for(int failed=0;failed<count;++failed){
        reset();
        for(auto &x:ksnd::positions)x=0;
        for(int i=0;i<count;++i){
            const auto who=key(i,now+150);
            confirmGuard(who,now,true,point);
            auto hit=plate;hit.at[0]+=i*19;
            acceptPost=i!=failed;
            ShieldFeedback feedback{who,&hit,17};
        }
        acceptPost=true;now+=40;output.hostFrames+=4;guardedFxTick(now);
        assert(clangs==unsigned(count));
        for(int i=0;i<count;++i){
            int matches=0;
            for(float x:ksnd::positions)matches+=x==60+19*i;
            assert(matches==1);
        }
    }
    std::puts("PASS production native particle sink: observed/refused/recycled, same-actor/multi-target, native priority, stale input, contact spatial audio");
}
"""
cpp = work / "guard_effect.cpp"
exe = work / "guard_effect.exe"
cpp.write_text(fixture, encoding="utf-8")
subprocess.run([args.compiler / "clang++.exe", "-std=c++17", "-O2", "-static",
                "-I" + str(root / "mod/src"), cpp, "-o", exe], check=True)
subprocess.run([exe], cwd=work, check=True)
