"""Exercise the actual host repeat/acquire/guide-retirement block without OpenXR."""
from pathlib import Path
import argparse
import re
import subprocess

root = Path(__file__).resolve().parents[1]
ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument('--compiler', type=Path, required=True)
ap.add_argument('--source', type=Path, default=root/'mod/src/host.cpp')
ap.add_argument('--policy', type=Path, default=root/'mod/src/render_policy.h')
args = ap.parse_args()
source = args.source.read_text()
start = source.index('    const bool fgNative =')
end = source.index('    const bool uiFresh =', start)
block = source[start:end]
fresh = re.search(r'bool gameFresh = [^;]+;', source).group()
assert 'repeatNativeFg' in block and 'retireGuides' in block and 'acquire(' in block
out = root/'build/native-repeat-check'
out.mkdir(parents=True, exist_ok=True)
cache = source[source.index("struct ObsScreenCopy {"):source.index("static ObsScreenCopy obsScreen;")] if "struct ObsScreenCopy {" in source else ""
cpp = r'''
#include <cwchar>
#include "gotvr_shared.h"
#include "theatre_surface.h"
#include "@POLICY@"
#include <cstdio>
#include <cstring>
using u32=uint32_t;using u64=uint64_t;
struct Shown {bool valid=true;u32 flags=GV_SLOT_NATIVE,epoch=7,frame=100,tex=0;u64 fence=10,guideCutSerial=5;};
struct XrRect2Di {int x,y,w,h;};
static LONG texGen=17;static u32 obsMaxLayers=16;
static bool consumer=false;static bool obsNeedsPicture(u64){return consumer;}
@CACHE@
struct Chain {bool everReleased=true,broken=false;};
static int acquisitions,resets,failures;static u64 fakeNow;
static bool acquire(Chain &,u32 &){++acquisitions;return true;}
static void captureScheduling(bool){}
namespace render_bridge {
struct Config {int frameGen=1;}cfg;
static bool active=true,requested=true;
static u32 previousFrame[2]{};
static void reset(){++resets;previousFrame[0]=previousFrame[1]=0;}
}
struct Fixture {
    Shown shown[2],pick[2];Chain chain[2];
    u64 now=600,frameAt=500,beat=500;u32 epoch=7;
    int mode=1;bool guides=true,useGame=true,active=true,afw=false,guidePublished=false;
    Fixture(){shown[1].tex=3;pick[0]=shown[0];pick[1]=shown[1];}
};
struct Result {bool repeat,publish;int acquisitions,resets;};
static Result evaluate(Fixture &f){
    static GvShared shared{};GvShared *S=&shared;S->afwOn=f.afw;S->gameBeat=f.beat;
    fakeNow=f.now;
#define GetTickCount64() fakeNow
''' + fresh + r'''

    auto &shown=f.shown,&pick=f.pick;auto &eyeSc=f.chain;Chain *ch[2]={&eyeSc[0],&eyeSc[1]};
    u32 idx[2]{};bool acq[2]{};const bool useGame=f.useGame,fgGuides=f.guides;
    const bool presentationHold=false;
    const int afwA=f.afw?0:-1;
    const u32 imageEpoch=f.epoch;const u64 fgNow=f.now,fgFrameAt=f.frameAt;
    render_bridge::cfg.frameGen=f.mode;render_bridge::active=f.active;
    render_bridge::previousFrame[0]=render_bridge::previousFrame[1]=f.guidePublished?100:0;
    acquisitions=resets=0;
''' + block + r'''
#undef GetTickCount64
    return {fgRepeat,fgPublish,acquisitions,resets};
}
static void check(bool ok,const char *name){if(!ok){++failures;std::printf("FAIL: %s\n",name);}}
int main(){
    for(u64 age:{249ull,250ull,650ull,1200ull,1499ull}){
        Fixture f;f.now=f.frameAt+age;const auto r=evaluate(f);
        std::printf("optical age=%llu repeat=%d acquisitions=%d guide-resets=%d\n",age,r.repeat,r.acquisitions,r.resets);
        check(r.repeat&&r.acquisitions==0&&!r.publish,"unchanged live optical endpoint must not be released as fresh during native stall");
    }
    {Fixture f;f.guides=false;check(evaluate(f).repeat,"optical color reuse does not need motion guides");}
    for(int mode:{2,3}){
        Fixture f;f.mode=mode;f.guidePublished=true;f.now=f.frameAt+500;
        const auto r=evaluate(f);check(r.repeat&&r.acquisitions==0&&r.resets==1&&!r.publish,"guided250ms retirement must not manufacture a new color endpoint");
        f.guidePublished=false;const auto retired=evaluate(f);
        check(retired.repeat&&retired.acquisitions==0&&retired.resets==0&&!retired.publish,"already retired guides do not force repeated color capture");
        f.pick[0].frame=f.pick[1].frame=102;f.frameAt=f.now;
        const auto resumed=evaluate(f);
        check(!resumed.repeat&&resumed.acquisitions==2&&resumed.publish,"new pair after stall publishes new guides immediately");
        f.pick[0]=f.shown[0];f.pick[1]=f.shown[1];f.guidePublished=true;
        f.now=f.frameAt+100;const auto freshResult=evaluate(f);
        check(freshResult.repeat&&!freshResult.acquisitions&&!freshResult.resets,"fresh guided repeated endpoint retains prior policy");
    }
    {Fixture f;f.now=f.beat+1500;f.guidePublished=true;const auto r=evaluate(f);check(!r.repeat&&r.resets==1,"expired producer heartbeat rejects repeat and retires guides");}
    {Fixture f;f.pick[0].guideCutSerial++;check(!evaluate(f).repeat,"native cut metadata prevents reuse across cut");}
    {Fixture f;f.epoch++;check(!evaluate(f).repeat,"new render epoch rejects old shown images");}
    {Fixture f;f.pick[1].epoch++;check(!evaluate(f).repeat,"mismatched eye epoch rejects repeat");}
    {Fixture f;f.pick[1].fence++;check(!evaluate(f).repeat,"new source fence rejects repeat");}
    {Fixture f;f.pick[1].tex++;check(!evaluate(f).repeat,"new source texture rejects repeat");}
    {Fixture f;f.pick[0].frame=f.pick[1].frame=102;f.frameAt=f.now;check(!evaluate(f).repeat,"new game pair is copied immediately");}
    for(int mode:{0,4}){Fixture f;f.mode=mode;check(!evaluate(f).repeat,"unsupported or disabled generator never repeats");}
    {Fixture f;f.afw=true;check(!evaluate(f).repeat,"AFW excluded");}
    {Fixture f;f.pick[0].flags=f.pick[1].flags=0;check(!evaluate(f).repeat,"non-native/AER excluded");}
    {Fixture f;f.pick[0].flags|=GV_SLOT_FLAT;check(!evaluate(f).repeat,"flat/menu excluded");}
    {Fixture f;f.pick[0].flags|=GV_SLOT_THEATER;check(!evaluate(f).repeat,"theatre excluded");}
    {Fixture f;f.active=false;check(!evaluate(f).repeat,"disabled bridge excluded");}
    {Fixture f;f.active=false;
     for(int e=0;e<2;e++)f.shown[e].flags=f.pick[e].flags=GV_SLOT_FLAT|GV_SLOT_THEATER;
     auto flat=evaluate(f);check(!flat.repeat&&!flat.publish&&flat.acquisitions==0,"unchanged flat theatre frame reuses only its prior surfaces");
#ifdef GOTVR_OBS_REUSE
     consumer=true;
     check(evaluate(f).acquisitions==2,"starting OBS on a paused menu refreshes the recording copy");
     obsScreen={texGen,f.pick[0].epoch,f.pick[0].frame,f.pick[0].tex,f.pick[0].fence,{}};
     check(evaluate(f).acquisitions==0,"an unchanged recording does not acquire again");
     ++texGen;
     check(evaluate(f).acquisitions==2,"a new swapchain cannot reuse the old recording");
     obsMaxLayers=3;
     check(evaluate(f).acquisitions==0,"a constrained layer budget cannot force recording work");
     obsMaxLayers=16;consumer=false;
#endif
     f.chain[1].broken=true;check(evaluate(f).acquisitions==2,"a broken partner forces a fresh theatre submission");}
    {Fixture f;f.useGame=false;check(!evaluate(f).repeat,"unavailable game excluded");}
    for(int e=0;e<2;++e){Fixture f;f.chain[e].everReleased=false;check(!evaluate(f).repeat,"unprimed swapchain excluded");}
    std::printf("actual host repeat/acquire/retire block: %d failures\n",failures);
    return failures?1:0;
}
'''
cpp=cpp.replace("@CACHE@",cache + "static ObsScreenCopy obsScreen;\n#define GOTVR_OBS_REUSE\n" if "obsScreen.matches" in block else "")
cpp=cpp.replace('@POLICY@',args.policy.resolve().as_posix())
name = args.source.stem
src, exe = out/(name+'.cpp'), out/(name+'.exe')
src.write_text(cpp)
subprocess.run([str(args.compiler/'clang++.exe'), '-std=c++17', '-O2', '-static',
               '-I'+str(root/'mod/src'), str(src), '-o', str(exe)], check=True)
r = subprocess.run([str(exe)],capture_output=True,text=True)
(out/(name+'.log')).write_text(r.stdout+r.stderr)
print(r.stdout+r.stderr,end='')
raise SystemExit(r.returncode)
