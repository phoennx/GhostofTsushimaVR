"""Exercise publication of measured, inferred and regained LOCAL left-hand poses."""
import argparse
from pathlib import Path
import subprocess

parser=argparse.ArgumentParser()
parser.add_argument("compiler",type=Path)
parser.add_argument("output",type=Path)
a=parser.parse_args()
root=Path(__file__).resolve().parents[1]
source=(root/"mod/src/gotvr.cpp").read_text(encoding="utf-8")
start=source.index("const bool carrying=h==0 && swd::carry::held;")
end=source.index("ap.w[h]=",start)
publish=source[start:end]
code=r'''
#include <cstdio>
#include "scabbard_tracking.h"
using LONG=int32_t;using u64=uint64_t;using u32=uint32_t;
struct GvPose {float q[4]{0,0,0,1},p[3]{};};
struct GvHand {GvPose grip;unsigned poseValid=0;};
struct {unsigned theaterRecenter=0;} shared,*S=&shared;
struct {bool stab=true;float stabMinHz=1.2f,stabBeta=10,stabRotMinHz=.9f,stabRotBeta=3,stabDeadMm=1.5f,stabDeadDeg=.25f;}g_fp;
namespace fp {
static int node=1,nJ=655,nSwingStab=0,stabLost[2]{},stabResets[stab::R_N]{},stabFiltered=0;
static u64 epoch=1;
static float stabSpeed[2]{};
static avatar_rig::Owner rigOwner(int,int count){return {uintptr_t(node),epoch,count};}
}
// The shared publication path also checks for a seated support hand.
// Keep that independent source off while checking the carried sheath.
static struct {bool ok[2]{};float w[2]{};} ap;
namespace swd {
static bool twoHand=false;
static struct {bool rightTracked=false,squeezeActive=false;float squeeze=0;} supportInput;
static bool swingStab(int){return false;}
namespace carry {
static bool held=true,visualReady=false,returningGrip=false;
static u64 serial=3;static scabbard_tracking::CarryInput<GvPose> tracking;
static void noteTracking(bool,bool,bool){}
}
}
static struct {unsigned epoch=1;bool flat=false;struct{bool valid=true;unsigned localOrigin=1;int64_t time=1000000000;}tracking;} pk;
struct Result {GvPose grip;bool shown,measured,source,returning;float weight;};
static int64_t seq=0;
static u64 wall=1000;static int64_t interval=11111111;
template<int CameraPath> static Result step(const GvPose &raw,unsigned flags=21,bool active=true,bool duplicate=false){
    const int h=0;const bool got=true,act=active;
    if(!duplicate){pk.tracking.time+=interval;wall+=u64(std::lround(double(interval)*1e-6));seq++;}
    static float tw[2]{};static u64 stamp=0;
    const u64 nowMs=wall;const float dt=stamp?std::min(.1f,float(nowMs-stamp)*.001f):0;
    stamp=nowMs;
    GvHand hd[2]{};hd[0].poseValid=flags;hd[0].grip=raw;
    const auto inputSample=seq,inputTime=pk.tracking.time;
    @PUBLISH@
    return {posedHand.grip,visible,usable,sourceMeasured,swd::carry::returningGrip,tw[0]};
}
static int failed=0;
static void check(bool ok,const char* reason){if(!ok){failed++;std::printf("FAIL %s\n",reason);}}
static GvPose local(float x,float angle=0){
    GvPose result;result.p[0]=x;result.q[2]=std::sin(angle/2);result.q[3]=std::cos(angle/2);return result;
}
int main(){
    auto raw=local(.1f);step<0>(raw);for(int i=0;i<30;i++)step<0>(raw);
    auto alternate=step<1>(local(44),0);
    check(alternate.shown&&!alternate.measured&&std::fabs(alternate.grip.p[0]-.1f)<.0001f,
          "late view retains the grip seeded by the early camera");
    check(alternate.weight>.999f,"late fallback retains the early wrist's fully held weight");
    step<0>(raw);
    ++pk.tracking.localOrigin;raw=local(.24f,.4f);
    auto observed=step<0>(raw);
    std::printf("reference-space change 14 cm/23 deg: first post-change grip error %.2f cm, %.2f deg\n",
                100*std::fabs(observed.grip.p[0]-raw.p[0]),57.29578f*stab::qangle(observed.grip.q,raw.q));
    check(observed.source&&!observed.returning&&std::fabs(observed.grip.p[0]-raw.p[0])<.0001f&&
          stab::qangle(observed.grip.q,raw.q)<.001f,"first measurement uses new coordinate system");
    for(int i=0;i<50;i++)observed=step<0>(raw);
    const float old=observed.grip.p[0];
    pk.tracking.valid=false;observed=step<0>(local(5),0,false);
    check(!observed.source&&!observed.shown,"no head or grip does not produce a spatial sample");
    pk.tracking.valid=true;raw=local(.60f,.7f);observed=step<1>(raw);
    std::printf("regain after full packet loss: first step %.2f cm\n",100*(observed.grip.p[0]-old));
    check(observed.shown&&observed.measured&&observed.returning&&!observed.source&&
          observed.grip.p[0]-old<.08f,"recover grip continuously after a missing complete packet");
    const auto repeated=step<0>(raw,21,true,true);
    check(!std::memcmp(&observed.grip,&repeated.grip,sizeof raw),"same packet reused without further motion");
    ++pk.tracking.localOrigin;
    observed=step<1>(local(33),1);
    check(!observed.shown&&!observed.source,"old room cannot fill in for an inferred pose after origin change");
    raw=local(.42f,.3f);observed=step<0>(raw);
    check(observed.source&&std::fabs(observed.grip.p[0]-.42f)<.0001f,"measured grip seeds new space after inferred input");
    fp::epoch++;raw=local(.32f,.1f);observed=step<0>(raw);
    check(observed.source&&std::fabs(observed.grip.p[0]-.32f)<.0001f,"reused avatar pointer cannot retain another generation's filter");
    auto invalid=local(.33f);invalid.q[3]=0;invalid.q[2]=0;
    observed=step<0>(invalid);
    check(observed.shown&&!observed.measured&&!observed.source,"smoothing cannot turn a malformed raw quaternion into a tracked squeeze");
    step<0>(raw);g_fp.stab=false;invalid.q[3]=2;
    observed=step<0>(invalid);
    check(observed.shown&&!observed.measured&&!observed.source,"invalid unsmoothed grip remains display-only");
    g_fp.stab=true;step<0>(raw);
    // Real timestamps, periodic host stalls and a noisy switch between the two
    // camera publication sites. Each minute includes a real origin change,
    // partial tracking, a full packet gap and a return to the ordinary hand.
    unsigned frames=0,duplicates=0,inferred=0,returns=0,spaceChanges=0;
    float biggestReturn=0;
    for(int hz:{38,55,72,90,120}){
        ++fp::epoch;interval=1000000000ll/hz;
        GvPose previous=local(0);bool previousShown=false;float base=0;
        for(int i=0;i<120*hz;++i){
            const unsigned phase=i%(7*hz);
            const float t=float(i)/hz;
            raw=local(base+.18f*std::sin(t),.7f*std::cos(.6f*t));
            const bool origin=(i>0&&i%(60*hz)==0);
            if(origin){++pk.tracking.localOrigin;raw.p[0]+=.18f;base+=.18f;++spaceChanges;}
            swd::carry::held=phase>=unsigned(hz/4);if(phase==unsigned(hz/4))++swd::carry::serial;
            const bool missing=phase>=unsigned(hz*2)&&phase<unsigned(hz*2+2);
            const bool guessed=phase>=unsigned(hz*3)&&phase<unsigned(4*hz);
            const bool quiet=phase>=unsigned(hz*5)&&phase<unsigned(hz*5+5);
            pk.tracking.valid=!missing;
            const unsigned flags=missing?0:guessed?1:21;
            auto out=(i%11<3)?step<1>(raw,flags,!missing):step<0>(raw,flags,!missing);
            if(missing)check(!out.shown&&!out.source,"no spatial rendering from a missing tracking packet");
            if(guessed&&swd::carry::held){
                check(out.shown&&!out.measured&&!out.source,"inferred tracked hand remains purely visual");++inferred;
                if(previousShown)check(std::fabs(out.grip.p[0]-previous.p[0])<.0001f,"inference retains the unchanged LOCAL grip");
            }
            if(out.returning&&previousShown){
                const float distance=std::fabs(out.grip.p[0]-previous.p[0]);biggestReturn=std::max(biggestReturn,distance);
                check(distance<=3.5f*std::min(.025f,1.f/hz)+.001f,"each measured return respects speed bound");++returns;
            }
            if(quiet){
                const auto same=(i%11<3)?step<0>(raw,flags,true,true):step<1>(raw,flags,true,true);
                check(same.shown&&out.shown&&!std::memcmp(&same.grip,&out.grip,sizeof raw)&&same.weight==out.weight,
                      "partner consumes identical pose and arm weight");
                ++duplicates;
            }
            previous=out.grip;previousShown=out.shown;++frames;
        }
    }
    std::printf("%u alternating-camera frames, %u duplicate pairs, %u inferred, %u returning, %u changed reference spaces; maximum measured recovery step %.2f cm\n",
                frames,duplicates,inferred,returns,spaceChanges,biggestReturn*100);
    swd::carry::held=false;pk.tracking.valid=true;
    observed=step<0>(local(.28f),1);check(observed.shown&&observed.measured,"ordinary hand keeps valid inferred rendering");
    observed=step<0>(local(.28f),0);check(!observed.shown&&!observed.measured,"ordinary missing pose retains prior fade behavior");
    std::printf("tracking publication: %d failures\n",failed);return failed?1:0;
}
'''
a.output.mkdir(parents=True,exist_ok=True)
file=a.output/"carried_tracking.cpp";exe=a.output/"carried_tracking.exe"
file.write_text(code.replace("@PUBLISH@",publish))
subprocess.run([str(a.compiler),"-std=c++17","-O2","-static","-I",str(root/"mod/src"),str(file),"-o",str(exe)],check=True)
subprocess.run([str(exe)],check=True)
