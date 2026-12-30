"""CPU checks for production XR spark release, stereo bounds and shield receipts."""
import argparse
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--compiler", type=Path, required=True)
parser.add_argument("--output", type=Path, required=True)
args = parser.parse_args()
out = args.output.resolve()
out.mkdir(exist_ok=True, parents=True)
src = root / "mod/src"
host = (src / "host.cpp").read_text(encoding="utf-8")
sparks = (src / "xrworldsparks.h").read_text(encoding="utf-8")
release = sparks[sparks.index("static void release(Frame &f)"):sparks.index("} // namespace world_sparks_host")]
receipt = host[host.index("    static u64 shieldOffered="):host.index("    // A submitted draw is still subject")]
fixture = r"""
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include "world_sparks_math.h"
using u64=uint64_t;
struct Chain { int calls=0;bool good=true; };
static bool release(Chain& c){++c.calls;return c.good;}
namespace world_sparks_host {
struct {unsigned ancOk=1;}mappings[2];
static Chain chains[2]{};
struct Frame {
    bool acquired[2]{},recorded=false,inScene=false;
    struct {u64 id=0; unsigned draws[2]{};} shield;
};
""" + release + r"""
}
using world_sparks_host::Frame;
using world_sparks_host::chains;
static char last[360];static int records=0;
static void logf(const char *fmt,...){
    va_list v;va_start(v,fmt);vsnprintf(last,sizeof last,fmt,v);va_end(v);++records;
}
struct XrCompositionLayerBaseHeader{};
static bool XR_SUCCEEDED(int value){return value>=0;}
static void report(Frame& sparkFrame,bool attached,int endResult,bool included=true){
    XrCompositionLayerBaseHeader pl{},sparkLayer{};
    const XrCompositionLayerBaseHeader *layers[1]={sparkFrame.inScene?&pl:&sparkLayer};
    const int nLayers=included?1:0;
    const bool sparkAttached=attached&&sparkFrame.recorded;
    const bool sparkAnchorRestored=false,headsetListQueued=true;
    const struct {bool image;} sparkDepth[2]={{true},{false}};
""" + receipt + r"""
}
// Use the production projection and per-eye bounds. A burst on one
// edge is geometrically visible in only one of the two valid views.
static unsigned project(Frame& f,float y){
    using namespace world_sparks;
    Burst b{};b.at[0]=.43f;b.at[1]=y;b.at[2]=1.f;b.away[0]=-1;b.power=.95f;b.seed=5;
    unsigned mask=0;
    for(int e=0;e<2;++e){
        Camera c{};c.units=100;
        c.basis[2]=-100;c.basis[3]=-100;c.basis[7]=100;c.origin[0]=-57;c.origin[2]=100;
        c.p[0]=e?.032f:-.032f;c.fov[0]=c.fov[3]=-.8f;c.fov[1]=c.fov[2]=.8f;
        Shown image{};Project(b,.041f,c,1,1,&image);
        f.shield.draws[e]=0;
        for(int i=0;i<kSparks;i+=4){
            float bounds[4]{};
            if(Box(image,i,4,i==0,bounds))++f.shield.draws[e];
        }
        if(f.shield.draws[e])mask|=1u<<e;
    }
    return mask;
}
int main(){
    int errors=0;
    for(int fail=0;fail<4;++fail){
        Frame f{};f.recorded=f.acquired[0]=f.acquired[1]=true;
        for(int e=0;e<2;++e)chains[e]={0,!(fail&(1<<e))};
        world_sparks_host::release(f);
        if(f.recorded!=(!fail))++errors;
        world_sparks_host::release(f);
        if(chains[0].calls!=1||chains[1].calls!=1)++errors;
    }
    printf("paired release mismatches %d\n",errors);
    unsigned seen=0;u64 id=900;
    for(bool direct:{false,true}){
        Frame f{};f.recorded=true;f.inScene=direct;
        int lastMask=-1;
        for(int j=-240;j<=240;++j){
            const unsigned mask=project(f,.01f*j);
            if(int(mask)==lastMask)continue;
            lastMask=mask;seen|=1u<<mask;
            f.shield.id=++id;
            const auto count=records;
            report(f,true,0);report(f,true,0);
            if(count+1!=records||!strstr(last,mask?"submitted 1":"submitted 0"))++errors;
        }
        f.shield.id=++id;
        const auto begin=records;
        for(unsigned mask:{0,0,2,2,1,1,2,3,3,1}){
            f.shield.draws[0]=mask&1;f.shield.draws[1]=mask>>1;
            report(f,true,0);
        }
        if(records!=begin+4||!strstr(last,"eye mask 3"))++errors;
        f.shield.draws[0]=f.shield.draws[1]=2;
        for(int failure=1;failure<=3;++failure){
            f.shield.id=++id;report(f,failure!=1,failure==2?-1:0,failure!=3);
            if(!strstr(last,"submitted 0"))++errors;
            report(f,true,0);if(!strstr(last,"submitted 1"))++errors;
        }
    }
    printf("paired, left-only, right-only and offscreen coverage 0x%x total errors %d\n",seen,errors);
    return errors || seen!=15;
}
"""
cpp = out / "shield-host-receipt.cpp"
exe = out / "shield-host-receipt.exe"
cpp.write_text(fixture, encoding="utf-8")
subprocess.run([args.compiler / "clang++.exe", "-std=c++17", "-O1", "-static",
                "-I" + str(src), cpp, "-o", exe], check=True)
subprocess.run([exe], check=True)
