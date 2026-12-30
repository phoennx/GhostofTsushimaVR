"""Exercise production combat stance and child request/contact ownership across scene boundaries."""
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
#include "strike_motion.h"
#include "combat_style.h"
namespace sword {enum {S_SHEATHED,S_DRAWN};}
struct Sys {int state=sword::S_DRAWN;bool onHilt=true;void pauseGeometry(){}void resetForScene(){state=sword::S_SHEATHED;onHilt=false;}}sys;
static bool lastTipOk=true,intentValid=true,drawLockOk=true,gameDrawn=true,twoHand=true,lockOn[2]{};
struct Empty {void reset(){}}chargeHaptics,thrustIntent;
static Empty adultSteering;
static struct {void clear(){}} visualWeight;
static u64 g_presentedDrawRig=0;
namespace cbt {namespace fragments {static int clears=0;static void clear(){++clears;}} namespace wounded_contact {static void clear(){}} static void witnessRecovery(int){} }
namespace flg {static struct {void cancel(){}} sys;}
namespace carry {static void pause(){} static void reset(){}}
namespace cbt {struct {bool have=true;}weightLag;struct {}intent;static Empty core;static int qn=0;
 static struct { bool staged=false; void cancel(){staged=false;} } bladeQuery;
 static strike_motion::ContactSamples contactSamples;
 static std::atomic<u64> defenseSampleStroke{0};
 namespace protected_plate {static bool pending=false;static void clear(){pending=false;}}
 static combat_contact::BladePass physicalPass;static combat_contact::ContactMotion bladeContact;static u64 physicalStroke=0;
 static u64 trainingGuardGeneration=0,clashAt=0,g_bAt=0;static u8*clashAtt=nullptr;
 static u64 trainingAxisEpoch=0,xtAt=0;static int xtW=0,xtN=0;static bool xtOriginKnown=false;
 namespace trainingNative {static training_stroke::Pass physicalIntent;static void cancel(){++cancels;::cancel();}}}
namespace fp {static std::atomic<unsigned long long> stanceFight{0};static int maskStance=0;static std::atomic<int> rigKind{634};}
namespace vrin {static std::atomic<u64> guardButtonUntil{0};static bool cinematic=false;bool trainingCinematic(){return cinematic;}}
static std::atomic<int> g_vrKatanaDrawn{1};
static int resetReq=0,g_onSheathNow=0;static bool g_stowSkippedSinceDraw=false;
static u64 g_physicalDrawRequestAt=0,g_physicalSheathRequestAt=0,sceneSerial=0;
static std::atomic<int>g_stowWhy{2};
static bool nativeHit=true,ownsHit=true,acceptedHit=true,feedbackGiven=true;
static uintptr_t nativeTarget=20; // Nested HitScope identity must never be reset here.
static unsigned adultTemplate=41,adultInput=42,adultPose=43;
'''
stub+='\nnamespace cbt {\n'+fn('static void xtDiscard() {')+'\n}\n'
# Exercise both ends of the actual game-thread / pose-thread handoff. The
# fixture supplies observed inputs, including native and VR sword states.
pub=s.index('const bool freePlay = fp::activeNow')
gate=s.index('const bool fighting = shOkT')
stub+=r'''
#include "body_policy.h"
static bool g_playFlat=false,duel=false;
static std::atomic<bool> g_mythStandoff{},g_ghOn{},g_mythNoHits{},g_gameCamView{},g_cineCur{},g_flatRender{};
static std::atomic<u64> g_mythAnimUntil{};
namespace duel_pouch { static bool active(const void*){ return duel; } }
namespace shade { static bool gameplayNow(){ return true; } }
static float combatGrabM=15.f;
static struct {float unitsPerM=100.f;} g_cfg;
namespace mth {
 static bool heroPos(float *p){p[0]=p[1]=p[2]=0;return true;}
}
namespace cbt {
 static u64 lastBlowAt=0,ctAt=0;
 // Keep an unaware guard first to test scanning past an unmarked actor.
 static constexpr int NR=2;
 static int reg[NR]{0,1};
 static bool regHostile[NR]{},living=true,windup=false;
 static float separation=300.f,height=0;
 static bool alive(int i){return !i||living;}
 static bool rdF3(int i,float *p){p[0]=i?separation:100.f;p[1]=0;p[2]=height;return true;}
 namespace gtr {
  static int *otherTurnThreat(void*,const float*){return windup?&reg[1]:nullptr;}
 }
}
namespace vrin {
 static bool manualThird(){return false;}
 static std::atomic<int> bowHeld{},thrHeld[2]{};static int thrAllowed=0;
}
namespace fp {
 static bool activeNow=true;
 static std::atomic<u64> rigEpoch{7},katGameUntil{};
 static std::atomic<int> gameDrawn{0},ridingNow{0},armsWant{1};
 static std::atomic<float> gateW{0};
 static bool animationOwnsPose(u64){return false;}
''' + fn('static bool recentFight(') + fn('static void publishFight(') + r'''
 static bool facing(u64 stamp,int mode=1,int cnt=655) {
    const bool shOkT=true,riding=ridingNow.load();
    struct {u64 epoch;} stanceNow{rigEpoch.load()};
    struct {int xr=4;} g_cfg;
    struct {bool bodyFollow=true,stanceSquare=true,arms=true,drawnChest=false,drawnWalk=false;} g_fp;
    ''' + s[gate:s.index(';',gate)+1] + r'''
    return fighting;
 }
''' + fn('struct StopHold {') + ';\n' + fn('static float stopHoldStep(') + r'''
}
''' + fn('struct StanceEncounter {') + r''';
static StanceEncounter stanceEncounter;
static void tickStance(u64 now,bool native,bool nearEnemy) {
    clockNow=now;fp::gameDrawn=native;
    const void *g_base=nullptr;
    auto fightNear=[nearEnemy](){return nearEnemy;};
    ''' + s[pub:s.index('vrin::thrKatanaFree =',pub)] + r'''
}
'''
tests=r'''
static void check(bool b,const char *s){if(!b){std::fprintf(stderr,"FAIL %s\n",s);std::exit(1);}}
static void stanceChecks(){
 fp::rigKind=655;g_vrKatanaDrawn=0;
 // .227 BODY PLACE/s samples. All had a hostile nearby. Before the
 // assassination neither sword was drawn, later the game remained drawn.
 struct Sample {u64 tick;int mode;bool native;float offsetDeg,speed;};
 const Sample observed[]={{376452531,2,false,-6,.9f},{376453531,1,false,2,4.3f},
     {376454640,4,false,-22,2.7f},{376456796,4,false,-2,0},{376457796,4,false,-6,0},
     {376458796,4,false,13,0},{376578265,1,true,50,4.3f},{376580718,1,true,50,.7f},
     {376589750,1,true,37,4.1f},{376590859,1,true,50,4.2f}};
 for(auto row:observed){
    tickStance(row.tick,row.native,true);
    const bool square=fp::facing(row.tick,row.mode);
    check(square==row.native,"recorded sheathed stance and stealth");
    if(!row.native)continue;
    // Treat the observed residual as the initial shoulder offset. Exercise
    // the actual visual correction over one second with a steady stance.
    for(int hz:{30,36,45,60,72,80,90,120,144,165,240}){
        fp::StopHold hold{};
        const float yaw=row.offsetDeg*.0174532925f;
        for(int i=0;i<hz;i++)
            fp::stopHoldStep(hold,0,yaw,true,row.speed,false,1.f/hz,90,true,square);
        check(std::fabs(hold.out+yaw)<.001f,"combat shoulders settle on body heading at every rate");
    }
 }
 const u64 t=0xfffffff4ULL;
 tickStance(t,true,true);tickStance(t+250,false,false);
 check(fp::facing(t+250),"one missed 250 ms scan across clock rollover keeps stance");
 check(!fp::facing(t+250,17)&&!fp::facing(t+250,16,634),"reaction and child pose keep ownership");
 vrin::thrHeld[0]=1;check(!fp::facing(t+250),"held item keeps its pose");vrin::thrHeld[0]=0;
 fp::ridingNow=1;check(!fp::facing(t+250),"mounted pose is preserved");fp::ridingNow=0;
 g_cineCur=true;check(!fp::facing(t+250),"cinematic pose is preserved");g_cineCur=false;
 fp::rigEpoch=8;check(!fp::facing(t+250),"another avatar cannot inherit combat stance");fp::rigEpoch=7;
 check(!fp::facing(t+500),"no recent fight after leaving the area");
 g_vrKatanaDrawn=1;check(fp::facing(t+500),"ordinary VR draw still activates stance");g_vrKatanaDrawn=0;
 duel=true;tickStance(t+501,false,false);
 check(fp::facing(t+501)&&!vrin::thrAllowed,"native duel owns stance and locks the pouch");
 duel=false;g_mythStandoff=true;tickStance(t+502,false,false);
 check(!fp::stanceFight.load()&&!vrin::thrAllowed,"standoff retires pose and keeps pouch locked");
 g_mythStandoff=false;tickStance(t+503,false,true);
 cbt::ctAt=t+510;tickStance(t+800,false,true);
 check(fp::facing(t+800)&&vrin::thrAllowed,"recent defense with both swords sheathed");
 vrin::bowHeld=1;check(!fp::facing(t+800),"bow keeps its pose");vrin::bowHeld=0;
 g_mythAnimUntil=t+3300;check(!fp::facing(t+800),"Heavenly Strike keeps its animation");g_mythAnimUntil=0;
 tickStance(t+3300,false,true);check(!fp::facing(t+3300),"old defense cannot start a new encounter");
 cbt::ctAt=0;cbt::lastBlowAt=t+3400;tickStance(t+3500,false,true);
 check(fp::facing(t+3500),"recent incoming hit with both swords sheathed");
 // The .227 defense receipts included a 6.34 s gap against the same opponent.
 // The nearby combatant must keep stance alive well past the original receipt.
 cbt::regHostile[1]=true;
 for(u64 elapsed=100;elapsed<=6400;elapsed+=100){
   tickStance(t+3500+elapsed,false,elapsed<4000||elapsed>=4300);
   check(fp::facing(t+3500+elapsed),"active sheathed combat across a missed enemy scan");
 }
 cbt::height=500.f;
 tickStance(t+10100,false,true);tickStance(t+10700,false,true);
 check(!fp::facing(t+10700),"another floor cannot prolong a fight");
 cbt::height=0;tickStance(t+10900,false,true);
 check(!fp::facing(t+10900),"marked opponent alone cannot start a fight");
 cbt::windup=true;tickStance(t+11100,false,true);
 check(fp::facing(t+11100,16),"hostile windup with both swords stowed");
 cbt::windup=false;cbt::living=false;
 tickStance(t+11300,false,true);tickStance(t+11900,false,true);
 check(!fp::facing(t+11900),"a dead opponent cannot sustain combat");
 cbt::living=true;cbt::ctAt=t+12000;tickStance(t+12100,false,true);
 check(fp::facing(t+12100),"a new defense starts another encounter");
 fp::rigEpoch=8;tickStance(t+12200,false,true);
 check(!fp::facing(t+12200),"old defense receipt cannot seed another rig");
 fp::rigEpoch=7;fp::rigKind=634;g_vrKatanaDrawn=1;fp::stanceFight=0;
 fp::gameDrawn=0;vrin::thrAllowed=0;
 cbt::lastBlowAt=cbt::ctAt=0;cbt::regHostile[1]=false;stanceEncounter={};
 std::puts("PASS combat stance: .227 samples, stealth, handoff, expiry, duel, pose exclusions and movement");
}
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
 stanceChecks();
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
 combat_style::oscillationAt=999;cbt::contactSamples.muted=1000;cbt::defenseSampleStroke=73;cbt::protected_plate::pending=true;
 cbt::bladeQuery.staged=true;cbt::physicalPass.id=73;cbt::physicalStroke=73;cbt::bladeContact.touch(73,1000);vrin::guardButtonUntil=1300;
 cbt::trainingAxisEpoch=7;cbt::xtN=4;cbt::xtW=4;cbt::xtAt=1000;cbt::xtOriginKnown=true;
 fp::stanceFight=123;stanceEncounter.began=clockNow;sceneBoundary(true);
 check(!fp::stanceFight.load()&&!stanceEncounter.began,"a fight cannot continue through scene stow");
 check(cancels==1&&request.at==0,"load/death stow entry clears private training owner");
 check(!cbt::bladeQuery.staged,"pending adult contact is discarded on scene stow");
 check(!combat_style::oscillationAt.load()&&!cbt::contactSamples.muted&&!cbt::defenseSampleStroke.load()&&!cbt::protected_plate::pending,
       "adult swing history, defense sample and protected contact are discarded on scene stow");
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
 const int cleared=cbt::fragments::clears;
 cbt::trainingAxisEpoch=8;pauseContext();
 check(cbt::fragments::clears==cleared+1,"a scene handoff cancels previous lethal effects");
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
