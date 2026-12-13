"""Compile the actual body-fade watchdog; no game or desktop is used."""
from pathlib import Path
import argparse
import subprocess

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--compiler', type=Path, required=True)
parser.add_argument('--source', type=Path, default=root/'mod/src/gotvr.cpp')
args = parser.parse_args()
source = args.source.read_text()
begin = source.index('static void cancelBodyFades(u64 now) {')
end = source.index('static void bodyStep(', begin)
production = source[begin:end]
prelude = r'''
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include "horse_mount.h"
#include "fade_hold.h"
#include "scene_transition.h"
using u64=uint64_t;using u32=uint32_t;
namespace vrin {static bool scout=false; static bool scoutUse(){return scout;}}
static std::atomic<int> g_jinMode{15};
static std::atomic<u32> g_crawlReleased{0},g_mountReleased{0};
static int g_crawlMaxMs=2200,g_horseMaxMs=2500;
static int g_crawlUseHold=1,g_crawlUseMaxMs=3200,g_crawlFade=1;static std::atomic<int> g_sceneBarsPub{0};   // 23 Nov: a crack / a crawl-under keeps the crawl's black (crawlUseHolding)
static u64 bodyLastMs=0;
static horse_mount::State mountFadeState;
static fade_hold::State crawlFadeState;
static void logf(const char*,...){}
'''
tests = r'''
static void check(bool pass,const char *why){
    if(!pass){std::fprintf(stderr,"FAIL %s\n",why);std::exit(1);}
}
static void reset(){
    mountFadeState={};crawlFadeState={};g_crawlReleased=g_mountReleased=0;
    bodyLastMs=1100;g_jinMode=15;g_crawlMaxMs=2200;g_horseMaxMs=2500;
}
static void mount(bool immediate){
    mountFadeState.step(1000,1,25,false,true);
    mountFadeState.step(1100,15,25,false,true,2500,700,700,300,8,false,250,immediate);
    check(mountFadeState.phase==horse_mount::State::Seat,"native mount setup");
}
int main(){
    // Good mounts still settle, align once, release, and never re-trigger on
    // a horse jump/load. No change to accepted facing or camera height.
    check(horse_mount::selfTest(),"existing mount/follow behavior");
    check(fade_hold::selfTest(),"existing crawl behavior");
    reset();mount(true);
    scene_transition::Host host;
    for(u64 t=1100;t<=1500;t+=10)host.step(7,0,t);
    check(host.alpha==1,"mount requested an opaque headset frame");
    maintainBodyFades(3599,false);
    check(mountFadeState.wantsBlack(),"stalled mount retains its bounded seat interval");
    maintainBodyFades(3600,false);
    check(!mountFadeState.busy()&&g_mountReleased==mountFadeState.request,
          "stalled immediate mount releases black at the deadline");
    check(mountFadeState.applied==0,"watchdog never aligns from stale pose");
    for(u64 t=3600;t<=4100;t+=10)host.step(7,g_mountReleased==1?7:0,t);
    check(host.alpha==0,"released request reaches visible headset image");
    maintainBodyFades(4200,false);
    check(mountFadeState.applied==0&&g_mountReleased==1,"release is idempotent");

    reset();mount(true);bodyLastMs=3599;
    maintainBodyFades(3600,false);
    check(mountFadeState.busy(),"live body step retains normal mount alignment ownership");
    bodyLastMs=1100;maintainBodyFades(3600,false);
    check(!mountFadeState.busy(),"only stopped body permits expiry cancellation");

    reset();mount(false);maintainBodyFades(3600,false);
    check(!mountFadeState.busy()&&mountFadeState.request==0&&mountFadeState.applied==0,
          "stalled non-immediate seat resets without inventing a fade or turn");
    reset();mount(false);
    mountFadeState.step(1800,15,25,false,true);
    check(mountFadeState.phase==horse_mount::State::Dark,"normal settled dark phase");
    bodyLastMs=1800;maintainBodyFades(2499,false);
    check(mountFadeState.wantsBlack(),"dark acknowledgement interval retained");
    maintainBodyFades(2500,false);
    check(!mountFadeState.busy()&&g_mountReleased==1&&mountFadeState.applied==0,
          "stalled dark phase cancels on native dark timeout");

    reset();mount(true);maintainBodyFades(1150,true);
    check(!mountFadeState.busy()&&g_mountReleased==1&&mountFadeState.applied==0,
          "context loss still cancels immediately without turn");
    reset();mount(true);maintainBodyFades(900,false);
    check(!mountFadeState.busy()&&mountFadeState.applied==0,"clock rollback refuses stale mount");
    reset();crawlFadeState.begin(1100);maintainBodyFades(3299,false);
    check(crawlFadeState.wantsBlack(),"crawl deadline unchanged");
    g_jinMode=7;check(crawlUseHolding(1300),"ordinary use still holds");
    vrin::scout=true; check(!crawlUseHolding(1300),"survey cannot prolong a crawl fade");vrin::scout=false;g_jinMode=15;
    maintainBodyFades(3300,false);
    check(!crawlFadeState.wantsBlack()&&g_crawlReleased==1&&crawlFadeState.applied==0,
          "crawl watchdog still cancels without turn");
    puts("body fade lifecycle: actual watchdog mount/crawl bounds, context loss, normal alignment and visible release PASS");
}
'''
out = root/'build/body-fade-lifecycle-check'
out.mkdir(parents=True, exist_ok=True)
cpp = out/'body_fade_lifecycle.cpp'
cpp.write_text(prelude+production+tests)
exe = out/'body_fade_lifecycle_test.exe'
compiler = args.compiler/'clang++.exe' if args.compiler.is_dir() else args.compiler
subprocess.run([str(compiler), '-std=c++17', '-O2', '-static', '-I', str(root/'mod/src'),
                str(cpp), '-o', str(exe)], check=True)
subprocess.run([str(exe)], check=True)
