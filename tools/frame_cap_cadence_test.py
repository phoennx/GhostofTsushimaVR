"""Replay short scheduling stalls through the shipping non-AFW frame cap."""
import argparse
from pathlib import Path
import subprocess
ROOT=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler',type=Path,required=True)
p.add_argument('--output',type=Path,default=ROOT/'build/frame-cap-cadence-check')
p.add_argument('--source',type=Path,default=ROOT/'mod/src/gotvr.cpp')
a=p.parse_args();s=a.source.read_text(encoding='utf8')
start=s.index('static std::atomic<u64> g_capWaits')
end=s.index('\n// 0.22.56',s.index('static void paceAdapt(bool adapt)',start))
cpp=r'''
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <atomic>
#include <cmath>
#include "aer_pacing.h"
#include "even_pace.h"
#include "theatre_pacing.h"
using u64=unsigned long long;using LONGLONG=long long;using UINT=unsigned;using HMODULE=void*;
#define WINAPI
struct LARGE_INTEGER {LONGLONG QuadPart;};
static LONGLONG clockUs=1000000;
static void QueryPerformanceFrequency(LARGE_INTEGER* p){p->QuadPart=1000000;}
static void QueryPerformanceCounter(LARGE_INTEGER* p){p->QuadPart=clockUs;}
static void Sleep(unsigned ms){clockUs+=ms*1000;}
static void YieldProcessor(){clockUs+=10;}
static void* LoadLibraryW(const wchar_t*){return nullptr;}
static void* GetProcAddress(void*,const char*){return nullptr;}
static u64 GetTickCount64(){return clockUs/1000;}
struct { int xr=4;}g_cfg;
static std::atomic<int>g_afw{0},g_flatRender{0},g_zPhase{-1};
static std::atomic<float>g_hostFps{0},g_displayHz{90};
static std::atomic<u64> g_pairTicks{0}, g_capDowns{0}, g_capUps{0};
static int g_evenPace=1, g_pairCap=36, g_pairCapMax=90,g_pairCapMin=36,g_menuCap=0;
static bool g_capDisplay=true, g_zSF=false, g_paceAdaptive=true,g_menuAuto=true,g_fgFixedCap=false,g_fgTriple=false,freshHost=true;
struct Host {
  int nativeFgPace=0,afwOn=0,imagesOk=1,gameRefuse=0,displayRefreshMilliHz=90000,opticalFgMultiplier=0;
  u64 hostFrames=0,hostTheater=0,hostCopied=0;
} host, *S=&host;
static bool hostFresh(){return freshHost;}
static void logf(const char*,...){}
namespace dres { static void second(double,double){} }
namespace render_policy { static int opticalPairCap(int,double,int){return 0;} }
''' + s[start:end] + r'''
static void check(bool ok,const char* what){if(!ok){printf("FAIL %s\n",what);std::exit(1);}}
// Exercise the shipping adaptive pacer. Recompute the number of copied eye
// images at each cap, leaving the measured copy yield and work per pair fixed.
static void observe(int hfps, int count, int workUs=18500, double yield=0.95){
 for (int i=0;i<count;++i){
  S->hostFrames+=hfps;
  S->hostCopied+=u64(0.5+yield*2*g_pairCap);
  g_pairTicks+=g_pairCap;
  for(int n=0;n<g_pairCap;++n)g_aerWork.add(workUs);
  clockUs+=1000000;
  paceAdapt(true);
 }
}
int main(){
 capPace(90);auto prior=clockUs;
 clockUs+=25000;capPace(90);check(clockUs-prior==25000,"late frame must not gain another full-period wait");prior=clockUs;
 clockUs+=2000;capPace(90);check(clockUs-prior>=11111,"short stall must not permit catch-up frames 2 ms apart");prior=clockUs;
 for(int i=0;i<100;++i){clockUs+=4000;capPace(90);check(clockUs-prior>=11111&&clockUs-prior<11250,"stable cadence after a short stall");prior=clockUs;}
 clockUs+=2000000;capPace(90);check(clockUs-prior==2000000,"load stall does not add another delay");
 prior=clockUs;capPace(0);check(clockUs==prior,"uncapped mode does not wait");
 g_aerWork={};
 for(int n=0;n<36;++n){clockUs+=18500;capPace(36,0,true);}
 check(g_aerWork.pairs==36&&g_aerWork.meanMs()==18.5,"AER samples exclude cap waits");
 paceAdapt(true);
 observe(45,8);
 check(g_pairCap==45,"AER responds to sustained source headroom at half-rate delivery");
 observe(79,4);
 check(g_pairCap==45,"AER no longer collapses at a busy compositor with spare source time");
 observe(44,5,19000,0.60);
 check(g_pairCap<45,"a host dropping too many eye images still lowers the limit");
 observe(20,15);
 check(g_pairCap==36,"persistent host starvation retains emergency backoff");
 g_capDisplay=false;
 observe(45,8);
 check(g_pairCap==36,"manual limit disables AER recovery");
 g_capDisplay=true;host.imagesOk=0;
 observe(45,8);
 check(g_pairCap==36,"reconnecting swapchains do not earn AER recovery");
 host.imagesOk=1;g_evenPace=0;
 observe(45,8);
 check(g_pairCap==45,"AER recovery independent of native even pacing");
 observe(90,4);
 check(g_pairCap>45,"healthy AER sessions can still rise above half");
 puts("PASS actual cap cadence: stalls, no catch-up bursts, AER recovery, pressure and manual limits");
}
'''
a.output.mkdir(parents=True,exist_ok=True);src=a.output/'check.cpp';exe=a.output/'check.exe';src.write_text(cpp)
subprocess.run([str(a.compiler),'-std=c++17','-O2','-static','-I'+str(ROOT/'mod/src'),str(src),'-o',str(exe)],check=True)
result=subprocess.run([str(exe)],capture_output=True,text=True)
(a.output/'result.txt').write_text(result.stdout+result.stderr);print(result.stdout+result.stderr,end='');raise SystemExit(result.returncode)
