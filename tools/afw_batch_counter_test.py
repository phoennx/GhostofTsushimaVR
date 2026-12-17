"""Exercise the production batch census across concurrent AFW workers and mode changes."""
import argparse
from pathlib import Path
import subprocess

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--compiler',required=True,type=Path)
parser.add_argument('--output',required=True,type=Path)
args=parser.parse_args()
args.output.mkdir(parents=True,exist_ok=True)
root=Path(__file__).resolve().parents[1]
game=(root/'mod/src/gotvr.cpp').read_text(encoding='utf8')
bins=next(line for line in game.splitlines() if line.startswith('static std::atomic<u32> gcFn['))
first=game.index('static inline bool classBin(')
last=game.index('\n',game.index('static void gcLog()',first))
cpp=r'''
#include <atomic>
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <thread>
#include <vector>
using u32=uint32_t;
static std::atomic<int> g_afw{0};
struct Shared {std::atomic<int> afwOn{};} state;
Shared* S=&state;
static u32 key(u32 i){return 0x20010u+0x90u*i;}
static u32 drain[96],logs;
// Count from the exact bcensus line, including keys with zero new draws.
static void logf(const char*,const char* s){
    int i=0,len=0;u32 k,n;
    while(std::sscanf(s," %x:%u%n",&k,&n,&len)==2){
        assert(len>0 && i<96 && key(i)==k);
        drain[i++]+=n;s+=len;
    }
    assert(i==96 && !*s);++logs;
}
'''+bins+'\n'+game[first:last]+r'''
int main(){
    static_assert(alignof(AfwBatchCounts)>=64 && !(sizeof(AfwBatchCounts)%64));
    for(auto &row:gcAfw)assert(!(uintptr_t(&row)&63));
    // Ordered first-use bins, no AFW, zero keys, and overflow unchanged.
    gcCount(0);
    for(u32 i=0;i<99;++i)gcCount(key(i));
    for(int i=0;i<96;++i)assert(gcFn[i]==key(i) && gcN[i]==1);
    gcLog();
    for(auto v:drain)assert(v==1);
    state.afwOn=1;gcCount(key(0));
    g_afw=1;state.afwOn=0;gcCount(key(0));
    S=nullptr;gcCount(key(0));S=&state;
    assert(!gcAfwNext && gcN[0]==3);
    // Wrap both the worker index and the physical row count. Run a mode
    // switch and the real log drain concurrently with updates.
    constexpr u32 threads=37,reps=300;
    gcAfwNext=UINT32_MAX-16u;
    state.afwOn=1;
    std::vector<std::thread> workers;
    for(u32 j=0;j<threads;++j)workers.emplace_back([=](){
        for(u32 k=0;k<reps;++k)
            for(u32 i=0;i<96;++i)gcCount(key((i+j)%96u));
    });
    for(u32 i=0;i<8;++i){g_afw=i&1;state.afwOn=(i+1)%3!=0;gcLog();}
    state.afwOn=1;g_afw=1;
    for(auto &w:workers)w.join();
    // Deterministically exercise turnover even if scheduling ran a whole
    // worker cohort on the disabled path.
    auto start=gcAfwNext.load();
    workers.clear();
    for(u32 j=0;j<threads;++j)workers.emplace_back([](){gcCount(key(1));});
    for(auto &w:workers)w.join();
    assert(gcAfwNext==u32(start+threads) && gcAfwNext<2*threads);
    g_afw=0;state.afwOn=0;
    gcLog();gcLog();
    for(u32 i=0;i<96;++i){
        assert(drain[i]==1+threads*reps+(i==0?3:i==1?threads:0));
        assert(!gcDrain(i));
    }
    // The public format remains a 32-bit cumulative count.
    gcN[4]=UINT32_MAX-1;gcAfw[0].n[4]=3;
    assert(gcDrain(4)==1 && !gcDrain(4));
    std::printf("AFW batch census: %u command drains, %u worker starts, %u concurrent draws, counters exact\n",
                logs,2*threads,threads*reps*96);
}
'''
source=args.output/'afw_batch_counter_test.cpp'
source.write_text(cpp,encoding='utf8')
exe=source.with_suffix('.exe')
subprocess.run([str(args.compiler),'-O2','-std=c++17','-static',str(source),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)
