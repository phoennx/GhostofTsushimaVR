"""Run the actual body follow branch against synthetic OpenXR centre and eye poses."""
from pathlib import Path
import argparse
import subprocess
root = Path(__file__).resolve().parents[1]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler', type=Path, required=True)
p.add_argument('--source', type=Path, default=root / 'mod/src/gotvr.cpp')
args = p.parse_args()
source = args.source.read_text(encoding='utf-8')
a = source.index('    static float Hw =',source.index('static void bodyStep('))
b = source.index('    // Apply the existing turn rate in the world frame.',a)
branch = source[a:b]
limit = next(line for line in source.splitlines() if line.startswith('static float bodyStepTo('))
prefix=r'''
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <atomic>
#include <initializer_list>
#include "movement_policy.h"
#include "ride_upright.h"
using u64=uint64_t;
using u32=uint32_t;
constexpr float PI=3.14159265f,D=movement_policy::degrees;
struct Config {
    bool bodyFollow=true,bodyHead=true,bodyTurnInstant=true,bodyStillDown=true;
    bool bodySquareOnStop=true,bodyAlignOnLoad=false;
    float headDeadDeg=20,headDeadDownDeg=30,bodyTurnS=.35f,headTau=.08f,moveTau=.15f;
    float bodyMaxSpeed=30,bodyTurnSpeed=1440;
} g_fp;
namespace vrin {
struct {int moveHead=1;} cfg;
std::atomic<u64> turnSeq{0};
std::atomic<bool> moveYawOk{true};
std::atomic<float> moveYaw{0};
}
std::atomic<u32> g_manualBodyCenter{0},g_jinMode{1};
std::atomic<u64> bodyAlignUntil{0},bodyAlignWhy{0};
std::atomic<float> bodyYaw{0},headTurnAt{0},headPitchDeg{0},rideTwist{0};
std::atomic<bool> headTurnOk{true},ridingNow{false};
std::atomic<movement_policy::TorsoAim> torsoAim{};
bool refOk=true,headOk=true,headTurning=false,stopWasMoving=false,wide=false,nativePose=false;
float stopStill=0,moveOffDeg=0,headF[2]{1,0},refF[2]{1,0},bodyYawCur=0,bodyDeg=0,facingDeg=0,bodyTurnAt=0,nodeYawDeg=0;
int nodeYawAt=0,bodyTurnLive=0,lookDownNow=0;
int nNodeComp=0,nBodyAligned=0,nBodyFrames=0,nBodyTurnWith=0,nBodyFast=0,nBodyRiding=0;
int nDeadTurns=0,nSnapTurns=0,nStopTurns=0,nDownHeld=0;
constexpr int bodyAlignMs=500,g_rideTorsoMaxDeg=50,g_rideTorsoTurn=1;
bool activityBody(){return nativePose;}
bool soWide(){return wide;}
bool bowKnockNow(){return false;}
u64 GetTickCount64(){return 5000;}
#define logf(...) ((void)0)
'''
wrapper=r'''
static void step(bool wasActive,float dt,float sp,float nodeDeg=0,bool ride=false,bool trav=false) {
    const float U[3]={0,0,1},F[3]={cosf(nodeDeg/D),sinf(nodeDeg/D),0};
    float target=0; bool expo=false,alignNow=false;
'''
main=r'''
}
int failed=0, checks=0,hz=0;
float sp=0;
void check(bool ok,const char *why) {
    ++checks;
    if(!ok && ++failed<=25)printf("FAIL %s hz %d moving %.1f follow %d yaw %.2f\n",why,hz,sp,vrin::cfg.moveHead,bodyDeg);
}
float err(float yaw){return std::fabs(std::remainder(bodyDeg-yaw,360.f));}
movement_policy::Heading feet;
void look(float yaw,float pitch,float roll=0,float cant=0){
    const float a=yaw/D,p=pitch/D,r=roll/D;
    const float x=cosf(a),y=sinf(a),z=sinf(p),c=cosf(p),sr=sinf(r),cr=cosf(r);
    float m[12]={x*c,y*c,z,0,-y*cr-x*z*sr,x*cr-y*z*sr,c*sr,0,
                 y*sr-x*z*cr,-x*sr-y*z*cr,c*cr,0};
    const float eye=cant/D;
    feet.update(m[0]*cosf(eye)+m[4]*sinf(eye),m[1]*cosf(eye)+m[5]*sinf(eye),
                m[2]*cosf(eye)+m[6]*sinf(eye),headTurnAt.load(),0);
    headF[0]=cosf(feet.yaw/D);headF[1]=sinf(feet.yaw/D);
    headPitchDeg=pitch;
    torsoAim=movement_policy::TorsoAim::from(m);
}
void tick(float velocity){step(true,1.f/hz,velocity);}
void wait(float seconds){for(int i=0;i<int(seconds*hz);++i)tick(sp);}
void reset(float initial=0){
    feet.reset();g_fp={};wide=nativePose=false;stopWasMoving=headTurning=false;stopStill=0;
    headTurnAt=0;vrin::moveYaw=initial;vrin::moveYawOk=true;bodyYawCur=initial/D;
    look(initial,0);step(false,1.f/hz,0);wait(.35f);
}
void trial(){
    reset();look(25,-38);wait(.55f);
    check(err(0)<.05f,"held inside down threshold");
    look(25,-29);wait(.55f);check(err(0)<.05f,"hysteresis until -25");
    look(30,-60);wait(.45f);check(err(0)<.05f,"inclusive threshold");
    look(31,-60);tick(sp);check(bodyDeg>0&&bodyDeg<10,"eases past threshold with no snap");
    wait(.9f);check(err(31)<1.2f,"finish inside dead zone");
    const float after=bodyDeg;look(15,-42);wait(.8f);check(err(after)<.05f,"re-hold after settling");
    look(-15,-42);wait(.8f);check(err(-15)<1.2f,"opposite side");
    reset();look(26,-50);wait(.45f);look(26,-24);wait(1.4f);check(err(26)<2.1f,"release when looking up");
    reset();g_fp.headDeadDownDeg=67;look(-63,-45);wait(.7f);check(err(0)<.05f,"larger custom limit");
    look(-69,-47);wait(1.f);check(err(-69)<1.2f,"custom limit passed");
    reset();look(25,-45);wait(.3f);++g_manualBodyCenter;wait(.4f);check(err(25)<.6f,"explicit recenter");
    reset();look(-10,-45);wait(.5f);headTurnAt=45;++vrin::turnSeq;look(35,-45);wait(.4f);
    check(err(35)<.65f,"user snap once");
    reset();look(0,-90);wait(.1f);look(64,-90);wait(1.f);
    check(err(64)<1.2f && std::fabs(feet.yaw)<.001f,"over feet: torso turns, locomotion stays stable");
    reset();look(0,-80,0);wait(.1f);
    for(int i=0;i<hz;++i){look(0,-82+(i&1),2,(i%2)?12.f:-12.f);tick(sp);}
    check(err(0)<.01f,"canted eyes never alternate the torso");
    for(int i=0;i<hz;++i){look(120.f*i/hz,-83,2,(i%2)?12.f:-12.f);tick(sp);}
    look(120,-83);wait(1.f);check(err(120)<1.2f,"deep look past both shoulders");
    reset();look(0,-70);wait(.5f);
    for(int i=0;i<hz;++i){look(0,-70.f-32.f*i/hz);tick(sp);}
    check(err(0)<.05f,"through vertical with no 180 degree flip");
    look(64,-95);wait(1.f);check(err(64)<1.2f,"past vertical");
    reset();look(0,-47);wait(.5f);
    for(int i=0;i<2*hz;++i){
        const float a=360.f*i/hz;
        look(a,-65);tick(sp);
        check(err(a)<65,"continuous turns across wrap");
    }
    look(0,-65);wait(1.f);check(err(0)<1.2f,"settle after turning");
    reset();look(0,-48,30);wait(.5f);check(err(0)<.01f,"head roll alone");
    reset(168);look(-171,-50);wait(.7f);check(err(168)<.1f,"short way held across wrap");
    look(-135,-52);tick(sp);check(bodyDeg>168&&bodyDeg<179,"short way initiated");
    wait(1.f);check(err(-135)<1.2f,"short way finished");
    reset();wide=true;look(75,-55);wait(.45f);check(err(0)<.05f,"standoff");
    wide=false;nativePose=true;wait(.4f);check(err(0)<.05f,"scripted pose");
    nativePose=false;wait(1.f);check(err(75)<1.2f,"resume on foot");
    reset();look(25,-45);wait(.3f);
    for(int i=0;i<hz;++i)tick(i<hz/3?2.f:0.f);
    check(err(0)<.05f,"stop squaring suppressed inside hold");
    reset();look(80,-50);
    for(int i=0;i<hz;++i){
        if(i==hz/3)vrin::moveYaw=-45;
        const float before=bodyDeg;
        tick(((i/3)%2)?1.5f:.3f);
        check(bodyDeg>=before-.05f&&bodyDeg<81.f,"no discontinuity on speed change");
    }
    check(err(80)<1.2f&&vrin::moveYaw.load()==-45,"changing capture never steers view");
    reset();look(75,-50);wait(.6f);
    const float held=bodyDeg;
    look(15,-50);torsoAim={INFINITY,NAN};wait(.25f);
    check(err(held)<.05f,"do not turn from invalid sample");
    float invalid[12]={};
    torsoAim=movement_policy::TorsoAim::from(invalid);wait(.3f);
    check(err(held)<.05f,"degenerate centre holds");
    invalid[2]=NAN;
    torsoAim=movement_policy::TorsoAim::from(invalid);wait(.3f);
    check(err(held)<.05f,"non-finite centre holds");
    look(15,-50);wait(.9f);check(err(15)<1.2f,"tracked pose returns");
    reset();look(70,-60);step(true,1.f/hz,1,0,false,true);check(err(0)<.01f,"traversal");
    step(true,1.f/hz,2,0,true,false);check(err(0)<.01f,"riding");
    reset();g_fp.bodyAlignOnLoad=true;bodyAlignUntil=6000;
    look(12,-51);tick(sp);check(err(12)<.01f,"keep entry alignment");bodyAlignUntil=0;
    reset();g_fp.bodyStillDown=false;look(65,-43);wait(1.6f);
    check(err(65)<2.1f,"legacy opt-out");
}
int main(){
    for(int rate:{30,36,40,45,60,72,80,90,96,100,120,144,165,240}) {
        hz=rate;
        for(int mode:{0,1})for(float speed:{0.f,1.7f}){
            vrin::cfg.moveHead=mode;sp=speed;trial();
        }
    }
    printf("Down-look body follow, 14 rates, 2 movement policies, stationary and moving: %d checks, %d failures\n",checks,failed);
    return failed?1:0;
}
'''
out=root/'build/look_down_follow'
out.mkdir(parents=True,exist_ok=True)
cpp=out/'actual.cpp'
exe=out/'actual.exe'
cpp.write_text(prefix+'\n'+limit+'\n'+wrapper+branch+main,encoding='utf8')
compiler=args.compiler/'clang++.exe' if args.compiler.is_dir() else args.compiler
subprocess.run([str(compiler),'-std=c++17','-O2','-static','-I',str(args.source.parent),str(cpp),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)
