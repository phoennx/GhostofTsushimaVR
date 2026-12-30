#!/usr/bin/env python3
"""Exercise AFW slot publication, consumed flags, cache identity and capture parity.

Usage: python tools/afw_fine_slot_test.py [path/to/clang++]
The bodies under test are extracted from the build's actual sources. All builds
and artifacts are confined to a fresh temporary directory.
"""
from pathlib import Path
from tempfile import TemporaryDirectory
import argparse, os, subprocess, sys


def generate(src: Path):
 def read(path): return path.read_text(encoding='utf-8')
 g=read(src/'gotvr.cpp');x=read(src/'xrafw.h');h=read(src/'host.cpp');r=read(src/'xrafwcap.h')
 def lines(a,l,m):
  i=a.index(l);j=a.index(m,i);return a[i:j]
 head=lines(g,'static uint32_t slotDep[','static ID3D12Resource *tex[GV_TEXCOUNT]')
 snapshot=lines(g,'const bool fineTagged=depthThisFrame','bool nhBit = false;')
 consume=lines(g,'bool fineOriginal=fineNear','heroClearOnExit.pending=nhBit;')
 producer=lines(g,'slotCover[ti]=pk.afwRender','if(pk.afwRender && !pk.flat && !pk.nativePair && region.w==')
 zero=lines(g,'slotCover[ti]=false;','if (dtex[ti]) depMiss')
 A=lines(h,'A.coverBit = (flA','A.barRows=afw_frame')
 B=lines(h,'B.coverBit = (flB','B.barRows=afw_frame')
 temp=lines(x,'auto &ki = key.inputs;', 'for (int i=0;i<4;i++) ki.add(dfov[i]);')
 cond=lines(x,'if(!a.coverBit || !b.coverBit)', '\n        }\n        k[82]')
 rsrc=lines(r,'static afw::Src srcOf(', '\n')
 template=r'''#define NOMINMAX
#include "gotvr_shared.h"
#include "afw_frame.h"
#include "afw_cache_inputs.h"
#include "afw_repeat.h"
namespace repeat=afw::repeat;
#include <cstdio>
#include <atomic>
#include <cstring>
#include <initializer_list>
using u32=uint32_t;using u64=uint64_t;
namespace mvfix { static std::atomic<u64> moveSeq,fineSeq; }
namespace trans { static std::atomic<u64> coverSeq; }
static void* tex[GV_TEXCOUNT],*dtex[GV_TEXCOUNT];
struct Packet {bool afwRender,flat,nativePair;};
namespace afw {
// Use afw::Cam from the production repeat classifier.
struct Src { int tex=-1;u64 fence=0;void *colour=nullptr,*depth=nullptr;Cam cam{};void *mv=nullptr;float tfwd=0;float rasterUV[2]{};bool coverBit=false;u32 barRows=0;bool fineMotion=false,sceneMotion=false; };
}
__head__
__source__
namespace dep { constexpr float nearM=.1f; }
static void publish(u32 ti,Packet pk,bool valid,bool nhBit,u32 ds,int trial){
 const bool depthThisFrame=valid && trial!=9;
 if(trial==10)mvfix::fineSeq=ds-1;
 if(trial==11)trans::coverSeq=ds-1;
 if(trial==12)mvfix::moveSeq=ds-1;
 __snapshot__
 if(trial>=10 && trial<=12)mvfix::fineSeq=mvfix::moveSeq=trans::coverSeq=ds;
 if(trial==13)mvfix::fineSeq=ds+1;
 if(trial==14)mvfix::moveSeq=ds+1;
 if(trial==15)trans::coverSeq=ds+1;
 if(trial==16)mvfix::fineSeq=ds+1;
 struct {unsigned w=1,h=1;} source,region;
 if(trial==17)region.w=0;
 if(trial==18)region.h=0;
 __consume__
 if(valid) { __producer__ } else { __zero__ }
}
static float mode(afw::Src a,afw::Src b,bool g_afwTSkipMoving=true,u32 hands=0) {
 struct {u32 mask;} grips{hands};
 float k[88]{};k[75]=1;k[78]=a.cam.moveBit;
 __cond__
 return k[78];
}
static bool active(afw::Src a,afw::Src b,bool on=true) {
 return mode(a,b,on)==2.f;
}
static afw_cache::Inputs cache(const afw::Src&a,const afw::Src&b,bool hasB=true) {
 struct { afw_cache::Inputs inputs; } key;
 __cache__
 return ki;
}
int main(){
 unsigned fail=0, tests=0;
 auto check=[&](bool ok){if(!ok){printf("Failed %u\n",tests);++fail;}++tests;};
 static_assert(!(GV_SLOT_SCENE_MOTION&(8191u|afw_frame::rowMask)));
 static_assert(!(GV_SLOT_FINE_MOTION&(4095u|afw_frame::rowMask)));
 for(u32 idx=0;idx<GV_TEXCOUNT;idx++) {
  for(unsigned phase=0;phase<2;phase++)for(unsigned trial=0;trial<16;trial++){
    const u32 ds=891+idx;
    mvfix::moveSeq=mvfix::fineSeq=trans::coverSeq=ds;
    if(trial==1)mvfix::moveSeq=ds-1;
    if(trial==2)mvfix::fineSeq=ds-1;
    if(trial==3)trans::coverSeq=ds-1;
    publish(idx,Packet{trial!=4,trial==5,trial==6},trial!=7,trial!=8,ds,trial);
    GvSlot sl{};sl.tex=idx;slotDep[idx][0]=1520;slotDep[idx][1]=1624;
    sl.flags=afw_frame::metadata(true,phase,true)|(431u<<16);
    slotDepTo(sl,idx);const u32 flA=sl.flags,flB=sl.flags;
    afw::Src A=srcOf(sl),B=srcOf(sl);
    check(A.fineMotion==(trial==0));check(A.sceneMotion==(trial==8));
    check(mode(A,B)==3.f ? trial==8 : trial!=8);
    check(mode(A,B,true,1)!=3.f && mode(A,B,true,3)!=3.f);
    check(A.barRows==431u&&afw_frame::actual(100,flA)==100+phase);
    A.coverBit=B.coverBit=A.fineMotion=B.fineMotion=A.sceneMotion=B.sceneMotion=false;
    __A__
    __B__
    check(A.sceneMotion==B.sceneMotion && A.sceneMotion==(trial==8));
    check(A.fineMotion==B.fineMotion && A.fineMotion==(trial==0));
    check(active(A,B)==(trial==0));check(!active(A,B,false));
    const auto initial=cache(A,B);
    check(initial.same(cache(A,B)));
    A.sceneMotion=!A.sceneMotion;check(!initial.same(cache(A,B)));
    A.sceneMotion=!A.sceneMotion;B.sceneMotion=!B.sceneMotion;
    check(!initial.same(cache(A,B)));B.sceneMotion=!B.sceneMotion;
    A.fineMotion=!A.fineMotion;check(!initial.same(cache(A,B)));
    A.fineMotion=!A.fineMotion;B.fineMotion=!B.fineMotion;
    check(!initial.same(cache(A,B)));
    B.fineMotion=!B.fineMotion;
    if(trial==8) {
       A.cam.heroBit=true;check(mode(A,B)!=3.f);A.cam.heroBit=false;
       B.fineMotion=true;check(mode(A,B)!=3.f);B.fineMotion=false;
       A.sceneMotion=false;check(mode(A,B)!=3.f);A.sceneMotion=true;
       B.coverBit=false;check(mode(A,B)!=3.f);B.coverBit=true;
    }
    if(trial==0){
      A.fineMotion=false;check(!active(A,B));
      A.fineMotion=true;B.fineMotion=false;check(!active(A,B));
      B.fineMotion=true;B.coverBit=false;check(!active(A,B));
      B.coverBit=true;A.cam.moveBit=false;check(!active(A,B));
      A.cam.moveBit=true;B.cam.heroBit=false;check(!active(A,B));
    }
  }
 }
 for(int trial=0;trial<=18;++trial) {
   u32 ds=58;
   mvfix::moveSeq=mvfix::fineSeq=trans::coverSeq=ds;
   if(trial==1)mvfix::moveSeq=ds-1;
   if(trial==2)mvfix::fineSeq=ds-1;
   if(trial==3)trans::coverSeq=ds-1;
   publish(0,Packet{trial!=4,trial==5,trial==6},trial!=7,false,ds,trial);
   check(slotSceneMotion[0]==(trial==0||trial==8));
 }
 for(bool valid:{true,false}) {
   u32 ds=98;
   mvfix::moveSeq=mvfix::fineSeq=trans::coverSeq=ds;
   publish(0,Packet{true,false,false},valid,true,ds,0);
   publish(1,Packet{true,false,false},true,false,ds,0);
   check(!slotSceneMotion[1] && !slotFineMotion[1]);
 }
 printf("Fine motion slot, cache and replay %u checks, %u failed\n",tests,fail);
 return fail?1:0;
}
'''
 for needle,s in [('head',head),('snapshot',snapshot),('consume',consume),('producer',producer),('zero',zero),('source',rsrc),('A',A),('B',B),('cond',cond),('cache',temp)]:
  template=template.replace(f'__{needle}__',s)
 return template


if __name__=='__main__':
    root=Path(__file__).resolve().parents[1]
    src=root/'mod/src'
    options=argparse.ArgumentParser(description=__doc__)
    options.add_argument('driver', nargs='?', type=Path)
    options.add_argument('--compiler',type=Path)
    options.add_argument('--out',type=Path)
    args=options.parse_args()
    compiler=args.compiler or args.driver or Path(os.environ.get('CXX','clang++'))
    if compiler.is_dir(): compiler=compiler/'clang++.exe'
    if args.out: args.out.mkdir(exist_ok=True,parents=True)
    with TemporaryDirectory(prefix='afw_slot_test_',dir=args.out) as tmp:
        fn=Path(tmp)/'slot.cpp'
        fn.write_text(generate(src),encoding='utf-8')
        exe=fn.with_suffix('.exe')
        subprocess.run([compiler, '-static','-std=c++17','-O2',str(fn),'-I'+str(src),'-o',str(exe)],check=True)
        subprocess.run([str(exe)],check=True)
