"""Exercise actual cinematic input ownership without changing camera context."""
from pathlib import Path
import argparse
import re
import subprocess

root=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler',type=Path,required=True)
p.add_argument('--source',type=Path,default=root/'mod/src/gotvr.cpp')
p.add_argument('--input-source',type=Path,default=root/'mod/src/vrinput.h')
a=p.parse_args()
s=a.source.read_text();v=a.input_source.read_text()

def function(text,needle):
    begin=text.index(needle);start=text.index('{',begin);depth=1;i=start+1
    while depth:
        depth+=(text[i]=='{')-(text[i]=='}');i+=1
    return text[begin:i]

wrapper=function(s,'bool vrin::trainingCinematic()') if 'bool vrin::trainingCinematic()' in s else 'bool vrin::trainingCinematic(){return false;}'
input_wrapper=function(s,'bool vrin::cinematicInput()') if 'bool vrin::cinematicInput()' in s else 'bool vrin::cinematicInput(){return trainingCinematic();}'
context=function(s,'static training_thrust::Context context() {')
held=re.search(r'const bool held=training_sword::held\(.*?;',s,re.S).group(0)
# Extract production ownership expressions and the complete existing native
# input branch, including InputGate. The unrelated game's acquisition and
# side effects are instrumented; button mappings are not reimplemented.
choice_state=v[v.index('struct ChoicePad {'):v.index('// Both the regular mapper and an already-connected')]
choice_read=v[v.index('const auto choice=ChoicePad::current();',v.index('static bool build(XINPUT_GAMEPAD')):v.index('static input_context::MenuRelease menuRelease;')]
prompt=(a.input_source.parent/'native_prompt_route.inc').read_text()
choice_route=prompt[prompt.index('static native_prompt::Route currentPromptRoute('):prompt.index('    if(!menu && cinematicInput())')]+'    return route;\n}'
beg=v.index('const bool nativeActivity=')
end=v.index('// Context ownership',beg)
ownership=v[beg:end]
child=re.search(r'const bool (\w+)\s*=\s*(?:trainingCinematic|cinematicInput)\(\).*?;',v)
child_decl=child.group(0) if child and child.group(0) not in ownership else ''
wand_begin=v.index('static vive_wand::Press wandPress[2];')
wand_state=v[wand_begin:v.index('if (!live)',wand_begin)]
beg=v.rindex('for(int h=0;h<2;h++){',0,v.index('if(wandClick[h]==vive_wand::Click::none)'))
end=v.index('// 0.22.80 while a ghost weapon',beg)
inputs=v[beg:end]
beg=s.index('static bool padImpl(');end=s.index('if (!built)',beg)
force=s[beg:end]
force_child=re.search(r'const bool cinematic\s*=\s*(?:trainingCinematic|cinematicInput)\(\);',force)
force=(force_child.group(0)+'\n' if force_child else '')+force[force.index('// Timed combat presses'):]
face=next(line.strip() for line in v.splitlines() if 'sceneFacingPending.load()&&gameplayFacingReady()' in line)
feedback=v[v.index('const bool contactAllowed[2]'):v.index('contactFeedbackTick(now,contactAllowed);')]
build_start=v.index('static bool build(XINPUT_GAMEPAD &g, bool ctxFlat) {')
enabled=v[v.index('if (!cfg.enabled)',build_start):v.index('    GvHand hd[2]',build_start)]
menu_decl='static menu_gesture::Cinematic cinematicMenu;' if 'static menu_gesture::Cinematic cinematicMenu;' in v[build_start:] else ''
menu_context=next((line.strip() for line in v.splitlines() if 'cinematicMenu.context(' in line),'')
live=re.search(r'const bool live = [^;]+;',v).group(0)
stale=function(v,'if (!live) {')
radial=function(v,'static void radial(')
axis=function(v,'static SHORT axis(')
presence=function(v,'static bool padPresent(')
movement_block=next(line.strip() for line in s.splitlines() if 'ladder_policy::blockMovement(activityBody(),ladderBody())&&!flat' in line)

pre=r'''
#include "manual_third_person.h"
#include "vive_wand_input.h"
static manual_third_person::Hold cameraHold;static manual_third_person::MenuChord padMenu;
static bool padOnly=false,nativePad=false;
#include <cstdio>
#include "training_cinematic.h"
#include "training_thrust.h"
#include "training_sword.h"
#include "scripted_activity.h"
#include "native_prompt_art.h"
#include "ladder_policy.h"
#include "input_context.h"
#include "menu_gesture.h"
#include "ghost.h"
#include <atomic>

// Dormant observer dependency; the tutorial fixture tests its real implementation.
namespace tutorial_trace {
struct RawInput {bool valid=false,live=false;unsigned active=0,buttons[2]{};unsigned long long samples=0,age=0,readAt=0;float axes[4]{};};
static thread_local RawInput raw;static std::atomic<unsigned>serial{0};static bool active(){return false;}
}
template<class...T>static void tutorialTracePad(T&&...){}

#include <cstdio>
#include <cstdlib>
#include <cstring>
using u8=unsigned char;using u32=uint32_t;using u64=uint64_t;using BYTE=unsigned char;using SHORT=short;
static void check(bool b,const char *s){if(!b){std::fprintf(stderr,"FAIL %s\n",s);std::exit(1);}}
namespace fp {static std::atomic<int> rigKind{634};static std::atomic<u64> rigEpoch{7};static u8 hero[0x2000];static u8 *heroPtr(){return hero;}}
namespace shade {static bool gameplayNow(){return true;}}
static bool g_playFlat=false;static int g_cineJin=1;
static std::atomic<int> g_mythStandoff{0},g_jinMode{0},g_cineCur{0},g_flatRender{0},g_vrKatanaDrawn{1};
static std::atomic<u64> g_trainingSwordEpoch{7},lookTgtAt{0};
static std::atomic<int> g_activityMode{scripted_activity::None};
static bool ladderActive=false;static bool ladderBody(){return ladderActive;}
static bool activityBody(){return ladderBody()||scripted_activity::nativeBody(g_activityMode);}
static bool readable(void*,int){return true;}static float rdF(void*){return 100;}
namespace vrin {bool trainingCinematic();bool cinematicInput();}
// The actual heavy-acknowledgement filter is covered by training_heavy_pad_test.
// This fixture isolates cinematic ownership around the same production wrapper.
namespace cbt {namespace trainingNative {static u32 filterTap(u32 force,u64){return force;}}}
'''
fixture=r'''
constexpr u32 GV_BTN_PRIMARY=1,GV_BTN_SECONDARY=2,GV_BTN_MENU=4,GV_BTN_STICK=8,GV_BTN_GRIP=32,GV_BTN_FRAME_PAD=512;
constexpr u32 XB_A=0x1000,XB_B=0x2000,XB_X=0x4000,XB_Y=0x8000,XB_START=0x10,XB_LB=0x100,XB_RB=0x200,XB_L3=0x40,XB_R3=0x80;
// 30 Nov scene_stick_chord: the scene mapping's L3 + R3 (both sticks pressed); its log line needs a logf here
static int ghostChordMs=250,sceneStickChord=1;static std::atomic<u64> nSceneChord{0};template<class...T>static void logf(const char*,T&&...){}
struct Pad {u32 wButtons=0;BYTE bLeftTrigger=0,bRightTrigger=0;int sThumbLX=0,sThumbLY=0,sThumbRX=0,sThumbRY=0;};
struct Hand {u32 buttons=0;float trigger=0,squeeze=0;float stick[2]{};int poseValid=5;};
struct Shared {char inProfile[2][32]{};int ovSeq=0,ovActivity=0;long long padPollMs=0;} shared,*S=&shared;
static void gvWriteBegin(int*){}static void gvWriteEnd(int*){}
static bool everActive=true;static int nStale=0;static u32 act=1;static u64 lastSmpT=1000;
struct {bool on=false;} snap;
static bool catching=false,atHeadWas[2]{},headingReset=false,trigWas[2]{},turnArmed=false,trigFist[2]{};
static u64 trigFrom[2]{},lessonKunaiUntil=0;
static menu_gesture::Cinematic cinematicMenu;static menu_gesture::Hold mg;
static u32 prevBtn[2]{};static float stickMag=0;static int padOutLX=0,padOutLY=0;static u64 rsDriveUntil=0,lungeUntil=0,lastPoll=0;
static input_context::HorseCharge horseCharge;
static input_context::StandoffTrigger standoffTrigger;
static std::atomic<u64> forceUntil{0},forceFrom{0},guardButtonUntil{0},nForced{0};static std::atomic<u32> forceMask{0};
ACTUAL_FORCED
static std::atomic<bool> sceneFacingPending{false};
static int turns=0,cancellations=0,overlays=0;
static bool gameplayFacingReady(){return true;}static void alignViewToGame(){++turns;}
static void ovPublish(bool*,bool){++overlays;}static void cancelContextActions(){++cancellations;}
static u64 clockNow=1000;static u64 GetTickCount64(){return clockNow;}
struct {float dead=.1f;bool enabled=true;bool menuGest=false,menuGestSteam=true,steamRuntime=false;int menuGestMs=2000;} cfg;
struct {int xr=4;} g_cfg;
@PRESENCE@
static std::atomic<int> headYawOk{0},gameYawOk{0};
static std::atomic<float> headYawNow{0},gameYaw{0},headPitchNow{0},gamePitch{0};
static float bowPitchSign=1;
@WRAP@
@RADIAL@
@AXIS@
using XINPUT_GAMEPAD=Pad;
static bool chosenSpring=false,chosenHaiku=false,directGaze=false,gotHead=true;
static u32 throwRoom=0,hv=1;
static struct{float q[4]{0,0,0,1};}head;
static void localLook(float yaw,float pitch){
 const float half=.00872664626f,y=yaw*half,p=pitch*half;
 head.q[0]=cosf(y)*sinf(p);head.q[1]=sinf(y)*cosf(p);
 head.q[2]=-sinf(y)*sinf(p);head.q[3]=cosf(y)*cosf(p);
}
static bool springChoiceInput(){return chosenSpring;}
static bool haikuChoiceInput(){return chosenHaiku;}
static bool haikuGazeInput(){return chosenHaiku&&directGaze;}
static bool manualThird(){return padOnly;}
namespace ui{static int fpBlockReason(){return 2;}}
static bool padFlatCtx(bool f,int reason){return f||reason==2;}
@CHOICE_STATE@
@CHOICE_ROUTE@
@INACTIVE@
using vrin::trainingCinematic;
using vrin::cinematicInput;
static bool build(Pad &g,Hand (&hd)[2],bool ctxFlat){
 const u64 now=clockNow;
 @MENU_DECL@
 memset(&g,0,sizeof g);
 @ENABLED@
 @CHOICE_READ@
 @LIVE@
 const auto &physical=hd;
 @WAND_STATE@
 @CHILD@
 @MENU_CONTEXT@
 @STALE@
 @OWNERSHIP@
 @FACE@
 @INPUTS@
 return false;
}
static bool held(){int on=1;bool gameplay=true,scripted=false;struct {u64 epoch=7;} owner;
 @HELD@
 return held;
}
static u32 forced(bool flat){
 @FORCE@
 return fm;
}
static bool feedback(){const bool live=true,ctxFlat=false;Hand hd[2];
 const bool choiceActive=ChoicePad::current()!=ChoicePad::Other;
 @CHILD@
 @FEEDBACK@
 return contactAllowed[0]||contactAllowed[1];
}
static void neutral(){Hand h[2];Pad g;build(g,h,false);}
static void finalMovement(Pad &g,bool flat){
 @MOVEMENT_BLOCK@
}
int main(){
 // Truth table excludes adult, unknown rigs, flat play and standoffs, and
 // preserves mode 9 unless the existing camera still explicitly owns it.
 for(int rig:{0,634,655})for(bool flat:{false,true})for(bool enabled:{false,true})
 for(bool stand:{false,true})for(int mode:{0,6,9})for(bool applied:{false,true})
  check(training_cinematic::active(rig,flat,enabled,stand,mode,applied)==
   (rig==634&&!flat&&enabled&&!stand&&(mode==6||applied)),"bounded child ownership truth table");
 neutral();g_jinMode=6;sceneFacingPending=true;turns=0;
 check(vrin::trainingCinematic(),"raw child mode 6 owns equipment and native prompt input");
 check(!held()&&!context().training,"entry handshake cannot rehold sword or arm training hits");
 check(!feedback(),"no optional collision feedback during native child cinematic");
 forceFrom=900;forceUntil=1200;forceMask=XB_Y;
 check(forced(false)==0&&forceUntil==0&&forceMask==0,"retire queued physical combat at cinematic entry");
 Hand h[2];Pad g;h[1].buttons=GV_BTN_SECONDARY;h[0].squeeze=h[1].squeeze=1;
 check(build(g,h,false)&&g.wButtons==0,"held B and two-hand grip cannot activate native story input on entry");
 check(turns==0&&sceneFacingPending,"pending load facing cannot rotate child cinematic");
 h[0]={};h[1]={};g={};build(g,h,false);
 h[1].buttons=GV_BTN_SECONDARY;g={};check(build(g,h,false)&&g.wButtons==XB_B,"fresh native story B reaches game without gameplay shortcuts");
 h[1]={};g={};build(g,h,false);h[1].buttons=GV_BTN_PRIMARY;g={};
 check(build(g,h,false)&&g.wButtons==XB_A,"fresh native story A reaches game");
 h[1]={};g={};build(g,h,false);h[1].buttons=GV_BTN_SECONDARY;g={};build(g,h,false);
 g_jinMode=9;g_cineCur=1;g={};check(build(g,h,false),"published cinematic still owns exit debounce");
 g_cineCur=0;g={};check(!build(g,h,false)&&h[1].buttons==0,"held story button cannot become gameplay dodge on exit");
 check(held()&&context().training,"mode 9 alone returns child sword and hit ownership");
 check(turns==1&&!sceneFacingPending,"pending facing handled once only after actual cinematic exit");
 h[1]={};g={};build(g,h,false);h[1].buttons=GV_BTN_SECONDARY;g={};
 check(!build(g,h,false)&&h[1].buttons==GV_BTN_SECONDARY,"fresh gameplay dodge survives release quarantine");
 // Native story mode is not a menu: no flat yaw/position snapshot or old gaze
 // restoration is introduced. Adult cinematics also own prompt input, even
 // when their picture stays native stereo instead of becoming a flat panel.
 fp::rigKind=655;g_jinMode=6;g_cineCur=1;neutral();
 check(!vrin::trainingCinematic(),"adult native cutscene classification unchanged");
 h[1]={};g={};check(build(g,h,false),"adult cinematic returns before gameplay wheel and gestures");
 check(!feedback(),"adult cinematic cannot produce physical collision feedback");
 forceFrom=900;forceUntil=1200;forceMask=XB_X;
 check(forced(false)==0&&forceUntil==0&&forceMask==0,"adult cinematic retires pending combat press");
 h[0].buttons=GV_BTN_PRIMARY;g={};check(build(g,h,false)&&g.wButtons==XB_X,"fresh cinematic X is native prompt, never weapon wheel");
 for(int mode:{0,1,5,9,16}){
  g_jinMode=mode;g_cineCur=0;neutral();h[0]={};h[1]={};g={};
  check(!vrin::cinematicInput()&&!build(g,h,false),"ordinary and downed adult gameplay retain controls");
 }
 g_jinMode=6;g_cineCur=0;neutral();
 check(vrin::cinematicInput(),"raw native mode owns controls before visual handoff");
 g_jinMode=9;g_cineCur=1;
 check(vrin::cinematicInput(),"applied cinematic owns interactive native prompt exit");
 g_mythStandoff=1;neutral();check(!vrin::cinematicInput(),"standoff is not cinematic input");g_mythStandoff=0;
 fp::rigKind=634;g_playFlat=true;neutral();check(!vrin::trainingCinematic(),"flat observer untouched");g_playFlat=false;
 h[1].buttons=GV_BTN_SECONDARY;g={};check(!build(g,h,true),"real pause menu keeps existing flat mapping");
 h[1]={};g={};build(g,h,true);h[1].buttons=GV_BTN_SECONDARY;g={};
 check(!build(g,h,true)&&h[1].buttons==GV_BTN_SECONDARY,"fresh menu B not stolen by cinematic mapping");
 g_jinMode=g_cineCur=0;neutral();g_activityMode=scripted_activity::Bamboo;neutral();
 h[1].buttons=GV_BTN_PRIMARY;g={};check(build(g,h,false)&&g.wButtons==XB_A,"existing bamboo native prompt mapping preserved");
 // Actual native input branch used to return here with both ladder axes zero.
 // Keep this separate from ordinary world-relative locomotion and every other activity.
 g_activityMode=scripted_activity::None;g_jinMode=g_cineCur=0;fp::rigKind=655;neutral();
 ladderActive=true;h[0]={};h[1]={};neutral();
 for(float yaw:{-179.f,-90.f,0.f,90.f,179.f})for(float x:{-1.f,-.4f,0.f,.4f,1.f})
 for(float y:{-1.f,-.4f,0.f,.4f,1.f}){
  headYawNow=yaw;gameYaw=37;headYawOk=gameYawOk=1;
  h[0].stick[0]=x;h[0].stick[1]=y;g={};
  check(build(g,h,false),"ladder uses native input branch");
  float expected[2];radial(h[0].stick,cfg.dead,expected);
  finalMovement(g,false);
  check(g.sThumbLX==axis(expected[0])&&g.sThumbLY==axis(expected[1]),"ladder keeps native stick axes at every head yaw");
 }
 h[0].stick[0]=.03f;h[0].stick[1]=.04f;g={};build(g,h,false);
 check(g.sThumbLX==0&&g.sThumbLY==0,"ladder native deadzone parity");
 h[0].stick[0]=0;h[0].stick[1]=4;g={};build(g,h,false);
 check(g.sThumbLX==0&&g.sThumbLY==32767,"ladder full-scale clamp");
 h[0].stick[1]=-1;g={};build(g,h,false);check(g.sThumbLY==-32767,"ladder descent sign");
 act=0;g={};build(g,h,false);check(g.sThumbLY==0,"unfocused action leaves ladder neutral");act=1;
 lastSmpT=750;g={};build(g,h,false);check(g.sThumbLY==0,"250ms stale sample leaves ladder neutral");lastSmpT=1000;
 standoffTrigger.step(clockNow,true,true,true);
 cfg.enabled=false;g={};check(!build(g,h,false)&&g.sThumbLY==0,"disabled VR controls leave ladder neutral");cfg.enabled=true;
 check(!standoffTrigger.held&&!standoffTrigger.upUntil&&standoffTrigger.needRelease,"disabled VR clears an outstanding challenge until trigger release");
 standoffTrigger.step(clockNow,false,false,true);standoffTrigger.step(clockNow,true,true,true);
 S=nullptr;g={};check(build(g,h,false)&&g.sThumbLY==0,"absent input leaves connected ladder neutral");S=&shared;
 check(!standoffTrigger.held&&!standoffTrigger.upUntil&&standoffTrigger.needRelease,"absent shared input clears an outstanding challenge until trigger release");
 g={};check(!build(g,h,true)&&g.sThumbLY==0,"flat mapping never uses ladder branch");
 ladderActive=false;neutral();
 for(auto kind:{scripted_activity::Bamboo,scripted_activity::Haiku,scripted_activity::Clash}){
  g_activityMode=kind;neutral();g={};build(g,h,false);finalMovement(g,false);
  check(g.sThumbLX==0&&g.sThumbLY==0,"other native activities retain zero locomotion");
 }
 std::puts("PASS actual ladder input: 125 direction/head-yaw combinations; ascent/descent, neutral/deadzone/clamp, focus/stale/disable/no-input/flat controls");

 // Adult cinematic pause must remain available when SteamVR reserves MENU.
 fp::rigKind=655;g_jinMode=6;g_cineCur=0;g_mythStandoff=0;g_playFlat=false;
 cfg.enabled=true;cfg.menuGest=false;cfg.menuGestSteam=true;cfg.steamRuntime=true;cfg.menuGestMs=2000;S=&shared;act=1;
 auto scenePoll=[&](u64 t,bool upper,float trigger,bool flat=false){clockNow=t;lastSmpT=t;h[0]={};h[1]={};h[0].buttons=upper?GV_BTN_SECONDARY:0;h[0].trigger=trigger;g={};return build(g,h,flat);};
 scenePoll(10000,false,0); // entry/release quarantine
 for(u64 t=10050;t<12050;t+=50){scenePoll(t,true,.9f);check(!(g.wButtons&(XB_Y|XB_START))&&g.bLeftTrigger==0,"cinematic pause chord neither fires early nor leaks Y/LT");}
 scenePoll(12050,true,.9f);check((g.wButtons&XB_START)&&!(g.wButtons&XB_Y)&&!g.bLeftTrigger,"SteamVR cinematic pause emits START after configured duration");
 for(u64 t=12100;t<15000;t+=50)scenePoll(t,true,.9f);
 check(!(g.wButtons&XB_START),"held cinematic pause only fires once");
 for(u64 t=15000;t<16000;t+=50)scenePoll(t,true,0);
 for(u64 t=16000;t<18500;t+=50)scenePoll(t,true,.9f);
 check(!(g.wButtons&(XB_START|XB_Y))&&!g.bLeftTrigger,"partial release neither rearms pause nor leaks remaining Y");
 scenePoll(18500,false,0);scenePoll(18550,true,0);check(g.wButtons==XB_Y,"fully released chord restores fresh native Y prompt");
 scenePoll(18600,false,0);
 for(u64 t=18650;t<19650;t+=50)scenePoll(t,true,.9f);
 scenePoll(20000,true,.9f);check(!(g.wButtons&XB_START),"stale polling gap resets cinematic hold");
 for(u64 t=20050;t<21500;t+=50)scenePoll(t,true,.9f);
 act=0;clockNow=21500;lastSmpT=21500;build(g,h,false);act=1;
 scenePoll(21550,true,.9f);check(!(g.wButtons&XB_START),"focus loss resets scene pause");
 scenePoll(21600,false,0,true); // menu handoff resets state and release quarantine
 scenePoll(21650,false,0);scenePoll(21700,false,0);
 h[0]={};h[1]={};h[1].buttons=GV_BTN_MENU;clockNow=lastSmpT=21750;g={};build(g,h,false);check(g.wButtons==XB_START,"native physical menu button still works");
 scenePoll(21800,false,0);cfg.steamRuntime=false;
 scenePoll(21850,true,.9f);check((g.wButtons&XB_Y)&&g.bLeftTrigger>0,"disabled shortcut preserves native Y and LT prompts");
 cfg.menuGest=true;scenePoll(21900,false,0);cfg.menuGestMs=300;
 for(u64 t=21950;t<22250;t+=50){scenePoll(t,true,.9f);check(!(g.wButtons&XB_START),"explicit cinematic shortcut uses configured duration");}
 scenePoll(22250,true,.9f);check(g.wButtons&XB_START,"explicit enabled pause works outside SteamVR");
 g_jinMode=1;g_cineCur=0;scenePoll(22300,true,.9f);check(!cinematicInput(),"scene pause does not own gameplay controls");
 // 30 Nov: the scene that first gives the Ghost Stance is a scripted pair (Clash) whose prompt is L3 + R3
 g_jinMode=1;g_cineCur=0;g_playFlat=false;g_mythStandoff=0;fp::rigKind=655;cfg.menuGest=false;cfg.menuGestSteam=true;cfg.steamRuntime=false;g_activityMode=scripted_activity::Clash;neutral();h[0]={};h[1]={};clockNow=lastSmpT=30000;g={};build(g,h,false);
 h[0].buttons=GV_BTN_STICK;clockNow=lastSmpT=30100;g={};check(build(g,h,false)&&!(g.wButtons&(XB_L3|XB_R3)),"one stick click alone in a scripted scene sends nothing");
 h[1].buttons=GV_BTN_STICK;clockNow=lastSmpT=30200;g={};check(build(g,h,false)&&(g.wButtons&(XB_L3|XB_R3))==(XB_L3|XB_R3),"both sticks pressed in a scripted scene are L3 + R3");
 clockNow=lastSmpT=30300;g={};check(build(g,h,false)&&(g.wButtons&(XB_L3|XB_R3))==(XB_L3|XB_R3),"held for 150 ms");
 clockNow=lastSmpT=30400;g={};check(build(g,h,false)&&!(g.wButtons&(XB_L3|XB_R3)),"then released, the sticks still down: no second chord");
 sceneStickChord=0;h[0]={};h[1]={};clockNow=lastSmpT=31000;g={};build(g,h,false);h[0].buttons=h[1].buttons=GV_BTN_STICK;clockNow=lastSmpT=31100;g={};
 check(build(g,h,false)&&!(g.wButtons&(XB_L3|XB_R3)),"scene_stick_chord 0: as before, nothing");sceneStickChord=1;h[0]={};h[1]={};
 g_activityMode=scripted_activity::None;neutral();
 // A native cinematic can precede or follow a choice without a gameplay
 // poll between them. Camera-only flat flags must not hand sticks to menus.
 g_activityMode=scripted_activity::None;fp::rigKind=655;g_cineCur=1;g_jinMode=6;
 headYawOk=gameYawOk=1;localLook(35,-26);gameYaw=88;gamePitch=12;
 clockNow=lastSmpT=40000;h[0]={};h[1]={};neutral();
 auto input=[&](u32 left,u32 right,bool cameraFlat=true,float lt=0,float rt=0){
     clockNow+=10;lastSmpT=clockNow;
     h[0]={};h[1]={};h[0].buttons=left;h[1].buttons=right;
     h[0].trigger=lt;h[1].trigger=rt;
     h[0].stick[0]=1;h[0].stick[1]=-.5f;h[1].stick[0]=1;h[1].stick[1]=.75f;
     g={};return build(g,h,cameraFlat);
 };
 auto quiet=[&](const Pad& p){return !p.sThumbLX&&!p.sThumbLY&&!p.sThumbRX&&!p.sThumbRY;};
 auto strongerPad=[&](){
     Pad p=g;p.sThumbLX=30000;p.sThumbLY=-31000;p.sThumbRX=32000;p.sThumbRY=-29000;
     p.bLeftTrigger=41;p.bRightTrigger=172;p.wButtons|=XB_START;
     filterChoiceSticks(p,g);
     check(p.wButtons==(g.wButtons|XB_START)&&p.bLeftTrigger==41&&p.bRightTrigger==172,
           "activity stick filter preserves physical triggers and buttons");
     return p;
 };
 check(input(0,GV_BTN_PRIMARY,false)&&g.wButtons==XB_A,"ordinary native cinematic A before question");
 chosenHaiku=directGaze=true;g_activityMode=scripted_activity::Haiku;
 check(input(0,GV_BTN_PRIMARY)&&!g.wButtons&&quiet(g),"camera-only prompt quarantines carried cinematic A");
 check(input(0,GV_BTN_PRIMARY,false)&&!g.wButtons,"changing render camera cannot manufacture a fresh confirmation");
 input(0,0);check(input(0,GV_BTN_PRIMARY)&&g.wButtons==XB_A&&quiet(g)&&quiet(strongerPad()),"fresh A and no virtual or physical stick override");
 check(!feedback(),"no contact feedback during question");
 input(0,0);check(input(GV_BTN_PRIMARY,0)&&g.wButtons==XB_X,"native haiku also maps left controls");
 chosenHaiku=directGaze=false;chosenSpring=true;g_activityMode=scripted_activity::None;
 check(input(GV_BTN_PRIMARY,0,true,.5f,.8f)&&!g.wButtons&&quiet(g),"haiku to spring requires new X");
 check(g.bLeftTrigger==127&&g.bRightTrigger==204,"native triggers remain analog on choice handoff");
 input(0,0);
 for(bool cameraFlat:{true,false}){
     check(input(GV_BTN_PRIMARY,0,cameraFlat)&&g.wButtons==XB_X&&quiet(g)&&quiet(strongerPad()),"spring X survives camera ownership without stick drift");
     input(0,0,cameraFlat);
     check(input(GV_BTN_SECONDARY,0,cameraFlat)&&g.wButtons==XB_Y,"spring Y remains a native selection");
     input(0,0,cameraFlat);
 }
 auto frame=[](u32 key){return GV_BTN_FRAME_PAD|(key<<16)|(key==XB_A?GV_BTN_PRIMARY:GV_BTN_SECONDARY);};
 check(input(0,frame(XB_X))&&g.wButtons==XB_X,"Frame spring X does not also emit B");
 check(input(0,frame(XB_Y))&&g.wButtons==XB_Y,"Frame spring Y is independent of the B alias");
 act=0;input(0,frame(XB_Y));act=1;
 check(input(0,frame(XB_Y))&&!g.wButtons,"focus return does not replay a held Frame key");
 check(input(0,frame(XB_X|XB_Y))&&g.wButtons==XB_X,"held Frame Y does not suppress a fresh X");
 input(0,0);
 vrprompt::Map map{};auto &r=map.hand[1];r.family=vrprompt::Family::Frame;
 using C=vrprompt::Control;using K=vrprompt::Key;using B=native_prompt::Button;
 r.key[unsigned(C::PadX)]=K::X;r.key[unsigned(C::PadY)]=K::Y;
 auto route=currentPromptRoute(map);
 check(route.slots[unsigned(B::X)].control==C::PadX&&route.slots[unsigned(B::Y)].control==C::PadY,
       "native spring prompt art points at actual Frame face buttons");
 r.key[unsigned(C::PadY)]=K::None;route=currentPromptRoute(map);
 check(route.slots[unsigned(B::Y)].control==C::Secondary&&route.slots[unsigned(B::Y)].hand==0,
       "unbound Frame Y retains the left-hand shortcut");
 g_jinMode=1;g_cineCur=0;
 check(input(0,frame(XB_Y),false)&&g.wButtons==XB_Y&&!feedback(),"spring can own input without an accompanying cinematic or activity body");
 chosenSpring=false;
 check(!input(0,frame(XB_Y),false)&&!(h[1].buttons&GV_BTN_SECONDARY),"held choice cannot become a gameplay dodge");
 input(0,0,false);
 check(!input(0,GV_BTN_PRIMARY,true)&&!quiet(strongerPad()),"genuine flat menus keep normal pad and stick controls");
 chosenHaiku=true;g_activityMode=scripted_activity::Haiku;
 check(input(0,0)&&quiet(g),"fallback is neutral despite entry head tilt and both deflected sticks");
 gamePitch=20;gameYaw=100;headPitchNow=20;headYawNow=100;
 check(input(0,0)&&quiet(g),"entrance camera movement alone cannot steer");
 localLook(37,-24);
 check(input(0,0)&&g.sThumbRX<-5400&&g.sThumbRY>5400&&!g.sThumbLX&&!g.sThumbLY,
       "small intentional fallback motions exceed the native 20/127 dead zone with correct signs");
 auto merged=strongerPad();
 check(merged.sThumbRX==g.sThumbRX&&merged.sThumbRY==g.sThumbRY&&!merged.sThumbLX&&!merged.sThumbLY,
       "fallback ignores even a stronger physical right stick");
 gameYaw=102;gamePitch=22;headYawNow=102;headPitchNow=22;
 check(input(0,0)&&quiet(g),"native catch-up returns to neutral");
 localLook(179,-5);++throwRoom;
 check(input(0,0)&&quiet(g),"recenter starts with a neutral new reference");
 localLook(-179,-5);check(input(0,0)&&g.sThumbRX==-axis(.22f),"short signed yaw across the seam");
 gotHead=false;check(input(0,0)&&quiet(g),"invalid tracking cannot drive a stick");gotHead=true;
 check(input(0,0)&&quiet(g),"first recovered pose is neutral");
 head.q[1]=NAN;check(input(0,0)&&quiet(g)&&quiet(strongerPad()),"invalid quaternion rejects both stick sources");
 localLook(-179,90);check(input(0,0)&&quiet(g),"near-vertical tracking has no stable yaw");
 localLook(0,0);check(input(0,0)&&quiet(g),"recovered orientation centers without an impulse");
 localLook(-10,-5);check(input(0,0)&&g.sThumbRX>5400&&g.sThumbRY< -5400,"right and down are the opposite signs");
 directGaze=true;localLook(20,60);
 check(input(0,frame(XB_A))&&g.wButtons==XB_A&&quiet(g)&&quiet(strongerPad()),"direct picker ignores all sticks but preserves Frame confirm");
 chosenHaiku=directGaze=false;g_activityMode=scripted_activity::None;neutral();
 std::puts("PASS haiku and spring input, camera-only context, handoffs, Frame aliases, fallback and merged pad");
 std::puts("PASS actual child/adult cinematic input/equipment/forced press/face/feedback branches; gameplay and menu controls");
}
'''
for key,val in [('MENU_DECL',menu_decl),('MENU_CONTEXT',menu_context),('CHILD',child_decl),('OWNERSHIP',ownership),('FACE',face),('INPUTS',inputs),('WAND_STATE',wand_state),('HELD',held),('FORCE',force),('FEEDBACK',feedback),('RADIAL',radial),('AXIS',axis),('ENABLED',enabled),('LIVE',live),('STALE',stale),('MOVEMENT_BLOCK',movement_block),('PRESENCE',presence)]:
    fixture=fixture.replace('@'+key+'@',val)
out=root/'build/tests/training-cinematic-input';out.mkdir(parents=True,exist_ok=True)
cpp=out/'test.cpp';exe=out/'test.exe'
fixture=fixture.replace('ACTUAL_FORCED',function(v,'static u32 forcedButtons(u64 now,u64 guardEnd)'))
fixture=fixture.replace('@INACTIVE@',function(v,'static void inactiveController('))
fixture=fixture.replace('@WRAP@',function(v,'static float wrap180(float a) {'))
fixture=fixture.replace('@CHOICE_STATE@',choice_state).replace('@CHOICE_ROUTE@',choice_route).replace('@CHOICE_READ@',choice_read)
cpp.write_text(pre+'\n'+wrapper+'\n'+input_wrapper+'\n'+context+'\n'+fixture)
compiler=a.compiler/'clang++.exe' if a.compiler.is_dir() else a.compiler
subprocess.run([str(compiler),'-std=c++17','-O2','-static','-I',str(root/'mod/src'),str(cpp),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)
