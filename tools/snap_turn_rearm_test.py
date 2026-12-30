"""Exercise production snap-turn rearming across cinematic/menu ownership.

Extracts the real radial deadzone, stale-input return, ownership expressions,
early-return cancellation statements and complete turning branch. Unrelated
native prompt mappings and rendering are excluded; no game is launched.
"""
from pathlib import Path
import argparse, subprocess
root=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler',type=Path,required=True)
p.add_argument('--source',type=Path,default=root/'mod/src/vrinput.h')
a=p.parse_args();v=a.source.read_text(encoding='utf-8')
def function(needle):
 begin=v.index(needle);i=v.index('{',begin);depth=1;j=i+1
 while depth:
  depth+=(v[j]=='{')-(v[j]=='}');j+=1
 return v[begin:j]
start=v.index('    const bool gameCam = g_gameCamView.load');end=v.index('    // 0.18.30 (owner:',start)
turn=v[start:end]
start=v.index('    if(nativeInput) {');end=v.index('    // 0.22.80 while a ghost weapon',start)
native=v[start:end];assert 'turnArmed' not in native
native_state=next(l.strip() for l in native.splitlines() if 'snap.on=false;catching=false;' in l)
start=v.index('    if (ctxFlat) {   // menus');end=v.index('    {   // 0.22.244 menu_gesture',start)
flat=v[start:end];assert 'turnArmed' not in flat
flat_state=next(l.strip() for l in flat.splitlines() if 'snap.on = false; catching = false;' in l)
start=v.index('    const bool nativeActivity=');end=v.index('    // Context ownership',start)
ownership=v[start:end]
stale=function('if (!live) {')
inactive=function('static void inactiveController()') if 'inactiveController();' in stale else ''
assert v.index(stale)<start,'Stale samples must return before context rearming'
radial=function('static void radial(');axis=function('static SHORT axis(')
rs=next(l.strip() for l in v.splitlines() if 'float ls[2], rs[2]; radial(hd[0].stick' in l)
pre=r'''
struct MenuState{};static MenuState padMenu;
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "ranged_slot.h"
using u64=unsigned long long;using SHORT=short;
struct {bool on=false;}snap;
static std::atomic<u64> lookTgtAt{0};
static bool turnArmed=true,catching=false,stickBusy=false;
static int nGameCamPolls=0,nSnaps=0,turnSeq=0,nBowArrowType=0,bowArrowDir=0,dartItem=0,arrowItem=0;
static u64 turnAt=0,bowArrowUntil=0,blowEventAt=0,stickMag=0,rsDriveUntil=0,lungeUntil=0;static int padOutLX=0,padOutLY=0;
static std::atomic<int>g_gameCamView{0},bowHeld{0},blowgunOn{0};static bool blowOnCfg=false;
static constexpr int XB_B=2,XB_X=4,XB_Y=8,XB_A=1;
struct {bool turnSmooth=false;float smoothGain=1,snapDeg=30,dead=.2f;}cfg;
struct {void forget(){}}dartL,arrowL;
static bool actionStickBusy(u64){return false;}
static bool rangedLoadPending=false;
static ranged_slot::Restore rangedRestore;
static std::atomic<int> thrHeld[2]{},gwTestKind{};
static u64 gwL2Until=0;
static bool aimedReleaseBusy(u64){return false;}

static int bowStickButton(float x,float y){return fabsf(x)>=fabsf(y)?(x>0?XB_B:XB_X):(y>0?XB_Y:XB_A);}
static void logf(const char*,...){}static void moveCapture(int){}
static float turned=0;static void userTurn(float a){turned+=a;}
static void cancelContextActions(){}static bool atHeadWas[2]{};static void ovPublish(const bool*,bool){}
static bool trigFist[2]{};static u64 trigFrom[2]{},lessonKunaiUntil=0;
static MenuState horseCharge,mg;
static struct{void interrupt(bool){}}standoffTrigger;
static struct{void interrupt(){}}cameraHold;
static struct{void reset(){}}cinematicMenu;
struct Pad {short sThumbRX=0,sThumbRY=0;};
static void check(bool x,const char*m){if(!x){puts(m);exit(1);}}

struct Hand {float stick[2]{};};
struct Shared {int ovSeq=0,ovActivity=0;long long padPollMs=0;}shared;static Shared *S=&shared;
static bool headingReset=false,everActive=true,trigWas[2]{};static int nStale=0;
static void gvWriteBegin(int*){}static void gvWriteEnd(int*){}
static bool padPresent(){return true;}static bool activityBody(){return false;}
static struct{void interrupt(){}}choicePad;
static constexpr bool choiceActive=false;
'''
main=r'''
int main(){
turnArmed=true;turned=0;g_gameCamView=1;poll(0);g_gameCamView=0;poll(1);
check(turned==-30,"FAIL neutral game-camera ownership loses first post-cutscene snap");
turnArmed=false;turned=0;poll(0,true);poll(1);check(turned==-30,"FAIL native-cinematic neutral cannot rearm first snap");
turnArmed=false;turned=0;poll(0,false,true);poll(1);check(turned==-30,"FAIL flat cutscene neutral cannot rearm first snap");
turnArmed=true;turned=0;g_gameCamView=1;poll(1);g_gameCamView=0;poll(1);check(!turned,"held game-camera stick leaked into snap");poll(0);poll(1);check(turned==-30,"fresh deflection after neutral must work");
turnArmed=true;turned=0;poll(1,true);poll(1);check(!turned,"held cinematic stick leaked into snap");
turnArmed=true;turned=0;poll(1,false,true);poll(1);check(!turned,"held menu stick leaked into snap");
turnArmed=false;turned=0;poll(0,true);stickBusy=true;poll(1);check(!turned,"wheel ownership must still suppress snap");stickBusy=false;
turnArmed=true;turned=0;bowHeld=1;poll(1);check(!turned&&nBowArrowType==1,"bow must select ammo not turn");bowHeld=0;poll(1);check(!turned,"held bow-selection stick must not carry into turn");
turnArmed=false;turned=0;cfg.turnSmooth=true;poll(1);check(turned<0,"smooth turn behavior unchanged");

turnArmed=false;turned=0;cfg.turnSmooth=false;poll(0,true,false,false);poll(1);check(!turned,"stale neutral cinematic sample cannot rearm");
turnArmed=false;turned=0;poll(0,false,true,false);poll(1);check(!turned,"stale neutral flat sample cannot rearm");
turnArmed=false;turned=0;g_gameCamView=1;poll(0,false,false,false);g_gameCamView=0;poll(1);check(!turned,"stale neutral game camera cannot rearm");
turnArmed=false;turned=0;poll(.45f,true);poll(.81f);check(turned==-30,"cinematic rearm must use actual radial deadzone");
turnArmed=false;turned=0;poll(.45f,false,true);poll(.81f);check(turned==-30,"flat rearm must use actual radial deadzone");
turnArmed=false;turned=0;g_gameCamView=1;poll(.45f);g_gameCamView=0;poll(.81f);check(turned==-30,"game camera rearm must use actual radial deadzone");
const auto before=nBowArrowType;cfg.turnSmooth=false;bowHeld=1;turned=0;
poll(0);thrHeld[1]=1;poll(1);thrHeld[1]=0;poll(0);
rangedLoadPending=true;poll(1);rangedLoadPending=false;poll(0);
rangedRestore.active=true;rangedRestore.last=ranged_slot::Seen::ThrowHand;poll(1);
check(nBowArrowType==before&&!turned,"ammo and turn must not leak during item swaps");
rangedRestore.last=ranged_slot::Seen::OtherHand;poll(0);poll(1);
check(nBowArrowType==before+1&&!turned,"ammo returns after confirmed equip");
puts("PASS source-extracted snap rearm: neutral first deflection, held carry, native/flat/game-camera ownership, bow/wheel/smooth controls");
}
'''

wrapper="static bool poll(float x,bool requestedNative=false,bool ctxFlat=false,bool live=true){Pad g;Hand hd[2]{};hd[1].stick[0]=x;u64 now=1000;float dt=.02f;const bool childCinematic=requestedNative;\n"
code=pre+function('static bool pouchOwnsSelection(')+'\n'+radial+'\n'+axis+'\n'+inactive+'\n'+wrapper+stale+'\n'+ownership+'\n'+rs+'\n'
code+='if(nativeInput){'+native_state+'return true;}\nif(ctxFlat){'+flat_state+'return true;}\n'+turn+'return true;}\n'+main
out=root/'build/snap_turn_rearm_check';out.mkdir(parents=True,exist_ok=True)
cpp=out/'actual.cpp';exe=out/'actual.exe';cpp.write_text(code,encoding='utf-8')
compiler=a.compiler/'clang++.exe' if a.compiler.is_dir() else a.compiler
subprocess.run([str(compiler),'-std=c++17','-O2','-static','-I',str(a.source.parent),str(cpp),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)
