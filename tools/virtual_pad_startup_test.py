"""Actual XInput proxy/merge/capabilities and production menu startup-path fixture."""
import argparse
from pathlib import Path
import re
import subprocess

root=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler',type=Path,required=True)
p.add_argument('--source',type=Path,default=root/'mod/src/gotvr.cpp')
p.add_argument('--input-source',type=Path,default=root/'mod/src/vrinput.h')
a=p.parse_args();s=a.source.read_text();v=a.input_source.read_text()
def function(t,needle):
    b=t.index(needle);i=t.index('{',b);depth=1;j=i+1
    while depth:
        depth+=(t[j]=='{')-(t[j]=='}');j+=1
    return t[b:j]
presence=function(v,'static bool padPresent(') if 'static bool padPresent(' in v else 'static bool padPresent(){return everActive;}'
prefix_start=v.index('    memset(&g, 0, sizeof g); nPolls++;',v.index('static bool build('))
prefix=v[prefix_start:v.index('    if (!ctxFlat) for(int h=0;h<2;++h) relativeHand')]
fresh=v[v.index('    static LONG64 lastSmp = -1;'):v.index('    const bool childCinematic=')]
item_press=next(line for line in v.splitlines() if 'const unsigned itemPress=itemGrips.read(' in line)
stale=function(v,'if (!live) {')
activation=v[v.index('    everActive = true; nActive++;'):v.index('    if(padOnly){',v.index('    everActive = true; nActive++;'))]
btn=next(line for line in v.splitlines() if 'auto btn = ' in line)
buttons=next(line for line in v.splitlines() if line.strip().startswith('if (btn(1, GV_BTN_PRIMARY)) apply'))
axes=next(line for line in v.splitlines() if line.strip().startswith('g.sThumbLX = axis(ls[0]);'))
constants=v[v.index('enum : u32 {'):v.index('struct Out {')]
merge=function(s,'static bool startupPad(')+'\n'+function(s,'static bool padImpl(')
caps=function(s,'static bool capsImpl(')
proxy='\n'.join(function(s,n) for n in ['static u64 padGet(', 'extern "C" u64 WINAPI XInputGetState(', 'extern "C" u64 WINAPI Ord100(', 'extern "C" u64 WINAPI XInputGetCapabilities('])
pre=r'''
#include "manual_third_person.h"
#include "pad_recovery.h"
#include "grab_zone.h"
#include "bow_samples.h"
static int bowOn=1;
#include <atomic>

// Dormant observer dependency; the tutorial fixture tests its real implementation.
namespace tutorial_trace {
struct RawInput {bool valid=false,live=false;unsigned active=0,buttons[2]{};unsigned long long samples=0,age=0,readAt=0;float axes[4]{};};
static thread_local RawInput raw;static std::atomic<unsigned>serial{0};static bool active(){return false;}
}
template<class...T>static void tutorialTracePad(T&&...){}

#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "input_context.h"
#include "menu_gesture.h"
#include "ladder_policy.h"
#include "scripted_activity.h"
using u8=uint8_t;using u32=uint32_t;using u64=uint64_t;using WORD=uint16_t;using SHORT=int16_t;using BYTE=uint8_t;using DWORD=uint32_t;using LONG64=int64_t;
#define WINAPI
struct XINPUT_GAMEPAD{WORD wButtons;BYTE bLeftTrigger,bRightTrigger;SHORT sThumbLX,sThumbLY,sThumbRX,sThumbRY;};
static_assert(sizeof(XINPUT_GAMEPAD)==12);
struct GvHand{u32 buttons=0;float stick[2]{};u32 poseValid=0;float trigger=0,squeeze=0;};struct GvPose{};
constexpr u32 GV_BTN_PRIMARY=1,GV_BTN_SECONDARY=2,GV_BTN_MENU=4,GV_BTN_STICK=8;
struct Shared{int inSeq=0,ovSeq=0;u32 inActive=0;GvHand hand[2];LONG64 inSamples=0,inTime=0,padPollMs=0;int ovActivity=0;char inProfile[2][96]{};
 int poseSeq=0,hostRecenterSeq=0;u32 poseValid=0;GvPose head{};LONG64 displayTime=0;} shared,*S=nullptr;
static bool readOk=true,publishAfterHands=false;
template<class F>bool gvRead(int* seq,F f){
 if(!readOk)return false;
 for(int i=0;i<8;++i){
  const int before=*seq;if(before&1)continue;
  f();if(*seq!=before)continue;
  // Advance the host immediately after an otherwise successful hand read.
  if(seq==&shared.inSeq&&publishAfterHands){
   publishAfterHands=false;
   shared.poseSeq+=2;shared.inSeq+=2;++shared.inSamples;
   shared.inTime+=10;shared.displayTime=shared.inTime;
  }
  return true;
 }
 return false;
}
static void gvWriteBegin(int*){}static void gvWriteEnd(int*){}
static u64 clockNow=1000;static u64 GetTickCount64(){return clockNow;}
static bool g_playFlat=false;static struct{int xr=4;}g_cfg;
static std::atomic<int> g_flatRender{1},g_activityMode{scripted_activity::None};
namespace ui{static std::atomic<int> downTp{0},hwTp{0};static int fpBlockReason(){return 1;}}
static bool activityBody(){return false;}static bool ladderBody(){return false;}
// Startup stays flat; native child-heavy acknowledgement has its own full-pad fixture.
namespace fp{static std::atomic<int> rigKind{0};}
namespace cbt{namespace trainingNative{static std::atomic<u64> trainingPadSerial{0};static u32 filterTap(u32 force,u64){return force;}}}
namespace vrin{
@CONSTANTS@
enum{C_RPRIMARY,C_RSECONDARY,C_RMENU};
struct Out{u32 m;};
static struct{bool enabled=true;float dead=.2f;Out out[3]={{XB_A},{XB_B},{XB_START}};}cfg;
static bool everActive=false,headingReset=false,atHeadWas[2]{},trigWas[2]{},wasFlat=false;
static bool trigFist[2]{},catching=false,turnArmed=true;
static float stickMag=0;static int padOutLX=0,padOutLY=0;
static u64 trigFrom[2]{},lessonKunaiUntil=0;
static constexpr bool menuReleaseEnabled=true;
static std::atomic<unsigned> deliveredInput{0};
static u32 packet=1;static XINPUT_GAMEPAD last{};static u64 nPolls=0,nActive=0,nStale=0;
static std::atomic<u64> nForced{0},forceFrom{0},forceUntil{0},guardButtonUntil{0},guardButtonReadUntil{0};static std::atomic<u32> forceMask{0};
ACTUAL_FORCED
static struct{bool on=false;}snap;
static u64 nowMs(){return clockNow;}
// Prompt art is validated by the controller-profile test.
static void promptHandActivity(const GvHand (&)[2],u64){}
static void promptPhysicalPad(const XINPUT_GAMEPAD&){}
static unsigned cancelCount=0;
static void cancelContextActions(){++cancelCount;}static void ovPublish(bool*,bool){}
static bool trainingCinematic(){return false;}
static bool manualThird(){return false;}
static void filterChoiceSticks(XINPUT_GAMEPAD&,const XINPUT_GAMEPAD&){}
struct ChoicePad{enum Kind{Other};static Kind current(){return Other;}void interrupt(){}};static ChoicePad choicePad;
static bool cinematicInput(){return false;}
static manual_third_person::Hold cameraHold;static manual_third_person::MenuChord padMenu;
static input_context::StandoffTrigger standoffTrigger;
static menu_gesture::Cinematic cinematicMenu;
static menu_gesture::Hold mg;
static input_context::HorseCharge horseCharge;
@INACTIVE@
@PRESENCE@
@RADIAL@
@AXIS@
@APPLY@
static grab_zone::Pad itemGrips;
static struct{float gripOn=.6f,gripOff=.35f;}bowCfg;
static u32 gripReads=0,presses=0;
static LONG64 seenHead=0,seenHand=0;
// Exact production connection, sample freshness and menu-button path. Gameplay
// gesture/combat code is outside this fixture's always-flat startup path.
static bool build(XINPUT_GAMEPAD&g,bool ctxFlat){
 assert(ctxFlat);
@PREFIX@
@FRESH@
@ITEM_PRESS@
 ++gripReads;seenHead=headTime;seenHand=handTime;
 presses=gotHead&&hv?itemPress:0;
@STALE@
@ACTIVATION@
@BTN@
@BUTTONS@
 float ls[2];radial(hd[0].stick,cfg.dead,ls);
@AXES@
 return true;
}
struct XS{DWORD packet;XINPUT_GAMEPAD g;};
@FLAT@
@MERGE@
@CAPS@
}
using FG=u64(*)(u64,u64,u64,u64);using FARPROC=FG;
static bool realConnected=false;static vrin::XS realState{};static unsigned realCalls=0;
static u64 realGet(u64,u64 b,u64,u64){++realCalls;if(!realConnected)return 1167;memcpy((void*)b,&realState,sizeof realState);return 0;}
static u64 realCaps(u64,u64,u64 c,u64){if(!realConnected)return 1167;if(c)memset((void*)c,0xCC,20);return 0;}
static FARPROC xreal(const char*n){return (uintptr_t)n==100||!strcmp(n,"XInputGetState")?realGet:realCaps;}
static thread_local uint32_t g_vrPadReads=0;
static bool(*g_padHook)(DWORD,u8*,bool)=vrin::padImpl;
static bool(*g_capsHook)(DWORD,u8*)=vrin::capsImpl;
static bool(*g_padScript)(u8*)=nullptr;
static std::atomic<bool>g_freezeNow{false};static bool g_padHave[2][4]{};
static u8 g_padLast[2][4][16]{};static std::atomic<u64>g_heavyBtnAt{0};
@PROXY@
'''
tests=r'''
static void check(bool b,const char*s){if(!b){fprintf(stderr,"FAIL %s\n",s);std::exit(1);}}
static void neutral(const vrin::XS&s){XINPUT_GAMEPAD zero{};check(!memcmp(&s.g,&zero,sizeof zero),"neutral startup/focus state");}
int main(){
 u8 caps[20];vrin::XS state{};
 g_padHook=vrin::startupPad;
 memset(&state,0xff,sizeof state);
 check(XInputGetState(0,(u64)&state,0,0)==0,"pre-host user 0 probe");neutral(state);
 check(XInputGetState(1,(u64)&state,0,0)==1167,"startup does not publish user 1");
 check(XInputGetCapabilities(0,0,(u64)caps,0)==0,"pre-host capabilities");
 realConnected=true;realState.g.wButtons=vrin::XB_X;
 check(Ord100(0,(u64)&state,0,0)==0&&state.g.wButtons==vrin::XB_X,"pre-host physical controller");
 realConnected=false;realState={};g_padHook=vrin::padImpl;
 // GetCapabilities before any state query or host publication must enumerate.
 check(XInputGetCapabilities(0,0,(u64)caps,0)==0,"configured startup caps before first sample");
 check(caps[0]==1&&caps[1]==1,"gamepad capabilities");
 vrin::standoffTrigger.step(clockNow,true,true,true);
 check(XInputGetState(0,(u64)&state,0,0)==0,"startup state connected before S");neutral(state);u32 initial=state.packet;
 check(!vrin::standoffTrigger.held&&!vrin::standoffTrigger.upUntil&&vrin::standoffTrigger.needRelease,"late host cannot retain a forced challenge press");
 for(int i=0;i<5;++i){check(Ord100(0,(u64)&state,0,0)==0,"ordinal100 startup state");neutral(state);check(state.packet==initial,"neutral packet stable");}
 // State-before-caps ordering is equally connected.
 vrin::everActive=false;check(XInputGetState(0,(u64)&state,0,0)==0,"state before caps");check(XInputGetCapabilities(0,0,(u64)caps,0)==0,"caps after state");
 S=&shared;shared.inSamples=1;check(XInputGetState(0,(u64)&state,0,0)==0,"host published but not focused");neutral(state);
 readOk=false;check(XInputGetState(0,(u64)&state,0,0)==0,"concurrent shared publication neutral");neutral(state);readOk=true;
 shared.inActive=1;++shared.inSamples;shared.hand[1].buttons=GV_BTN_PRIMARY;shared.hand[0].stick[1]=1;
 check(XInputGetState(0,(u64)&state,0,0)==0&&state.g.wButtons==vrin::XB_A&&state.g.sThumbLY==32767,"first focused menu press and stick reach actual proxy");
 check(vrin::everActive,"first live sample acknowledged");
 check(vrin::deliveredInput.load()==1,"non-neutral menu input reaches game");
 check(shared.padPollMs==(LONG64)clockNow,"focused menu heartbeat");
 const auto p1=state.packet;const auto calls1=realCalls;
 g_freezeNow=true;
 check(Ord100(0,(u64)&state,0,0)==0 && state.packet==p1 && state.g.wButtons==vrin::XB_A && realCalls==calls1,
       "frozen ordinal read must not replay its stale pre-focus packet after a named read");
 g_freezeNow=false;
 vrin::snap.on=vrin::catching=vrin::turnArmed=vrin::trigWas[0]=vrin::trigFist[1]=vrin::atHeadWas[0]=true;
 vrin::mg.from=vrin::mg.pressUntil=vrin::lessonKunaiUntil=vrin::trigFrom[0]=100;
 vrin::cinematicMenu.owns=true;shared.ovActivity=1;const auto cancelled=vrin::cancelCount;
 vrin::stickMag=.9f;vrin::padOutLX=-20000;vrin::padOutLY=27000; // .290: a push held as the controller goes away
 shared.inActive=0;check(XInputGetState(0,(u64)&state,0,0)==0,"focus loss remains connected");neutral(state);check(!shared.padPollMs,"unfocused levels expire");
 check(!vrin::snap.on&&!vrin::catching&&!vrin::turnArmed&&!vrin::trigWas[0]&&!vrin::trigFist[1]&&!vrin::atHeadWas[0]&&
       !vrin::mg.from&&!vrin::mg.pressUntil&&!vrin::lessonKunaiUntil&&!vrin::trigFrom[0]&&!vrin::cinematicMenu.owns&&
       !shared.ovActivity&&vrin::cancelCount==cancelled+1,"interrupted menu, gesture, trigger and turn state retired");
 check(!vrin::stickMag&&!vrin::padOutLX&&!vrin::padOutLY,"no walk request outlives the controller");
 shared.inActive=1;++shared.inSamples;clockNow+=10;XInputGetState(0,(u64)&state,0,0);
 clockNow+=250;check(XInputGetState(0,(u64)&state,0,0)==0,"stale host connected");neutral(state);
 ++shared.inSamples;shared.hand[1].buttons=GV_BTN_SECONDARY;
 check(XInputGetState(0,(u64)&state,0,0)==0&&state.g.wButtons==vrin::XB_B,"new live menu state resumes");
 check(XInputGetState(1,(u64)&state,0,0)==1167&&XInputGetCapabilities(1,0,(u64)caps,0)==1167,"virtual device user0 only");
 realConnected=true;realState.packet=8;realState.g.wButtons=vrin::XB_X;realState.g.sThumbLX=-32768;realState.g.sThumbLY=-32768;
 check(XInputGetState(0,(u64)&state,0,0)==0&&state.g.wButtons==(vrin::XB_X|vrin::XB_B)&&state.g.sThumbLX==-32768,"real controller merged unchanged");
 const auto combined=state.packet;realState.packet=65536;
 check(Ord100(0,(u64)&state,0,0)==0&&state.packet==combined,"raw provider packets cannot churn an unchanged combined state");
 realConnected=false;
 check(XInputGetState(0,(u64)&state,0,0)==0&&state.packet!=combined&&state.g.wButtons==vrin::XB_B,"unplug must release real X even at raw packet 65536");
 realConnected=true;
 check(XInputGetCapabilities(0,0,(u64)caps,0)==0&&caps[0]==0xCC,"native capabilities preserved");
 check(XInputGetState(1,(u64)&state,0,0)==0&&state.g.wButtons==vrin::XB_X,"other real user passes through");
 realConnected=false;vrin::everActive=false;S=nullptr;vrin::cfg.enabled=false;
 check(XInputGetState(0,(u64)&state,0,0)==1167&&XInputGetCapabilities(0,0,(u64)caps,0)==1167,"disabled controls disconnected");
 vrin::cfg.enabled=true;g_playFlat=true;g_cfg.xr=0;
 check(XInputGetState(0,(u64)&state,0,0)==1167&&XInputGetCapabilities(0,0,(u64)caps,0)==1167,"flat-only observer not a VR device");
 vrin::nForced=1;check(XInputGetCapabilities(0,0,(u64)caps,0)==0,"forced flat capabilities unchanged");
 using pad_recovery::Event;
 pad_recovery::Watch watch;
 unsigned requests=0,connected=0;
 for(u64 t=1000;t<11000;t+=50){
     const auto event=watch.step(t,true,t,(t==2100?2100:0),true,3);
     if(event==Event::rescan)++requests;
     if(event==Event::connected)++connected;
 }
 check(requests==2&&!connected,"no storm after a single startup probe");
 for(u64 t=11000;t<12000;t+=50)if(watch.step(t,true,t,t,true,3)==Event::connected)++connected;
 check(connected==1&&!watch.attempts,"sustained polling restores menu");
 for(u64 t=12000;t<15000;t+=50)check(watch.step(t,false,t,0,true,3)==Event::none,"no rescan without focus");
 for(u64 t=15000;t<18000;t+=50)check(watch.step(t,true,1,0,true,3)==Event::none,"no rescan for stale host");
 for(u64 t=18000;t<21000;t+=50)check(watch.step(t,true,t,0,false,3)==Event::none,"no other process receives a rescan");
 check(watch.step(21000,true,21000,0,true,3)==Event::rescan,"menu reconnect after focus returns");
 using pad_recovery::readiness;
 Shared wake{};watch={};requests=0;
 for(u64 t=1000;t<11000;t+=50)
     check(watch.step(t,true,t,0,true,readiness(wake))==Event::none,"empty OpenXR sync reserves discovery");
 wake.hand[0].poseValid=5;
 check(readiness(wake)==1,"tracked left controller before profile");
 for(u64 t=11000;t<21000;t+=50)
     requests+=watch.step(t,true,t,0,true,readiness(wake))==Event::rescan;
 check(requests==2,"single hand still has normal bounded discovery");
 wake.hand[1].buttons=GV_BTN_PRIMARY;
 check(readiness(wake)==3&&watch.step(21000,true,21000,0,true,readiness(wake))==Event::rescan,
       "right controller arrives after previous probes, no profile required");
 for(u64 t=21100;t<31100;t+=50){
     wake.hand[1].buttons=(t%100)?0:GV_BTN_PRIMARY;
     check(watch.step(t,true,t,0,true,readiness(wake))==Event::none,"no retry storm on reacquisition");
 }
 wake.inProfile[1][0]='/';
 check(watch.step(32000,true,31050,0,true,readiness(wake))==Event::none,"stale right profile cannot rearm");
 check(watch.attempts==2,"stale host did not spend or restore probe budget");
 for(u64 t=32100;t<34500;t+=50)
     check(watch.step(t,true,t,t,true,readiness(wake))!=Event::rescan,"active polling needs no discovery");
 watch={};requests=0;
 for(u64 t=1000;t<5100;++t){
     const auto event=watch.step(t,true,t,0,true,t<1829?1:3);
     if(event==Event::rescan){++requests;check(t==2000||t==5000,"829ms delayed right hand cannot postpone discovery");}
 }
 check(requests==2,"both controllers participate in original probes");
 // The pad must retry both copies on a host update. A torn sample can
 // neither spend the one press nor make a held grip into another press.
 shared={};S=&shared;vrin::cfg.enabled=true;g_playFlat=false;g_cfg.xr=4;
 shared.inActive=shared.poseValid=1;shared.inSamples=100;
 shared.hand[0].poseValid=shared.hand[1].poseValid=21;
 auto poll=[&](){clockNow+=10;XINPUT_GAMEPAD g{};vrin::build(g,true);};
 auto next=[&](float v){shared.hand[0].squeeze=shared.hand[1].squeeze=v;
  ++shared.inSamples;shared.inTime+=10;shared.displayTime=shared.inTime;};
 next(0);poll();
 next(1);publishAfterHands=true;poll();
 check(!publishAfterHands&&vrin::seenHead==30&&vrin::seenHand==30&&vrin::presses==3,"one matched two-hand press across a host publication");
 poll();check(!vrin::presses,"duplicate poll cannot replay the pickup");
 next(0);poll();const auto reads=vrin::gripReads;
 next(1);++shared.poseSeq;poll();++shared.poseSeq;
 ++shared.inSeq;poll();++shared.inSeq;
 check(vrin::gripReads==reads,"a busy outer or inner publication cannot consume a squeeze");
 poll();check(vrin::presses==3,"first coherent read sees both grips");
 next(0);poll();next(1);shared.displayTime-=10;poll();
 check(!vrin::presses,"a stable mismatched legacy pose cannot grant pickup");
 next(1);poll();check(!vrin::presses,"mismatched legacy press cannot carry into range");
 next(0);poll();next(1);poll();check(vrin::presses==3,"fresh press works after mismatch");
 std::puts("PASS paired pose and grip samples during publication, retries, duplicate polls and legacy mismatch");
 std::puts("PASS actual proxy/caps/merge + startup menu path: late host, stable neutral packets, focus/stale/reactivation, A/B/stick, user0/ordinal100, disabled/flat/native merge");
}
'''
parts={'CONSTANTS':constants,'PRESENCE':presence,'RADIAL':function(v,'static void radial('),'AXIS':function(v,'static SHORT axis('),
       'APPLY':function(v,'static void apply(u32 m, XINPUT_GAMEPAD &g, float analog ='),'PREFIX':prefix,'FRESH':fresh,'ITEM_PRESS':item_press,'STALE':stale,'ACTIVATION':activation,
       'BTN':btn,'BUTTONS':buttons,'AXES':axes,'FLAT':function(s,'static bool padFlatCtx('),'MERGE':merge,'CAPS':caps,'PROXY':proxy}
parts['INACTIVE']=function(v,'static void inactiveController(')
for k,val in parts.items():pre=pre.replace('@'+k+'@',val)
out=root/'build/tests/virtual-pad-startup';out.mkdir(parents=True,exist_ok=True)
cpp=out/'test.cpp';exe=out/'test.exe';cpp.write_text(pre.replace('ACTUAL_FORCED',function(v,'static u32 forcedButtons(u64 now,u64 guardEnd)'))+tests)
compiler=a.compiler/'clang++.exe' if a.compiler.is_dir() else a.compiler
subprocess.run([str(compiler),'-std=c++17','-O2','-static','-I',str(root/'mod/src'),str(cpp),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)
