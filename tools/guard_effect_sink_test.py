"""Inject the native particle sink into the actual outgoing guard presentation call path."""
import argparse
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--compiler", type=Path, required=True)
args = parser.parse_args()
work = root / "build" / "guard-effect-sink"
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
using u8=unsigned char;using u32=uint32_t;using u64=uint64_t;
static u64 now=10000;
#define GetTickCount64() now
#define GV_RVA(x) (x)
static bool g_playFlat=false,g_parryImpact=true,g_bfxOn=true,nullableScriptFx=true;
static const u64 g_bfxGuardId=42,g_bfxParryId=75;
static const int NR=2;
alignas(16) static u8 actor[3][0x400]{},fx[3][0x140]{},def[3][0x100]{},weap[2][0x400]{};
static u8 *reg[NR]={actor[1],actor[2]};static unsigned regGen[NR]={7,8};
static u8 *g_bfxTpl=fx[0],*g_base=(u8*)0x10000000;
static std::atomic<u64> g_defFirst{0},g_bfxOursAt{0},g_bfxGameAt{0},g_bfxNativeParryAt{0},nBfxLog{0};
static std::atomic<u32> g_bfxOurTid{0};
namespace fp {static std::atomic<u64> rigEpoch{15};static u8 *heroPtr(){return actor[0];}}
static unsigned callbacks=0,requests=0,sounds=0,withoutPoint=0;static const void *effectActor[8]{};
static bool engineAccept=true,createVisual=true,tickDuringNative=false;
static void guardedFxTick(u64);
static float soundPoint[3]{};static u8 *soundActor=nullptr;static u64 soundAt=0,soundStroke=0;
static u8 *oInstVr(u8*,int){++callbacks;if(tickDuringNative)guardedFxTick(now);return engineAccept?actor[0]:nullptr;}
static void logf(const char *,...){}
static bool bfxLogOn(){return false;}static void bfxCtx(char *,size_t,u8*){}
static struct{float unitsPerM=100;}g_cfg;static bool bfxWorldPoint(u8*,float*){return false;}
static bool bfxIsTpl(u8 *p,u64 id){for(auto &v:fx)if(v==p)return !id||*(u64*)(*(u8**)(p+0x28)+0x18)==id;return false;}
static bool bfxEntity(u8 *p){for(auto &a:actor)if(a==p)return true;for(auto &w:weap)if(w==p)return true;return false;}
static bool bfxOwned(u8 *t,u8 *owner){if(!bfxIsTpl(t,0))return false;auto *o=*(u8**)(t+0x38);return o==owner||(bfxEntity(o)&&*(u8**)(o+0x38)==owner);}
static blade_clash::GuardKey plan{};
static blade_clash::GuardKey plannedGuardKey(u64){return plan;}
static bool alreadyPresented(u8 *,const void*){return false;}
namespace ksnd{static void queueSilentClash(u8 *en,u64 at,const float *p,bool confirmed,u64 stroke){
    assert(confirmed&&stroke);soundStroke=stroke;if(!p){++withoutPoint;return;}
    ++sounds;soundAt=at;soundActor=en;memcpy(soundPoint,p,sizeof soundPoint);}}
"""
fixture += section("static blade_clash::GuardContacts guardEffects;", "static void bfxWPosSet(")
fixture += r"""
struct ClashFx {bool visible,made;};static bool restarted=false;
static ClashFx contactFx(u64,const char*,bool learned,bool owned){
    assert(learned&&owned);assert(requests<8);effectActor[requests++]=spawningGuard.actor;return {createVisual||restarted,createVisual};}
"""
fixture += section("static blade_clash::GuardKey nativeGuardIdentity(", "static void bfxTick() {")
fixture += r"""
static float point[3]={-53,30,92};
static void reset(){
    guardEffects={};guardWatchUntil=0;g_defFirst=0;g_bfxOurTid=0;engineAccept=createVisual=true;tickDuringNative=false;
    now+=1000;requests=callbacks=sounds=withoutPoint=0;plan={};spawningGuard={};fp::rigEpoch=15;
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
    now=k.at+40;guardedFxTick(now);assert(requests==1&&effectActor[0]==actor[1]&&sounds==1&&soundActor==actor[1]&&soundAt==k.at&&soundStroke==k.stroke&&!memcmp(soundPoint,point,sizeof point));
    now+=5;guardedFxTick(now);assert(requests==1);assert(!repeatGuard(k,fx[1],g_base+GV_RVA(0xced459)));
    assert(!repeatGuard(k,fx[0],g_base+101));assert(repeatGuard(k,fx[0],g_base+GV_RVA(0xced459)));
    assert(!repeatGuard(k,fx[0],g_base+GV_RVA(0xced459)));

    // When a game particle really exists, the matching actor keeps that single
    // effect. This works for both the defender and a child of its weapon actor.
    for(int owned=0;owned<2;++owned){
        reset();k=key(0,8);touchedGuard(k,2);assert(confirmGuard(k,now,true,point)==1);
        if(owned)*(u8**)(fx[1]+0x38)=weap[0];
        now+=18;assert(hInstVr(fx[1],0)&&guardEffects.find(k)->native);
        now+=22;guardedFxTick(now);assert(callbacks==1&&!requests&&!sounds);}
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
    // A predicted guard does not prove that an audible Wwise event was accepted.
    // Each confirmed newly made spark gets exactly one request to check the post.
    reset();k=key(0,9);touchedGuard(k,3);confirmGuard(k,now,true,point,true);
    now+=40;guardedFxTick(now);assert(requests==1&&sounds==1&&soundActor==actor[1]&&soundAt==k.at&&soundStroke==k.stroke);
    now+=9;guardedFxTick(now);assert(requests==1&&sounds==1);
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
        now+=mode==5?110:42;guardedFxTick(now);assert(!requests&&!sounds);}
    reset();k=key(0,6);now+=112;assert(!confirmGuard(k,now,true,point));guardedFxTick(now);assert(!requests);
    // When the eligible game template refuses even the fallback, no claimed
    // emission may suppress a future successful engine effect or start audio.
    reset();k=key(0,4);touchedGuard(k,3);confirmGuard(k,now,true,point);createVisual=false;now+=42;guardedFxTick(now);
    assert(requests==1&&!sounds&&!guardEffects.find(k)->made);assert(hInstVr(fx[1],0));
    // In actor-owned mode a verified learned particle restart is ours too.
    // It has no new handle to suppress the engine's later game effects.
    reset();k=key(0,4);confirmGuard(k,now,true,point);createVisual=false;restarted=true;
    now+=42;guardedFxTick(now);guardedFxTick(now+5);restarted=false;
    assert(requests==1&&sounds==1&&!guardEffects.find(k)->made);
    // Multi-target, same position is legal. Each actor gets one presentation.
    reset();k=key(0,5);other=key(1,5);touchedGuard(k,3);touchedGuard(other,3);
    confirmGuard(k,now,true,nullptr);confirmGuard(other,now,true,point);now+=38;guardedFxTick(now);assert(requests==2&&withoutPoint==1&&sounds==1&&soundActor==actor[2]);
    std::puts("PASS production native particle sink: observed/refused/recycled, same-actor/multi-target, native priority, stale input, contact spatial audio");
}
"""
cpp = work / "guard_effect.cpp"
exe = work / "guard_effect.exe"
cpp.write_text(fixture, encoding="utf-8")
subprocess.run([args.compiler / "clang++.exe", "-std=c++17", "-O2", "-static",
                "-I" + str(root / "mod/src"), cpp, "-o", exe], check=True)
subprocess.run([exe], cwd=work, check=True)
