"""Exercise the AFW host's depth reuse decisions and release checks without an XR session."""
import argparse
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler', type=Path, required=True)
p.add_argument('--source', type=Path, default=root/'mod/src/host.cpp')
p.add_argument('--output', type=Path, default=root/'build/afw-depth-repeat-check')
a = p.parse_args()
host = a.source.read_text(encoding='utf-8')


def section(start, end, offset=0):
    i = host.index(start, offset)
    return host[i:host.index(end, i)]


eligibility = section('    u32 dIdx[2] =', '    aer_pair_reprojection::Motion')
route = section('    const auto& sa=pick[afwA];', '\n                }',
                host.index('else if (afwA >= 0 && depthUse)'))
releases = section('    for (int e = 0; e < 2; e++) if (dAcq[e])', '    const bool hudReleased')
validate = section('    if(retainedDepth[0] || retainedDepth[1]){', '\n    }') + '\n    }'
pair = section('    if (anyDepth && (!pv[0].next || !pv[1].next))', '\n')

cpp = r'''
#include "afw_frame.h"
#include "afw_theatre_pair.h"
#include "afw_source_view.h"
#include <cassert>
#include <cstdio>
#include <cstring>
using u32=uint32_t; using u64=uint64_t;
struct Shown {
    bool valid=true,guideJitterValid=true;
    u32 dFrame=30,imgFrame=30,frame=30,epoch=5,localOrigin=7,tex=1,imgFlags=GV_SLOT_CUT_VALID;
    u32 dW=1800,dH=1920;u64 fence=91;
    float dNear=.12f,guideJitter[2]{.5f,-.25f},imgFov[4]{},fov[4]{};
    struct {u32 gen=3;}source;
    GvPose imgPose{},pose{};
};
struct Chain {int sc;bool everReleased=true,broken=false;u32 w=2696,h=2880,img[1]{};int attempts=0;};
struct DepShown{bool valid=false;float nearM=0;};
static bool cleanImageCalls;
static int fault,bChain,copies,exports,acquires;
static bool acquire(Chain& chain,u32&){
    ++acquires;
    if(chain.sc==bChain && (fault&1))return cleanImageCalls=false;
    return true;
}
static bool release(Chain& chain){
    ++chain.attempts;
    if(chain.sc==bChain && (fault&4))return cleanImageCalls=false;
    return true;
}
namespace afw {
    struct Src{
        int tex,depth,colour;u64 fence;float rasterUV[2];u32 barRows;
        struct {GvPose pose;float fov[4],nearM;u32 dW,dH;}cam;
    };
    static struct {bool success,reused;int actual;}trace[2];
    static int outNTex;static bool outN;static u64 outNFence;
    static float outNUV[2];static u32 outNBarRows,mapW,mapH,outW,outH;
    static bool nativeDepth(int,int,Src&,u32,u32,u32){++copies;return true;}
    static bool depthOut(int,int,u32){++exports;return !(fault&2);}
}
int main(){
    unsigned cases=0;
    for(int afwA=0;afwA<2;afwA++)for(int hit=0;hit<2;hit++)
    for(int key=0;key<32;key++)for(fault=0;fault<128;fault++){
        const int b=1-afwA;copies=exports=acquires=0;
        Chain eyeSc[2]={{11},{12}},depSc[2]={{21},{22}};bChain=depSc[b].sc;
        Shown pick[2];pick[b].tex=2;pick[b].fence=90;pick[b].imgFrame=29;
        auto &native=pick[afwA];
        DepShown depShown[2]={{true,.12f},{true,.12f}};
        afw::outNTex=native.tex;afw::outNFence=native.fence;afw::outN=true;
        afw::mapW=native.dW;afw::mapH=native.dH;afw::outW=2696;afw::outH=2880;
        afw::outNBarRows=0;afw_source_view::phase(native,afw::outNUV);
        afw::trace[b]={true,bool(hit),3};afw::trace[afwA]={};
        int local=2,texGen=3,imageEpoch=5,displayOrigin=7,g_afwResolve=3;
        struct {int64_t predictedDisplayTime=110000000,predictedDisplayPeriod=10000000;}fs;
        afw_handoff::Pair<int,int> afwPrevious;
        afwPrevious.finish(true,true,false,100000000,10000000,3,5,7,2,eyeSc,depSc,true,pick);
        bool afwFresh=false,previousDepth=true,depthUse=true,g_afwLate=false,g_afwDepthPhase=true;
        bool g_afwCopyOwn=true,transitionRead=true,presentationHold=false,acq[2]={true,true},layOpen=false;
        struct {bool fixedEye=false;}lateContext;struct {int phase=0;}transition;
        struct {bool afwOn=true;int afwDebug=0;}shared,*S=&shared;
        auto afwHandoffAllowed=[](){return true;};
        cleanImageCalls=true;
        switch(key){
            case 1:++native.dFrame;break; case 2:++afw::mapW;break; case 3:++afw::mapH;break;
            case 4:++afw::outW;break;case 5:++afw::outH;break;case 6:++afw::outNFence;break;
            case 7:afw::outNTex=-1;break;case 8:++afw::outNBarRows;break;
            case 9:afw::outNUV[0]=0;break;case 10:afw::outNUV[1]=0;break;
            case 11:depShown[b].nearM=.1f;break;case 12:++imageEpoch;break;
            case 13:++displayOrigin;break;case 14:previousDepth=false;break;
            case 15:transition.phase=1;break;case 16:afwFresh=true;break;
            case 17:g_afwLate=true;break;case 18:lateContext.fixedEye=true;break;
            case 19:cleanImageCalls=false;break;case 20:layOpen=true;break;
            case 21:++depSc[afwA].w;break;case 22:++eyeSc[afwA].h;break;
            case 23:++native.fence;break;case 24:++pick[b].fence;break;
            case 25:S->afwDebug=4;break;case 26:presentationHold=true;break;
            case 27:g_afwResolve=1;break;case 28:afw::outN=false;break;
            case 29:fs.predictedDisplayTime+=10000000;break;
            case 30:if(hit)afw::outN=false;break; // invalidate targets during B rebuild below
            case 31:if(hit)g_afwResolve=1;else afw::trace[b].actual=1;break;
        }
''' + eligibility + r'''
        for(int i=0;i<2;i++){
            const int e=i?afwA:b,warpedFrom=i?-1:afwA;
            const bool warped=!i;
            int c=1,ring=0,dtex[3]{},tex[3]{};
            auto &h=eyeSc[e];depShown[e].valid=false;
            if(!i && key==30)afw::outNTex=-1;
''' + route + r'''
        }
        const bool headsetListQueued=!(fault&8),eyeReleased[2]={!(fault&16),!(fault&32)};
        if(fault&64)cleanImageCalls=false;
''' + releases + validate + r'''
        bool anyDepth=false;
        struct {void* next;}pv[2]{};
        const bool bothHeld=!key && hit;
        const bool nativeHeld=bothHeld || (!key && !(fault&3));
        assert(retainedDepth[b]==bothHeld && retainedDepth[afwA]==nativeHeld);
        assert(copies==!nativeHeld && acquires==2-int(nativeHeld)-int(bothHeld));
        assert(exports==(!bothHeld && !(fault&1)));
        for(int e=0;e<2;++e){
            assert(depSc[e].attempts==int(dAcq[e]));
            if(depShown[e].valid && (dAcq[e] || retainedDepth[e])){anyDepth=true;pv[e].next=&depSc[e];}
        }
''' + pair + r'''
        const bool expected=!(fault&56) && (bothHeld || !(fault&7)) && (!nativeHeld || !(fault&64));
        assert(anyDepth==expected && bool(pv[0].next)==expected && bool(pv[1].next)==expected);
        if(nativeHeld && !expected)assert(!depShown[0].valid && !depShown[1].valid);
        ++cases;
    }
    printf("PASS %u AFW depth repeat cases, both roles, exact reuse, rebuilt peer, invalidation and release failures\n",cases);
}
'''
a.output.mkdir(parents=True, exist_ok=True)
src = a.output/'afw_depth_repeat.cpp'
exe = a.output/'afw_depth_repeat.exe'
src.write_text(cpp, encoding='utf-8')
compiler = a.compiler/'clang++.exe' if a.compiler.is_dir() else a.compiler
subprocess.run([compiler, '-std=c++17', '-O2', '-static', '-I'+str(root/'mod/src'),
                src, '-o', exe], check=True)
subprocess.run([exe], check=True)
