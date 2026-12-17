"""Compile the actual host depth-copy route: depth must belong to displayed color."""
import argparse
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler', type=Path, required=True)
p.add_argument('--source', type=Path, default=ROOT/'mod/src/host.cpp')
p.add_argument('--output', type=Path, default=ROOT/'build/host-depth-submission-check')
a = p.parse_args()
s = a.source.read_text()
start = s.index('                depShown[e].valid = false;   // v19')
end = s.index('                else if (afwA >= 0', start)
body = s[start:end]
pair_start = s.index('    if (anyDepth && (!pv[0].next || !pv[1].next))')
pair_end = s.index('\n', pair_start)
pair_body = s[pair_start:pair_end]
release_start = s.index('    for (int e = 0; e < 2; e++) if (dAcq[e])')
release_end = s.index('    const bool hudReleased',release_start)
release_body = s[release_start:release_end]
cpp = r'''
#include <cstdio>
#include <cstdlib>
enum { GV_SLOT_FLAT=1, GV_SLOT_THEATER=2, D3D12_RESOURCE_STATE_DEPTH_WRITE=1,
       D3D12_RESOURCE_STATE_COPY_DEST=2 };
struct D3D12_RESOURCE_BARRIER { int from,to; };
static int copies, exports, acquisitions, barriers;
static bool canAcquire=true, canExport=true;
static D3D12_RESOURCE_BARRIER barrier(int,int from,int to){return {from,to};}
struct Commands {
 void ResourceBarrier(int,const D3D12_RESOURCE_BARRIER*){++barriers;}
 void CopyResource(int,int){++copies;}
};
struct Chain{
 int img[1]={8};
 bool everReleased=true,succeed=true;
 int attempts=0;
};
static bool release(Chain& c){
 ++c.attempts;
 if(!c.succeed)return false;
 c.everReleased=true;
 return true;
}
static bool acquire(Chain&,unsigned&){++acquisitions;return canAcquire;}
namespace afw {static bool depthOut(Commands*,int,int){++exports;return canExport;}}
struct Result { bool valid, acquired; float nearM; };
static Result run(bool warped, bool pairWarped, bool pairCheap, bool depthUse,
                  bool depthSame, unsigned flags=0, bool sameSize=true,
                  bool sameFrame=true, bool hasTexture=true) {
 copies=exports=acquisitions=barriers=0;
 const int e=0,afwA=-1,texW=3840,texH=2160;
 Commands commands,*c=&commands;
 Chain depSc[1]; unsigned dIdx[1]={0}; bool dAcq[1]={false};
 struct {bool valid=true;float nearM=0;}depShown[1];
 int dtex[1]={hasTexture?7:0};
 struct {int tex,dW,dH;unsigned flags,dFrame,frame;float dNear;}best{
     0,sameSize?texW:1920,texH,flags,20u,sameFrame?20u:22u,0.13f};
''' + body + r'''
 return {depShown[0].valid,dAcq[0],depShown[0].nearM};
}
static void check(bool ok,const char*what){if(!ok){std::fprintf(stderr,"FAIL: %s\n",what);std::exit(1);}}
// A release failure leaves a previously released image available to the runtime.
static void afwReleaseChecks(){
 for(int afwA=-1;afwA<=1;++afwA)for(int m=0;m<2048;++m){
   Chain depSc[2];bool dAcq[2]{},eyeReleased[2]{};
   struct{bool valid;}depShown[2];
   const bool headsetListQueued=m&1;
   for(int e=0;e<2;++e){
     dAcq[e]=(m>>(1+e))&1;
     depShown[e].valid=dAcq[e]&&((m>>(3+e))&1);
     depSc[e].everReleased=(m>>(5+e))&1;
     depSc[e].succeed=(m>>(7+e))&1;
     eyeReleased[e]=(m>>(9+e))&1;
   }
''' + release_body + r'''
   struct{const void* next;}pv[2]{};
   bool anyDepth=false,expect=true;
   for(int e=0;e<2;++e){
     check(depSc[e].attempts==int(dAcq[e]),"release every acquired depth once");
     const bool written=dAcq[e]&&((m>>(3+e))&1);
     expect &= written && (afwA<0 ? depSc[e].everReleased :
               (headsetListQueued&&eyeReleased[e]&&depSc[e].succeed));
     if(depShown[e].valid && depSc[e].everReleased){pv[e].next=&depSc[e];anyDepth=true;}
   }
''' + pair_body + r'''
   check(anyDepth==expect&&bool(pv[0].next)==expect&&bool(pv[1].next)==expect,
         "AFW needs both current color and depth releases, including on a subsequent hold");
 }
}
int main(){
 afwReleaseChecks();
 // The tester's TAA path: a cheap color warp with same-size native depth.
 auto r=run(true,true,true,true,true);
 check(!r.valid&&!r.acquired&&!copies&&!exports&&!acquisitions,
       "cheap late-warped color must not submit original-pose depth");
 r=run(true,true,false,true,true);
 check(r.valid&&r.acquired&&exports==1&&!copies&&r.nearM==0.13f,"full warp exports matching depth");
 canAcquire=false;r=run(true,true,false,true,true);
 check(!r.valid&&!copies&&acquisitions==1,"failed full-warp depth acquire cannot fall back to native depth");
 canAcquire=true;canExport=false;r=run(true,true,false,true,true);
 check(!r.valid&&r.acquired&&!copies&&exports==1,"failed depth export is never valid");
 canExport=true;r=run(false,false,false,true,true);
 check(r.valid&&r.acquired&&copies==1&&barriers==2&&!exports,"unwarped native image retains native depth and barriers");
 // Failed color warp also presents original color, so its original depth is valid.
 r=run(false,false,true,true,true);
 check(r.valid&&copies==1,"failed color warp retains matching original depth");
 r=run(false,false,false,true,false);check(!r.valid&&!copies,"depth disabled for native frames");
 r=run(false,false,false,true,true,0,false);check(!r.valid&&!copies,"upscaled extent mismatch");
 r=run(false,false,false,true,true,0,true,false);check(!r.valid&&!copies,"frame mismatch");
 r=run(false,false,false,true,true,0,true,true,false);check(!r.valid&&!copies,"missing depth");
 for(unsigned f:{unsigned(GV_SLOT_FLAT),unsigned(GV_SLOT_THEATER)}){
   r=run(false,false,false,true,true,f);check(!r.valid&&!copies,"flat/theatre exclusion");
 }
 for(int mask=0;mask<4;++mask){
   struct{const void*next;}pv[2]={{mask&1?&r:nullptr},{mask&2?&r:nullptr}};
   bool anyDepth=mask!=0;
''' + pair_body + r'''
   check(anyDepth==(mask==3)&&bool(pv[0].next)==(mask==3)&&bool(pv[1].next)==(mask==3),"OpenXR depth is both eyes or neither");
 }
 std::puts("PASS actual host depth route: warped/native pose ownership, failures, extents, frame identity, both-eye submission, 6144 AFW and native release cases");
}
'''
cpp = '#include <initializer_list>\n' + cpp
a.output.mkdir(parents=True, exist_ok=True)
src=a.output/'host_depth_submission.cpp'; exe=a.output/'host_depth_submission.exe'
src.write_text(cpp)
compiler=a.compiler/'clang++.exe' if a.compiler.is_dir() else a.compiler
subprocess.run([str(compiler),'-std=c++17','-O2','-static',str(src),'-o',str(exe)],check=True)
r=subprocess.run([str(exe)],capture_output=True,text=True)
(a.output/'result.txt').write_text(r.stdout+r.stderr)
print(r.stdout+r.stderr,end='')
raise SystemExit(r.returncode)
