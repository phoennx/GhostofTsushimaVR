"""Exercise the held-case palette replay with the actual adult skeleton indices."""
import argparse
from pathlib import Path
import subprocess

parser = argparse.ArgumentParser()
parser.add_argument("compiler", type=Path)
parser.add_argument("output", type=Path)
parser.add_argument("--reference-source",type=Path,help="compare ordinary fast turns against an earlier game's adapter")
a = parser.parse_args()
root = Path(__file__).resolve().parents[1]
s = (root / "mod/src/gotvr.cpp").read_text(encoding="utf-8")
entity = (root / "mod/src/tutorial_frozen_blade_game.inc").read_text(encoding="utf-8")
def function(source, signature):
    begin = source.index(signature)
    opening = source.index("{",begin)
    depth = 0
    for end in range(opening,len(source)):
        if source[end] == "{":
            depth += 1
        elif source[end] == "}":
            depth -= 1
            if not depth:
                return source[begin:end+1]
    raise ValueError(signature)
start = s.index("static bool turnRailBlade(")
stop = s.index("static std::atomic<u64> wipeArmThrough", start)
replay = s[start:stop]
cpp = r'''
#include <atomic>
#include <cstdio>
#include "scabbard_mount.h"
#include "avatar_rig.h"
#include "katana_gadget.h"
#include "sword.h"
#include "pose_blend.h"
#include "fast_draw.h"
#include "stab.h"
using u8=uint8_t;using u64=uint64_t;
static std::atomic<u64> g_simTicks{100},popReceipt{0},popDepth{0};
static std::atomic<int> homeOk{1},parState{1},armsReady{0},armsWant{0};
static std::atomic<float>gateW{0};
static katana_gadget::Shared katanaShared;
static fing::Aff homeX{{0,-1,0,1,0,0,0,0,1},{2,-3,4}};
static fbik::Arm armsD[2];
static int16_t parents[655];static float g_armBodyA=0;
static struct{bool arms=true;float forearmTwist=.5f,armStretchKatana=.2f;}g_fp;
static struct{float unitsPerM=100;}g_cfg;
static float armStretchNow(){return .1f;}
static unsigned GetTickCount64(){return 3000;}
using SRWLOCK=int;
#define SRWLOCK_INIT 0
static void AcquireSRWLockShared(int*){} static void ReleaseSRWLockShared(int*){}
static void AcquireSRWLockExclusive(int*){} static void ReleaseSRWLockExclusive(int*){}
static int jobTurnNow=0;
@CATCH@
static Catch catchFor(int,const float*,int,bool){return {};}
struct SwordPub {
 avatar_rig::Owner owner{};int joint=591,blade=592,gameBlade=637,mouthLok=1,state=sword::S_DRAWING,onHilt=1,ref=0,sheXok=0;
 bool carrySheath=true,looseBlade=false;uint64_t carrySerial=42;uint32_t popSerial=0;
 int katOk=0,capNoSnap[2]{};float s=18,preW=0,holdW[2]{1,1},contactRailL[3]{1,0,0},mouthL[3]{},sheXR[9]{1,0,0,0,1,0,0,0,1},sheXT[3]{};
 float preR[9]{1,0,0,0,1,0,0,0,1},mouthW[3]{},hiltAx=18;
 fing::Aff carriedRail{};scabbard_mount::WristMount carryMount{},carryHilt{};
};
static bool published=true;static SwordPub sp;static int swordSnapshot(SwordPub &out){if(!published)return -1;out=sp;return 0;}
static avatar_rig::Owner rigOwner(u8*nd,int cnt){return {(uintptr_t)nd,5,cnt};}
namespace swd { @PART@ }
@ORTHO@
@REPLAY@
static fing::Aff translated(float x,float y=0,float z=0){return {{1,0,0,0,1,0,0,0,1},{x,y,z}};}
static int failures=0;
static void require(bool ok,const char *msg){if(!ok){++failures;std::printf("FAIL %s\n",msg);}}
static bool near(const fing::Aff &a,const fing::Aff &b){
 for(int k=0;k<3;++k)if(std::abs(a.t[k]-b.t[k])>.001f)return false;
 for(int k=0;k<9;++k)if(std::abs(a.R[k]-b.R[k])>.0001f)return false;
 return true;
}
static fing::Aff insert(const float *N,const float *pose,const SwordPub& sp,const Catch& cs,fing::Aff Mt){
 int cnt=655,j=591;
 @INSERTION@
 return Mt;
}
@ENTITY_CASES@
@DIFFERENTIAL@
int main(){
 compareOrdinary();
 alignas(16) u8 node[0x200]{};
 static float A[655*16]{},B[655*16]{};
 fing::toPose(translated(600000,-900000,1000),reinterpret_cast<float*>(node+0x150));
 for(int i=0;i<655;++i){
  parents[i]=-1;
  fing::toPose(translated(0),A+i*16);fing::toPose(translated(0),B+i*16);
 }
 parents[591]=5;parents[592]=591;parents[593]=592;parents[638]=637;
 const auto nodeSpace=fing::fromPose(reinterpret_cast<float*>(node+0x150));
 sp.owner=rigOwner(node,655);carriedCopy.owner=sp.owner;scabbardWasCarried=true;
 katana_gadget::Seen seen;seen.entity=0x1000;seen.joint=637;seen.why=katana_gadget::Found;
 katanaShared.publish(seen,637,false,false,100);
 auto fresh=[&](float *skin,float hip){
  const auto relative=translated(0,hip);
  sp.carriedRail=fing::mul(nodeSpace,translated(45,20,5));
  const auto shown=translated(45,20,5);
  carriedCopy.remember(skin,shown,relative,true);
  fing::toPose(shown,skin+591*16);
  require(replayCarriedScabbard(node,skin,655),"case follows wrist");
 };
 fing::toPose(translated(0,5),A+5*16);fing::toPose(translated(0,15),B+5*16);
 fresh(A,1);fresh(B,7);
 static float clone[655*16];memcpy(clone,A,sizeof clone);
 published=false;
 require(!replayCarriedScabbard(node,clone,655),"missed publication cannot follow stale controller");
 require(!replayCarriedScabbard(node+8,clone,655,true),"new actor cannot inherit native hip");
 require(replayCarriedScabbard(node,clone,655,true),"cinematic recovers carried socket without controller publication");
 require(!replayCarriedScabbard(node,clone,655,true),"fresh native hip never overwritten on subsequent shots");
 published=true;
 require(near(fing::fromPose(clone+591*16),translated(0,6)),"new buffer cloned from first eye restores its own native hip");
 auto expected=fing::mul(translated(63,20,5),homeX);
 require(near(fing::fromPose(A+637*16),expected),"copied manual draw carries 18 cm of exposed blade");
 sp.s=27;sp.carriedRail=fing::mul(nodeSpace,translated(-10,15,9));
 replayCarriedScabbard(node,A,655);
 require(near(fing::fromPose(A+637*16),fing::mul(translated(17,15,9),homeX)),"changed extension and case target reach same copied eye");
 sp.state=sword::S_SHEATHING;sp.s=12;replayCarriedScabbard(node,B,655);
 require(near(fing::fromPose(B+637*16),fing::mul(translated(2,15,9),homeX)),"inserting blade follows case");
 sp.state=sword::S_SHEATHED;sp.s=0;replayCarriedScabbard(node,A,655);
 require(near(fing::fromPose(A+637*16),fing::mul(translated(-10,15,9),homeX)),"seated blade still attached to 637 follows case");
 const auto free=translated(300,-100,77);
 for(int i=0;i<3;++i){
  sp.state=i==0?sword::S_DRAWN:sword::S_DRAWING;sp.looseBlade=i==1;
  if(i==2)katanaShared.publish(seen,592,false,false,100);
  fing::toPose(free,A+637*16);replayCarriedScabbard(node,A,655);
  require(near(fing::fromPose(A+637*16),free),"free, loose or hip-mounted steel remains independent");
 }
 sp.carrySheath=false;
 replayCarriedScabbard(node,A,655,true);replayCarriedScabbard(node,B,655,true);
 require(near(fing::fromPose(A+591*16),translated(0,6)),"first eye restores its own animated native hip");
 require(near(fing::fromPose(B+591*16),translated(0,22)),"other eye restores its own animated native hip");
 // A fresh skin has already solved the real wrist on the angled, partial
 // blade. The copied skin only gets a new left-hand target this interval.
 katanaShared.publish(seen,637,false,false,100);
 sp.carrySheath=true;sp.state=sword::S_DRAWING;sp.onHilt=1;sp.s=18;sp.preW=.5f;
 armsReady=1;armsWant=1;armSolvedJob[1]=true;
 auto& right=armsD[1];right.frame=true;right.clav=10;right.sh=11;right.el=12;right.hand=13;
 right.upper=right.lower=28;right.fl[0]=right.tl[1]=1;
 for(int i=0;i<4;++i)for(int j=i;j<4;++j)right.sub[i][right.nSub[i]++]=10+j;
 const float pos[4][3]={{0,0,0},{0,4,0},{8,25,-16},{30,31,-19}};
 for(int i=0;i<4;++i)fing::toPose(translated(pos[i][0],pos[i][1],pos[i][2]),A+(i+10)*16);
 // The combined 592 model has no free 637 to drive the other grip.
 sp.state=sword::S_SHEATHED;sp.s=0;
 katanaShared.publish(seen,592,false,false,100);
 const float aim[]={1,0,0},up[]={0,1,0},wrist0[]={30,31,-19};
 sp.carryHilt.bind(translated(0),sp.mouthL,wrist0,aim,up);
 sp.carriedRail=fing::mul(nodeSpace,translated(2,4,0));
 require(replayCarriedScabbard(node,A,655),"seated carried assembly updates copied pose");
 const auto seatedWrist=fing::fromPose(A+13*16);
 require(std::fabs(seatedWrist.t[0]-32)<.08f&&std::fabs(seatedWrist.t[1]-35)<.08f,"seated right wrist moves with case on a copied frame");
 // The game can continue using the combined 592 attachment through the
 // first part of a draw. The carrier turns while contact pins the case.
 for(int phase:{sword::S_DRAWING,sword::S_SHEATHING}){
   for(int i=0;i<4;++i)fing::toPose(translated(pos[i][0],pos[i][1],pos[i][2]),A+(i+10)*16);
   const float lifted[]={35,31,-19};
   sp.state=phase;sp.s=5;sp.carryHilt.bind(translated(0),sp.mouthL,lifted,aim,up);
   const fing::Aff rotated{{0,-1,0,1,0,0,0,0,1},{2,4,0}};
   sp.carriedRail=fing::mul(nodeSpace,rotated);
   require(replayCarriedScabbard(node,A,655),"partially seated rail updates copied pose");
   const auto result=fing::fromPose(A+13*16);
   require(std::fabs(result.t[0]+29)<.08f&&std::fabs(result.t[1]-39)<.08f,
           "partial draw or insertion retained the old wrist while the carried case turned");
 }
 sp.carryHilt={};sp.state=sword::S_DRAWING;sp.s=18;
 katanaShared.publish(seen,637,false,false,100);
 for(int i=0;i<4;++i)fing::toPose(translated(pos[i][0],pos[i][1],pos[i][2]),A+(i+10)*16);
 const fing::Aff bend{{0,-1,0,1,0,0,0,0,1},{3,-2,5}};
 fing::toPose(translated(0),A+591*16);fing::toPose(fing::mul(translated(18),bend),A+637*16);
 rememberCarriedSteel(node,A,655,sp);
 sp.carriedRail=fing::mul(nodeSpace,translated(0,5));sp.s=20;
 replayCarriedScabbard(node,A,655);
 require(near(fing::fromPose(A+637*16),fing::mul(translated(20,5),bend)),"captured angular draw survives copied update");
 const auto wrist=fing::fromPose(A+13*16);
 std::printf("copied hilt moved 2 by 5 cm; right wrist moved %.3f by %.3f cm\n",wrist.t[0]-30,wrist.t[1]-31);
 require(std::fabs(wrist.t[0]-32)<.08f&&std::fabs(wrist.t[1]-36)<.08f,"right gripping wrist follows its solved hilt");
 for(unsigned i=0;i<9;++i){++g_simTicks;katanaShared.publish(seen,637,false,false,g_simTicks.load());replayCarriedScabbard(node,A,655);}
 require(near(fing::fromPose(A+637*16),fing::mul(translated(20,5),bend)),
         "lower animation cadence preserves a constant held angular pose across nine current attachment observations");
 const auto heldEntity=seen.entity;
 seen.entity+=0x100;katanaShared.publish(seen,637,false,false,g_simTicks.load());
 replayCarriedScabbard(node,A,655);
 require(near(fing::fromPose(A+637*16),fing::mul(translated(20,5),homeX)),"replacement katana on the same socket starts from its current authored pose");
 seen.entity=heldEntity;katanaShared.publish(seen,637,false,false,g_simTicks.load());
 sp.onHilt=0;replayCarriedScabbard(node,A,655);sp.onHilt=1;replayCarriedScabbard(node,A,655);
 require(near(fing::fromPose(A+637*16),fing::mul(translated(20,5),homeX)),"a right hand released and regripped between native skins cannot reuse an old hold");
 sp.state=sword::S_SHEATHING;sp.sheXok=1;
 Catch cs{};cs.jOn=true;cs.J=translated(12,3,0);
 const auto before=fing::fromPose(A+637*16);
 const auto after=insert((float*)(node+0x150),A,sp,cs,before);
 std::printf("straight insertion on translated body: extra blade motion %.2f by %.2f cm\n",after.t[0]-before.t[0],after.t[1]-before.t[1]);
 require(near(before,after),"no second body step while inserting into a carried case");
 sp.carriedRail=nodeSpace;sp.s=10;
 const float turn[9]={0,-1,0,1,0,0,0,0,1};std::memcpy(sp.sheXR,turn,sizeof turn);
 sp.sheXT[0]=nodeSpace.t[0]+nodeSpace.t[1];sp.sheXT[1]=nodeSpace.t[1]-nodeSpace.t[0];
 replayCarriedScabbard(node,A,655);
 const fing::Aff inserted{{0,-1,0,1,0,0,0,0,1},{0,10,0}};
 require(near(fing::fromPose(A+637*16),fing::mul(inserted,homeX)),"newly published insertion pivot works before a fresh skin");
 sp.s=18;replayCarriedScabbard(node,A,655);
 auto longer=inserted;longer.t[1]=18;
 require(near(fing::fromPose(A+637*16),fing::mul(longer,homeX)),"changing extension follows the angled hilt during copied poses");
 // A returning 637 has both a full-strength rail wrist and a rendered
 // wrist, different during the 180 ms blend. The fitted target must win,
 // even on repeat calls where retargetModel reports no further movement.
 ++sp.carrySerial;sp.sheXok=0;sp.s=18;sp.carriedRail=nodeSpace;
 for(int i=0;i<4;++i)fing::toPose(translated(pos[i][0],pos[i][1],pos[i][2]),A+(i+10)*16);
 fing::toPose(translated(0),A+591*16);fing::toPose(fing::mul(translated(18),bend),A+637*16);
 const float raw[]={37,21,-14};
 sp.carryHilt.bind(translated(0),sp.mouthL,raw,aim,up);
 rememberCarriedSteel(node,A,655,sp,true);
 sp.carriedRail=fing::mul(nodeSpace,translated(0,5));sp.s=20;
 for(int k=0;k<4;++k){
   replayCarriedScabbard(node,A,655);
   const auto fitted=fing::fromPose(A+13*16);
   require(near(fing::fromPose(A+637*16),fing::mul(translated(20,5),bend)),"return keeps rendered 637");
   require(std::fabs(fitted.t[0]-32)<.08f&&std::fabs(fitted.t[1]-36)<.08f,
           "copied scene retains fitted wrist over raw grip");
 }
 sp.capNoSnap[1]=1;
 replayCarriedScabbard(node,A,655);
 auto checkRail=[&](){const auto wrist=fing::fromPose(A+13*16);
   require(std::fabs(wrist.t[0]-37)<.08f&&std::fabs(wrist.t[1]-26)<.08f,
           "captured or unavailable returning wrist uses its rail sample");};
 checkRail();sp.capNoSnap[1]=0;
 for(int i=0;i<4;++i)fing::toPose(translated(pos[i][0],pos[i][1],pos[i][2]),A+(i+10)*16);
 rememberCarriedSteel(node,A,655,sp,false);
 replayCarriedScabbard(node,A,655);checkRail();
 sp.carryHilt={};
 // Hold both grips through a canceled insertion and immediately start a
 // second one. The carry serial does not tell these two gestures apart.
 for(auto ended : {sword::S_DRAWN,sword::S_SHEATHED}){
   sp.state=sword::S_SHEATHING;
   rememberCarriedSteel(node,A,655,sp,true);
   require(carriedCopy.bladeSerial==sp.carrySerial && carriedCopy.rightGrip,"held return cached");
   sp.state=ended;
   replayCarriedScabbard(node,A,655);
   require(!carriedCopy.bladeSerial && !carriedCopy.rightGrip,"old insertion retired under held grip");
   sp.state=sword::S_SHEATHING;
   replayCarriedScabbard(node,A,655);
   require(near(fing::fromPose(A+637*16),fing::mul(translated(20,5),homeX)),"new return starts without a stale bend");
 }
 // A new carry serial prevents a previous wrist's native residual from
 // supplying the answer. The blade rotates about the grip at x=20.
 ++sp.carrySerial;sp.state=sword::S_DRAWING;sp.sheXok=0;sp.preW=.5f;sp.s=10;sp.hiltAx=20;
 std::memcpy(sp.preR,turn,sizeof turn);sp.carriedRail=nodeSpace;
 fing::toPose(translated(0),A+591*16);fing::toPose(translated(0),A+592*16);
 replayCarriedScabbard(node,A,655);
 const float c45=std::sqrt(.5f);
 fing::Aff expectedTurn{{c45,-c45,0,c45,c45,0,0,0,1},{20-10*c45,-10*c45,0}};
 require(near(fing::fromPose(A+637*16),fing::mul(expectedTurn,homeX)),"copied fast draw pivots 45 degrees about the visible fist");
 sp.preW=1;replayCarriedScabbard(node,A,655);
 const fing::Aff fullTurn{{0,-1,0,1,0,0,0,0,1},{20,-10,0}};
 require(near(fing::fromPose(A+637*16),fing::mul(fullTurn,homeX)),"latest calibrated turn reaches 90 degrees while native animation is reused");
 // A fresh held case and wrist entered the 250 ms scripted body transition.
 // The game blends different parent hierarchies for the wrist and hip item.
 static float reference[655*16];
 for(int i=0;i<655;++i){fing::toPose(translated(0),A+16*i);fing::toPose(translated(0),reference+16*i);}
 armsD[0].hand=23;armsD[0].frame=true;armsD[0].fl[0]=armsD[0].tl[1]=1;
 sp.state=sword::S_SHEATHED;sp.s=0;sp.carryMount.valid=true;sp.carryMount.jointInGrip=translated(0,3);
 fing::toPose(translated(20,30),A+23*16);fing::toPose(translated(20,33),A+591*16);
 carriedCopy.remember(A,translated(20,33),translated(0,3,-22),true);
 fing::toPose(translated(25,-10,4),reference+23*16);fing::toPose(translated(0,-22,-15),reference+591*16);
 static pose_blend::Scratch<655> scratch;pose_blend::mixPose(A,reference,.5f,parents,655,nullptr,scratch);
 auto afterBlend=[&](){
  bool exitHave=true,trainingItemPlaced=false,moved=false;
  int cnt=655,poseFrame=123;u64 tweenCarry=sp.carrySerial;float *pose=A;u8 *nd=node;
  struct {SwordPub value;}jobSword{sp};
  struct {bool apply(avatar_rig::Owner,int,float*,bool){return false;}}youngHeldItem;
  @AFTER_BLEND@
 };
 afterBlend();
 const auto blendedWrist=fing::fromPose(A+23*16),caseEnd=fing::fromPose(A+591*16);
 const auto intended=fing::mul(blendedWrist,translated(0,3));
 float diff[3];for(int c=0;c<3;++c)diff[c]=intended.t[c]-caseEnd.t[c];
 std::printf("mid-script-exit case displacement from visible wrist %.2f cm\n",fbik::len3f(diff));
 require(near(caseEnd,intended),"blended case meets actual blended wrist");
 sp.carrySheath=false;replayCarriedScabbard(node,A,655,true);
 require(near(fing::fromPose(A+591*16),translated(0,3,-22)),"transition does not overwrite authored hip");
 // Measure in world units after applying actual scaled node and case axes.
 // The far-map translation is deliberately excluded from the displacement.
 float worstAxisCm=0;unsigned axisCases=0;
 sp={};sp.carrySheath=true;sp.s=47;sp.preW=0;sp.sheXok=0;
 for(float units:{70.f,100.f,165.f})for(int i=0;i<900;++i){
  g_cfg.unitsPerM=units;
  const float a=i*.031f,b=i*.017f,c=std::cos(a),t=std::sin(a),d=std::cos(b),u=std::sin(b);
  const fing::Aff n{{c*.8f,-t*1.4f,0,t*.8f,c*1.4f,0,0,0,1.2f},{600000,-900000,1000}};
  const fing::Aff seat{{1,0,0,0,d,-u,0,u,d},{-25.f+i*.03f,40,-6}};
  sp.contactRailL[0]=.2f;sp.contactRailL[1]=-.6f;sp.contactRailL[2]=.77f;
  fing::toPose(n,reinterpret_cast<float*>(node+0x150));fing::toPose(seat,A+591*16);
  fing::Aff socket{};
  require(carriedSocketAt(node,A,sp,socket),"scaled carried rail has a valid exposed socket");
  float actual[3]{},dir[3]{};const auto at=fing::mul(n,seat);
  for(int r=0;r<3;++r)for(int k=0;k<3;++k){
   actual[r]+=n.R[3*r+k]*(socket.t[k]-seat.t[k]);dir[r]+=at.R[3*r+k]*sp.contactRailL[k];
  }
  fbik::norm3(dir);for(int k=0;k<3;++k)actual[k]=actual[k]*100/units-dir[k]*47;
  worstAxisCm=std::max(worstAxisCm,fbik::len3f(actual));++axisCases;
 }
 std::printf("%u scaled node and axis cases: worst exposure-vector error %.5f cm\n",axisCases,worstAxisCm);
 require(worstAxisCm<.001f,"47 cm extension along the actual wrist's rail at every scale");
 g_cfg.unitsPerM=100;
 attachment::test();
 std::printf("held case rendering: %d failures\n",failures);return failures?1:0;
}
'''
insertion=function(s,"if (sp.state == sword::S_SHEATHING && sp.sheXok)")
begin=s.index("// The native scene blend interpolates the wrist");end=s.index("const contacts::PosePublication posePublication(",begin)
cpp = cpp.replace("@REPLAY@",replay).replace("@INSERTION@",insertion).replace("@AFTER_BLEND@",s[begin:end])
cpp = cpp.replace("@CATCH@",function(s,"struct Catch { bool on")+";")
cpp = cpp.replace("@PART@",function(s,"static void rotPart(const float *R, float w, float *o) {"))
cpp = cpp.replace("@ORTHO@",function(s,"static void orthoCols(float *R)"))
cases = (root / "tools/scabbard_entity_cases.inc").read_text(encoding="utf-8")
hlock = s[s.index("namespace hlock {",s.index("static bool solveArms(")):]
local = "\n".join(function(hlock,x) for x in ["static bool finite(", "static inline void quatToR(",
    "static bool orthoCols(", "static bool parentOf(", "static bool localFits("])
refresh = "\n".join(function(entity,x) for x in ["static bool katanaStill(", "static bool katanaUpdate(",
    "static bool refreshCaseIfStale(", "static bool jointWorldOk(",
    "static void refreshCarriedForView(", "static bool refreshRecoilForView("])
cpp = cpp.replace("@ENTITY_CASES@",cases.replace("@LOCAL@",local).replace("@REFRESH@",refresh))
if a.reference_source:
    old=a.reference_source.read_text(encoding="utf-8")
    block=function(old,"if (sp.preW > 0.0f && (sp.state")
    differential=r'''
static void compareOrdinary(){
 unsigned state=31;auto value=[&](float scale){state=1664525u*state+1013904223u;return (float(state>>8)/8388608.f-1)*scale;};
 auto transform=[&](float distance){
  const float a=value(3.14f),b=value(1.57f),ca=std::cos(a),sa=std::sin(a),cb=std::cos(b),sb=std::sin(b);
  return fing::Aff{{ca*cb,-sa,ca*sb,sa*cb,ca,sa*sb,-sb,0,cb},{value(distance),value(distance),value(distance)}};
 };
 float worstPosition=0,worstBasis=0;
 for(int trial=0;trial<16000;++trial){
  const auto node=transform(450000),seat=transform(100),Pb=transform(100);
  const auto world=fing::mul(node,seat);float N[16],W[16];
  fing::toPose(node,N);fing::toPose(world,W);
  SwordPub sp{};sp.carrySheath=false;sp.state=sword::S_DRAWING;sp.s=std::fabs(value(70));sp.hiltAx=sp.s+9;
  auto rotation=transform(0);memcpy(sp.preR,rotation.R,36);sp.preW=.01f+.99f*std::fabs(value(1.f));
  sp.mouthLok=trial%3!=0;for(int c=0;c<3;++c){sp.mouthL[c]=value(30);sp.mouthW[c]=world.t[c];}
  Catch cs{};cs.on=trial%4!=0;cs.jOn=trial%2==0;cs.J=transform(100);
  const float ang=value(1.2f);cs.c=std::cos(ang);cs.s=std::sin(ang);
  for(int c=0;c<3;++c){cs.anc[c]=node.t[c];cs.t[c]=value(20);}
  float am[3]={seat.R[0],seat.R[3],seat.R[6]};const float u=1;
  auto Mt=Pb;for(int c=0;c<3;++c)Mt.t[c]+=am[c]*sp.s*u;
  auto current=Mt;bool preOn=false;int nFastTurn=0;
  @PREVIOUS@
  const bool ran=turnRailBlade(sp,cs,N,W,am,u,Pb,current);
  require(ran==preOn,"ordinary turn retains existing eligibility");
  for(int c=0;c<3;++c)worstPosition=std::max(worstPosition,std::fabs(current.t[c]-Mt.t[c]));
  for(int c=0;c<9;++c)worstBasis=std::max(worstBasis,std::fabs(current.R[c]-Mt.R[c]));
 }
 std::printf("16000 ordinary fast-turn comparisons: peak positional difference %.4f native cm, orientation basis difference %.7f\n",worstPosition,worstBasis);
 require(worstPosition<.18f&&worstBasis<.00001f,"ordinary rotation algorithm agrees with released source including distant scene origins");
}'''.replace("@PREVIOUS@",block)
else:
    differential="static void compareOrdinary(){}"
cpp=cpp.replace("@DIFFERENTIAL@",differential)
a.output.mkdir(parents=True,exist_ok=True)
file = a.output / "carried_skin.cpp"
exe = a.output / "carried_skin.exe"
file.write_text(cpp)
subprocess.run([str(a.compiler),"-std=c++17","-O2","-static","-I",str(root/"mod/src"),str(file),"-o",str(exe)],check=True)
subprocess.run([str(exe)],check=True)
