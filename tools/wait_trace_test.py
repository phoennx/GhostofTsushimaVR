"""Exercise production wait wrappers, copy observer and drain. No driver, window or simulator required."""
from pathlib import Path
import argparse, subprocess, tempfile
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler',required=True)
a=p.parse_args()
cc=Path(a.compiler)
if cc.is_dir():cc=cc/'clang++.exe'
root=Path(__file__).resolve().parents[1]
src=root/'mod'/'src'
dll=(src/'gotvr.cpp').read_text(encoding='utf-8-sig')
host=(src/'host.cpp').read_text(encoding='utf-8-sig')
wrappers=dll[dll.index('static wait_trace::Rows slowRecords;'):dll.index('#undef TW_WRAP')+len('#undef TW_WRAP')]
copy=host[host.index('static wait_trace::Monitor copyMonitor;'):host.index('\n}',host.index('static void drainCopyHistory()'))+2]
assert 'GetCompletedValue' not in copy and 'SetEventOnCompletion' not in copy
assert 'sampled.consider(sl.gen,sl.fence,sl.frame);' in host
assert 'const u64 lastHostDone=ownFence ? ownFence->GetCompletedValue() : 0;' in host
assert 'if(ownFence && lastHostDone<ownVal[(ring+1)%3])' in host
assert 'copyMonitor.sample(useGame && gameFresh && gameFence && ownFence && focused && fs.shouldRender' in host
assert 'drainCopyHistory();' in host[host.index('if(frameAfterControl-at>=5000000)'):]
assert 'drainWaits();' in dll[dll.index('static void line(u64 ticks)'):]
assert 'logf(' not in wrappers[:wrappers.index('static void drainWaits()')]
pre=r'''
#include "wait_trace.h"
#include <cassert>
#include <cstring>
#include <cstdio>
#include <cstdarg>
#include <initializer_list>
using u32=std::uint32_t;using u64=std::uint64_t;using DWORD=u32;using HANDLE=void*;using BOOL=int;using USHORT=unsigned short;
#define WINAPI
constexpr DWORD WAIT_FAILED=0xffffffffU;
static unsigned err=0,stacks=0,calls=0,logs=0,frame=16131,timeoutArg=0;
static unsigned char* g_base=(unsigned char*)&frame;
constexpr unsigned RVA_FRAMECTR=0;
static DWORD GetLastError(){return err;}
static void SetLastError(DWORD e){err=e;}
namespace game_layout { static bool updated=true; }
namespace afwt { static u64 now=508106005300ull;static u64 us(){return now;} }
static u64 GetTickCount64(){return afwt::us()/1000;}
static USHORT RtlCaptureStackBackTrace(int, int, void**, void*){++stacks;err=421;return 0;}
static unsigned depth=0;static bool enabled=true;
static bool want(){return enabled&&!depth;}
static std::atomic<u64> lastSubmitted{16130},lastObservedDone{16128};
static u64 elapsed=0,incr=0;static DWORD answer=0;
static DWORD run(DWORD ms){++calls;err=901;timeoutArg=ms;afwt::now+=incr;return answer;}
static DWORD oWso(HANDLE, DWORD ms){return run(ms);}
static DWORD oWsoEx(HANDLE, DWORD ms,BOOL){return run(ms);}
static DWORD oWmo(DWORD,const HANDLE*,BOOL,DWORD ms){return run(ms);}
static DWORD oWmoEx(DWORD,const HANDLE*,BOOL,DWORD ms,BOOL){return run(ms);}
static DWORD oSlEx(DWORD ms, BOOL){return run(ms);}
static void oSl(DWORD ms){run(ms);}
static void note(u64,u64 t){elapsed+=t;}
static char msg[640];
static void logf(const char*fmt,...){va_list args;va_start(args,fmt);int n=std::vsnprintf(msg,sizeof msg,fmt,args);va_end(args);++logs;assert(n>0 && n<640);}
'''
run=r'''
using namespace wait_trace;
static Snapshot s(u64 t,u64 done=12,u64 pub=13,u64 own=35,I gen=4){
    return {508106000+t/1000,508106000000ull+t,done,own,pub,gen,16131};
}
int main(){
    // Common calls, outside-scope calls and nested wrappers must be invisible.
    Wait w{};incr=39999;answer=258;
    assert(hWso(nullptr,49)==258 && elapsed==39999 && timeoutArg==49 && calls==1);
    assert(!slowRecords.pop(w) && stacks==0 && !depth && !logs);
    incr=500000;enabled=false;hSl(450);enabled=true;
    depth++;assert(hWsoEx(nullptr,310,0)==258);depth--;
    assert(calls==3 && !slowRecords.pop(w) && elapsed==39999);
    // Genuine fence signature and both native call paths, including a June build.
    const auto base=(u64)g_base;
    slow(Call::single,base+0x4f9b6e,165700,0xffffffffU,0);
    assert(err==901 && stacks==1 && !logs);
    assert(slowRecords.pop(w) && w.frame==16131 && w.fence() && w.submitted==16130 && w.observed==16128);
    assert(w.duration==165700 && w.timeout==0xffffffffU && w.error==0 && !std::strcmp(w.path(),"game-fence"));
    void *addresses[]={(void*)(base+0xeeeeeeeeULL),(void*)(base+0x4f9b6e),(void*)(base+0x4f816d),(void*)(base+0x577a9b)};
    w.stack(base,addresses,4);assert(!std::strcmp(w.path(),"game-fence-begin") && w.parent[1]==0x577a9b);
    addresses[2]=(void*)(base+0x502bf8);w.stack(base,addresses,4);assert(!std::strcmp(w.path(),"game-fence-end"));
    w.november=false;assert(!w.fence());w.site=0x4f9d6e;assert(w.fence()&&!std::strcmp(w.path(),"game-fence"));
    w.api=Call::sleep;assert(!w.fence());
    // No modified timeout, result or repeat calls. Sleep returns no status.
    answer=WAIT_FAILED;incr=40000;assert(hWso(nullptr,91)==WAIT_FAILED && timeoutArg==91 && !depth && err==901);
    assert(slowRecords.pop(w) && w.api==Call::single && w.error==901 && w.duration==40000);
    answer=258;
    assert(hWsoEx(nullptr,178,1)==258);assert(slowRecords.pop(w) && w.api==Call::singleEx && w.timeout==178);
    assert(hWmo(1,nullptr,0,9)==258);assert(slowRecords.pop(w) && w.api==Call::multiple && !w.error);
    assert(hWmoEx(1,nullptr,0,11,0)==258);assert(slowRecords.pop(w) && w.api==Call::multipleEx);
    hSl(112);assert(slowRecords.pop(w) && w.api==Call::sleep && !w.result);
    assert(hSlEx(105,1)==258);assert(slowRecords.pop(w) && w.api==Call::sleepEx && w.result==258);
    assert(!logs && calls==9 && !depth);
    for(unsigned j=0;j<21;j++)slowRecords.push(w);
    assert(slowRecords.dropped==5);drainWaits();assert(logs==17 && !slowRecords.pop(w));
    auto o=s(0);o.consider(5,19,101);o.consider(4,UINT64_MAX,22);o.consider(4,2,100);assert(o.published==13 && o.frame==16131);
    o.consider(4,14,170);assert(o.published==14 && o.frame==170);
    // Repeated headset polls in a .262-like game stall. Eye publication 13
    // stays incomplete, even while target 14/15 and host GPU serials advance.
    for(unsigned i=0;i<12;i++)copyMonitor.sample(s(i*13889ull,12,13+i/4,35+i));
    copyMonitor.sample(s(166700,13,15,48));
    assert(copyMonitor.n==1 && copyMonitor.rows[0].pending && copyMonitor.rows[0].first.published==13 && copyMonitor.rows[0].last.published==15);
    drainCopyHistory();assert(logs==18 && std::strstr(msg,"published-incomplete") && std::strstr(msg,"35..46"));
    // Completed renderer with no new source and an ongoing report.
    Monitor x{};for(unsigned i=0;i<12;i++)x.sample(s(i*13889ull,13,13));
    unsigned hit=0;x.drain([&](const Span&b,bool open){assert(open&&!b.pending&&b.elapsed()>150000);hit++;});assert(hit==1);
    x.sample(s(170000,13,14));assert(x.n==1&&!x.rows[0].pending);
    // No false positives on queue turnover, missed observations, discontinuity or device removal.
    Monitor p{};
    for(unsigned i=0;i<1000;i++)p.sample(s(i*41667ull,11+i,13+i,35+i));
    p.finish();assert(!p.n);
    for(unsigned i=0;i<20;i++)p.sample(s(i*55000ull));
    p.finish();assert(!p.n);
    p.sample(s(0));p.sample(s(40000));p.sample(s(50000,UINT64_MAX));p.sample(s(80000));p.finish();assert(!p.n);
    p.sample(s(0));p.sample(s(40000));p.sample(s(50000,12,13,35,5));p.sample(s(80000,12,13,35,5));p.finish();assert(!p.n);
    for(unsigned period : {6944u,8333u,11111u,12500u,13889u,16667u,22222u,27778u,33333u,41667u}){
        Monitor stable{}; for(unsigned i=0;i<1000;i++)stable.sample(s(period*u64(i),i+1,i+2,31+i));stable.finish();assert(!stable.n);
        for(unsigned i=0;period*i<165700;i++)stable.sample(s(period*u64(i),100,101,31+i));
        stable.finish();assert(stable.n==1 && stable.rows[0].pending);
    }
    for(unsigned i=0;i<20;i++){for(unsigned j=0;j<6;j++)p.sample(s(j*15000ull,9,10));p.finish();}
    assert(p.n==16&&p.dropped==4);
    puts("PASS wait API/timeout/return/errors, nested + fast waits, caller/path evidence, bounds, pending vs completed, turnover, disjoint samples, rates 24-144 Hz");
}
'''
with tempfile.TemporaryDirectory(dir=root) as t:
    exe=Path(t)/'wait_trace_test.exe'
    cpp=Path(t)/'wait_trace_test.cpp'
    cpp.write_text(pre+wrappers+'\n'+copy+run,encoding='utf8')
    subprocess.run([str(cc),'-std=c++17','-O2','-static','-I'+str(src),str(cpp),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
