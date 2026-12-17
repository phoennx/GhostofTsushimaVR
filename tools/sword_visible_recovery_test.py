"""Actual adult mesh gate and native-blade writer; no draw action is invented."""
import argparse
from pathlib import Path
import subprocess

root=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler',type=Path,required=True)
p.add_argument('--source',type=Path,default=root/'mod/src/gotvr.cpp')
p.add_argument('--output',type=Path,default=root/'build/tests/sword-visible-recovery')
a=p.parse_args();s=a.source.read_text()

def block(t,at):
    i=t.index('{',at);j=i+1;depth=1
    while depth:
        depth+=(t[j]=='{')-(t[j]=='}');j+=1
    return t[at:j]

start=s.index('static bool swordApply(');end=s.index('static std::atomic<u64> nArmSolves',start)
t=s[start:end]
pose_input=block(s,s.index('struct SwordPoseInput {'))+';'
owner=t[t.index('    const auto& sp=jobSword.value;'):t.index('    const float *N =')]
assert 'solveArms(nd, pose, cnt, armFacing, poseFrame, &handTime,jobSword)' in s
assert 'swordApply(nd,pose,cnt,jobSword,wipeSample,' in s
gate=block(t,t.index('    if (sp.state == sword::S_SHEATHED ||'))
sheathed=block(t,t.index('    if (gbMode && sp.state == sword::S_SHEATHED)'))
gap_mark=t.index('static u64 gapSince = 0;')
gap_start=t.rfind('    {',0,gap_mark)
gap=block(t,gap_start)
move=block(t,t.index('    auto moveSub ='))+';'
blade=next(x for x in t.splitlines() if 'const int b = (sp.blade' in x)
native_mode=next(x for x in t.splitlines() if 'const bool gbMode =' in x)
native_write=block(t,t.index('    if (gbMode) {',t.index('const auto publishContact=')))
activity=next(x for x in t.splitlines() if 'if(activityBody())return false;' in x)
lesson_at=s.index('static katana_gadget::Shared katanaShared;')
lesson=s[lesson_at:s.index('static bool frozenLessonBlade(')]+block(s,s.index('static bool frozenLessonBlade('))
chord=next(x.strip() for x in s.splitlines() if 'if (hold && !gd' in x and 'fp::frozenLessonBlade' in x)
retry=s[s.index('if (hold && !gd && sys.state==sword::S_DRAWN && requestedThisGrip'):s.index('if (hold && !gd && !(fp::homeOk')].replace('fp::','')
chord=retry+chord[:chord.rfind('{')].replace('fp::','')
code=r'''
#include <atomic>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "avatar_rig.h"
#include "fingers.h"
#include "wipe_steel.h"
#include "katana_gadget.h"
using u8=uint8_t;using u64=uint64_t;
static std::atomic<u64>g_simTicks{1};
namespace sword{enum{S_SHEATHED,S_DRAWN};}
static u64 now=1000;static u64 GetTickCount64(){return now;}
static bool activity=false;static bool activityBody(){return activity;}
static int16_t parents[655];static float pose[655*16];
static std::atomic<int>parState{1},kChild{592},homeOk{1},gameDrawn{0};
static bool parkOk=true;static int lastState=0;static bool lastMtOk=true;static unsigned nGap=0,nGameBlade=0,nSwordMoves=0;
static fing::Aff homeX{{1,0,0,0,1,0,0,0,1},{.25f,.5f,.75f}};
static struct{void subtree(int,int,int){}}contactItems;
static std::atomic<int> g_cineCur{0},g_gameCamView{0};
struct SwordPub{avatar_rig::Owner owner{};bool carrySheath=false;int32_t sourceRecenter=0;int joint=591,blade=592,gameBlade=637,state=sword::S_DRAWN;};
// This fixture uses a belt-mounted case; carried palette replay is exercised in scabbard_skin_test.py.
static void rememberCarriedSteel(u8*,const float*,int,const SwordPub&,bool){}
static SwordPub publication;static int publicationIndex=0;
static avatar_rig::Owner current{0x1000,1,655};
static avatar_rig::Owner rigOwner(u8*,int cnt){auto r=current;r.joints=cnt;return r;}
struct ArmPub{};
static int swordSnapshot(SwordPub&sp,ArmPub* =nullptr){sp=publication;return publicationIndex;}
static u8*node=(u8*)0x1000,*hero=node,*g_base=(u8*)0x140000000ull;static int nJ=655;
static u8*heroPtr(){return hero;}static std::atomic<int>rigKind{655};static std::atomic<u64>rigEpoch{71};
namespace prologue_targeting_game {static u64 lesson=0;static u64 generation(){return lesson;}}
@LESSON@
static std::atomic<int>g_mythHoldDraw{0};static std::atomic<u64>g_drawChordAt{0};
namespace vrin{
static std::atomic<int>gwFreezeView{0};
}   // 30 Nov: the game aims / selects a ghost weapon - no draw request then
static u64 sceneChordAt=0;   // 30 Nov: the shorter wait after a scene / load (not part of this check)
static bool requestsNativeDraw(u64 nw=10000,bool requestedThisGrip=false){const auto& sys=publication;bool hold=true;const bool gd=false,lostDrawn=false;const u64 lastChord=0;const int gameBladeJ=publication.gameBlade;
 @CHORD@ return true;
 return false;
}
@POSE_INPUT@
static bool render(u8*nd,float*pose,int cnt,wipe::SteelAnchor* wipeSteel=nullptr){
 const SwordPoseInput jobSword{};
@ACTIVITY@
@OWNER@
 const int j=sp.joint,gb=sp.gameBlade;
 const bool sheathMoved=false; // This fixture leaves the optional carried scabbard at the hip.
 static uint16_t sub[512];
@MOVE@
@NATIVE_MODE@
@SHEATHED@
@GATE@
@GAP@
@BLADE@
 // Exercise the real native637 placement after a synthetic90-degree final
 // controller/fist transform. Palm calibration math is outside this change.
 const fing::Aff delta{{0,-1,0,1,0,0,0,0,1},{10,20,30}};
 const auto Pb=fing::fromPose(pose+size_t(b)*16);fing::Aff PbI{};
 if(!fing::inv(Pb,PbI))return false;
 const auto Mt=fing::mul(delta,Pb);
 const auto publishContact=[](int){};const auto fitReturnHand=[](){return false;};
@NATIVE_WRITE@
 return moveSub(b,delta);
}
static void check(bool v,const char*s){if(!v){fprintf(stderr,"FAIL %s\n",s);std::exit(1);}}
static void setup(){
 current.epoch++;current.joints=655;publication={};publication.owner=current;
 publicationIndex=0;parState=1;kChild=592;homeOk=1;gameDrawn=0;parkOk=true;activity=false;
 node=hero=(u8*)current.model;nJ=655;rigKind=655;prologue_targeting_game::lesson=0;g_simTicks=1;katanaShared.publish({},-1,false,false,0);
 for(int i=0;i<655;++i){parents[i]=-1;for(int k=0;k<16;++k)pose[i*16+k]=k%5==0?1.f:0.f;}
 parents[592]=591;parents[593]=592;parents[638]=637;now+=4000;
}
// What the game tick thread publishes each tick (katana_gadget.h): the katana gadget and the joint it rides.
static void seenOn(int joint,bool armed=false,bool forced=false){
 katana_gadget::Seen seen;seen.entity=0x2000;seen.why=katana_gadget::Found;seen.joint=joint;katanaShared.publish(seen,joint,armed,forced,g_simTicks.load());
}
static void attach(u8*nd){
 node=hero=nd;current.model=(uintptr_t)nd;publication.owner=current;prologue_targeting_game::lesson=17;seenOn(637);
}
static void unchanged(const float*before){check(!memcmp(before,pose,sizeof pose),"refusal leaves every native pose unchanged");}
int main(){
 u8 dummy{};float before[655*16];
 setup();memcpy(before,pose,sizeof pose);
 // 22 Nov audit: the adult katana is no longer withheld for good while the game's own blade is away (the owner's
 // 14:53 run: an empty hand). The hip keeps it for the 3 s gap, then it shows in the hand as before the guard.
 check(!render(&dummy,pose,655),"adult katana stays on the hip while the 3 s gap runs");unchanged(before);
 now+=2999;check(!render(&dummy,pose,655),"adult katana waits the whole gap");unchanged(before);
 now++;check(render(&dummy,pose,655)&&pose[592*16+12]==10,"after 3 s without the native blade the katana shows in the hand");
 check(!gameDrawn&&publication.state==sword::S_DRAWN,"visual guard does not forge native state or drop physical hold");
 setup();publication.blade=591;memcpy(before,pose,sizeof pose);
 check(!render(&dummy,pose,655),"whole katana also waits the gap");unchanged(before);now+=60000;check(render(&dummy,pose,655)&&pose[591*16+12]==10,"whole katana shows after the gap");
 setup();publication.blade=-1;check(!render(&dummy,pose,655),"missing blade cannot fall back to parent591");
 setup();homeOk=0;gameDrawn=1;check(render(&dummy,pose,655)&&pose[592*16+12]==10,"before the native home is calibrated the katana shows at once (no gap to wait for)");
 setup();publication.gameBlade=-1;check(render(&dummy,pose,655)&&pose[592*16+12]==10,"with no native blade joint the katana shows at once");
 setup();publication.blade=600;memcpy(before,pose,sizeof pose);
 check(!render(&dummy,pose,655),"custom topology retains prior delay");unchanged(before);
 now+=2999;check(!render(&dummy,pose,655),"custom topology waits full old interval");now++;
 check(render(&dummy,pose,655)&&pose[600*16+12]==10,"custom delayed fallback preserved");
 setup();parents[592]=590;memcpy(before,pose,sizeof pose);
 check(!render(&dummy,pose,655),"wrong parent cannot prove separate mesh");unchanged(before);
 setup();kChild=590;check(!render(&dummy,pose,655),"discovery mismatch cannot authorize combined mesh");
 setup();current.joints=654;publication.owner=current;check(!render(&dummy,pose,654),"unknown rig keeps delay");
 setup();activity=true;memcpy(before,pose,sizeof pose);check(!render(&dummy,pose,655),"native activity owns sword");unchanged(before);
 setup();publication.owner.epoch--;check(!render(&dummy,pose,655),"stale scene publication refused");
 setup();publication.owner.model++;check(!render(&dummy,pose,655),"other actor publication refused");
 setup();publicationIndex=-1;check(!render(&dummy,pose,655),"missing publication refused");
 setup();publication.state=sword::S_SHEATHED;check(!render(&dummy,pose,655),"physical sheathed pose unaffected");
 setup();parState=0;check(!render(&dummy,pose,655),"unvalidated parent table refused");
 setup();current.joints=634;publication.owner=current;parents[0]=-1;parents[9]=8;parents[15]=14;parents[78]=15;parents[582]=4;parents[583]=582;parents[616]=0;parents[633]=632;
 check(!render(&dummy,pose,634),"young Jin remains on dedicated held-item path");
 setup();gameDrawn=1;memcpy(before,pose,sizeof pose);const auto savedHome=homeX;
 check(render(&dummy,pose,655),"ready separate native blade still follows hand");
 check(pose[637*16+12]==9.5f&&pose[637*16+13]==20.25f&&pose[637*16+14]==30.75f,"native home calibration applied through final transform");
 check(pose[637*16]==0&&pose[637*16+1]==1&&pose[637*16+4]==-1,"native blade orientation follows final transform");
 check(!memcmp(pose+637*16,pose+638*16,64),"native attached child follows blade");
 for(int i=0;i<655;++i)if(i!=637&&i!=638)check(!memcmp(before+i*16,pose+i*16,64),"native blade path leaves hip sheath and body intact");
 check(!memcmp(&savedHome,&homeX,sizeof homeX),"saved adult calibration unchanged");
 // 22 Nov, third headset run: the native blade joint is placed by where the katana model IS - the joint its gadget rides,
 // found by the tick thread - not only by the game's pose. In the frozen lesson (no pose job, nothing to read the pose
 // from) and after it (the game left the draw unanswered and the mod hung the katana on the hand joint). The sheath stays.
 setup();attach(&dummy);memcpy(before,pose,sizeof pose);
 check(frozenLessonBlade(&dummy,655,637),"the lesson's blade is the published katana on the hand joint");
 check(!requestsNativeDraw(),"real native blade in exact lesson avoids redundant draw chord");
 check(render(&dummy,pose,655),"frozen lesson native blade follows controller without forged gameDrawn");
 check(!gameDrawn&&pose[637*16+12]==9.5f,"native drawn state untouched and existing calibration retained");
 for(int i=0;i<655;++i)if(i!=637&&i!=638)check(!memcmp(before+i*16,pose+i*16,64),"scoped recovery leaves combined hip sheath/body unchanged");
 // After the lesson: no lesson, the game's pose says "away", the katana gadget hung on the hand joint by the mod.
 setup();attach(&dummy);prologue_targeting_game::lesson=0;seenOn(637,false,true);memcpy(before,pose,sizeof pose);
 check(!frozenLessonBlade(&dummy,655,637)&&requestsNativeDraw(),"outside the lesson the game is still asked to draw");
 katanaShared.forced=1;
 check(requestsNativeDraw()&&!requestsNativeDraw(10000,true),"first native draw stays eligible, recovered blade avoids repeated toggles");
 katanaShared.forced=0;
 check(requestsNativeDraw(10000,true),"native attachment outside a lesson retains its ordinary readiness path");
 check(requestsNativeDraw(10050)&&requestsNativeDraw(10151),"disabled VR blade clean never delays normal redraw");
 vrin::gwFreezeView=1;check(!requestsNativeDraw(),"30 Nov: no draw request while the game aims a ghost weapon (it would switch the game to the bow)");vrin::gwFreezeView=0;check(requestsNativeDraw(),"... and again once the aim is over");
 check(render(&dummy,pose,655)&&pose[637*16+12]==9.5f&&!gameDrawn,"katana on the hand joint: the blade joint goes to the hand, no game state forged");
 for(int i=0;i<655;++i)if(i!=637&&i!=638)check(!memcmp(before+i*16,pose+i*16,64),"the hip joints (the scabbard) are never moved for it");
 // One tick before the mod hangs it there, joint 637 is already placed (armed): never a frame at the parking place.
 setup();attach(&dummy);prologue_targeting_game::lesson=0;seenOn(592,true);
 check(render(&dummy,pose,655)&&pose[637*16+12]==9.5f,"armed: joint 637 placed a tick ahead");
 for(int negative=0;negative<7;++negative){setup();attach(&dummy);prologue_targeting_game::lesson=negative<5?0:17;memcpy(before,pose,sizeof pose);
   switch(negative){
   case 0:seenOn(592);break;                                        // the katana rides the hip: joint 637 carries nothing
   case 1:katanaShared.publish({},637,true,true,g_simTicks.load());break;   // the search failed this tick
   case 2:g_simTicks=g_simTicks.load()+4;break;                     // an observation four ticks old
   case 3:node=hero=&dummy+1;break;                                 // not the hero the pose belongs to
   case 4:parState=0;break;
   case 5:seenOn(592);break;                                        // in the lesson too: the gadget's joint decides
   case 6:homeOk=0;break;}
   if(negative==6){check(render(&dummy,pose,655)&&!memcmp(before+637*16,pose+637*16,64),"uncalibrated: the katana shows, the native blade joint is not placed");}
   else{check(!render(&dummy,pose,655),"katana not on the hand joint / stale / other hero: no native placement");unchanged(before);}
   if(negative!=6)check(requestsNativeDraw(),"the normal native draw request stays available");
 }
 setup();attach(&dummy);publication.state=sword::S_SHEATHED;
 check(render(&dummy,pose,655)&&pose[637*16+12]==.25f&&pose[637*16+13]==.5f&&pose[637*16+14]==.75f,"physical sheathed state places native blade at calibrated home, not controller transform");
 puts("PASS adult katana gap/native637 writer: hip for 3 s then in the hand, ready blade calibrated position/rotation intact, custom delay, child/epoch/activity negatives");
}
'''
for key,val in {'ACTIVITY':activity,'OWNER':owner,'GATE':gate,'SHEATHED':sheathed,'GAP':gap,'MOVE':move,'BLADE':blade,'NATIVE_MODE':native_mode,'NATIVE_WRITE':native_write,'LESSON':lesson,'CHORD':chord}.items():code=code.replace('@'+key+'@',val)
code=code.replace('@POSE_INPUT@',pose_input)
out=a.output;out.mkdir(parents=True,exist_ok=True)
cpp=out/'test.cpp';exe=out/'test.exe';cpp.write_text(code)
compiler=a.compiler/'clang++.exe' if a.compiler.is_dir() else a.compiler
subprocess.run([str(compiler),'-std=c++17','-O2','-static','-I',str(root/'mod/src'),str(cpp),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)
