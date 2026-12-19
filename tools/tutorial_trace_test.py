"""Exercise actual dormant tutorial queue, input/output integration and worker clock reader."""
from pathlib import Path
import argparse,subprocess
root=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser(description=__doc__);p.add_argument('--compiler',type=Path,required=True);a=p.parse_args()
s=(root/'mod/src/gotvr.cpp').read_text();v=(root/'mod/src/vrinput.h').read_text()
def block(text,needle):
 b=text.index(needle);i=text.index('{',b);d=1;j=i+1
 while d:d+=(text[j]=='{')-(text[j]=='}');j+=1
 return text[b:j]
raw=block(v,'if(tutorial_trace::active()){auto &r=tutorial_trace::raw;')
live=block(v,'if(tutorial_trace::active()){tutorial_trace::raw.live=')
assert v.index(raw)>v.index('if (!gvRead(&S->inSeq') and v.index(raw)<v.index('static input_context::MenuRelease menuRelease;')
launch=block(s,'static void hLaunch(u8 *act)')
assert launch.index('tutorial_trace::Launch')>launch.index('stowSkip(') and launch.index('tutorial_trace::Launch')<launch.rindex('oLaunch(act);')
stop=block(s,'static void hStop(u8 *act)')
stop=stop[stop.index('{')+1:stop.index('AcquireSRWLockExclusive(&g_activityLock)')]
assert '#include "movement_stall_receipt.inc"' not in s and 'movementStallReceipt(now);' not in s
for token in ('tutorial_trace::Stop','tutorial_trace::Plan','tutorial_trace::Outcome','tutorial_trace::Target','tutorialTraceTick(now);','!strcmp(k,"tutorialtrace")'):assert token in s
flat_poll=s[s.index('#ifdef GOTVR_SCRIPTED_OBSERVER\n        // The flat observer has xr=0,'):]
flat_poll=flat_poll[:flat_poll.index('#endif')]
assert 'nd::fileTick(g_dir);' in flat_poll and 'fov::soloFileTick' not in flat_poll
cpp=r'''
#include <windows.h>
#include <xinput.h>
#include <atomic>
#include <cassert>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>
#include <thread>
using u8=unsigned char;using u32=uint32_t;using u64=uint64_t;
static u64 clockNow=1000;static u64 mockNow(){return clockNow;}
#define GetTickCount64 mockNow
#include "tutorial_trace.h"
static std::atomic<int>g_flatRender{0},g_activityMode{0},g_jinMode{1},g_cineCur{0};static std::atomic<u32>g_renderEpoch{7};static bool g_playFlat=false;
static bool activity=false,ladder=false,cine=false;static bool activityBody(){return activity;}static bool ladderBody(){return ladder;}
namespace scripted_activity{enum{Haiku=4};}namespace ladder_policy{static bool blockMovement(bool a,bool l){return a&&!l;}}
namespace ui{static std::atomic<int> downTp{0},hwTp{0};static std::atomic<int>worldMode{2},pausedTick{0},loadingTick{0};static int reason=0;static int fpBlockReason(){return reason;}}
static u32 nativeFrame=22;static u32 frameCtr(){return nativeFrame;}
namespace fp{static u8*hero=(u8*)0x123400;static bool clearHeroOnRead=false;static unsigned heroReads=0;static u8*heroPtr(){++heroReads;auto*h=hero;if(clearHeroOnRead){hero=nullptr;clearHeroOnRead=false;}return h;}static std::atomic<u64>rigEpoch{9};static std::atomic<float>speedMs{0};}
static bool readable(const void*p,size_t){return p!=nullptr;}static u64 flrId(u8*){return 42;}
// Playback's weak-handle cleanup is independent of the tutorial recorder.
static int retireNotices=0;
static void replayStopped(u8 *act){assert(act);++retireNotices;}
static void stopRecorder(u8*act){@STOP@}
namespace fp{static std::atomic<int>rigKind{0};}
namespace cbt{namespace trainingNative{static std::atomic<u64> trainingPadSerial{0};static u32 filterTap(u32 f,u64){return f;}}}
namespace vrin{
@BUTTONS@
static std::atomic<u64>nForced{0},forceUntil{0},forceFrom{0},guardButtonUntil{0},guardButtonReadUntil{0};static std::atomic<u32>forceMask{0};
@FORCED@
static XINPUT_GAMEPAD last{},wanted{},promptObserved{};static DWORD packet=0;struct XS{DWORD packet;XINPUT_GAMEPAD g;};
static void promptPhysicalPad(const XINPUT_GAMEPAD &g){promptObserved=g;}template<class...T>static void cutsceneSkipPad(T&&...){}
static std::atomic<unsigned> deliveredInput{0};
static bool built=true,armMid=false,liveInput=true,rawAvailable=true;static bool manualThird(){return false;}
static void filterChoiceSticks(XINPUT_GAMEPAD&,const XINPUT_GAMEPAD&){}
static bool cinematicInput(){return cine;}
static float rawAxes[4]={.5f,-.25f,.75f,.1f};
static bool build(XINPUT_GAMEPAD&g,bool){g=wanted;if(armMid)tutorial_trace::arm(clockNow,1000);
 struct Hand{float stick[2];u32 buttons;};Hand hd[2]={{{rawAxes[0],rawAxes[1]},2},{{rawAxes[2],rawAxes[3]},4}};u32 act=liveInput?1:0;u64 smp=123;
 if(rawAvailable){@RAW@}
 const bool live=liveInput;const u64 now=clockNow,lastSmpT=clockNow-12;
 @LIVE@
 return built;
}
@FLAT@
@OBSERVER@
@PAD@
}
static float nativeClock[0xf4/4];static u8*g_base=(u8*)nativeClock;static constexpr int RVA_CLOCK=0;static int copies=0;
static bool readableClock=true;static bool gv_safe_copy(void*d,const void*s,size_t n){++copies;if(!readableClock)return false;memcpy(d,s,n);return true;}
static std::vector<std::string>logs;static void logf(const char*f,...){char b[2048];va_list a;va_start(a,f);vsnprintf(b,sizeof b,f,a);va_end(a);logs.emplace_back(b);}
namespace tutorial_time_trace{static u32 timeMask=15,moveMask=7;static u32 install(){return timeMask;}static u32 installMovement(){return moveMask;}static u32 hookMask(){return timeMask;}static u32 moveHookMask(){return moveMask;}}
static void runCommand(const char*k,const char*v){do{@COMMAND@}while(false);}
#include "tutorial_trace_worker.inc"
static void clear(){tutorial_trace::arm(clockNow,0);tutorial_trace::Record out[64];while(tutorial_trace::pending.load())tutorial_trace::take(clockNow,out,64);}
static tutorial_trace::Record one(){tutorial_trace::Record r{};auto b=tutorial_trace::take(clockNow,&r,1);assert(b.count==1);return r;}
int main(){using namespace tutorial_trace;using namespace vrin;
 for(float &x:nativeClock)x=1;float unchanged[0xf4/4];memcpy(unchanged,nativeClock,sizeof unchanged);
 XS state{};wanted.sThumbLX=12345;wanted.sThumbLY=-2345;wanted.wButtons=0x4000;
 auto expected=state;assert(padImpl(0,(u8*)&state,false));expected=state;
 assert(!promptObserved.wButtons && wanted.wButtons); // synthetic output is never reported as a physical pad
 tutorialTraceTick(clockNow);assert(!pending&&!copies&&logs.empty()); // dormant has no clock read/log
 assert(arm(clockNow,40000));assert(until==clockNow+30000);assert(!arm(clockNow,1000));
 state={};assert(padImpl(0,(u8*)&state,false));assert(memcmp(&state.g,&expected.g,sizeof state.g)==0);
 auto r=one();assert(r.kind==Pad&&r.owner==0x123400&&r.rig==9&&r.frame==22&&r.epoch==7);
 assert(r.flags==11&&r.data[0]==.5f&&r.data[4]==12345&&r.data[8]==12345&&r.id==123&&r.object==12&&r.sampleAt==clockNow);
 assert(r.words[2]==0x4000&&r.words[3]==0x4000);
 assert(padImpl(0,(u8*)&state,false));assert(read==write); // same packet throttle
 ++clockNow;activity=true;assert(padImpl(0,(u8*)&state,false));r=one();assert((r.flags&64)&&r.data[4]==12345&&r.data[8]==0);activity=false;
 ++clockNow;fp::rigEpoch=10;g_renderEpoch=8;fp::hero=(u8*)0x567800;assert(padImpl(0,(u8*)&state,false));r=one();assert(r.owner==0x567800&&r.rig==10&&r.epoch==8);
 ++clockNow;built=false;rawAvailable=false;state.g.sThumbLX=-29000;const auto saved=state;assert(!padImpl(0,(u8*)&state,true));assert(!memcmp(&state,&saved,sizeof state));r=one();assert((r.flags&256)&&!(r.flags&1)&&r.data[4]==0&&r.data[8]==-29000);
 clear();++clockNow;built=true;rawAvailable=true;armMid=true;assert(padImpl(0,(u8*)&state,false));assert(read==write);armMid=false;clear(); // arm midcall cannot borrow stale raw
 assert(arm(clockNow,1000));for(int j=0;j<11;++j){clockNow+=10;tutorialTraceTick(clockNow);}assert(copies==2);assert(!memcmp(unchanged,nativeClock,sizeof unchanged));
 nativeClock[0x84/4]=NAN;clockNow+=100;tutorialTraceTick(clockNow);assert(std::isnan(nativeClock[0x84/4]));nativeClock[0x84/4]=1;
 readableClock=false;clockNow+=100;tutorialTraceTick(clockNow);assert(logs.back().find("flags=0 ")!=std::string::npos);readableClock=true;
 clockNow+=1000;tutorialTraceTick(clockNow);assert(!pending&&logs.back().find("reason=2")!=std::string::npos); // ends without input
 assert(arm(clockNow,1000));Record e{};e.kind=Launch;e.ms=clockNow;e.owner=4;
 AcquireSRWLockExclusive(&lock);bool got=true;std::thread t([&]{got=push(e);});t.join();ReleaseSRWLockExclusive(&lock);assert(!got&&dropped==1);
 for(u32 i=0;i<capacity;++i){e.id=i;assert(push(e));}assert(!push(e)&&dropped==2);clear();
 assert(arm(clockNow,1000));clockNow--;Record out[1];auto b=take(clockNow,out,1);assert(b.finished&&b.reason==3);
 assert(!arm(UINT64_MAX-10,1000));assert(!arm(clockNow,-1));
 // Reload teardown may stop thousands of ownerless actions while hero is null.
 alignas(8) u8 action[0x40]{};const auto savedHero=fp::hero;fp::hero=nullptr;
 assert(arm(clockNow,1000));for(int i=0;i<6000;++i)stopRecorder(action);assert(retireNotices==6000);
 assert(total==0&&dropped==0); // leaves room for actual post-reload evidence
 fp::hero=savedHero;stopRecorder(action);assert(total==0); // foreign/null action owner
 memcpy(action+0x38,&savedHero,sizeof savedHero);fp::clearHeroOnRead=true;
 const auto reads=fp::heroReads;stopRecorder(action);r=one();
 assert(r.kind==Stop&&r.owner==(u64)savedHero&&fp::heroReads==reads+1);
 clear();fp::hero=savedHero;const auto dormantReads=fp::heroReads;
 stopRecorder(action);assert(fp::heroReads==dormantReads); // dormant stays dormant
 g_playFlat=true;tutorial_time_trace::moveMask=1;
 runCommand("tutorialtrace","30000");assert(!pending&&logs.back().find("accepted=0")!=std::string::npos);
 tutorial_time_trace::moveMask=7;tutorial_time_trace::timeMask=7;
 runCommand("tutorialtrace","30000");assert(!pending);
 tutorial_time_trace::timeMask=15;
 runCommand("tutorialtrace","30000");assert(pending&&logs.back().find("flatPlay=1")!=std::string::npos);
 assert(logs.back().find("nativeTimeHooks=15 nativeMoveHooks=7")!=std::string::npos);
 runCommand("tutorialtrace","0");assert(!active());clear();g_playFlat=false;
 // Save the actual emitter's complete normal capture for the analyzer fixture.
 clockNow+=2000;logs.clear();activity=ladder=cine=false;built=rawAvailable=liveInput=true;g_flatRender=0;ui::reason=0;
 runCommand("tutorialtrace","20000");const u64 start=clockNow;
 for(int i=0;i<20000;i+=20){clockNow=start+i;rawAxes[0]=i>=2000&&i<4000?-1.f:i>=4000&&i<6000?1.f:0.f;rawAxes[1]=rawAxes[2]=rawAxes[3]=0;
     wanted.sThumbLX=(SHORT)(rawAxes[0]*32767);wanted.sThumbLY=0;state={};padImpl(0,(u8*)&state,false);tutorialTraceTick(clockNow);}
 clockNow=start+20000;tutorialTraceTick(clockNow);assert(!pending);
 FILE*f=fopen("emitted.log","w");assert(f);for(const auto&line:logs)fprintf(f,"%s\n",line.c_str());fclose(f);
 puts("PASS tutorial actual pad/worker/core: dormant,30s/cap/rate/drop/deadline,raw snapshot,epoch/context/passthrough,midcall arm,unchanged controls and clock; native launch after suppression");
}
'''
for key,value in {'BUTTONS':v[v.index('enum : u32 {'):v.index('struct Out {')],'FORCED':block(v,'static u32 forcedButtons(u64 now,u64 guardEnd)'),'RAW':raw,'LIVE':live,'STOP':stop,'FLAT':block(s,'static bool padFlatCtx('),'OBSERVER':block(s,'static void tutorialTracePad('),'PAD':block(s,'static bool padImpl('),'COMMAND':block(s,'if (!strcmp(k,"tutorialtrace"))')}.items():cpp=cpp.replace('@'+key+'@',value)
out=root/'build/tutorial-trace-check';out.mkdir(parents=True,exist_ok=True);src=out/'actual.cpp';exe=out/'actual.exe';src.write_text(cpp)
compiler=a.compiler/'clang++.exe' if a.compiler.is_dir() else a.compiler
subprocess.run([str(compiler),'-std=c++17','-O2','-static','-I',str(root/'mod/src'),str(src),'-o',str(exe)],check=True)
r=subprocess.run([str(exe)],capture_output=True,text=True,cwd=out);(out/'result.txt').write_text(r.stdout+r.stderr);print(r.stdout+r.stderr,end='');raise SystemExit(r.returncode)
