"""Replay the production DLSS velocity substitution at the GPU copy boundary."""
import argparse
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--compiler', type=Path, required=True)
parser.add_argument('--source', type=Path, default=root / 'mod/src/gotvr.cpp')
args = parser.parse_args()
text = args.source.read_text(encoding='utf-8')
start = text.index('static void prePass(u8 *ctx) {')
end = text.index('} // namespace dlss', start)
body = text[start:end]
signature = 'static bool privateMotionCurrent('
helper = ''
if signature in text:
    first = text.index(signature)
    helper = text[first:text.index('\n}',first)+2]
harness = r'''
#include "native_motion_history.h"
#include <atomic>
#include <cstdio>
#include <cstring>
#include <vector>
#include <utility>
using u8=unsigned char;
using u32=unsigned;
using u64=unsigned long long;
struct ID3D12Resource {};
using Resource=ID3D12Resource;
struct ID3D12GraphicsCommandList {
    std::vector<std::pair<Resource*,Resource*>> copies;
    void CopyResource(Resource *dest,Resource *src){copies.emplace_back(dest,src);}
} commands;
alignas(16) static u8 image[0x10080]{};
static u8 *g_base=image;
constexpr int RVA_AA_OBJ=0x80,RVA_CAMA=16,RVA_FRAMECTR=64;
constexpr int D3D12_RESOURCE_STATE_COPY_SOURCE=1,D3D12_RESOURCE_STATE_COPY_DEST=2;
static bool individual=true,need=true;
static void EnterCriticalSection(int*){}
static void LeaveCriticalSection(int*){}
namespace shadow_history {
    static void save(ID3D12GraphicsCommandList *l,Resource *dst,Resource *src){l->CopyResource(dst,src);}
    static void restore(ID3D12GraphicsCommandList *l,Resource *dst,Resource *src){l->CopyResource(dst,src);}
}
namespace jit { static void beforeUpscale(){} }
namespace taa {
    struct Rep { int eye{}; u8 r2c0[192]{},r400[48]{}; } camera;
    static bool repFor(u8*,Rep &out){out=camera;return true;}
    static Resource *active{};
    static struct { Resource *src=nullptr,*t[2]{}; bool ok[2]{}; } velo;
    static native_motion_history::Stamp privateVelocity;
    @OWNERSHIP_HELPER@
    static int bcs;
    static ID3D12GraphicsCommandList *listOf(u8*){return &commands;}
    static Resource *nativeOf(u8*){return active;}
    static void engTrans(u8*,u8*,int){}
    static void barrier(ID3D12GraphicsCommandList*,Resource*,int,int){}
}
static bool velWanted(){return need;}
static bool perEye(){return individual;}
static bool tl_swapped=false;
static Resource *tl_velocitySurface=nullptr,*tl_parkedVelocity=nullptr;
static u64 nVelSwap{};
static std::atomic<u64> stalePrivateMotion[2]{};
@PASS_BODY@
int main(){
    Resource native{},replacement{},privateEye{},parked{};
    u8 ctx{};
    std::memcpy(image+RVA_CAMA,&g_base,sizeof g_base);
    taa::active=&native;
    taa::velo.src=&native;
    taa::velo.t[0]=&privateEye;
    taa::velo.t[1]=&parked;
    taa::velo.ok[0]=true;
    auto &frame=*reinterpret_cast<u32*>(image+RVA_FRAMECTR);
    frame=7;
    int checks=0,failures=0;
    auto replay=[&](const char *name,bool expect){
        commands.copies.clear();
        prePass(&ctx);
        bool ok=tl_swapped==expect;
        postPass(&ctx);
        if(expect){
            const std::vector<std::pair<Resource*,Resource*>> correct{
                {&parked,&native},{&native,&privateEye},{&native,&parked}};
            ok=ok&&commands.copies==correct;
        }else ok=ok&&commands.copies.empty();
        ++checks;
        if(!ok){++failures;std::printf("FAIL %s eye %d copies %zu\n",name,taa::camera.eye,commands.copies.size());}
    };
    auto stamp=[&](){auto &r=taa::camera;taa::privateVelocity.record(reinterpret_cast<uintptr_t>(&native),frame,r.eye,r.r2c0,r.r400);};
    for(int eye=0;eye<2;++eye){
        taa::camera.eye=eye;
        stamp();replay("matching eye restores native surface after evaluation",true);
        taa::camera.eye=1-eye;replay("other eye's copy",false);taa::camera.eye=eye;
        ++frame;replay("older render",false);stamp();
        ++taa::camera.r2c0[191];replay("different reprojection",false);stamp();
        ++taa::camera.r400[47];replay("changed previous camera",false);stamp();
        taa::privateVelocity.clear();replay("no current producer",false);stamp();
        taa::active=&replacement;replay("recreated velocity surface",false);taa::active=&native;
        taa::velo.ok[0]=false;replay("engine already supplied current motion",false);taa::velo.ok[0]=true;
        individual=false;replay("shared mono path",false);individual=true;
        need=false;replay("private velocity disabled",false);need=true;
        for(int replaceScratch=0;replaceScratch<2;++replaceScratch){
            stamp();commands.copies.clear();prePass(&ctx);
            if(replaceScratch)taa::velo.t[1]=&replacement;
            else taa::active=&replacement;
            postPass(&ctx);++checks;
            if(commands.copies.size()!=2){++failures;std::printf("FAIL replaced surface received a restore eye %d\n",eye);}
            taa::velo.t[1]=&parked;taa::active=&native;
        }
    }
    std::printf("Production upscaler motion copies and native restoration: %d checks, %d failures\n",checks,failures);
    return failures?1:0;
}
'''
with tempfile.TemporaryDirectory() as directory:
    unit = Path(directory) / 'upscaler-motion.cpp'
    program = unit.with_suffix('.exe')
    unit.write_text(harness.replace('@PASS_BODY@',body).replace('@OWNERSHIP_HELPER@',helper), encoding='utf-8')
    subprocess.run([args.compiler,'-std=c++17','-O2','-static','-I',root / 'mod/src',unit,'-o',program],check=True)
    raise SystemExit(subprocess.run([program]).returncode)
