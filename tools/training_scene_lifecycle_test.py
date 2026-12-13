"""Exercise production child request/contact retirement across scene boundaries."""
from pathlib import Path
import argparse,ast,subprocess
root=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler',type=Path,required=True)
p.add_argument('--source',type=Path,default=root/'mod/src/gotvr.cpp')
a=p.parse_args()
out=root/'build/training-scene-lifecycle-check';out.mkdir(parents=True,exist_ok=True)
s=a.source.read_text()

def fn(needle):
    b=s.index(needle);start=s.index('{',b);depth=1;i=start+1
    while depth:
        depth+=(s[i]=='{')-(s[i]=='}');i+=1
    return s[b:i]

tree=ast.parse((root/'tools/training_contact_input_test.py').read_text())
pre=next(ast.literal_eval(n.value) for n in tree.body if isinstance(n,ast.Assign) and any(isinstance(t,ast.Name) and t.id=='pre' for t in n.targets))
pre=pre.replace('static void AcquireSRWLockShared(int*){}static void ReleaseSRWLockShared(int*){}\nstatic void AcquireSRWLockExclusive(int*){}static void ReleaseSRWLockExclusive(int*){}',r'''
static unsigned lockDepth=0,cancels=0;
static void AcquireSRWLockShared(int*){if(lockDepth++)std::abort();}
static void ReleaseSRWLockShared(int*){if(lockDepth!=1)std::abort();--lockDepth;}
static void AcquireSRWLockExclusive(int*){if(lockDepth++)std::abort();}
static void ReleaseSRWLockExclusive(int*){if(lockDepth!=1)std::abort();--lockDepth;}
''')
assert 'lockDepth=0' in pre
pre=pre.replace('static training_thrust::Request request;', 'static training_thrust::Request request;static training_thrust::Tap heavyTap;')
pre+=r'''
#include "training_presentation.h"
static training_presentation::Stroke practiceView,nativeView;
static training_charge_move::Lease observedPreparation;
static struct {uintptr_t partner=0;} nativeThrustRoute;
'''
beg=s.index('static void noteInput(int kind,u64 now){');end=s.index('static bool nativeSwordRecord(',beg) if 'static bool nativeSwordRecord(' in s[beg:] else s.index('struct HitScope {',beg)
contact=s[beg:end]
cancel_fn=fn('static void cancel() {') if 'static void cancel() {' in s[s.index('namespace trainingNative {'):s.index('struct HitScope {')] else 'static void cancel(){}'
stub=r'''
#include "combat_contact_identity.h"
#include "training_stroke.h"
namespace sword {enum {S_SHEATHED,S_DRAWN};}
struct Sys {int state=sword::S_DRAWN;bool onHilt=true;void pauseGeometry(){}void resetForScene(){state=sword::S_SHEATHED;onHilt=false;}}sys;
static bool lastTipOk=true,intentValid=true,drawLockOk=true,gameDrawn=true,twoHand=true,lockOn[2]{};
struct Empty {void reset(){}}chargeHaptics,thrustIntent;
static Empty adultSteering;
static struct {void clear(){}} visualWeight;
static u64 g_presentedDrawRig=0;
namespace cbt {namespace wounded_contact {static void clear(){}} static void witnessRecovery(int){} }
namespace flg {static struct {void cancel(){}} sys;}
namespace carry {static void pause(){} static void reset(){}}
namespace cbt {struct {bool have=true;}weightLag;struct {}intent;static Empty core;static int qn=0;
 static struct { bool staged=false; void cancel(){staged=false;} } bladeQuery;
 static combat_contact::BladePass physicalPass;static combat_contact::ContactMotion bladeContact;static u64 physicalStroke=0;
 static u64 trainingGuardGeneration=0,clashAt=0,g_bAt=0;static u8*clashAtt=nullptr;
 static u64 trainingAxisEpoch=0,xtAt=0;static int xtW=0,xtN=0;static bool xtOriginKnown=false;
 namespace trainingNative {static training_stroke::Pass physicalIntent;static void cancel(){++cancels;::cancel();}}}
namespace fp {static int maskStance=0;static std::atomic<int> rigKind{634};}
namespace vrin {static std::atomic<u64> guardButtonUntil{0};static bool cinematic=false;bool trainingCinematic(){return cinematic;}}
static int resetReq=0,g_vrKatanaDrawn=1,g_onSheathNow=0;static bool g_stowSkippedSinceDraw=false;
static u64 g_physicalDrawRequestAt=0,g_physicalSheathRequestAt=0,sceneSerial=0;
static std::atomic<int>g_stowWhy{2};
static bool nativeHit=true,ownsHit=true,acceptedHit=true,feedbackGiven=true;
static uintptr_t nativeTarget=20; // Nested HitScope identity must never be reset here.
static unsigned adultTemplate=41,adultInput=42,adultPose=43;
'''
stub+='\nnamespace cbt {\n'+fn('static void xtDiscard() {')+'\n}\n'
tests=r'''
static void check(bool b,const char *s){if(!b){std::fprintf(stderr,"FAIL %s\n",s);std::exit(1);}}
static void reset(){
 vrin::cinematic=false;sceneBoundary(false);owner={10,7,true};request={};heavyTap={};contactGate={};inputOwner={};
 inputAt=inputSerial=inputDeniedSerial=0;inputKind=-1;clockNow=1000;vrin::presses=0;
 vrin::nForced=vrin::forceUntil=vrin::forceFrom=0;vrin::forceMask=0;
 sys.state=sword::S_DRAWN;sys.onHilt=true;cancels=0;
}
static void gap(bool stow){
 clockNow=1100;owner.training=false;vrin::cinematic=true;sceneBoundary(stow);
 vrin::forceFrom=vrin::forceUntil=0;vrin::forceMask=0;
 clockNow=1500;vrin::cinematic=false;sceneBoundary(false);owner.training=true;
}
int main(){
 for(bool stow:{false,true}){
  reset();check(start(1000),"pending native thrust");noteInput(2,1000);gap(stow);
  check(!request.current(owner,clockNow),"scene exit cannot revive old thrust request");
  check(start(clockNow),"fresh thrust not delayed by pre-scene life window");
  reset();vrin::forcePressFresh(vrin::XB_X,90,40);noteInput(0,1000);gap(stow);
  check(contact((u8*)20,0,1500),"new physical stroke requests native input");
  check(vrin::presses==2&&inputSerial==2,"pre-scene input cannot authorize fresh stroke without new press");
  reset();check(contact((u8*)20,0,1000),"old physical contact armed");gap(stow);
  check(!contactGate.take(owner,1500,10,20,vrin::nForced,0x74bf02936aeeeb48ULL),"old native contact cannot deliver after scene");
 }
 reset();check(start(1000),"ordinary pending request");noteInput(2,1000);
 heavyTap.begin(owner,vrin::nForced,1000,2000);inputDeniedSerial=99;
 nativeView.takeMode(owner,1000,1);practiceView.takeMode(owner,1000,1);
 auto before=request;sceneBoundary(false);
 check(request.at==before.at&&request.current(owner,1100)&&inputAt==1000&&cancels==0,"ordinary gameplay keeps native request intact");
 const auto serial=vrin::nForced.load();vrin::cinematic=true;sceneBoundary(false);
 check(cancels==1&&request.at==0&&heavyTap.serial==0&&contactGate.serial==0&&inputOwner.hero==0&&
  inputAt==0&&inputSerial==0&&inputDeniedSerial==0&&inputKind==-1,"native scene rising edge clears every private ownership field");
 check(!nativeView.serial&&!practiceView.serial,"scene exit cannot revive prior training camera ownership");
 check(vrin::nForced==serial&&nativeHit&&ownsHit&&acceptedHit&&feedbackGiven&&nativeTarget==20,"cancel preserves serial and nested HitScope");
 sceneBoundary(false);check(cancels==1,"blocked duplicate tick does not repeatedly cancel");
 vrin::cinematic=false;sceneBoundary(false);vrin::cinematic=true;sceneBoundary(false);
 check(cancels==2,"new native scene entry cancels again");
 // Stow is independent: death/load is not required to have native cinematic mode.
 reset();start(1000);noteInput(2,1000);
 cbt::bladeQuery.staged=true;cbt::physicalPass.id=73;cbt::physicalStroke=73;cbt::bladeContact.touch(73,1000);vrin::guardButtonUntil=1300;
 cbt::trainingAxisEpoch=7;cbt::xtN=4;cbt::xtW=4;cbt::xtAt=1000;cbt::xtOriginKnown=true;
 sceneBoundary(true);
 check(cancels==1&&request.at==0,"load/death stow entry clears private training owner");
 check(!cbt::bladeQuery.staged,"pending adult contact is discarded on scene stow");
 check(!cbt::physicalPass.id&&!cbt::physicalStroke&&!cbt::bladeContact.stroke&&!vrin::guardButtonUntil,
       "scene stow retires the prior blade pass, its contact and queued guard button");
 check(!cbt::trainingAxisEpoch&&!cbt::xtN&&!cbt::xtW&&!cbt::xtAt&&!cbt::xtOriginKnown,
       "child scene stow discards fitted blade calibration and the previous motion samples together");
 sceneBoundary(true);check(cancels==1,"repeat stow does not repeatedly cancel");
 check(adultTemplate==41&&adultInput==42&&adultPose==43,"no adult state touched");
 // An actor/rig handoff already refuses stale state, independently of scene clear.
 reset();start(1000);noteInput(2,1000);owner.hero=11;
 check(!request.current(owner,1100),"new actor cannot own old request");
 owner.hero=10;owner.epoch=8;check(!request.current(owner,1100),"new rig epoch cannot own old request");
 fp::rigKind=655;cbt::xtW=4;cbt::xtN=8;cbt::xtAt=1000;cbt::xtOriginKnown=true;
 pauseContext();
 check(cbt::xtW==4&&cbt::xtN==8&&cbt::xtAt==1000&&cbt::xtOriginKnown,
       "ordinary adult context pause retains the existing raw controller history");
 cbt::trainingAxisEpoch=8;pauseContext();
 check(!cbt::trainingAxisEpoch&&!cbt::xtN&&!cbt::xtOriginKnown,
       "a rig handoff cannot reuse samples measured on the previous child blade");
 check(lockDepth==0,"all cancellation and contact locks balanced");
 std::puts("PASS actual scene-entry cancellation: same-owner short scene, no-stow cinema, fresh input, old contact refusal, duplicate edge and ownership guards");
}
'''
cpp=out/'training-scene-lifecycle.cpp';exe=out/'training-scene-lifecycle.exe'
cpp.write_text('#include <initializer_list>\n'+pre+contact+cancel_fn+stub+fn('static void pauseContext() {')+'\n'+fn('static void sceneBoundary(bool stow) {')+tests)
compiler=a.compiler/'clang++.exe' if a.compiler.is_dir() else a.compiler
subprocess.run([str(compiler),'-std=c++17','-O2','-static','-I',str(root/'mod/src'),str(cpp),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)
