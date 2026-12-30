"""Exercise the real draw, sheath and dodge hooks without loading the game.

Extracts production hLaunch, hSetMode, walking retention/input and hStop.
Only external engine services, clock and caller addresses are fixture inputs.
"""
import argparse
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler', type=Path, required=True)
p.add_argument('--source', type=Path, default=root / 'mod/src/gotvr.cpp')
p.add_argument('--output', type=Path, default=root / 'build/katana-movement-hook-test')
a = p.parse_args()
a.output.mkdir(parents=True, exist_ok=True)
source = a.source.read_text(encoding='utf-8')

def section(start, end):
    begin = source.index(start)
    return source[begin:source.index(end, begin)]

hooks = section('static thread_local bool drawModeCall', '// Observe the controller\'s final planar request')
if 'keptWalkMotion' not in hooks:  # so the .289 source still compiles and shows its behaviour
    hooks += '\nstatic std::atomic<u8*>keptWalkMotion{nullptr};\n'
launch = section('static void hLaunch(u8 *act) {', '// the put-away action learned as well')
stop = section('static void hStop(u8 *act) {', 'struct Cap {')
dodge = section('static int g_dodgeNoHitMs =', 'static bool ordinaryParryProtected(')
assert 'f(L"dodge_no_hit_ms", 400.0f)' in source, "INI fallback must match the runtime cooldown"
stub = r'''
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <initializer_list>
#include "combat_policy.h"
#include "game_layout.h"
#include "training_walk.h"
#include "training_presentation.h"
using u8=uint8_t; using u32=uint32_t; using u64=uint64_t; using USHORT=unsigned short;
namespace tutorial_trace {enum{Launch,Stop};static bool active(){return false;}template<class...T>static void event(T...){} }
static u64 clockMs=10000,fakeCaller=0; static u32 frame=20;
static u8 *g_base=nullptr; static const u32 RVA_FRAMECTR=0;
#define __builtin_return_address(n) ((void*)((uintptr_t)g_base+fakeCaller))
static u64 GetTickCount64(){return clockMs;} static u32 frameCtr(){return frame;}
static bool readable(const void *p,size_t){return p!=nullptr;}
static void logf(const char *,...){}
static USHORT RtlCaptureStackBackTrace(int,int,void**,void*){return 0;}
static void AcquireSRWLockExclusive(int*){} static void ReleaseSRWLockExclusive(int*){}
using SRWLOCK=int;
#define SRWLOCK_INIT 0
static void AcquireSRWLockShared(int*){} static void ReleaseSRWLockShared(int*){}
#include "parry_recovery_walk.h"
static void recoveryHeroLaunch(u8*,u64,u64){}
static void witnessRecovery(parry_recovery_walk::Witness){}
static std::atomic<int>g_zPhase{-1},g_freezeNow{0};
#include "dodge_recovery.h"
#include "locomotion_action.h"
static dodge_recovery::Cycle g_dodgeCycle;
static int g_rollActionLock,g_activityLock;
struct Noop {template<class... T> void mode(T...){} template<class... T>void launch(T...){} template<class... T>void stop(T...){} };
static locomotion_action::Roll g_rollAction;
#include "scripted_activity.h"
static scripted_activity::ClashLead g_clashLead;
static std::atomic<int>g_mythStandoff{0};
static scripted_activity::State g_activityState;
static Noop g_ladderActions;
static bool g_playFlat=false,scene=false,activity=false; static struct {int xr=4;}g_cfg;
static bool activityBody(){return activity;}
namespace shade {static bool gameplayNow(){return !scene;}}
alignas(16) static u8 hero[0x200]{},otherHero[0x200]{};
namespace fp {static u8*heroPtr(){return hero;} static std::atomic<u64>rigEpoch{1}; static std::atomic<int>rigKind{700}; static std::atomic<bool>ridingNow{false};static int classId(u8*){return 0;}}
namespace vrin {static unsigned scoutResets=0;static void resetScoutUse(){++scoutResets;}static bool third=false;static bool manualThird(){return third;}static std::atomic<float>stickWorldYaw{0},stickMag{0}; static std::atomic<u64>stickSampleAt{0},stickAt{0},bowTraceUntil{0},bowTraceFrom{0},bowGestAt{0},bowGestMaskUntil{0},forceFrom{0};static float wrap180(float v){return std::remainder(v,360.f);}}
namespace vrin {
static std::atomic<u64>rsDriveUntil{0},lungeUntil{0};
static std::atomic<int>padOutLX{0},padOutLY{0};
}
static std::atomic<int>g_gameCamView{0},g_flatRender{0},g_cineCur{0};
static std::atomic<u64>g_sheathedAt{0};
static std::atomic<u64>g_dodgeAt{0};static float g_nativeUnitsPerM=100;
namespace vrin {static std::atomic<u64>nForced{0},jumpAt{0},r3At{0};static std::atomic<bool>gameYawOk{true};}
namespace trainingNative {
static training_contact::Context context(){return {};}
static training_contact::Context inputOwner{};
static training_thrust::Tap heavyTap;
static training_presentation::Stroke practiceView;
static int lock,inputKind=-1;static u64 inputAt,inputStroke,inputSerial,inputDeniedSerial;
static void launched(u64,u8*){} static void speedPreparation(u8*){} static void speedAttack(u8*){}}   // 23 Nov: the lesson's attack rate (a live action; not part of this check)
static std::atomic<u8*>g_bowGestAct{nullptr},g_jinAct{nullptr},g_flrIgAct{nullptr},g_flameAct{nullptr},g_fluteAct{nullptr};
static std::atomic<u64>g_jinActId{0},g_jinActAt{0},g_jinActStopAt{0},g_physicalDrawRequestAt{0},g_physicalSheathRequestAt{0},g_bowGestActAt{0},g_nBowActs{0},g_stnLaunchId{0},g_stnLaunchAt{0},g_stnLaunchSeq{0},g_flrIgAt{0},g_flameMaskUntil{0},g_stnBusyUntil{0},g_drawChordAt{0},g_jinOtherLaunchAt{0},g_nStowSkipped{0},g_flrFrom{0},g_mode16At{0},g_modeDrawAt{0};
static std::atomic<bool>g_bowKeepMove{false},g_stowBlock{false},g_stowSkippedSinceDraw{false};
static std::atomic<int>g_vrKatanaDrawn{0},g_jinMode{1};static std::atomic<u32>g_renderEpoch{1};static std::atomic<float>g_flatParkCm{-1};
namespace vrin { static void pulse(int,float,u32){}
static u64 observedAssn=0;static void assassinationLaunch(u64 id,u64 at){observedAssn=id;}
}
static constexpr u64 kBowAction=0xa2b5f396f686b6adull;
namespace stn {static bool moveOf(u64){return false;}}
namespace flt {enum{START=1,END=2,E_LAUNCH,E_END,E_STOP};}
static void fluteEv(int,u8*){}static bool flameIgniteId(u64){return false;}
static bool flrOn(){return false;} static bool flrMine(u8*own){return own==hero;}
struct FlrL{u8*act;u64 t,id;};static FlrL flrL[32];static std::atomic<int>flrLN{0};
static u8*g_act=nullptr;static const u32*stowTestRa=nullptr;static int stowFightTest=0;
static bool stowFightNear(){return false;}static bool stowIsDef(u8*def){return def&&*(u64*)(def+0x18)==0x2370580330e7bb16ull;}
static bool refuseStow=false;
static bool stowSkip(bool,bool,bool,bool,u64,u64,u64,const u32*,bool,u64){return refuseStow;}
static void actPush(u8*,u64,u8*,bool){}
static u64 flrId(u8*act){auto*def=act?*(u8**)(act+0x28):nullptr;return def?*(u64*)(def+0x18):0;}
static u8 *stoppedReplay=nullptr;
static void replayStopped(u8 *p){stoppedReplay=p;}
using FnAct=void(*)(u8*);static FnAct oLaunch=nullptr,oStopH=nullptr;
using FnSetMode=void(*)(u8*,int,u8*);static FnSetMode oSetMode=nullptr;
static std::atomic<u8*>heroCtl{nullptr};static std::atomic<int>inOurs{0},stanceBlock{0},jinMode{1};static std::atomic<u32>nBlocked{0};static std::atomic<u64>jinModeAt{0};
'''
tests=r'''
alignas(16) static u8 ctl[0x700]{},motion[0x300]{},act[0x100]{},def[0x100]{},otherAct[0x100]{};
static int deactivations,launches,stops,inputs,failures;static float consumedMag,consumedHeading;
static void check(bool ok,const char*what){if(!ok){printf("FAIL: %s\n",what);++failures;}}
static void reset(u64 id){
 clockMs=10000;fakeCaller=0;frame=20;g_playFlat=false;g_cfg.xr=4;scene=activity=false;fp::rigKind=700;g_stowBlock=false;refuseStow=false;
 g_dodgeCycle={};g_dodgeAt=0;g_rollAction={};vrin::third=false;fp::rigEpoch=11;g_renderEpoch=27;
 activeNativeDrawAction=nullptr;activeNativeDrawId=0;activeNativeDrawAt=0;retainedDrawAction=nullptr;retainedDrawMotion=nullptr;retainedDrawAt=0;
 g_physicalDrawRequestAt=0;g_physicalSheathRequestAt=9990;g_jinActId=0;g_jinActAt=0;g_bowGestAct=nullptr;g_jinMode=1;
 memset(ctl,0,sizeof ctl);memset(motion,0,sizeof motion);memset(act,0,sizeof act);memset(def,0,sizeof def);
 *(u8**)(ctl+0x38)=hero;*(int*)(ctl+0x658)=1;
 *(u8**)(motion+0x38)=hero;*(int*)(motion+0x60)=1;motion[0x10c]=1;motion[0x10d]=0;
 *(float*)(motion+0x11c)=0;*(float*)(motion+0x110)=*(float*)(motion+0x118)=0;
 *(u64*)(def+0x18)=id;*(u8**)(act+0x28)=def;*(u8**)(act+0x38)=hero;
 deactivations=launches=stops=inputs=0;nativeDrawInputEnabled=true;nativeDrawInputReady=true;
 oMotionDeactivate=[](u8*){++deactivations;};
 oSetMode=[](u8*c,int mode,u8*){*(int*)(c+0x658)=mode;const u64 prior=fakeCaller;fakeCaller=0x88c89c;hKatanaMotionDeactivate(motion);fakeCaller=prior;};
 oLaunch=[](u8*){++launches;const u64 prior=fakeCaller;fakeCaller=0xb20fe4;hSetMode(ctl,16,nullptr);fakeCaller=prior;};
 oStopH=[](u8*){++stops;};
 oWalkInput=[](u8*m)->u64{++inputs;consumedMag=*(float*)(m+0x11c);consumedHeading=*(float*)(m+0x110);return 123;};
}
static void consume(u64 at,float x,float y){clockMs=at;++frame;vrin::stickSampleAt=at;vrin::stickAt=at;vrin::stickMag=std::hypot(x,y);nativeDrawInput=combat_policy::moveRequest((uintptr_t)hero,frame-2,at,x,y);fakeCaller=0xc14b34;hKatanaWalkInput(motion);}
static void dodgeHooks(){
 constexpr u64 step=0x913d73b9fd1eb335ULL,roll=0xf64e1dfd6c32c8d1ULL,unrelated=0xd4d2e52b1ed5e4eeULL;
 auto prepare=[](u64 id){reset(id);fp::rigKind=655;g_dodgeAt=clockMs;g_physicalSheathRequestAt=0;};
 auto change=[](u64 at,int mode){clockMs=at;hSetMode(ctl,mode,nullptr);};
 // Duel #4. The native launch enters mode 16 synchronously. A different
 // child action may replace Jin's last action before he regains control.
 prepare(step);hLaunch(act);
 check(launches==1 && g_jinMode==16 && playerDodgeCycle().owns(hero,11) &&
       playerDodgeCycle().press==10000 && playerDodgeCycle().start==10000,
       "adult sidestep launch reaches the cycle with the rig epoch");
 check(!g_rollAction.active((uintptr_t)hero,16,27) && !retainedDrawMotion,
       "sidestep preserves ordinary camera and walking ownership");
 clockMs=10078;
 check(dodgeProtected(9999),"delivery during sidestep rejects an earlier queued touch");
 *(u64*)(def+0x18)=unrelated;hLaunch(act);
 check(g_jinActId==unrelated && playerDodgeCycle().start==10000 && !playerDodgeCycle().exit,
       "unrelated launch inside mode 16 cannot replace the dodge");
 change(10531,1);clockMs=10969;
 const auto stepCycle=playerDodgeCycle();
 check(stepCycle.exit==10531 && stepCycle.opening(10000,10969,10913,0,0,g_dodgeNoHitMs,3000),
       "direct sidestep recovery admits the first fresh contact in duel 4");
 check(g_dodgeNoHitMs==400 && dodgeProtected(10078) && dodgeProtected(10530) && !dodgeProtected(10531),
       "a sidestep still in progress stays protected beyond 400 ms until recovery");
 prepare(step);hLaunch(act);change(10300,1);clockMs=10399;
 check(dodgeProtected(clockMs),"a short sidestep cannot damage before 400 ms");
 clockMs=10400;
 check(dodgeProtected(10399) && !dodgeProtected(10400) &&
       playerDodgeCycle().opening(10000,10400,10350,0,0,g_dodgeNoHitMs,3000),
       "at 400 ms only a new touch after recovery can counter");
 clockMs=10650;
 check(dodgeProtected(10399) && !dodgeProtected(10401),"delayed delivery cannot revive a protected touch");
 g_dodgeNoHitMs=700;
 check(dodgeProtected(10401),"explicit custom cooldown still applies");
 g_dodgeNoHitMs=400;
 ++fp::rigEpoch;
 check(!playerDodgeCycle().press && !dodgeProtected(10078),"scene change drops the prior hero's cycle");

 prepare(roll);clockMs=10030;hLaunch(act);clockMs=10800;
 check(launches==1 && g_rollAction.active((uintptr_t)hero,16,27) &&
       playerDodgeCycle().start==10030 && dodgeProtected(clockMs),
       "a native roll remains protected past the 400 ms sidestep cooldown");
 hStop(act);
 check(!g_rollAction.active((uintptr_t)hero,16,27) && dodgeProtected(clockMs),
       "the roll action stop alone cannot grant a counter");
 change(10900,1);clockMs=11000;
 check(!dodgeProtected(clockMs) && playerDodgeCycle().opening(10000,11000,10930,0,0,g_dodgeNoHitMs,3000),
       "returning to mode 1 releases the roll");

 // Duels #1 and #5. A second 16 -> 1 on the injury recovery tick cannot
 // turn the interrupted sidestep into a successful dodge.
 for(u64 back:{11125u,10703u}){
  prepare(step);hLaunch(act);
  const u64 hit=back==11125?10312:10343;
  change(hit,0);change(hit,17);change(back,16);change(back,1);
  const auto failed=playerDodgeCycle();
  check(g_jinMode==1 && failed.exit==hit && !failed.recovered &&
        !failed.opening(10000,back+100,back+50,0,0,g_dodgeNoHitMs,3000),
        "native injury sequence cancels the dodge even without a damage sample");
 }
 auto rejected=[](const char *why){
  hLaunch(act);clockMs+=550;hSetMode(ctl,1,nullptr);
  check(launches==1 && *(int*)(ctl+0x658)==1 && !g_dodgeCycle.press &&
        !playerDodgeCycle().press && !dodgeProtected(10080),why);
 };
 prepare(unrelated);rejected("B plus an unrelated mode 16 launch has no dodge ownership");
 prepare(step);g_dodgeAt=0;rejected("a sidestep without B stays native");
 prepare(step);clockMs=10401;rejected("stale B cannot own a later native sidestep");
 prepare(step);*(u8**)(act+0x38)=otherHero;rejected("another actor's sidestep cannot own Jin's B press");
 for(u64 id:{step,roll}){
  prepare(id);fp::rigKind=634;rejected("young Jin keeps native training control");
  prepare(id);g_playFlat=true;rejected("flat movement is untouched");
  prepare(id);vrin::third=true;rejected("manual third person is untouched");
 }
}
// .290 (owner: "stuck directional movement when I let go of the bow itself"). The
// hilt is usually taken within half a second of the bow, so our draw keeps the
// walking object alive. Its ownership can end while mode 16 persists, and the
// object still holds the request it had when the draw began.
static void tick(u64 at,float x,float y,u32 age,bool polled=true){
 clockMs=at;frame+=2;
 if(polled){vrin::stickSampleAt=at;vrin::stickMag=std::hypot(x,y);vrin::padOutLX=int(-y*32767);vrin::padOutLY=int(x*32767);if(std::hypot(x,y)>.05f)vrin::stickAt=at;}
 nativeDrawInput=combat_policy::moveRequest((uintptr_t)hero,frame-age,at,x,y);
 fakeCaller=0xc14b34;hKatanaWalkInput(motion);
}
static void rest(){vrin::padOutLX=vrin::padOutLY=0;vrin::rsDriveUntil=vrin::lungeUntil=0;g_cineCur=g_flatRender=g_gameCamView=0;vrin::third=false;}
static void keptWalkAfterBow(){
 constexpr u64 clean=0x2d0d9bd22a09d31full,stow=0x2370580330e7bb16ull,draw=0x096c2dfb4a13f724ull;
 constexpr float before=1.2f; // the way Jin was walking as the bow was let go
 auto begin=[&](u64 id){rest();reset(id);fp::rigKind=655;g_physicalDrawRequestAt=g_physicalSheathRequestAt=9990;
  *(float*)(motion+0x11c)=.8f;*(float*)(motion+0x110)=*(float*)(motion+0x118)=before;*(int*)(motion+0x60)=2;
  hLaunch(act);check(retainedDrawMotion==motion,"walking survives the blade request after the bow");};
 const float hx=.8f*std::cos(before),hy=.8f*std::sin(before);
 // Request age in frame counts: native same-frame 1-2, alternate-eye and
 // AFW pacing can leave it older than the live window. Neutral must win in all.
 for(u64 id:{draw,stow,clean})for(int hz:{60,72,80,90,120,144})for(u32 age:{1u,2u,6u})for(int drop:{0,3,5}){
  begin(id);int n=0;double t=10010;const double dt=1000.0/hz;
  for(;t<10300;t+=dt)tick((u64)t,hx,hy,age);
  hStop(act); // the action ends; the game stays in mode 16 and never deactivates the walk
  float worst=0;bool first=true;
  for(;t<10900;t+=dt,++n){tick((u64)t,0,0,age,first||!drop||n%drop==0);worst=std::fmax(worst,consumedMag);first=false;}
  check(worst==0,"neutral stick after the draw ended cannot keep the old walk");
  for(;t<11200;t+=dt,++n)tick((u64)t,-hx,-hy,age,!drop||n%drop==0);
  check(consumedMag>.5f,"a stick pushed again still moves Jin");
  if(age<=2)check(std::fabs(std::remainder(consumedHeading-(before+3.14159265f),6.2831853f))<.01f,"and in the direction pushed, not the old one");
 }
 // The same hole when ownership merely times out, with no Stop at all.
 begin(draw);tick(10100,hx,hy,2);tick(11500,0,0,2);check(consumedMag==0,"expired ownership leaves no walk behind");
 // A new blade request replaces the owner without another mode change.
 begin(draw);tick(10100,hx,hy,2);{const auto keep=oLaunch;oLaunch=[](u8*){++launches;};clockMs=10200;g_physicalSheathRequestAt=10200;*(u64*)(def+0x18)=stow;hLaunch(act);oLaunch=keep;}
 check(!retainedDrawMotion,"fresh launch without a mode change owns no walk");tick(10250,0,0,2);check(consumedMag==0,"replaced owner leaves no walk behind");
 // Never brake a stick that is held, even with no usable native request.
 begin(draw);tick(10100,hx,hy,2);hStop(act);tick(10200,hx,hy,9);check(consumedMag==.8f && consumedHeading==before,"held stick with an old native request stays native");
 tick(10220,hx,hy,2);check(std::fabs(consumedMag-.8f)<1e-5f && std::fabs(consumedHeading-before)<1e-5f,"held stick keeps walking");
 tick(10240,.1f,0,2);check(std::fabs(consumedMag-.1f)<1e-6f,"a gentle walk stays gentle");
 check(*(float*)(motion+0x11c)==.8f && *(float*)(motion+0x110)==before,"the native descriptor itself is never rewritten");
 // Standing Jin: nothing may be added.
 begin(draw);*(float*)(motion+0x11c)=0;hStop(act);tick(10200,hx,hy,2);check(consumedMag==0,"a roll cannot inherit a new walk");
 // Assisted steps and room-scale own movement with a resting stick.
 begin(draw);hStop(act);vrin::lungeUntil=10300;tick(10200,0,0,9);check(consumedMag==.8f,"assisted step untouched");
 begin(draw);hStop(act);vrin::rsDriveUntil=10300;tick(10200,0,0,9);check(consumedMag==.8f,"room-scale drive untouched");
 // Lost tracking: a short gap is unknown and stays native; a real loss is not a held stick.
 begin(draw);tick(10100,hx,hy,2);hStop(act);tick(10280,0,0,9,false);check(consumedMag==.8f,"short sample gap is not a release");
 tick(10400,0,0,9,false);check(consumedMag==0,"lost controller cannot keep Jin walking");
 // The first ticks after the handoff back to normal walking.
 begin(draw);fp::rigKind=700;tick(10100,hx,hy,2);hStop(act);clockMs=10300;{const auto keep=oSetMode;oSetMode=[](u8*c,int m,u8*){*(int*)(c+0x658)=m;};hSetMode(ctl,1,nullptr);oSetMode=keep;}
 tick(10310,0,0,2);check(consumedMag==0,"first normal tick cannot replay the old walk");
 tick(10320,hx,hy,2);check(consumedMag==.8f,"intentional walk at the handoff is native");
 tick(10450,0,0,2);check(consumedMag==.8f,"normal walking belongs to the game again");
 tick(10460,0,0,2);check(consumedMag==.8f && !keptWalkMotion,"and is forgotten");
 // Paired negatives: everything the repair does not own.
 begin(draw);hStop(act);fakeCaller=0x9999;hKatanaMotionDeactivate(motion);check(!keptWalkMotion,"native deactivation ends it");tick(10200,0,0,2);check(consumedMag==.8f,"a deactivated walk is the game's");
 for(int bad=0;bad<10;++bad){
  begin(draw);hStop(act);
  switch(bad){case 0:++fp::rigEpoch;break;case 1:scene=true;break;case 2:activity=true;break;case 3:g_playFlat=true;break;case 4:vrin::third=true;break;
   case 5:g_cineCur=1;break;case 6:g_gameCamView=1;break;case 7:*(u8**)(motion+0x38)=otherHero;break;case 8:motion[0x10d]=1;break;case 9:fp::rigKind=634;break;}
  tick(10200,0,0,2);check(consumedMag==.8f,"scene, activity, flat, camera, other actor and lesson walking stay native");
 }
 begin(draw);hStop(act);clockMs=10200;vrin::stickSampleAt=clockMs;vrin::stickMag=0;fakeCaller=0x1234;hKatanaWalkInput(motion);check(consumedMag==.8f,"another native caller is untouched");
 rest();reset(draw);
}
int main(){
 keptWalkAfterBow();
 for(auto id:{scripted_activity::clashHero,scripted_activity::clashHeroKhan}){
   for(int bad=0;bad<=7;bad++){
     reset(id);fp::rigKind=655;g_base=(u8*)&frame;
     if(bad==1)fp::rigKind=634;
     if(bad==2)g_playFlat=true;
     if(bad==3)g_mythStandoff=1;
     if(bad==4)g_jinMode=21;
     if(bad==5)*(u8**)(act+0x38)=otherHero;
     if(bad==6)vrin::third=true;
     if(bad==7)g_base=nullptr;
     hLaunch(act);check(g_clashLead.active(clockMs)==(bad==0),"only adult first person hero bind bridges its launch tick");
     hStop(act);check(!g_clashLead.active(clockMs),"bind stop cancels launch hold");
     vrin::third=false;g_base=nullptr;g_mythStandoff=0;
   }
 }
 constexpr u64 clean=0x2d0d9bd22a09d31full,stow=0x2370580330e7bb16ull,draw=0x096c2dfb4a13f724ull;
 vrin::observedAssn=0; // end bind launch fixtures; the observer records every hero action
 constexpr u64 opener=0xa2b5f396f68702c2ULL;
 reset(opener);*(u8**)(act+0x38)=otherHero;hLaunch(act);
 check(vrin::observedAssn==0,"other actor cannot take the player's arms");
 reset(opener);g_playFlat=true;hLaunch(act);check(vrin::observedAssn==0,"flat launch cannot consume a VR opener");
 reset(opener);hLaunch(act);check(vrin::observedAssn==opener,"native hero action reaches VR arm observer");
 for(u64 id:{clean,stow}){
  reset(id);hLaunch(act);check(launches==1,"native action launched exactly once");check(retainedDrawAction==act&&retainedDrawMotion==motion&&deactivations==0,"physical sheath owns walking through actual launch/mode chain");
  consume(10100,.4f,0);check(std::fabs(consumedMag-.4f)<1e-6f,"stationary sheath accepts later stick");
  consume(10500,0,.9f);check(std::fabs(consumedMag-.9f)<1e-6f&&std::fabs(consumedHeading-1.5707963f)<1e-5f,"sheath changes speed and heading");
  consume(10600,0,0);check(consumedMag==0,"sheath releases to neutral");
  hStop(otherAct);check(stoppedReplay==otherAct,"action stop reaches replay cleanup");check(retainedDrawAction==act,"unrelated stop preserves owner");hStop(act);check(stoppedReplay==act,"own stop also reaches replay cleanup");check(!retainedDrawAction&&!activeNativeDrawAction&&!retainedDrawMotion,"own stop immediately releases walking");
  consume(10620,1,0);check(consumedMag==0,"following mode16 roll does not inherit movement");
 }
 reset(clean);hLaunch(act);consume(12250,.6f,0);check(std::fabs(consumedMag-.6f)<1e-6f,"owner-observed 2250ms sheath remains mutable");consume(12600,.8f,0);check(std::fabs(consumedMag-.8f)<1e-6f,"recorded 2600ms clean swipe remains mutable");consume(13000,1,0);check(consumedMag==0,"clean-swipe ownership bounded at3000ms");
 // A draw of the hidden blade can begin as the hero brakes (walk state 3).
 // The owner let go of the stick, then pushed again during the animation.
 for (int k=0;k<11;++k) {
  reset(k==6?stow:draw); fp::rigKind=655;g_physicalDrawRequestAt=9860;
  *(int*)(motion+0x60)=3;g_vrKatanaDrawn=1;
  switch(k) {
   case 1:fp::rigKind=634;break;case 2:scene=true;break;case 3:activity=true;break;
   case 4:g_playFlat=true;break;case 5:g_physicalDrawRequestAt=0;break;
   case 7:g_physicalDrawRequestAt=9500;break;case 8:vrin::third=true;break;
   case 9:nativeDrawInputReady=false;break;case 10:fp::rigKind=0;break;
  }
  hLaunch(act);
  if(k){check(!retainedDrawMotion&&deactivations==1,"state 3 is specific to a live adult VR draw");continue;}
  check(retainedDrawAction==act&&retainedDrawMotion==motion&&deactivations==0,"native redraw while slowing keeps the walk controller");
  consume(10140,0,0);check(consumedMag==0,"no drift at neutral");
  consume(10340,.8f,0);check(consumedMag==.8f,"walk resumes inside the native draw");
  const float first=consumedHeading;
  consume(10734,0,-.9f);check(consumedMag==.9f&&std::fabs(first-consumedHeading)>1.f,"change direction while drawing");
  consume(10980,0,0);check(consumedMag==0,"release stops motion during draw");
  clockMs=11141;hStop(act);check(!retainedDrawAction&&!retainedDrawMotion,"state 3 ends with the hidden draw");
 }
 g_vrKatanaDrawn=0;
 reset(draw);g_physicalDrawRequestAt=9990;g_physicalSheathRequestAt=0;hLaunch(act);consume(11400,.5f,0);check(consumedMag==.5f,"adult draw retained duration unchanged");consume(11450,1,0);check(consumedMag==0,"adult draw still bounded at1450ms");
 for(int kind=0;kind<7;++kind){reset(clean);switch(kind){case0:g_physicalSheathRequestAt=0;break;case1:g_physicalSheathRequestAt=9500;break;case2:fp::rigKind=634;break;case3:scene=true;break;case4:activity=true;break;case5:g_playFlat=true;break;case6:*(u8**)(act+0x38)=otherHero;break;}hLaunch(act);check(!retainedDrawAction&&deactivations==1,"nonphysical/stale/child/scene/activity/flat/other actor stays native");}
 reset(clean);hLaunch(act);fakeCaller=0x9999;hKatanaMotionDeactivate(motion);check(!retainedDrawAction&&!retainedDrawMotion&&deactivations==1,"later native deactivation clears ownership");
 reset(stow);g_stowBlock=true;refuseStow=true;hLaunch(act);check(!launches&&!activeNativeDrawAction&&!retainedDrawAction,"suppressed native launch never obtains movement ownership");
 reset(clean);oLaunch=[](u8*){++launches;fakeCaller=0x1234;hSetMode(ctl,16,nullptr);};hLaunch(act);check(!retainedDrawAction&&deactivations==1,"different mode caller cannot retain walking");
 reset(clean);*(int*)(motion+0x60)=3;hLaunch(act);check(!retainedDrawAction&&deactivations==1,"unverified nonwalking motion remains native");
 reset(clean);hLaunch(act);hStop(act);g_physicalSheathRequestAt=0;*(int*)(ctl+0x658)=1;hLaunch(act);check(!retainedDrawAction&&!activeNativeDrawAction,"same action object cannot reuse previous physical request after Stop");
 reset(clean);oLaunch=[](u8*){++launches;g_jinActId=0xdead;g_jinActAt=1;fakeCaller=0xb20fe4;hSetMode(ctl,16,nullptr);};hLaunch(act);check(retainedDrawAction==act,"unrelated diagnostic last action cannot replace entry owner");consume(12500,.7f,0);check(consumedMag==.7f,"mutable last-action hash cannot truncate clean-swipe lifetime");
 reset(clean);hLaunch(act);oLaunch=[](u8*){++launches;};clockMs=10100;g_physicalSheathRequestAt=10100;hLaunch(act);check(activeNativeDrawAction==act&&activeNativeDrawAt==10100&&!retainedDrawAction&&!retainedDrawMotion,"fresh launch reusing native object needs fresh retention");
 reset(clean);oLaunch=[](u8*){++launches;clockMs+=101;fakeCaller=0xb20fe4;hSetMode(ctl,16,nullptr);};hLaunch(act);check(!retainedDrawAction&&deactivations==1,"delayed unrelated mode change cannot claim old launch");

 reset(clean);vrin::scoutResets=0;
 hSetMode(ctl,21,nullptr);hSetMode(ctl,0,nullptr);hSetMode(ctl,1,nullptr);
 check(!vrin::scoutResets,"lookout preroll cannot admit a marker");
 hSetMode(ctl,7,nullptr);hSetMode(ctl,7,nullptr);
 check(vrin::scoutResets==1,"same lookout retains head steering between confirmations");
 hSetMode(ctl,1,nullptr);check(vrin::scoutResets==2,"exit forgets lookout ownership");
 // The native clean/sheathe animation can start for other reasons. Without
 // a real physical sheath request, the mod never takes movement ownership.
 reset(clean);g_physicalSheathRequestAt=0;hLaunch(act);
 check(launches==1 && deactivations==1 && !retainedDrawAction && !retainedDrawMotion,"native clean passes through without VR gesture ownership");
 reset(stow);g_physicalSheathRequestAt=0;g_stowBlock=true;refuseStow=true;hLaunch(act);
 check(!launches && !activeNativeDrawAction,"disabled wipe cannot override stow suppression");
 // Delayed physical sheath while stationary. A constrained native sample can
 // still be nonzero even when both hardware and final XInput are neutral.
 for(u64 id:{clean,stow,draw}){
  reset(id);fp::rigKind=655;g_sheathedAt=8000;g_physicalDrawRequestAt=9990;
  hLaunch(act);clockMs=10160;vrin::stickSampleAt=clockMs;vrin::stickMag=0;
  nativeDrawInput=combat_policy::moveRequest((uintptr_t)hero,frame-2,clockMs,.8f,0.f);
  fakeCaller=0xc14b34;*(float*)(motion+0x11c)=.6f;
  hKatanaWalkInput(motion);
  check(consumedMag==(id==draw?.8f:0.f),"only an owned stow rejects residual walking");
  check(*(float*)(motion+0x11c)==.6f,"walking descriptor restored after use");
  if(id==draw){check(!neutralSheathMotion(hero,clockMs),"draw is not a stow");continue;}
  check(neutralSheathMotion(hero,clockMs) && !neutralSheathMotion(otherHero,clockMs),"ownership requires the current actor");
  vrin::padOutLX=500;check(!neutralSheathMotion(hero,clockMs),"nonzero final movement preserved");vrin::padOutLX=0;
  vrin::rsDriveUntil=10250;check(!neutralSheathMotion(hero,clockMs),"room-scale preserved");vrin::rsDriveUntil=0;
  vrin::lungeUntil=10250;check(!neutralSheathMotion(hero,clockMs),"assisted step preserved");vrin::lungeUntil=0;
  for(auto* gate:{&g_gameCamView,&g_flatRender,&g_cineCur,&g_vrKatanaDrawn}){
   *gate=1;check(!neutralSheathMotion(hero,clockMs),"native view or drawn sword must pass through");*gate=0;
  }
  check(!neutralSheathMotion(hero,10260),"stale input is not evidence of rest");
  fp::rigKind=634;check(!neutralSheathMotion(hero,clockMs),"young Jin is excluded");fp::rigKind=655;
  consume(10270,.5f,0);check(consumedMag==.5f && !neutralSheathMotion(hero,clockMs),"walk immediately during sheath");
  consume(10310,0,0);check(neutralSheathMotion(hero,clockMs),"release returns to neutral without delay");
  hStop(act);check(!neutralSheathMotion(hero,clockMs),"native interruption clears protection");
 }
 g_sheathedAt=0;
 dodgeHooks();
 printf("production katana hook chain: %s (%d failures)\n",failures?"FAIL":"PASS",failures);return failures?1:0;
}
'''.replace('case0:','case 0:').replace('case1:','case 1:').replace('case2:','case 2:').replace('case3:','case 3:').replace('case4:','case 4:').replace('case5:','case 5:').replace('case6:','case 6:')
out=a.output/'hook_test.cpp'
out.write_text(stub+'\n'+hooks+'\n'+launch+'\n'+stop+'\n'+dodge+'\n'+tests,encoding='utf-8')
exe=a.output/'hook_test.exe'
cc=a.compiler/'clang++.exe' if a.compiler.is_dir() else a.compiler
subprocess.run([str(cc),'-std=c++17','-O2','-static',f'-I{root / "mod/src"}',str(out),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)
# The trace that reports walking on with the stick at rest. Nothing else builds this test.
trace=a.output/'move_trace_test.exe'
subprocess.run([str(cc),'-std=c++17','-O2','-static',f'-I{root / "mod/src"}',str(root/'tools/move_trace_test.cpp'),'-o',str(trace)],check=True)
subprocess.run([str(trace)],check=True)
