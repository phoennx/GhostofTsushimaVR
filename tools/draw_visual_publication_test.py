"""Exercise the actual sword/arm publication interleavings without a headset."""
import argparse
from pathlib import Path
import subprocess
import tempfile

root=Path(__file__).resolve().parents[1]
cli=argparse.ArgumentParser(description=__doc__)
cli.add_argument("--compiler",type=Path,required=True)
a=cli.parse_args()
s=(root/"mod/src/gotvr.cpp").read_text(encoding="utf8")
def between(first,last):
    p=s.index(first)
    return s[p:s.index(last,p)]
publish=between("static SwordPub spub[2]","// A scripted camera can suppress")
job=between("struct SwordPoseInput {","static bool swordApply(")
read=between("    ArmPub ap;\n    if(jobSword.index","    const float *N =")
phase=next(line for line in s.splitlines() if line.startswith("static inline bool tickSimulated("))
assert "fp::swordPublish(k, sp, &ap);" in s
# A simulated eye publishes before its arm slot is made current. Neither a
# second render nor a copy of an already solved palette should advance it.
def ordered(*parts):
    offset=0
    for part in parts:
        offset=s.index(part,offset)+len(part)
ordered("g_pairPhase = 0; g_zPhase = 0; g_simTicks++;","prepareEarlyPose(true);","runNativeGameTick();")
ordered("if (freeze) fp::hlock::frozenSet();","else g_simTicks++;","if(!freeze)prepareEarlyPose();","runNativeGameTick();")
ordered("static void publishTrackedBody(","tickSimulated(g_pairPhase, g_afw.load(), g_zPhase.load())",
        "swd::frame(ap);","fp::apub[k]=ap;","static void prepareEarlyPose(bool nativePair) {",
        "publishTrackedBody(pk,gm,hdSnap,turnSnap,o,compose,node+12,nativePair||alternatePair);",
        "render_tracking::earlyOwns(g_earlyPacket.frame,pk.frame,g_earlyNative)","publishTrackedBody(pk,gm,hdSnap,turnSnap,o,compose);")
ordered("const SwordPoseInput jobSword{};","solveArms(nd, pose, cnt, armFacing, poseFrame, &handTime,jobSword)",
        "swordApply(nd,pose,cnt,jobSword,wipeSample,","contacts::applyForView(","worldFromPose(",
        "const bool carriedMoved=replayCarriedScabbard(","copiedMoved|=contacts::applyForView(")
code=r'''
#include <windows.h>
#include <atomic>
#include <thread>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include "contact_stereo.h"
#include "render_tracking.h"
$phase
using u64=uint64_t;
using u32=uint32_t;
namespace sword { enum { S_SHEATHED=0,S_DRAWN=2,S_SHEATHING=3 }; }
struct ArmPub { long long sourceTime=0; int sourceRecenter=1; int ok[2]={1,1}; unsigned sourceGripMask=3; int marker=0; float yaw=0; };
struct SwordPub { long long drawSample=0; int sourceRecenter=1,state=sword::S_DRAWN,katOk=1; avatar_rig::Owner owner{100,1,655}; int marker=0;
    bool onHilt=false,carrySheath=false;unsigned carrySerial=0;struct {bool trackedValid=false;} carryMount; };
static std::atomic<u64> g_simTicks{10},rigEpoch{1};
static std::atomic<u32> g_renderEpoch{1};
static avatar_rig::Owner rigOwner(uintptr_t nd,int cnt){return {nd,rigEpoch.load(),cnt};}
static ArmPub apub[2]{};
static SRWLOCK apubLock=SRWLOCK_INIT;
static std::atomic<int> apubIdx{0};
$publish
$job
static bool arm(const SwordPoseInput& jobSword,int expected,uintptr_t nd=100,int cnt=655){
    $read
    return ap.marker==expected && ap.yaw==float(expected)*.03125f;
}
static void check(bool v,const char *label){if(!v){std::printf("FAIL %s\n",label);std::exit(1);}}
static void send(int i,long long time=1000,bool valid=true,int joints=655){
    ArmPub arms{}; arms.sourceTime=time; arms.marker=i; arms.yaw=float(i)*.03125f;
    arms.sourceGripMask=valid?3:1;
    SwordPub item{};item.drawSample=time;item.marker=i;item.owner.joints=joints;
    swordPublish(i&1,item,&arms);
}
int main(){
    // Two ticks can share a controller sample while the root moves/turns.
    // The old arm slot is deliberately populated with a different root.
    apub[0].marker=-1;apub[0].yaw=-.03125f;
    for(bool aer:{true,false})for(int i=0;i<500;i++){
        ++g_simTicks;send(i,1000+i/2);
        SwordPoseInput first{};
        check(tickSimulated(0,false,aer?-1:0),"simulated eye publishes");
        check(!tickSimulated(1,false,aer?-1:1),"partner eye must not republish");
        const u32 id=u32(-8)+u32(i)*2;
        check(render_tracking::earlyOwns(id,id+1,true) && !render_tracking::earlyOwns(id,id+2,true),"first pair only");
        check(arm(first,i),"job between sword and arm publications");
        for(int j=0;j<3;j++){
            check(contact_stereo::frozenView(aer,aer?-1:1),"partner eye");
            SwordPoseInput partner{};
            check(arm(partner,i),"duplicate skin and partner eye");
        }
        send(i+1,1000+i/2);apub[0].marker=i+1;apub[0].yaw=(i+1)*.03125f;
        check(arm(first,i),"next publication cannot tear job-local state");
    }
    apub[0].marker=-1;apub[0].yaw=-.03125f;
    send(9);check(arm(SwordPoseInput{},-1,222),"another owner's arm");
    ++g_simTicks;check(arm(SwordPoseInput{},9),"first pre-animation tick");
    ++g_simTicks;check(arm(SwordPoseInput{},-1),"expired tick");
    send(10);++g_renderEpoch;check(arm(SwordPoseInput{},-1),"world switch");
    send(11);++rigEpoch;check(arm(SwordPoseInput{},-1),"rig switch");--rigEpoch;
    send(12,1000,false);check(arm(SwordPoseInput{},-1),"missing grip");
    send(13,1000,true,634);check(arm(SwordPoseInput{},-1,100,634),"child still uses original arm path");
    send(14,0);check(arm(SwordPoseInput{},-1),"invalid time");
    { ArmPub arms{};arms.sourceTime=1000;arms.sourceRecenter=2;
      SwordPub sword{};sword.drawSample=1000;
      swordPublish(0,sword,&arms);check(arm(SwordPoseInput{},-1),"recenter between hand and object");
      arms.sourceRecenter=1;arms.sourceTime=1011;
      swordPublish(0,sword,&arms);check(arm(SwordPoseInput{},-1),"time mismatch");
      arms.sourceTime=1000;arms.ok[1]=0;
      swordPublish(0,sword,&arms);check(arm(SwordPoseInput{},-1),"missing wrist"); }
    { SwordPub held{};held.state=sword::S_SHEATHING;held.onHilt=true;held.katOk=0;
      ArmPub grip{};grip.marker=17;grip.yaw=17*.03125f;grip.sourceTime=788;grip.sourceGripMask=2;
      swordPublish(1,held,&grip);SwordPoseInput first{};
      check(arm(first,17)&&first.value.drawSample==0,"hip return pairs right wrist, separate draw clock");
      grip.marker=18;grip.yaw=18*.03125f;
      swordPublish(0,held,&grip);
      check(arm(first,17)&&arm(SwordPoseInput{},18),"same-time hip return uses same-tick arm");
      grip.sourceGripMask=1;swordPublish(0,held,&grip);
      check(arm(SwordPoseInput{},-1),"missing dominant hand during return");
      grip.sourceGripMask=2;held.onHilt=false;swordPublish(0,held,&grip);
      check(arm(SwordPoseInput{},-1),"released return never repins wrist");
    }
    send(15);SwordPub empty{};swordPublish(1,empty);check(arm(SwordPoseInput{},-1),"detached publish clears pair");
    { SwordPub held{};held.state=sword::S_SHEATHED;held.katOk=0;held.carrySheath=true;
      held.carrySerial=8;held.carryMount.trackedValid=true;
      ArmPub carrying{};carrying.marker=57;carrying.yaw=57*.03125f;carrying.sourceTime=334;
      carrying.sourceGripMask=1;
      swordPublish(1,held,&carrying);SwordPoseInput first{};
      check(arm(first,57)&&first.value.drawSample==0,"detached rail matches left hand without invoking draw easing");
      carrying.marker=58;carrying.yaw=58*.03125f;carrying.sourceGripMask=3;
      swordPublish(0,held,&carrying);
      check(arm(first,57)&&arm(SwordPoseInput{},58),"same-time moving carry publishes both hands atomically");
      carrying.sourceGripMask=2;swordPublish(1,held,&carrying);
      check(arm(SwordPoseInput{},-1),"missing left grip must not capture a held pose"); }
    send(16);
    std::atomic<bool> start{false};
    std::thread writer([&]{while(!start.load())std::this_thread::yield();for(int i=0;i<50000;i++)send(i);});
    start=true;
    for(int i=0;i<50000;i++){SwordPoseInput job{};check(arm(job,job.value.marker),"concurrent publication");}
    writer.join();
    std::puts("PASS: 50000 concurrent snapshots, 1000 modeled AER/native ticks, repeated samples, stale and unrelated fallback");
}
'''.replace("$publish",publish).replace("$job",job).replace("$read",read).replace("$phase",phase)
with tempfile.TemporaryDirectory(prefix="gotvr-draw-job-") as tmp:
    cpp=Path(tmp)/"job.cpp"
    exe=Path(tmp)/"job.exe"
    cpp.write_text(code,encoding="utf8")
    subprocess.run([a.compiler,"-DNOMINMAX","-std=c++17","-O2","-static","-I",root/"mod/src",cpp,"-o",exe],check=True)
    subprocess.run([exe],check=True)
