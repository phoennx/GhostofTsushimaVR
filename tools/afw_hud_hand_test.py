"""Verify AFW body/head wrist placement and short overlay read contention using production HUD code."""
import argparse
import subprocess
from pathlib import Path
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler',type=Path,required=True)
p.add_argument('--out',type=Path,required=True)
a=p.parse_args()
root=Path(__file__).resolve().parents[1]
src=root/'mod/src'
a.out.mkdir(parents=True,exist_ok=True)
cc=a.compiler/'clang++.exe' if a.compiler.is_dir() else a.compiler
overlay=(src/'xroverlay.h').read_text()
host=(src/'host.cpp').read_text()
assert 'afwInteractive && !(uiFlags&(GV_UI_INTACT|GV_UI_FULL)),(u32)imageEpoch' in host
assert 'afwInteractive && !practiceTitle,(u32)imageEpoch,displayOrigin' in host
def part(t,start,end):
    i=t.index(start)
    return t[i:t.index(end,i)]
state=part(overlay,'struct St {','static bool init()')
request=part(overlay,'static bool wantDraw(', 'static u64 pendingSig')
signature=part(overlay,'static u64 sigOf(', '// quad facing the viewer:')
t=r'''
#include <cwchar>
#include <cassert>
#include <initializer_list>
#include <atomic>
#include <cstring>
#include <cstdio>
#include <cmath>
#include <openxr/openxr.h>
#include "gotvr_shared.h"
#include "scripted_activity.h"
using u32=uint32_t;using u64=uint64_t;
static GvShared storage{},*S=&storage;
struct Chain{};static void logf(const char*,...){}
static u64 mockNow=10000;
#define GetTickCount64() (::mockNow)
#include "xrwrist.h"
namespace ov {
''' + state + r'''
static bool init(){return true;}
''' + request + signature + r'''
}
XrPosef head{};bool useAfw=true;
static float distance(XrPosef p,XrPosef q){
    const float x=p.position.x-q.position.x,y=p.position.y-q.position.y,z=p.position.z-q.position.z;
    return sqrtf(x*x+y*y+z*z);
}
static float rotation(XrPosef p,XrPosef q){
    const auto& a=p.orientation;const auto& b=q.orientation;
    float dot=fabsf(a.x*b.x+a.y*b.y+a.z*b.z+a.w*b.w);
    return 114.59156f*acosf(fminf(dot,1.f));
}
static XrPosef frame(float x,float y,float z,bool busy=false){
    auto &h=S->hand[0];
    S->armLocalOrigin=S->hostRecenterSeq;
    S->armSeq=busy ? 1 : 2; S->armOk=1;
    float a[]={x,y,z};
    for(int i=0;i<3;++i){
        S->armWristD[i]=.05f*a[i];
        S->armElbowD[i]=.34f*a[i];
    }
    wrist::decide(head,true,2280,2432,useAfw,7);
    return wrist::pose;
}
static void active(bool afw,u32 epoch=7){wrist::decide(head,true,2280,2432,afw,epoch);}
static void handover(){
    auto& h=S->hand[0];const auto valid=frame(-.8f,0.f,.6f);
    ++mockNow;
    S->armSeq=1;S->armWristD[0]=1.7f;h.grip.p[0]+=.05f;active(true);
    XrPosef translated=valid;translated.position.x+=.05f;
    assert(distance(translated,wrist::pose)<1e-6f); // live grip, last relative offsets
    mockNow+=24;active(true);assert(distance(translated,wrist::pose)<1e-6f);
    ++mockNow;active(true);assert(distance(translated,wrist::pose)>.05f && !wrist::afwArm.valid);
    h.grip.p[0]-=.05f;
    for(int reason=0;reason<7;++reason){
        ++mockNow;
        frame(-.8f,0.f,.6f);assert(wrist::afwArm.valid);
        S->armSeq=1;
        if(reason==0){S->armSeq=2;S->armOk=0;} // explicit loss
        if(reason==1){S->armSeq=2;S->armLocalOrigin=99;}
        if(reason==2)++S->hostRecenterSeq;
        if(reason==3)S->inSeq=1;
        if(reason==4)S->inActive=0;
        active(reason!=5,reason==6?8:7);
        assert(!wrist::afwArm.valid);
        S->inSeq=0;S->inActive=1;S->hostRecenterSeq=7;
    }
    // The existing gesture enters only at the head with a deliberate press.
    const float home[3]={-.3f,1.2f,-.4f};
    frame(-.8f,0.f,.6f);assert(!wrist::headNow && wrist::shownNow);
    h.grip.p[0]=-.1f;h.grip.p[1]=head.position.y;h.grip.p[2]=-.08f;
    active(true);assert(!wrist::headNow);
    h.trigger=.8f;active(true);assert(wrist::headNow && !wrist::shownNow && !wrist::cutNow);
    h.trigger=0;active(true);assert(wrist::headNow);
    memcpy(h.grip.p,home,12);active(true);
    assert(!wrist::headNow && wrist::shownNow && wrist::cutNow);
}
static void text(){
    constexpr u32 hint=scripted_activity::readFromRight|scripted_activity::Bamboo;
    int checks=0;
    for(int rate:{60,72,75,80,90,100,120,135,144,165,240}){
        for(int reason=0;reason<9;++reason){
            const u64 t=1000+100*checks;
            S->ovActivity=hint;S->ovWheelOpen=0;S->ovSeq=2;
            ov::wantDraw(t,nullptr,true,7,3);ov::sigDrawn=ov::sigOf(t);
            ov::haveImage=ov::stripImage=true;
            S->ovSeq=3;
            const u64 next=t+1000/rate;
            if(reason==0){
                for(u64 at=next;at<t+42;at+=1000/rate){
                    assert(!ov::wantDraw(at,nullptr,true,7,3));
                    assert(bool(ov::cur.activity)==(at<=t+25));
                }
            }else{
                if(reason==1){S->ovActivity=0;S->ovSeq=4;}
                if(reason==2){S->ovWheelOpen=1;S->ovSeq=4;}
                if(reason==3)ov::haveImage=false;
                if(reason==4)ov::stripImage=false;
                ov::St practice{};practice.wheelOpen=1;
                ov::wantDraw(next,reason==5?&practice:nullptr,reason!=6,reason==7?8:7,reason==8?4:3);
                assert(!ov::cur.activity);
                if(reason==2 || reason==5)assert(ov::cur.wheelOpen);
            }
            ++checks;
        }
    }
    printf("PASS %d activity hint races, elapsed-time expiry, explicit hide, wheel, practice, mode, epoch and LOCAL origin resets\n",checks);
}
static void sweep(){
    float maxSide=0.f,maxTurn=0.f,maxAngle=0.f;
    int samples=0;
    for(int hz:{60,72,75,80,90,100,120,135,144,165,240}){
        for(int sign:{-1,1})for(float side:{.07f,-.07f,.0f,.18f})for(float out:{.0f,.045f,-.035f}){
            wrist::sideM=side;wrist::outM=out;
            for(int i=0;i<hz;++i){
                ++samples;mockNow=100000+samples*1000/hz;
                const float z=(i&1)?.0001f:-.0001f;
                const auto a=frame(sign*sqrtf(1.f-z*z),0,z),b=frame(sign*sqrtf(1.f-z*z),0,-z);
                maxSide=fmaxf(maxSide,distance(a,b));
                auto& h=S->hand[0];const auto p=a.position;
                const float x=p.x-h.grip.p[0]-.15f*sign*sqrtf(1.f-z*z),y=p.y-h.grip.p[1],zz=p.z-h.grip.p[2]-.15f*z;
                assert(fabsf(x*x+y*y+zz*zz-(side*side+out*out))<1e-6f);
                const float v=.92f+((i&1)?1.f:-1.f)*.00001f,w=1.84f-v;
                const auto c=frame(sign*sqrtf(1-v*v),-sign*v,0),d=frame(sign*sqrtf(1-w*w),-sign*w,0);
                maxTurn=fmaxf(maxTurn,distance(c,d));maxAngle=fmaxf(maxAngle,rotation(c,d));
            }
        }
    }
    printf("PASS %d moving axes at 11 rates. Max side %.3f mm, vertical %.3f mm / %.3f deg. Calibrated radius preserved.\n",
           samples,1000*maxSide,1000*maxTurn,maxAngle);
    assert(maxSide<.0001f && maxTurn<.0005f && maxAngle<.2f);
    wrist::sideM=.07f;wrist::outM=.045f;
}
static void smooth(){
    constexpr float pi=3.141592654f;
    float maxMove=0,maxTurn=0;float badY=0,badA=0;
    for(int rev:{-1,1})for(int sign:{-1,1})for(int j=0;j<=72;++j){
        XrPosef prior{};
        for(int i=0;i<=2000;++i){
            const float y=sign*(.80f+.000099f*(rev<0?2000-i:i)),r=sqrtf(1.f-y*y);
            const float az=2*pi*j/72+.1f*i/2000;
            auto p=frame(cosf(az)*r,y,sinf(az)*r);
            if(i){
                auto step=distance(p,prior),angle=rotation(p,prior);
                if(step>maxMove){maxMove=step;badY=y;badA=az;}
                maxTurn=fmaxf(maxTurn,angle);
            }
            prior=p;
        }
    }
    assert(maxMove<.004f && maxTurn<.35f);
    printf("PASS 584000 continuous wrist steps. Maximum %.4f mm, %.4f deg, at y %.5f az %.5f.\n",maxMove*1000,maxTurn,badY,badA);
}
int main(){
    wrist::on=true;wrist::lockTop=1;wrist::fromAim=2;wrist::glanceOn=false;wrist::alongM=.15f;
    head.orientation.w=1;head.position.y=1.7f;
    S->afwOn=1;S->hostRecenterSeq=7;S->inActive=1;
    auto& h=S->hand[0];h.poseValid=5;h.grip.q[3]=1;
    h.grip.p[0]=-.3f;h.grip.p[1]=1.2f;h.grip.p[2]=-.4f;
    const float y1=.91999f,y2=.92001f;
    for(bool afw:{false,true}){
        useAfw=afw;
        const auto left=frame(1.f,0.f,-.0001f),right=frame(1.f,0.f,.0001f);
        const auto low=frame(sqrtf(1.f-y1*y1),y1,0),high=frame(sqrtf(1.f-y2*y2),y2,0);
        const auto good=frame(-.8f,0.f,.6f),busy=frame(-.8f,0.f,.6f,true);
        printf("%s side crossing %.3f mm. Vertical %.3f mm / %.3f degrees. Busy arm sample %.3f mm.\n",
           afw?"AFW":"Legacy",1000*distance(left,right),1000*distance(low,high),rotation(low,high),1000*distance(good,busy));
        if(afw)assert(distance(left,right)<.0001f && rotation(low,high)<.2f && distance(good,busy)<1e-6f);
        else assert(distance(left,right)>.13f && rotation(low,high)>90.f && distance(good,busy)>.10f);
    }
    handover();sweep();smooth();text();
}
'''
cpp=a.out/'afw_hud_hand.cpp'
cpp.write_text(t,encoding='utf-8')
exe=cpp.with_suffix('.exe')
subprocess.run([str(cc),'-std=c++17','-O2','-static','-I'+str(src),'-I'+str(root/'deps/openxr/include'),str(cpp),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)
