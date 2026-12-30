"""Exercise the mounted body and actual centre-eye handoff without loading a game."""
import argparse
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
ap = argparse.ArgumentParser()
ap.add_argument("--compiler", required=True, type=Path, help="llvm-mingw clang++.exe")
ap.add_argument("--out", type=Path, default=root / "build/ride-body")
args = ap.parse_args()
src = (root / "mod/src/gotvr.cpp").read_text(encoding="utf-8")


def block(start, end):
    i = src.index(start)
    return src[i:src.index(end, i)]


view = block("struct BodyView {", "struct ArmPub {")
read = block("static bool mountedEyeOwner(){", "static bool bodyCenterStep(")
capture = block("                        ap.bodyView.owner=", "\n                    }")
fit = block("                    if (ru.w>0.f && cnt==655", "                    rideLeanDeg =")
assert src.index("vlock.step(") < src.index(fit) < src.index("moved |= solveArms(", src.index(fit))
cpp = r"""
#define NOMINMAX
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <cmath>
#include "avatar_rig.h"
#include "body_eye_anchor.h"
#include "fingers.h"
#include "render_tracking.h"
#include "ride_body.h"
#include "fbik.h"
using u8=uint8_t;using u32=uint32_t;using u64=uint64_t;
static u64 nowMs=1000;
#define GetTickCount64() nowMs
static void logf(const char*,...){}
static bool g_playFlat=false,scripted=false,exitHave=false,manual=false,torso=true;
static bool g_rideUpright=true,g_rideNeckSpine=true,g_rideViewLock=true;
static std::atomic<int> apubIdx{0},rigKind{655},ridingNow{1},g_jinMode{15},g_afwAnchorHold{1},g_afw{0};
static std::atomic<u64> g_simTicks{100};
static bool activityBody(){return scripted;}
static bool torsoUnderEnabled(){return torso;}
static bool walkingEyeOwner(){return !ridingNow.load()&&g_jinMode.load()==1;}
static bool readable(const void*,size_t){return true;}
namespace vrin { static bool manualThird(){return manual;} static bool bowHeld=false; }
static SRWLOCK apubLock=SRWLOCK_INIT;
static struct {LONG theaterRecenter=10;} shared,*S=&shared;
static struct {float unitsPerM=100.f;}g_cfg;
static struct {float eyeFwdCm=3.f;bool shouldersUnderEyes=true;}g_fp;
static float g_nativeUnitsPerM=100.f;
static body_eye_anchor::Reference bodyEyeReference;
alignas(16) static u8 model[0x240];
static float *nr=(float*)(model+0x150);
static u32 poseEpoch=4;
static int cnt=655;
static u64 generation=9;
""" + view + """
static struct Publication{BodyView bodyView;} apub[1];
""" + read + r"""
namespace fp {
static u8 *node=model;static int nJ=655;
static avatar_rig::Owner rigOwner(u8 *p,int n){return {(uintptr_t)p,generation,n};}
using ::walkingEyeOwner;using ::mountedEyeOwner;
}
static void publish(const float *center,const float *gm,const float *earlyRoot,bool earlyPaired,float hdSnap,float turnSnap){
    struct {u32 epoch;}pk{poseEpoch};
    Publication &ap=apub[0];ap={};
""" + capture + r"""
}
static float pose[655*16],initial[655*16];
static int16_t parents[655];
static uint8_t spScratch[655];
static bool g_rideTorsoTurn=true,copied=false;
static float armFacingOffset=0,jobApplied=0;
static void place(float weight,float hold=0,float turn=0,int rideNeck=8) {
    const auto spineNow=fp::rigOwner(model,cnt);
    const float s=g_cfg.unitsPerM*.01f;
    bool spineMoved=false;armFacingOffset=0;
    struct {int target=11;}p;
    struct {int sh;}armsD[2]={{6},{7}};
    int c0=4,c1=5;
    struct {int joint[1]={2};}chain;
    struct {float w;}ru{weight};
    struct {float hold,turn;}jobViewTurn{hold,turn};
    u8 *nd=model;
""" + fit + r"""
}
using ride_body::Vec;
static int failures=0,cases=0,refusals=0,ahead=0;
static float maxRear=0,maxSide=0,maxYaw=0;
static void check(bool ok,const char *what) {
    if(!ok && ++failures<=8)std::printf("FAIL %s (sample %d)\n",what,cases);
}
static Vec pos(int j,const float *p=pose){return Vec(p+16*j+12);}
static void put(int i,int parent,Vec loc) {
    parents[i]=parent;float *m=pose+16*i;
    m[0]=m[5]=m[10]=m[15]=1;m[12]=loc.x;m[13]=loc.y;m[14]=loc.z;
}
static void toArray(Vec v,float *out){out[0]=v.x;out[1]=v.y;out[2]=v.z;}
static Vec up(0,0,1),f(1,0,0),l(0,1,0);
static void prepare(Vec axis,float yaw,Vec neck,float scale){
    std::fill_n(parents,655,int16_t(-1));std::fill_n(pose,655*16,0.f);
    up=axis;up.normalize();
    Vec north=Vec(1,0,0)-up*up.x;north.normalize();
    const Vec west=up.cross(north);
    f=north*std::cos(yaw)+west*std::sin(yaw);l=up.cross(f);
    nr[0]=north.x;nr[4]=north.y;nr[8]=north.z;
    nr[1]=west.x;nr[5]=west.y;nr[9]=west.z;
    nr[2]=up.x;nr[6]=up.y;nr[10]=up.z;
    nr[12]=44173;nr[13]=-367968;nr[14]=7519;nr[15]=1;
    // A synthetic upper body. The bind depth, neck, eye and bank in the
    // first case reproduce the measured free ride. The shoulder pose was
    // not logged and is modelled from the neutral skeleton.
    const Vec mid=neck-(up*9.f+f*2.3f-l)*scale;
    const Vec low=mid-up*(52.f*scale);
    put(0,-1,low-up*(9*scale));put(1,0,low-(up*20+l*9)*scale);
    put(2,0,low);put(3,2,mid-up*(13*scale));
    put(4,3,mid+(l*5+up*.6f)*scale);put(5,3,mid-(l*5+up*.6f)*scale);
    put(6,4,mid+l*(18*scale));put(7,5,mid-l*(18*scale));
    put(8,3,neck);put(9,0,low-(up*20-l*9)*scale);
    put(10,6,mid+(l*30+f*22)*scale);put(11,7,mid-(l*30+f*22)*scale);
    std::memcpy(initial,pose,sizeof pose);
    bodyEyeReference.valid=true;bodyEyeReference.behind=12.35f*scale;
    g_nativeUnitsPerM=scale*100;
}
static Vec world(Vec p){return Vec(nr+12)+Vec(
    nr[0]*p.x+nr[4]*p.y+nr[8]*p.z,nr[1]*p.x+nr[5]*p.y+nr[9]*p.z,nr[2]*p.x+nr[6]*p.y+nr[10]*p.z);}
static void verify(Vec eye,float scale){
    ++cases;
    if(((pos(6,initial)+pos(7,initial))*.5f-eye).dot(f)>0)++ahead;
    Vec mid=(pos(6)+pos(7))*.5f;
    const float rear=bodyEyeReference.behind+g_fp.eyeFwdCm*g_cfg.unitsPerM*.01f;
    maxRear=std::max(maxRear,std::fabs((mid-eye).dot(f)+rear)/scale);
    maxSide=std::max(maxSide,std::fabs((mid-eye).dot(l))/scale);
    Vec newF=(pos(4)-pos(5)).cross(up);newF.normalize();
    maxYaw=std::max(maxYaw,(newF-f).length());
    check((mid-eye).dot(f)<-9*scale,"shoulders behind eye");
    check((pos(8)-eye).dot(f)<-6*scale,"neck behind eye");
    for(int j:{0,1,9})check(!std::memcmp(initial+16*j,pose+16*j,64),"seat and legs unchanged");
    check((pos(2)-pos(2,initial)).length()<.002f,"waist stays planted");
    for(int j=1;j<12;++j) {
        const int k=parents[j];
        check(std::fabs((pos(j)-pos(k)).length()-(pos(j,initial)-pos(k,initial)).length())<.002f,"bone length");
    }
}
// Run the actual mounted pose block and both two-bone solves. A target on the
// midline is the difficult case: the bend has to stay outboard as the rider turns.
static void checkElbows(){
    int bent=0,oldInward=0;
    for(int deg=-225;deg<=225;++deg)for(float sc:{.75f,1.f,1.25f}){
        g_cfg.unitsPerM=100*sc;
        const float yaw=deg*.01745329252f;
        prepare({0,0,1},yaw,{0,0,150*sc},sc);
        jobApplied=.17f;
        place(1.f);
        float facing=jobApplied+armFacingOffset;
        check(std::cos(facing-yaw)>.99999f,"rider arms use the actual turned heading");
        for(int h=0;h<2;++h){
            const int sh=6+h,el=12+h,hand=14+h;
            const Vec outward=l*(h?-1.f:1.f),s=pos(sh);
            const Vec end=s+(f*38-outward*12-up*19)*sc;
            for(bool old:{true,false}){
                put(el,sh,s+(f*24-up*18)*sc);
                put(hand,el,s+(f*54-up*18)*sc);
                fbik::Arm arm{};
                arm.clav=4+h;arm.sh=sh;arm.el=el;arm.hand=hand;
                const int ids[]={arm.clav,sh,el,hand};
                for(int k=0;k<4;k++)arm.nSub[k]=fbik::subtree(parents,16,ids[k],arm.sub[k],fbik::MAXSUB);
                fbik::Target target{};toArray(end,target.pos);
                fbik::Params param;param.bodyYaw=old?0.f:facing;
                fbik::solveArm(pose,arm,h,target,1.f,param);
                const float out=(pos(el)-s).dot(outward)/sc;
                if(old){if(out<0)++oldInward;continue;}
                check(out>3.f,"elbow stays outside on a backward turn");
                check((pos(hand)-end).length()<.002f,"tracked wrist unchanged");
                ++bent;
            }
        }
    }
    check(oldInward>0,"previous horse-relative solve reproduces inward bend");
    std::printf("%d rider arm solves, %d inward in negative control\n",bent,oldInward);
    prepare({0,0,1},2.f,{0,0,150},1);
    auto unchanged=[](){place(1.f);check(armFacingOffset==0,"unowned heading unchanged");};
    copied=true;unchanged();copied=false;
    g_rideTorsoTurn=false;unchanged();g_rideTorsoTurn=true;
    manual=true;unchanged();manual=false;
    scripted=true;unchanged();scripted=false;
    place(0);check(armFacingOffset==0,"blend off retains previous policy");
    put(4,3,pos(5));unchanged();pose[4*16+12]=NAN;unchanged();
    jobApplied=0;g_cfg.unitsPerM=100.f;
}
int main(){
    checkElbows();
    prepare({-.14f,.15f,.98f},144*.01745329252f,{-4,5,150},1);
    const Vec logged(-1,-2,166);
    const float oldNeck=(pos(8)-logged).dot(f);
    const float oldMid=((pos(6)+pos(7))*.5f-logged).dot(f);
    check(oldNeck>9&&oldMid>6,"negative control reproduces camera behind rider");
    float center[16]{},gm[16]{};toArray(world(logged),center+12);
    publish(center,center,nr+12,true,0,0);place(1);verify(logged,1);
    std::printf("Banked 144-degree turn, modelled shoulders %.2f cm ahead -> %.2f cm behind\n",
                oldMid,(logged-(pos(6)+pos(7))*.5f).dot(f));
    for(float sc:{.75f,1.f,1.25f})for(int mode=0;mode<4;++mode)
    for(int deg=-270;deg<=270;deg+=15)for(float dz:{-24.f,0.f,32.f}){
        nowMs+=17;++g_simTicks;g_afw=mode==2;vrin::bowHeld=(deg%30)==0;
        g_cfg.unitsPerM=100*sc;g_afwAnchorHold=mode!=2;
        const float yaw=deg*.01745329252f;
        const Vec neck=Vec(5,-3,147)*sc;
        prepare({.35f*std::cos(yaw),.19f*std::sin(yaw),.92f},yaw,neck,sc);
        const Vec base=neck+(up*(15+dz)+f*2-l*3)*sc;
        const Vec head=base+(f*(6*std::sin(yaw))+l*(5*std::cos(yaw)))*sc;
        toArray(world(head),center+12);toArray(world(base),gm+12);
        const bool late=mode==3;
        publish(center,gm,late?nullptr:nr+12,mode<2,0,0);
        const auto retained=apub[0].bodyView;
        if(late){nowMs+=15;++g_simTicks;}
        nr[12]+=2;nr[13]-=4;nr[14]+=.75f;
        place(1);verify(head,sc);
        check(!std::memcmp(&retained,&apub[0].bodyView,sizeof retained),"eye publication stays unmodified");
    }
    check(maxRear<.10f&&maxSide<.10f&&maxYaw<.0001f,"horizontal clearance and heading throughout");
    // The retained anchor compensates only an explicit turn. A banked
    // model must stay registered across the wrap and a carried root.
    for(bool alternate:{false,true})for(bool hold:{false,true}){
        ++g_simTicks;nowMs+=24;g_afw=alternate;g_afwAnchorHold=hold;
        g_cfg.unitsPerM=100;
        const Vec neck(-5,2,146);
        prepare({-.19f,.15f,.97f},1.7f,neck,1);
        const Vec base=neck+up*14.f,point=world(base);
        toArray(point,gm+12);toArray(point+Vec(4,6,0),center+12);
        publish(center,gm,nr+12,!alternate,159,170);
        nr[12]-=7;nr[13]+=3;
        const float angle=(alternate&&!hold?54.f:30.f)*.01745329252f;
        const Vec horizontal(4*std::cos(angle)-6*std::sin(angle),4*std::sin(angle)+6*std::cos(angle),0);
        const Vec head=base+Vec(nr[0],nr[4],nr[8])*horizontal.x+Vec(nr[1],nr[5],nr[9])*horizontal.y;
        place(1,-147,-160);verify(head,1);
    }
    check(maxRear<.10f&&maxSide<.10f&&maxYaw<.0001f,"carried turns across yaw wrap");
    g_afw=0;g_cfg.unitsPerM=100.f;
    prepare({0,0,1},0,{0,0,145},1);
    toArray(world({1,0,160}),center+12);
    publish(center,center,nr+12,true,0,0);
    auto refuse=[&](float w=1.f,int neck=8){
        ++refusals;place(w,0,0,neck);check(!std::memcmp(initial,pose,sizeof pose),"out-of-scope pose unchanged");
        std::memcpy(pose,initial,sizeof pose);
    };
    refuse(0);refuse(1,11);
    place(.5f);
    const float half=((pos(6)+pos(7))*.5f).x;
    std::memcpy(pose,initial,sizeof pose);place(1.f);
    const float full=((pos(6)+pos(7))*.5f).x;
    check(std::fabs(half-(full-2.3f)*.5f)<.015f,"seat blend fades in once");
    place(1.f);
    check(std::fabs(((pos(6)+pos(7))*.5f).x-full)<.015f,"aligned pose does not creep");
    std::memcpy(pose,initial,sizeof pose);
    bodyEyeReference.valid=false;place(1.f);
    check(std::fabs(((pos(6)+pos(7))*.5f).x+16.f)<.02f,"safe default with no usable bind pose");
    bodyEyeReference.valid=true;std::memcpy(pose,initial,sizeof pose);
    // A deep physical lean has bounded reach, without translating the seat.
    toArray(world({-45,0,151}),center+12);publish(center,center,nr+12,true,0,0);place(1.f);
    const float back=((pos(6)+pos(7))*.5f).x;
    check(back<-24.f&&back>-29.f&&std::memcmp(initial,pose,2*64)==0,"bounded backward lean");
    std::memcpy(pose,initial,sizeof pose);
    toArray(world({1,0,160}),center+12);publish(center,center,nr+12,true,0,0);
    parents[7]=1;refuse();parents[7]=5;
    g_rideUpright=false;refuse();g_rideUpright=true;
    g_rideNeckSpine=false;refuse();g_rideNeckSpine=true;
    g_fp.shouldersUnderEyes=false;refuse();g_fp.shouldersUnderEyes=true;
    for(int m:{1,4,6,7,11,12,16,18,20}){g_jinMode=m;refuse();}g_jinMode=15;
    rigKind=634;refuse();rigKind=655;manual=true;refuse();manual=false;
    scripted=true;refuse();scripted=false;exitHave=true;refuse();exitHave=false;
    g_playFlat=true;refuse();g_playFlat=false;ridingNow=0;refuse();ridingNow=1;
    torso=false;refuse();torso=true;g_rideViewLock=false;refuse();g_rideViewLock=true;
    ++generation;refuse();--generation;++poseEpoch;refuse();--poseEpoch;
    ++shared.theaterRecenter;refuse();--shared.theaterRecenter;
    ++g_simTicks;refuse();
    publish(center,center,nullptr,false,0,0);++g_simTicks;nowMs+=101;refuse();
    publish(center,center,nullptr,false,0,0);++g_simTicks;nr[12]+=120;refuse();nr[12]-=120;
    g_jinMode=1;ridingNow=0;publish(center,center,nr+12,true,0,0);ridingNow=1;g_jinMode=15;refuse();
    center[12]=NAN;publish(center,center,nr+12,true,0,0);refuse();
    std::printf("%d seated poses (%d previously ahead), %d refusals, worst depth/side %.4f/%.4f cm, heading error %.6f, %d failures\n",
        cases,ahead,refusals,maxRear,maxSide,maxYaw,failures);
    return failures?1:0;
}
"""
args.out.mkdir(parents=True, exist_ok=True)
source = args.out / "ride.cpp"
exe = args.out / "ride.exe"
source.write_text(cpp, encoding="utf-8")
subprocess.run([args.compiler, "-std=c++17", "-O2", "-static", "-I" + str(root / "mod/src"),
                source, "-o", exe], check=True)
subprocess.run([exe], check=True)
