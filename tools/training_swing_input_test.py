"""Replay actual child swing startup, native pad ownership and physical-hit boundary."""
from pathlib import Path
import argparse, ast, subprocess

root=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler',type=Path,required=True)
p.add_argument('--source',type=Path,default=root/'mod/src/gotvr.cpp')
a=p.parse_args();s=a.source.read_text();inp=(root/'mod/src/vrinput.h').read_text()
def block(text,key):
    b=text.index(key);i=text.index('{',b)+1;depth=1
    while depth:
        depth+=(text[i]=='{')-(text[i]=='}');i+=1
    if text[i:i+1]==';':i+=1
    return text[b:i]
tree=ast.parse((root/'tools/training_contact_input_test.py').read_text())
pre=next(ast.literal_eval(n.value) for n in tree.body if isinstance(n,ast.Assign) and any(isinstance(t,ast.Name) and t.id=='pre' for t in n.targets))
if 'namespace fp{' not in pre:
    pre+='\nnamespace fp{static std::atomic<int>rigKind{634};}\n'
for key in ('static bool start(u64 now)','static bool startHeavy(u64 now,u32 ms)'):
    pre=pre.replace(block(pre,key),'')
pre=pre.replace(block(pre,'static unsigned forcePressFresh('),
    'static std::atomic<u64>guardButtonUntil{0};\n'+block(inp,'static bool forceActive(')+'\n'+block(inp,'static u32 forcePressFresh('))
pre+='\nstatic training_thrust::Tap heavyTap;\n'
for key in ('static bool start(u64 now)','static bool startHeavy(u64 now,u32 ms)',
            'static void noteInput(int kind,u64 now)','static bool contact(u8 *target,int kind,u64 stroke)'):
    pre+=block(s,key)+'\n'
if 'static bool awaitingApproach(' in s:
    pre+=block(s,'static bool awaitingApproach(')+'\n'
    if 'static bool alreadyStarted(' in s:
        pre+=block(s,'static bool alreadyStarted(')+'\n'
    approach=s.split('const bool lessonApproach=',1)[1].split(';',1)[0]
    approach=approach.replace('cbt::trainingNative::physicalIntent.stroke','stroke').replace('cbt::intent.motionAt','moving').replace('cbt::trainingNative::','')
else:
    approach='false'  # The original build looked for the partner only on the onset frame.
pre+='static bool followsApproach(bool beganSwing,bool tracked,bool allowSwing,u64 stroke,u64 moving){return '+approach+';}\n'
begin=s.index('    // The child lesson observes',s.index('static void onSwing('))
end=s.index('    // A guard earned by prior hits',begin)
swing=s[begin:end].replace('trainingNative::','')
target_state=s[s.index('in.targetAttacking = ',s.index('static void onSwing(')):begin].split(' = ',1)[1].split(';',1)[0]
target_query=block(s,'static bool attackingNow(u8 *en)')
if 'swingTargetAttacking(' in target_state:
    target_query+='\n'+block(s,'static bool swingTargetAttacking(u8 *en,u64 now)')
receipt=block(s,'struct RefusalReceipt {')
scope=block(s,'struct HitScope {')
hook=s[s.index('    trainingNative::HitScope trainingHit(rec);',s.index('static void hHitProc(')):
       s.index('    if (g_playFlat && !injecting && !parryReplay',s.index('static void hHitProc('))].replace('trainingNative::','')
pre+=r'''
#include "combat_style.h"
#include <cstring>
#include <initializer_list>
#include "game_layout.h"
#include "guard.h"
#include "melee.h"
#include "training_defense.h"
namespace gtr {
static int currentPhase;static u64 windup;static bool recent;
static int phase(u8*,u64* =nullptr,float* =nullptr,u64* =nullptr,u64* began=nullptr){if(began)*began=windup;return currentPhase;}
static bool attacking(u8*,u64){return recent;}
}
namespace gtr::icpt{static struct {bool moving;u64 moveStart;} trk;static int leadMs=300;}
static std::atomic<u64> g_lastSwingBeganTick{0},g_lastSwingAt{0};
ACTUAL_TARGET_QUERY
static bool actualTargetState(int nativePhase,u64 incoming,u64 handBegan,u64 strokeBegan){
 const u64 now=clockNow;u8* reg[]={(u8*)20};const int best=0;
 gtr::currentPhase=nativePhase;gtr::windup=incoming;gtr::recent=true;
 gtr::icpt::trk={true,handBegan};g_lastSwingBeganTick=strokeBegan;g_lastSwingAt=now;
 return ACTUAL_TARGET_STATE;
}
static unsigned regGen[3]={7,8,9};
static int adultFallthrough=0,nativeEffects=0;
static gdg::Tel tel;static u64 defendedAt=0;
static void precontact(int strikeKind,bool allowed=true,bool rising=false,bool attacking=false,int best=0,float hp=300,int guardOwner=7,u64 sourceEpoch=UINT64_MAX){
 const u64 now=clockNow;gdg::TelIn in;in.now=now;in.swing=true;in.allowed=allowed;in.rising=rising;
 const u64 lessonEpoch=sourceEpoch==UINT64_MAX?(fp::rigKind.load()==634?owner.epoch:0):sourceEpoch;
 in.target=best;in.targetAttacking=attacking;in.targetGate=false;in.targetHp=hp;in.defendedAt=defendedAt;
 gdg::Cfg cfg;cfg.mode=gdg::M_GAME;cfg.pressMs=90;
 ACTUAL_SWING
 ++adultFallthrough;
}
static bool nativeHit=false,ownsHit=false,acceptedHit=false,feedbackGiven=false,injecting=false;
static uintptr_t nativeTarget=0;
static bool readable(const void*p,size_t){return p!=nullptr;}
static bool gv_safe_copy(void*,const void*,size_t);
static bool nativeSwordRecord(u8*,const training_thrust::Context&,u32*stage){*stage=0;return true;}
ACTUAL_RECEIPT
static RefusalReceipt refusalReceipt;
ACTUAL_SCOPE
namespace gtr{static unsigned nHp=0;}
static void nativeDelivery(u8*rec){
 ACTUAL_HOOK
 ++nativeEffects; // Native compositor/receiver/script boundary, never a fake hit.
}
alignas(8) static u8 record[0x90]{};
static void check(bool b,const char*m){if(!b){std::fprintf(stderr,"FAIL %s\n",m);std::exit(1);}}
static void reset(){
 owner={10,7,true};inputOwner={};request={};heavyTap={};contactGate={};lifecycle={};
 inputAt=inputSerial=inputDeniedSerial=inputStroke=0;recognizedStroke=0;g_jinMode=0;inputKind=-1;clockNow=1000;
 vrin::nForced=vrin::forceUntil=vrin::forceFrom=0;vrin::forceMask=0;vrin::guardButtonUntil=0;
 fp::rigKind=634;tel={};defendedAt=0;adultFallthrough=nativeEffects=0;refusalReceipt={};
 memset(record,0,sizeof record);*(uintptr_t*)(record+0x58)=owner.hero;*(uintptr_t*)(record+0x48)=20;
 *(u64*)(record+0x80)=0x74bf02936aeeeb48ULL;
}
// Use the shipped blade projection with a 72 Hz headset and a full or missed game tick.
static int bladeApproach(unsigned interval,float tipAdvance,float range,int ownerId=7,bool overlap=false){
 melee::Core blade{};melee::Cfg cfg;melee::V3 body{},guard=melee::v3(25,0,105),tip=melee::v3(100,0,105);
 blade.seed(1000-interval,guard,tip,cfg,&body);
 melee::Target targets[2]{};targets[0].id=ownerId;targets[0].r=26;
 targets[0].a=melee::v3(range,0,25);targets[0].b=melee::v3(range,0,170);
 targets[1]=targets[0];targets[1].id=4104;
 return blade.guardTarget(1000,guard,melee::add(tip,melee::v3(tipAdvance,0,0)),body,targets,overlap?2:1,cfg,90);
}
int main(){
 for(int paid=0;paid<2;++paid){
  reset();recognizedStroke=103818135;paidStroke=paid?103818135:103817100;
  check(start(clockNow)&&request.stroke==103818135,"12:18 actual start retains recognized physical stroke");
  const auto serial=request.inputSerial;paidStroke=0;recognizedStroke=103818515;
  check((issuedPaidStroke==103818135)==bool(paid)&&request.inputSerial==serial,
        "subsequent physical light does not erase earned Y or confer payment on an unpaid Y");
  clockNow+=training_thrust::lifeMs+1;recognizedStroke=103821000;paidStroke=0;
  check(start(clockNow)&&request.inputSerial!=serial&&!issuedPaidStroke,"fresh native Y cannot inherit an older paid request");
 }
 // The headset saw 219 ms between recognition and impact. At recognition the
 // real partner is outside the native pulse horizon, then the same blade closes.
 for(unsigned dt:{8u,11u,14u,28u})for(int kind:{0,1,2}){
  reset();const u64 stroke=960;recognizedStroke=stroke;
  melee::Core blade{};melee::Cfg cfg;melee::V3 body{};
  melee::Target target{};target.id=7;target.r=26;
  target.a=melee::v3(235,0,25);target.b=melee::v3(235,0,170);
  u64 prepared=0,touched=0;
  for(unsigned elapsed=0;elapsed<=290;elapsed+=dt){
   clockNow=1000+elapsed;
   const auto tip=melee::v3(100.f+elapsed*.5f,0,105),guard=melee::v3(tip.x-75.f,0,105);
   const bool onset=elapsed==0;
   const bool following=followsApproach(onset,true,true,stroke,stroke);
   const int who=(onset||following)?blade.guardTarget(clockNow,guard,tip,body,&target,1,cfg,90):-1;
   if(onset||who>=0)precontact(kind,true,false,false,0,300,who,owner.epoch);
   if(!prepared&&vrin::nForced)prepared=clockNow;
   float u,v;
   if(melee::segSeg(guard,tip,target.a,target.b,u,v)<=(target.r+cfg.contactCm)*(target.r+cfg.contactCm)){
    check(!contactGate.at&&!nativeEffects,"approach cannot grant an early hit");
    touched=clockNow;check(contact((u8*)20,kind,stroke),"actual training contact can still issue its action");break;
   }
   blade.seed(clockNow,guard,tip,cfg,&body);
  }
  check(touched&&prepared&&touched>=prepared+45&&vrin::nForced==1,"recognized real swing should start one native input before physical contact");
  check(!followsApproach(false,true,true,stroke,stroke),"issued swing cannot repeat during follow-through");
  reset();recognizedStroke=stroke;
  for(int rig:{634,655}){
   fp::rigKind=rig;
   check(!followsApproach(false,false,true,stroke,stroke)&&!followsApproach(false,true,false,stroke,stroke),
         "tracking and permission protect the approach");
   check(!followsApproach(false,true,true,stroke,0)&&!followsApproach(false,true,true,stroke,stroke+1)&&
         !followsApproach(false,true,true,0,stroke),"stopped, reversing, or unrecognized stroke cannot initiate the lesson");
   if(rig==655)check(!followsApproach(false,true,true,stroke,stroke),"adult never schedules child approach");
  }
  reset();owner.training=false;fp::rigKind=655;
  precontact(kind,true,false,false,0,300,7,7);
  check(!vrin::nForced&&!adultFallthrough,"child stroke spanning a load cannot enter adult guard/attack code");
  reset();precontact(kind,true,false,false,0,300,7,0);
  check(!vrin::nForced&&!adultFallthrough,"adult stroke cannot enter a newly loaded child lesson");
  reset();precontact(kind,true,false,false,0,300,7,owner.epoch-1);
  check(!vrin::nForced&&!adultFallthrough,"stale stroke cannot reach the next wooden-sword lesson");
 }
 puts("PASS recorded approach window: 12 light/heavy/thrust trajectories, native press leads touch, no new movement, adult and missed-target controls");
 for(int kind:{0,1,2}){
  for(int phase:{0,1}){
   reset();recognizedStroke=820;const bool busy=actualTargetState(phase,930,810,820);
   precontact(kind,true,false,busy);check(vrin::nForced==1,"finished windup or later enemy startup delayed Jin's real outgoing stroke");
  }
  for(int phase:{1,2}){
   reset();recognizedStroke=950;const bool busy=actualTargetState(phase,930,940,950);
   precontact(kind,true,false,busy);check(!vrin::nForced,"already incoming swing retained native defensive priority");
  }
  reset();fp::rigKind=655;check(actualTargetState(0,0,810,820),"adult's 700ms native guard safety survives");
 }
 for(unsigned interval:{14u,28u})for(int kind:{0,1,2}){
  for(int approach:{bladeApproach(interval,.7f,336),bladeApproach(interval,.7f,342),
                   bladeApproach(interval,10,135,6),bladeApproach(interval,10,135,4104),
                   bladeApproach(interval,10,135,7,true)}){
   reset();recognizedStroke=700;precontact(kind,true,false,false,0,300,approach);
   check(!vrin::nForced&&!contactGate.at,"out-of-reach, ambiguous, or wrong blade target produced native training attack");
  }
  const int exact=bladeApproach(interval,10,135);check(exact==7,"real blade approaches the selected training partner");
  reset();recognizedStroke=700;precontact(kind,true,false,false,0,300,exact);
  check(vrin::nForced==1&&inputKind==kind&&!contactGate.at,"one native preparation on the real approach");
  reset();recognizedStroke=700;precontact(kind,true,false,false,0,300,-1);
  clockNow=1010;check(contact((u8*)20,kind,700)&&vrin::nForced==1,"unexpected real contact still sends its own action");
 }
 // A real new stroke can reuse the native button once its previous owner has
 // been replaced. A still-held or acknowledged native Piercing remains intact.
 reset();recognizedStroke=40010;precontact(2);clockNow=1040;
 check(!startHeavy(clockNow,90),"active same-serial charge keeps its whole native hold");
 vrin::forcePressFresh(vrin::XB_X,20,0);clockNow=1120;recognizedStroke=40100;
 check(startHeavy(clockNow,90),"replaced thrust cannot block the next real heavy for 400 ms");
 reset();recognizedStroke=40010;precontact(2);clockNow=1050;
 vrin::forcePressFresh(vrin::XB_X,20,0);clockNow=1120;recognizedStroke=40100;
 check(start(clockNow)&&request.inputAt==1120&&request.stroke==40100,"superseded thrust cannot lock a new thrust out for 1.8 s");
 reset();recognizedStroke=40010;precontact(2);clockNow=1450;
 check(!start(clockNow),"same physical motion cannot restart a missed hold");
 recognizedStroke=40420;g_jinMode=16;check(!start(clockNow),"live native combat still owns its prior action");
 g_jinMode=0;check(start(clockNow)&&vrin::forceUntil==1850,"a new physical stab after an unlaunched miss still gets one full native charge");
 reset();recognizedStroke=40010;precontact(0);const auto current=vrin::nForced.load();clockNow=1170;
 recognizedStroke=40110;
 check(!contact((u8*)20,0,40010)&&vrin::nForced==current,"late queued earlier stroke cannot claim or replace a newer gesture");
 check(contact((u8*)20,0,40110)&&vrin::nForced==current+1&&contactGate.stroke==40110,
       "a fresh physical stroke cannot silently reuse a missed earlier input");
 for(int kind:{0,1,2}){
  reset();precontact(kind);
  check(vrin::nForced==1&&inputKind==kind&&inputAt==1000,"qualified child swing prepares native input even when guard is down");
  check(!contactGate.at&&!contactGate.consumed,"swing startup grants no hit authorization");
  const u64 serial=vrin::nForced,from=vrin::forceFrom,until=vrin::forceUntil;
  clockNow=1060;check(contact((u8*)20,kind,1000),"real contact arms same prepared input");
  check(vrin::nForced==serial&&vrin::forceFrom==from&&vrin::forceUntil==until,"physical contact does not restart press or charge");
  clockNow=kind==2?1410:1110;nativeDelivery(record);check(nativeEffects==1,"only native delivery consumes real contact");
  nativeDelivery(record);check(nativeEffects==1,"duplicate native event has no second reaction or objective");
  check(!contact((u8*)20,kind,1000)&&vrin::nForced==serial,"delivered physical stroke cannot rearm");
  reset();precontact(kind);clockNow=kind==2?1410:1110;nativeDelivery(record);
  check(!nativeEffects&&!contactGate.consumed&&*(int*)(record+0x38)==3,"miss/early native hit stops before native effects and lesson advancement");
  // A declined early native action cannot masquerade as an accepted contact.
  if(kind==2)check(request.launch(owner,clockNow,training_thrust::piercingAction),"early thrust came from completed native preparation");
  clockNow+=40;check(contact((u8*)20,kind,1000),"later actual contact can recover rejected early request");
  check(vrin::nForced==2&&contactGate.serial==2,"recovery owns a fresh finite native input");
  nativeDelivery(record);check(nativeEffects==1,"recovered real contact permits only one native receiver");
  reset();vrin::forcePressFresh(vrin::XB_LB,300,40);precontact(kind);
  check(vrin::nForced==1&&vrin::forceMask==vrin::XB_LB&&!contactGate.at,"precontact startup cannot displace real held defense");
  for(int refused=0;refused<6;++refused){
   reset();if(refused==5)owner.training=false;
   precontact(kind,refused!=0,refused==1,refused==2,refused==3?-1:0,refused==4?0:300);
   check(!vrin::nForced&&!contactGate.at,"invalid/unavailable/defensive target cannot start an action");
  }
  reset();fp::rigKind=655;precontact(kind);check(!vrin::nForced&&adultFallthrough==1,"adult native guard path unchanged");
 }
 for(int kind:{0,1}){
  reset();precontact(kind);clockNow=1100;precontact(kind);
  check(vrin::nForced==1,"qualified pre-contact preparation retains configured press cooldown");
  reset();defendedAt=990;precontact(kind);check(!vrin::nForced,"recent real defense retains native preparation busy window");
 }
 // Native heavy acknowledgement removes the synthetic held Y without changing
 // the input serial. Actual contact still reuses it; no second down/up cycle.
 reset();precontact(1);clockNow=1020;
 check(heavyTap.launch(owner,clockNow,vrin::nForced,training_thrust::Tap::startAction),"native heavy acknowledges prepared press");
 clockNow=1060;check(contact((u8*)20,1,1000)&&vrin::nForced==1,"acknowledged heavy is reused at contact");
 // Use the measured 406ms charge-selector launch lag as a replay constant.
 // This is deterministic scheduling evidence, not a new headset measurement.
 reset();precontact(2);clockNow=1160;check(contact((u8*)20,2,1000),"thrust contact after 160ms approach");
 check(request.inputAt==1000&&vrin::forceUntil==1400,"400ms native discriminator unchanged, no double charge");
 check(heavyTap.serial==0,"charged request is never ordinary-heavy acknowledgement");
 check(request.inputAt+406-clockNow==246,"preparation overlaps physical approach by 160ms");
 puts("PASS actual qualified swing/start/press/contact/native-effect boundary: 3 kinds; no miss effects, double charge, duplicate contact, defense displacement or adult change; deterministic 160ms approach saves160ms");
}
'''
for key,value in [('ACTUAL_SWING',swing),('ACTUAL_RECEIPT',receipt),('ACTUAL_SCOPE',scope),('ACTUAL_HOOK',hook),('ACTUAL_TARGET_QUERY',target_query),('ACTUAL_TARGET_STATE',target_state)]:pre=pre.replace(key,value)
speed=block(s,'static void speedAttack(u8 *action)')
native_rate_call='((void(*)(u8*,float))(g_base+GV_RVA(0x9ee6e0)))(action,attackRate);'
assert speed.count(native_rate_call)==1
# Replace only the external engine call; execute its real ownership/layout gates.
speed=speed.replace(native_rate_call,'nativeRate(action,attackRate);')
speed_pre=r'''
static float attackRate=2.f;static std::atomic<u64>nRated{0};
static u8*g_base=(u8*)0x10000000;
alignas(8)static u8 actionBytes[0x180]{},definitionBytes[0x30]{};
static const u8 signatureBytes[]={0x0f,0x57,0xc0,0x0f,0x2f,0xc8,0x73,0x08,0xf3,0x0f,0x10,0x0d,0x80,0xdf,0x9a,0x00};
static bool badSignature=false;static unsigned rateCalls=0;
static bool gv_safe_copy(void*d,const void*s,size_t n){
 const uintptr_t p=(uintptr_t)s;
 if(p==(uintptr_t)g_base+0x9ee6e0&&n==sizeof signatureBytes){memcpy(d,signatureBytes,n);if(badSignature)((u8*)d)[0]^=1;return true;}
 for(auto r:{std::pair<uintptr_t,size_t>{(uintptr_t)actionBytes,sizeof actionBytes},std::pair<uintptr_t,size_t>{(uintptr_t)definitionBytes,sizeof definitionBytes}})
  if(p>=r.first&&p-r.first<=r.second&&n<=r.second-(p-r.first)){memcpy(d,s,n);return true;}
 return false;
}
static void nativeRate(u8*action,float rate){check(action==actionBytes&&rate==2.f,"native private-action rate arguments retained");++rateCalls;}
static void actionReset(){memset(actionBytes,0,sizeof actionBytes);memset(definitionBytes,0,sizeof definitionBytes);
 *(uintptr_t*)actionBytes=(uintptr_t)g_base+0x1215428;*(uintptr_t*)(actionBytes+0x28)=(uintptr_t)definitionBytes;
 *(uintptr_t*)(actionBytes+0x38)=owner.hero;*(u64*)(definitionBytes+0x18)=0x0b7cc655658e2e2eULL;
 *(float*)(actionBytes+0x138)=1.f;badSignature=false;rateCalls=0;}
'''
pre=pre.replace('#include <initializer_list>','#include <initializer_list>\n#include <utility>')
pre=pre.replace('int main(){',speed_pre+speed+'\nint main(){')
pre=pre.replace(' // Native heavy acknowledgement',r'''
 // The old thrust request can outlive its delivered hit. Its 1.8s duplicate
 // lifetime must not disable acceleration of another owned light/heavy input.
 for(int kind:{0,1}){
  reset();precontact(kind);actionReset();clockNow=1050;speedAttack(actionBytes);
  check(rateCalls==1,"new light/heavy retains existing native attack acceleration");
  request.owner=owner;request.at=request.inputAt=900;request.inputSerial=99;request.launched=950;
  rateCalls=0;speedAttack(actionBytes);
  check(rateCalls==1,"older thrust serial cannot add full-speed delay to new light/heavy");
  request.inputSerial=inputSerial;rateCalls=0;speedAttack(actionBytes);
  check(!rateCalls,"same-input charged preparation stays outside ordinary acceleration");
  request={};badSignature=true;speedAttack(actionBytes);check(!rateCalls,"unsupported native setter refused");
  badSignature=false;fp::rigKind=655;speedAttack(actionBytes);check(!rateCalls,"adult attack rate unchanged");
  fp::rigKind=634;clockNow=1800;speedAttack(actionBytes);check(!rateCalls,"expired input cannot speed a later action");
 }
 // Native heavy acknowledgement''')
room_samples=r'''
#include <cmath>
namespace room_samples {
struct XTip{float p[3];u64 ms;float hp[3];};
static XTip xt[64];static int xtW=0,xtN=0;
static bool xtCurrent(){return xtN!=0;}
'''
room_samples+=block(s,'static bool xtMotion(u64 now, float winMs,')+'\n}\n'
pre=pre.replace('int main(){',room_samples+'#include "training_light_motion_replay.h"\nint main(){\n training_light_replay::runAll();')
assert 'memcpy(swd::intentGripRotation,hd[1].grip.q' in s
assert 'trainingRoomBlade.project(cbt::intent,nowA,intentHands[1],intentGripRotation,cbt::trainingAxisXR,gestureLengthCm(),intentTip,intentHeadRotation)' in s
assert 'cbt::physicalStroke.store(pass.stroke)' in s and 'if(!attacks){' in s
if 'static bool awaitingApproach(' in s:
    assert 'const u64 lessonEpoch=childSample?cbt::trainingAxisEpoch:0;' in s
    assert 'cbt::intent.strikeKind(),guardOwner,lessonEpoch,gate.localOnly());' in s
    assert 'const bool trackedAdultCut=fp::rigKind.load()==655 && g_cfg.xr==4 && !g_playFlat &&' in s
    assert '!g_flatRender.load() && !vrin::manualThird() && !g_mythStandoff.load() && intentValid;' in s
    assert 'vrin::cfg.turnSmooth!=0,trackedAdultCut);' in s
    assert 'cbt::acfg,allowSwing,stab.thrust,!combat_style::classic() && trackedAdultCut && !childSample);' in s
    assert 'const bool mayStep=gate.assist &&' in s
assert 'physicalIntent.owns(cbt::intent.swingBeganAt)' in s and 'cbt::intent.swDz>cbt::lungeRiseCm&&!trainingCut' in s
assert 'if(held && (!intentValid || !gripOk[1] || (tw2>.5f && !gripOk[0])))interruptTrainingGrip();' in s
assert 'else if(fp::rigKind.load()==634)interruptTrainingGrip();' in s
child_frame=block(s,'static void trainingFrame(fp::ArmPub &ap,bool gameplay,bool scripted)')
assert child_frame.index('training_sword::controllerBlade(')<child_frame.index('if(!twoHand && nearSupport')<child_frame.index('item,leftTarget,tw2,twoSteerK')<child_frame.index('combatFrame(true,tip,guard,item,dt)')
out=root/'build/training-swing-input-check';out.mkdir(parents=True,exist_ok=True)
cpp=out/'actual.cpp';exe=out/'actual.exe';cpp.write_text(pre)
compiler=a.compiler/'clang++.exe' if a.compiler.is_dir() else a.compiler
subprocess.run([str(compiler),'-std=c++17','-O2','-static','-I',str(root/'mod/src'),'-I',str(root/'tools'),str(cpp),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)
