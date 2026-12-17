"""Compile the actual AFW producer wait and model asynchronous host publications."""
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
host=(src/'host.cpp').read_text(encoding='utf8')
start=game.index('static bool afwTicketReady(')
producer=game[start:game.index('\nstatic ',game.index('    g_afwPaceUs +=',start))]
consume=next(l for l in game.splitlines() if 'g_afwTicket = psq;' in l)
for signature in ('publishGamePose(next.state','publishGamePose(fs,target'):
    body=host[host.index(signature):].splitlines()
    assert body[1].strip()=='if(S->afwOn)afwPoseSignal.notify(g_pid);'
cpp=r'''
#include "render_tracking.h"
#include <atomic>
#include <cassert>
#include <cstdio>
#include <initializer_list>
using u32=uint32_t;using u64=uint64_t;
GvShared shared,*S=&shared;
int g_afwPace=1,g_afwPoseWaitMs=50;
LONG g_afwTicket=2;bool g_afwStalled=false;
u64 g_afwPaceWaits,g_afwPaceFree,g_afwPaceUs,g_afwPaceTimeouts,g_afwPaceNoPose,g_afwPaceUnpaced;
int opens=0,closed=0,sleeps=0,waits=0;
u64 now=1000000,due=0,coarse=1000;
enum Mode{Normal,Failure,Stuck,Stale,Torn,Lost,Absent}mode;
static HANDLE token(){return (HANDLE)(uintptr_t)17;}
static HANDLE lookup(const wchar_t* key){
    ++opens;
    wchar_t suffix[32];_snwprintf(suffix,32,L"_afw_pose_%u",S->hostPid);
    assert(wcsstr(key,suffix));
    return mode==Absent?nullptr:token();
}
static void advance(u64 delta){
    now+=delta;
    if(now>=due){
        if(mode==Lost)S->poseValid=0;
        else S->poseSeq=4;
    }
}
static DWORD wait(DWORD timeout){
    assert(++waits<100 && timeout==1);
    if(mode==Failure)return WAIT_FAILED;
    if(mode==Stuck || (mode==Stale && waits==1))return WAIT_OBJECT_0;
    if(mode==Torn && waits==1){S->poseSeq=3;return WAIT_OBJECT_0;}
    if(now+coarse>=due){advance(due-now);return WAIT_OBJECT_0;}
    advance(coarse);return WAIT_TIMEOUT;
}
static void pauseOne(int ms){assert(ms==1&&++sleeps<100);advance(coarse);}
#define Sleep(ms) pauseOne(ms)
#define GetTickCount64() (::now/1000)
#define WaitForSingleObject(h,ms) ::wait(ms)
#define OpenEventW(flags,inherit,key) lookup(key)
#define CloseHandle(h) (++closed)
#define QueryPerformanceFrequency(f) ((f)->QuadPart=1000000)
#define QueryPerformanceCounter(q) ((q)->QuadPart=now)
#include "afw_pose_signal.h"
'''+producer+r'''
static void consumedTickets(){
    struct Config{int xr=4;} g_cfg;
    std::atomic<int> g_afw{1};
    GvShared data{};
    render_tracking::Cache cache;
    for(u32 start:{2u,0x7FFFFFFEu,0xFFFFFFFEu}){
        cache={};data={};g_afw=1;
        data.poseValid=data.inActive=1;data.hostRecenterSeq=11;
        data.poseSeq=LONG(start);data.displayTime=data.inTime=100000000;data.poseFrame=100;
        render_tracking::Sample sample{};
        assert(cache.read(data,7,sample)==render_tracking::Result::matched);
        // Start one tick. Let a legacy host advance head before hands.
        data.poseSeq=LONG(start+2);data.poseFrame++;data.displayTime+=11111111;
        g_afwTicket=data.poseSeq;
        auto read=[&](){
            const auto trackingResult=cache.read(data,7,sample);
            const LONG psq=sample.seq;
'''+consume+r'''
            return trackingResult;
        };
        assert(read()==render_tracking::Result::reused && (u32)sample.seq==start);
        assert(afwPaceStep(data.poseSeq,g_afwTicket,1,false)==1);
        data.inTime=data.displayTime;data.poseSeq=LONG(start+4);data.poseFrame++;
        assert(read()==render_tracking::Result::matched && g_afwTicket==data.poseSeq);
        data.displayTime+=60000000;data.poseSeq=LONG(start+6);
        assert(read()==render_tracking::Result::headOnly && g_afwTicket==data.poseSeq);
        g_afw=0;data.poseSeq=LONG(start+8);data.inTime=data.displayTime;
        assert(read()==render_tracking::Result::matched && (u32)g_afwTicket==start+6);
    }
}
static void start(Mode m,u64 target){
    mode=m; waits=sleeps=0;S->poseValid=1;S->poseSeq=g_afwTicket=2;g_afwStalled=false;
    due=target?now+target:UINT64_MAX;
}
int main(){
 consumedTickets();
 S->hostPid=201;
 for(u64 tick:{1000u,15625u}) {
  coarse=tick;
  for(auto m:{Normal,Torn,Stale})for(auto delay:{70u,1010u,9876u,18501u,45321u}){
      start(m,delay);const auto first=now;afwPace();
      assert(g_afwTicket==4 && now-first==delay && !g_afwStalled && !sleeps);
  }
  start(Lost,2400);const auto lost=g_afwPaceNoPose;afwPace();
  assert(!S->poseValid && g_afwTicket==2 && g_afwPaceNoPose==lost+1);
  for(auto m:{Normal,Stuck,Failure}){
      start(m,0);const auto first=now,count=g_afwPaceTimeouts;afwPace();
      assert(now-first>50000 && now-first<=50000+tick && g_afwStalled && g_afwPaceTimeouts==count+1);
      if(m==Stuck)assert(waits==2 && sleeps>0);
      if(m==Failure)assert(waits==1 && sleeps>0);
      const auto stopped=now;afwPace();assert(stopped==now);
      S->poseSeq=4;afwPace();assert(!g_afwStalled && g_afwTicket==4);
  }
 }
 assert(opens==1);coarse=1000;
 ++S->hostPid;start(Absent,2510);afwPace();
 assert(opens==2 && closed==1 && sleeps==3 && !waits && g_afwTicket==4);
 start(Absent,2510);afwPace();assert(opens==2 && sleeps==3);
 ++S->hostPid;start(Normal,930);afwPace();
 assert(opens==3 && !sleeps && waits==1 && g_afwTicket==4);
 start(Normal,0);S->poseSeq=4;afwPace();assert(!waits && !sleeps);
 start(Normal,0);g_afwPace=0;afwPace();assert(!waits && !sleeps);
 puts("AFW event wake, coarse timer, timeout, absent/old host, restart, tracking loss, stale, torn and legacy tracking samples passed");
}
'''
base=args.output/'afw_pose_signal_test'
base.with_suffix('.cpp').write_text(cpp,encoding='utf8')
subprocess.run([args.compiler,'-std=c++17','-O2','-static','-I'+str(src),
                base.with_suffix('.cpp'),'-o',base.with_suffix('.exe')],check=True)
subprocess.run([base.with_suffix('.exe')],check=True)
