"""Exercise actual diagnostic defaults, body publication and worker boundaries."""
import argparse,re,subprocess
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler',type=Path,required=True)
p.add_argument('--source',type=Path,default=ROOT/'mod/src/gotvr.cpp')
p.add_argument('--output',type=Path,default=ROOT/'build/scenario-diagnostics-gate-check')
a=p.parse_args();s=a.source.read_text();a.output.mkdir(parents=True,exist_ok=True)
compiler=a.compiler/'clang++.exe' if a.compiler.is_dir() else a.compiler
results=[]
def run(name,code,defs=()):
 src=a.output/(name+'.cpp');exe=a.output/(name+'.exe');src.write_text(code)
 subprocess.run([str(compiler),'-std=c++17','-O2','-static','-I'+str(ROOT/'mod/src'),*defs,str(src),'-o',str(exe)],check=True)
 r=subprocess.run([str(exe)],capture_output=True,text=True);results.append(r.stdout+r.stderr)
 (a.output/'result.txt').write_text(''.join(results));print(results[-1],end='')
 if r.returncode:raise SystemExit(r.returncode)
def block(text,start):
 i=text.index('{',start);depth=1;j=i+1
 while depth:depth+=(text[j]=='{')-(text[j]=='}');j+=1
 return i,j
def fn(needle):
 start=s.index(needle);_,end=block(s,start);return s[start:end]
default_start=s.index('        g_ctOn = fl(L"debug_combat_test"')
if s[s.rfind('\n',0,default_start-1)+1:default_start].strip()=='#ifdef GOTVR_ISOLATED_VR_TEST':
 default_start=s.rfind('#ifdef GOTVR_ISOLATED_VR_TEST',0,default_start)
default_end=s.index('        logf("COMBAT TEST:',default_start)
defaults=s[default_start:default_end]
base=r'''
#include <cstdio>
#include <cstdlib>
static void check(bool ok,const char*s){if(!ok){std::fprintf(stderr,"FAIL: %s\n",s);std::exit(1);}}
'''
config=base+r'''
static int requested=-1,g_ctOn=0,g_arrowScan=0;
static float fl(const wchar_t*,float fallback,float,float){return requested<0?fallback:float(requested);}
static void read(){
'''+defaults+r'''
}
int main(){requested=-1;read();check(!g_ctOn&&!g_arrowScan,"research must default off in every build profile");
 requested=1;read();check(g_ctOn,"explicit combat research remains available");
 requested=0;read();check(!g_ctOn&&!g_arrowScan,"explicit off respected");std::puts("PASS actual diagnostic profile defaults and explicit override");}
'''
for name,defs in [('isolated',['-DGOTVR_ISOLATED_VR_TEST']),('release',[]),('observer',['-DGOTVR_SCRIPTED_OBSERVER'])]:run('defaults_'+name,config,defs)
gate=fn('static bool bodyTraceWanted(u64 now)')
world=fn('static void worldFromPose(')
note_start=s.index('static void noteRenderedBody(');note_end=s.index('    static body_render_trace::Trace trace;',note_start)
note=s[note_start:note_end]+' ++consumerCalls;\n}\n'
camera_start=s.index('compose(vr ? &epose : nullptr, o);')
assert 'fp::bodyTraceWanted(GetTickCount64())' in s[camera_start:s.index('if (vr && !right && g_cfg.headPos)',camera_start)]
assert 'if (bodyTraceWanted(GetTickCount64())) {   // 0.22.61 BODYJIT/s' in s
body=base+r'''
#include <atomic>
#include <cstring>
#include "body_render_trace.h"
using u8=unsigned char;using u32=unsigned;using u64=unsigned long long;
static struct{int census=0;float unitsPerM=100;}g_cfg;
static std::atomic<u64>heightTraceUntil{0};static u64 clockNow=1000;
static u64 GetTickCount64(){return clockNow;}
static bool activeNow=true,valid=true;static u8*node=nullptr;
struct SRWLOCK{};
#define SRWLOCK_INIT {}
static unsigned sampleCalls=0,consumerCalls=0,bodyLocks=0;
static SRWLOCK drawnBodyObservationLock;
static void AcquireSRWLockExclusive(SRWLOCK*l){if(l==&drawnBodyObservationLock)++bodyLocks;}
static void ReleaseSRWLockExclusive(SRWLOCK*){}
struct DrawnBodyObservation{body_render_trace::Sample sample{};u8*node=nullptr;int64_t handTime=0;};
static DrawnBodyObservation drawnBodyObservation;
struct HidePub{int n=0,idx[8]{},target=0;};
constexpr int JOINT_CAP=16;
static std::atomic<bool>armsReady{true};
static struct{int el=0,hand=1,sh=2,clav=-1;}armsD[2];
static std::atomic<bool> g_afw{true};
static std::atomic<u32> rigEpoch{21},parState{1};
static int parents[3]{-1,0,1},published=0;static float g_nativeUnitsPerM=100;
struct GvSurface {u32 frame,epoch,rig;int root;float tip[3];};
namespace afw_surface{
static void sample(GvSurface&,int,const float*,int,int,const float* = nullptr){}
static int trunk(const int*,int,int,int){return 0;}}
struct SwordPoseInput{};
static uintptr_t afwHiltSurface(GvSurface&,u8*,const float*,int,const uint8_t*,const SwordPoseInput&){return 0;}
namespace afwgrip{static void placed(const GvSurface& s,uintptr_t){if(s.rig==21 && s.epoch==7)++published;}}
namespace wipe{struct SteelAnchor{u32 rig=21;int root=1;
bool sample(const float*,int,float,float*,float*) const{return false;}};}
static int wipeCalls=0;
static void observeWipeArm(u8*,const float*,int,u32,u32,int64_t,const wipe::SteelAnchor*){++wipeCalls;}
static void sampleBodyWorld(body_render_trace::Sample&,const float*,const float*,int){++sampleCalls;}
'''+gate+'\n'+world+'\n'+note+r'''
int main(){
 alignas(16) u8 storage[0x300]{};node=storage;
 float worlds[4*16]{},poses[3*16]{};*reinterpret_cast<float**>(node+0x278)=worlds;
 float*N=reinterpret_cast<float*>(node+0x150);N[0]=N[5]=N[10]=N[15]=1;N[12]=10;N[13]=20;N[14]=30;
 for(int j=0;j<3;j++){float*M=poses+j*16;M[0]=M[5]=M[10]=M[15]=1;M[12]=float(j+1);M[13]=2;M[14]=3;}
 HidePub hp;
 wipe::SteelAnchor steel;
 worldFromPose(node,poses,3,hp,5,7,900,&steel);
 check(published==1,"AFW surface publication stays live with body diagnostics disabled");
 g_afw=false;
 check(wipeCalls==1,"gameplay wipe observation stays active with diagnostics disabled");
 check(sampleCalls==0&&bodyLocks==0,"disabled diagnostic does no body sampling or publication lock");
 check(worlds[16+12]==11&&worlds[32+12]==12&&worlds[48+12]==13,"all world matrices still updated");
 noteRenderedBody(5,7,900,N);check(!consumerCalls,"disabled camera diagnostic does not read body sample");
 g_cfg.census=1;worldFromPose(node,poses,3,hp,6,7,901);noteRenderedBody(6,7,901,N);
 check(sampleCalls==1&&bodyLocks==1&&consumerCalls==1,"census enables body evidence");
 g_cfg.census=0;heightTraceUntil=1001;worldFromPose(node,poses,3,hp,7,7,902);noteRenderedBody(7,7,902,N);
 check(sampleCalls==2&&consumerCalls==2,"bounded height trace independently enables evidence");
 clockNow=1001;worldFromPose(node,poses,3,hp,8,7,903);noteRenderedBody(8,7,903,N);
 check(sampleCalls==2&&consumerCalls==2,"trace expiry stops diagnostics only");
 check(published==1,"non-AFW draws do not publish AFW surfaces");
 check(wipeCalls==1,"without a steel anchor there is no wipe observation");
 std::puts("PASS actual body publication: world matrices preserved; observation lock/sampling and camera reads gated");}
'''
run('body',body)
# Compile the actual one-second worker boundary, replacing only the contents of
# the large census/timing blocks with counters. The placement of real controls,
# device-health checks and optional particle calls remains production source.
start=s.index('        { static u64 lastSync = 0;')
end=s.index('        static u64 lastR1 = 0;',start);worker=s[start:end]
i=worker.index('if (g_cfg.census) { // verbose scenario/body/render diagnostic work');b,e=block(worker,i)
worker=worker[:b]+'{ ++verbose; }'+worker[e:]
for needle in ('{   // 0.22.60 AFWTIME/s','{ const u64 pf = g_afwPaceFree.exchange(0)'):
 b=worker.index(needle);_,e=block(worker,b);worker=worker[:b]+'{ ++timing; }'+worker[e:]
worker_cpp=base+r'''
#include <atomic>
using u64=unsigned long long;using HRESULT=long;constexpr HRESULT S_OK=0;
static struct{int xr=4,census=0;}g_cfg;
namespace ui{static std::atomic<u64>afwNullBinds{0},afwHudBusy{0},afwHudRejected{0};}
#include "afw_latency.h"
static bool g_afwLatencyLog=false;
static afw_latency::Trace g_afwLatency;
static unsigned verbose=0,timing=0,foveation=0,gpuProbe=0,arrowProbe=0,health=0,particle=0,faults=0;
static HRESULT deviceReason=S_OK;
static bool requestGpu=false,requestArrow=false;static int g_peCensus=0;static std::atomic<int>g_s2Lv{0};
static void logf(const char*,...){}
namespace fov{static void soloFileTick(){++foveation;}}
namespace gpt{static void log10s(){if(requestGpu)++gpuProbe;}}
namespace ascan{static void tick(){if(requestArrow)++arrowProbe;}}
namespace pub{struct Device{HRESULT GetDeviceRemovedReason(){++health;return deviceReason;}}device;static Device*dev=&device;}
namespace gpu_fault{static void pollStartup(bool){} static void capture(pub::Device*dev,HRESULT hr,const char*){check(dev==pub::dev&&hr==deviceReason,"device-health capture retains native device/reason");++faults;}}
namespace r1{static std::atomic<u64>peItems[2][2],peBodies[2];static void peDetailLog(){++particle;}static void peAllLog(){++particle;}namespace s2{static void log10s(){++particle;}}}
static void tick(u64 now){
'''+worker+r'''
}
int main(){
 g_afwLatency.ready=true;
 tick(1000);check(g_afwLatency.ready,"disabled latency log leaves reports alone");
 check(!verbose&&timing==2&&foveation==1&&health==1&&!gpuProbe&&!arrowProbe,"ordinary worker retains timing/foveation/health only");
 g_afwLatencyLog=true;
 requestGpu=requestArrow=true;g_peCensus=1;tick(11000);
 check(!g_afwLatency.ready,"explicit AFW latency logging is independent of the census");
 check(!verbose&&gpuProbe==1&&arrowProbe==1&&particle==2,"explicit GPU/arrow/particle work independent of census");
 g_cfg.census=1;tick(12000);check(verbose==1&&timing==6&&foveation==3&&health==3,"census restores detail without removing regular controls");
 check(!faults,"healthy device does not trigger fault capture");
 deviceReason=-1;g_cfg.census=0;tick(13000);tick(14000);check(faults==1,"device fault captured once even with scenario diagnostics disabled");
 std::puts("PASS actual worker boundary: verbose work off; timing, foveation, device health and explicit probes retained");}
'''
run('worker',worker_cpp)
# Native inventory code is not used by this legacy scan. Exercise its real early
# guard before the first address walk, rather than only checking its log text.
arrow=fn('static void tick() {\n    if (!g_arrowScan')
cut=arrow.index(' const u64 now =');arrow=arrow[:cut]+' ++walks;\n}\n'
run('arrow',base+r'''
using u64=unsigned long long;static int g_arrowScan=0,walks=0;static struct{int xr=4;}g_cfg;
'''+arrow+r'''
int main(){tick();check(!walks,"legacy arrow address walk off by default");g_arrowScan=1;tick();check(walks==1,"explicit arrow research runs");g_cfg.xr=0;tick();check(walks==1,"flat unsupported scan stays off");std::puts("PASS actual arrow scan address-walk guard");}
''')
# Automatic action-ring dumps are research; the stow learner is gameplay.
start=s.index('    { static u64 seenDr = 0;')
end=s.index('    tq2 = afwt::us();',start)
run('automatic_action_dumps',base+r'''
#include <atomic>
using u64=unsigned long long;
static int g_ctOn=0,dumps=0,learns=0;static struct{int census=0;}g_cfg;
static std::atomic<u64>g_modeDrawAt{0},g_putAwayAt{0},g_drawChordAt{0};
static u64 now=5000;static u64 GetTickCount64(){return now;}
namespace gtr{namespace r6{static void actDump(u64,const char*){++dumps;}static void stowLearn(u64){++learns;}}}
static void tick(){
'''+s[start:end]+r'''
}
int main(){g_modeDrawAt=g_putAwayAt=4000;tick();
 check(!dumps&&learns==1,"automatic research dumps off, native stow learning preserved");
 now=7000;g_modeDrawAt=g_putAwayAt=6000;g_cfg.census=1;tick();
 check(dumps==2&&learns==2,"explicit census restores action evidence");
 now=9000;g_modeDrawAt=g_putAwayAt=8000;g_cfg.census=0;g_ctOn=1;tick();
 check(dumps==4&&learns==3,"explicit combat research restores action evidence");
 std::puts("PASS automatic action dumps opt-in, functional stow learning preserved");}
''')
