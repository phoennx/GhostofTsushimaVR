"""Exercise the actual AFW producer phase, physical eye and live host mode without XR."""
import argparse
from pathlib import Path
import subprocess

root=Path(__file__).resolve().parents[1]
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--compiler',type=Path,required=True)
parser.add_argument('--output',type=Path,required=True)
args=parser.parse_args()
args.output.mkdir(parents=True,exist_ok=True)
src=root/'mod/src'
game=(src/'gotvr.cpp').read_text(encoding='utf8')
host=(src/'host.cpp').read_text(encoding='utf8')

def block(s,a,b):
    i=s.index(a)
    return s[i:s.index(b,i)]

def line(s,needle):
    return next(l for l in s.splitlines() if needle in l)

tick=block(game,'    const bool freeze = g_pairPhase','    float *clk = ')
after=line(game,'g_pairPhase ^ 1;')
swap=block(game,'        const int effectiveSwap=', '        p.tracking=g_pairSample.tracking;')
hostfixed=block(host,'        const bool fixedEye =','        // 0.18.50')
assert 'const bool fixed=S->afwOn && (S->afwDebug&16);' in (src/'spectator_host.h').read_text()
assert 'afw_input::history(sa,so,lateContext.fixedEye)' in host
context=line(host,'Context lateContext{')
settings=block(game,'    u32 settings[12]=','    if(haveSettings && memcmp(previous,settings')
front=r'''
#include "afw_input.h"
#include "afw_late_pick.h"
#include "afwmath.h"
#include <atomic>
#include <cstdio>
#include <cassert>
using u32=uint32_t;
GvShared shared,*S=&shared;
std::atomic<int> g_afw{},g_afwDepth{},g_afwLateOff{},g_afwDebug{},g_eyeSwap{},g_hdSameEyes{};
int g_afwFixedEye=1,g_pairPhase=0,g_flatCut=0,g_eyeSwapLatched=0;
float g_afwAgree=0.03f,g_levelMarginDeg=0,g_fovMarginDeg=0;
bool g_levelRoll=false,g_afwUnion=true;
struct Config{int xr=4,headPos=1;float unitsPerM=1;}g_cfg;
static bool hostFresh(){return true;}
struct Record{bool valid;u32 epoch,imgFlags;uint64_t fence;} pick[2]{};
struct Pair{GvPose e[2]{};float f[2][4]{};}g_pairSample;
struct Packet{bool afwRender=false,nativePair=false,flat=false;int eye=0,phase=0;GvPose pose;float fov[4];}g_cur;
int host(bool configured,bool duringWait=false) {
 const int g_afwFixedEye=configured;
 const u32 texGen=1,imageEpoch=1,displayOrigin=0;
 u32 waitedTicket=42;
 if(duringWait)S->afwDebug^=16;
'''+context+r'''
 if(duringWait)S->afwDebug^=16;
'''+hostfixed+r'''
 assert(lateContext.fixedEye==bool(S->afwDebug&16));
 assert(waitedTicket==(duringWait?0u:42u));
 return afw_input::source(pick,1,fixedEye);
}
u32 sig(){
'''+settings+r'''
 return settings[4];
}
int step(bool afw,bool fixed,int swap,bool switchDuring=false) {
 S->afwOn=g_afw=afw;g_afwFixedEye=fixed;g_eyeSwap=swap;
 g_afwDepth=0;g_afwLateOff=1;g_afwDebug=3;
'''+tick+r'''
 assert((S->afwDebug&15)==15);
 if(switchDuring)g_afwFixedEye=!g_afwFixedEye;
 auto& p=g_cur;p.afwRender=afw;
 g_pairSample.e[0].p[0]=-.03f;g_pairSample.e[1].p[0]=.03f;
 g_pairSample.f[0][0]=-.8f;g_pairSample.f[1][0]=-.5f;
'''+swap+r'''
 assert(p.pose.p[0]==g_pairSample.e[e].p[0]&&p.fov[0]==g_pairSample.f[e][0]);
 assert(g_eyeSwap.load()==swap);
 static uint64_t fence=0;
 pick[e]={true,1,0,++fence};
'''+after+r'''
 return p.eye;
}
'''
cpp=front+r'''
int main(){
 S->imagesOk=1;
 int bad=0,sticky=0,disabled=0;
 for(int swap=0;swap<2;swap++)for(int phase=0;phase<2;phase++)for(int cfg=0;cfg<2;cfg++){
    g_eyeSwapLatched=swap;g_pairPhase=phase;
    for(int i=0;i<4;i++){
       int e=step(false,true,swap);
       assert(e==((phase+i+swap)&1));disabled++;
    }
    for(int i=0;i<5;i++){
       int e=step(true,true,swap,i==2);
       if(e!=0||g_cur.phase||host(cfg)!=0||host(cfg,true)!=0||afw::obOtherEye(e,true)!=1)++bad;
    }
    for(int i=0;i<6;i++){
       int e=step(true,false,swap);
       if(e!=((i+swap)&1)||host(cfg)!=e||host(cfg,true)!=e)++sticky;
    }
 }
 printf("AFW disabled unchanged %d/32, fixed conflicts %d/40, alternating conflicts after exit %d/48\n",disabled,bad,sticky);
 assert(!bad&&!sticky);
 g_eyeSwapLatched=0;g_pairPhase=1;
 step(true,false,0);const auto normal=sig();
 step(true,true,0);assert(sig()!=normal);
 step(true,true,1);assert(g_eyeSwapLatched==0);
 step(true,false,1);assert(g_eyeSwapLatched==1&&sig()!=normal);
 step(true,false,0);assert(g_eyeSwapLatched==1); // no half-pair swap
 step(true,false,0);assert(g_eyeSwapLatched==0&&sig()==normal);
}
'''
p=args.output/'afw_fixed_eye_test'
p.with_suffix('.cpp').write_text(cpp,encoding='utf8')
subprocess.run([args.compiler,'-std=c++17','-O2','-static','-I'+str(src),p.with_suffix('.cpp'),
                '-o',p.with_suffix('.exe')],check=True)
subprocess.run([p.with_suffix('.exe')],check=True)
