"""Run the AFW host-vector publication gate and scratch tag, without a device."""
import argparse
from pathlib import Path
import subprocess

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--compiler',type=Path,required=True)
parser.add_argument('--output',type=Path,required=True)
args=parser.parse_args()
args.output.mkdir(parents=True,exist_ok=True)
src=Path(__file__).resolve().parents[1]/'mod/src'
game=(src/'gotvr.cpp').read_text(encoding='utf8')
scratch=game.index('static ID3D12Resource *mvScratch =')
declarations=game[scratch:game.index('static void onVel(u8 *aa,',scratch)]
start=game.index('        if (S && S->mvOn && gvHostNeedsMotion(')
gate=game[start:game.index('\n    }\n    if (g_zPhase.load() < 0',start)]
assert 'dep::mvSeq.load()==ds' in game
assert 'mvfix::atVel(gl, vr, dr, cam, currentNear' in game
cpp=r'''
#define WIDL_EXPLICIT_AGGREGATE_RETURNS
#include "gotvr_shared.h"
#include <d3d12.h>
#include <atomic>
#include <cassert>
#include <cstdio>
#include <initializer_list>
using u32=uint32_t;using u64=uint64_t;
static GvShared shared,*S=&shared;
static std::atomic<int> g_afw{1},g_zPhase{-1};
static int g_afwTemporal=1;
static void logf(const char*,...) {}
namespace render_addons {struct Config{bool guide=false;bool guided()const{return guide;}}cfg;}
namespace taa {
 static int transitions=0;
 static void engTrans(void*,void*,D3D12_RESOURCE_STATES s){assert(s==D3D12_RESOURCE_STATE_COPY_SOURCE);++transitions;}
 static void bury(ID3D12Resource*){assert(false);}
}
struct List {
 int copies=0;
 void CopyResource(ID3D12Resource* dest,ID3D12Resource* src){assert(dest!=src);++copies;}
};
namespace shadow_history {
 static void save(List*,ID3D12Resource*,ID3D12Resource*){assert(false);}
}
static std::atomic<u32> seq{0};
'''+declarations+r'''
static void publish(List* gl){
 static unsigned char aa[0xf000];
 void* ctx=aa;
 auto* vr=reinterpret_cast<ID3D12Resource*>(aa);
 mvScratch=reinterpret_cast<ID3D12Resource*>(aa+16);
 D3D12_RESOURCE_DESC vd{};
 vd.Format=mvFmt=DXGI_FORMAT_R16G16_FLOAT;vd.Width=mvW=1520;vd.Height=mvH=1624;
'''+gate+r'''
 ++seq;
}
int main(){
 S->texGen=3;S->afwOn=1;
 unsigned tests=0;
 for(u32 before:{0u,79u,UINT32_MAX-1,UINT32_MAX})for(unsigned state=0;state<8;++state) {
    const bool enabled=state&1,temporal=state&2,guided=state&4;
    S->mvOn=enabled;g_afwTemporal=temporal;render_addons::cfg.guide=guided;
    for(auto request:{gvMotionForR3(3),gvMotionForR3(2),GV_MOTION_DEMAND,GV_MOTION_CAPTURE,0L}) {
       S->motionRequest=request;
       seq=before;mvSeq=u32(before+1); // stale pixels carrying the next tag after a complete wrap
       const bool expected=enabled && (guided || (temporal && request!=gvMotionForR3(3)));
       List list;taa::transitions=0;
       publish(&list);
       assert(seq.load()==u32(before+1) && list.copies==expected && taa::transitions==expected);
       assert((mvSeq.load()==seq.load())==expected);
       ++tests;
    }
 }
 printf("AFW motion gate and private scratch tag, including 32-bit wrap: %u passed\n",tests);
}
'''
base=args.output/'afw_motion_test'
base.with_suffix('.cpp').write_text(cpp,encoding='utf8')
subprocess.run([args.compiler,'-std=c++17','-O2','-static','-I'+str(src),
                base.with_suffix('.cpp'),'-o',base.with_suffix('.exe')],check=True)
subprocess.run([base.with_suffix('.exe')],check=True)
