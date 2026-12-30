"""Exercise the real swapchain compute hook and HUD mapping without launching the game."""
import argparse
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--compiler', type=Path, required=True)
parser.add_argument('--out', type=Path, default=root / 'build' / 'render-aspect-check')
args = parser.parse_args()
args.out.mkdir(parents=True, exist_ok=True)
text = (root / 'mod/src/gotvr.cpp').read_text()


def snippet(start, end):
    first = text.index(start)
    return text[first:text.index(end, first)]


program = r'''
#include <atomic>
#include <cassert>
#include <cmath>
#include "render_size_startup.h"
#include "cinematic_lens.h"
#include "render_policy.h"
using u8=unsigned char;
using u32=std::uint32_t;
using u64=std::uint64_t;
static render_size_startup::StepAspect g_stepAspect;
static float g_uiAspect=16.f/9.f;
static struct {float hudDist=2.f,hudDown=0.f;} g_ui;
static bool readable(void*,size_t){return true;}
static u64 GetTickCount64(){static u64 now;return now+=1001;}
static int rejected=0;
static void logf(const char* format,...){if(std::strstr(format,"did NOT make"))++rejected;}
namespace rsz {
''' + snippet('enum class DesktopFirst : unsigned', 'static void recoveryFrameReady()') + \
    snippet('static std::atomic<int> want{0};', '// BUG-63 (0.16.0 froze') + r'''
}
''' + snippet('struct View { bool ok; int eye; float tl', '\n') + '\n' + \
    snippet('static bool panel(const View &v,', 'static u32 clampu(') + r'''
static int drop, computed;
static int& dim(u8* p,int index){return *reinterpret_cast<int*>(p+index);}
static float& field(u8* p,int index){return *reinterpret_cast<float*>(p+index);}
static u64 compute(u8* camera,u8* settings) {
    ++computed;
    int w=dim(settings,0x10),h=dim(settings,0x14);
    if(!settings[0]) {
        assert(!dim(settings,0x28));
        if(h>w)assert(field(camera,0x25c)<float(w)/h && field(camera,0x264)<float(w)/h);
    }
    // Internal upscaling dimensions and the desktop can legitimately differ.
    dim(camera,0x190)=w/2;dim(camera,0x194)=h/2;
    dim(camera,0x160)=w;dim(camera,0x164)=drop==1?w:h;
    dim(camera,0x1C0)=w;dim(camera,0x1C4)=drop==2?w:h;
    return 1;
}
int main() {
    alignas(16) u8 camera[0x300]{},settings[0x100]{};
    dim(settings,0x10)=2560;dim(settings,0x14)=1440;dim(settings,0x28)=3;
    field(camera,0x25c)=field(camera,0x264)=1.f;rsz::oCS=compute;
    for(const auto* basis:{L"2064x2208",L"3840x3552",L"square"}) {
        g_stepAspect=render_size_startup::StepAspect::parse(basis);
        for(bool afw:{false,true})for(bool custom:{false,true})for(drop=0;drop<=2;++drop) {
            g_stepAspect.alignAfw=afw;
            rsz::want=custom?2496:2560;rsz::wantH=custom?2688:0;
            auto wanted=rsz::requestedSize();
            assert(!custom || (wanted.width==2496 && wanted.height==2688));
            const bool refused=drop && wanted.width!=wanted.height;
            const int w=wanted.width,h=refused?w:wanted.height;
            computed=rejected=0;
            assert(rsz::hCS(camera,settings));
            assert(computed==1+refused && rejected==refused);
            assert(dim(settings,0x10)==2560 && dim(settings,0x14)==1440 && dim(settings,0x28)==3);
            assert(field(camera,0x25c)==1.f && field(camera,0x264)==1.f);
            assert(field(camera,0x208)==g_uiAspect && rsz::ana==g_uiAspect);
            assert(rsz::computedSize==((u64(w)<<32)|u32(h)));
            assert(rsz::requestedSize().width==w && rsz::requestedSize().height==h);
            float p[4];View eye{true,0,-1,1,1,-1,0};
            assert(panel(eye,w,h,90,p));
            assert(std::fabs((p[2]-p[0])-w)<.5f && std::fabs((p[3]-p[1])-h/g_uiAspect)<.5f);
            const float a[4]={-.93f,.74f,.76f,-.88f},b[4]={-.74f,.93f,.76f,-.88f};
            const float authored=.8f,wide=render_policy::coverageFov(authored,a,b,float(w)/h,3);
            particle_fov::AuthoredFov lens;
            lens.remember(10,authored,wide);
            assert(cinematic_lens::lensInput(lens,10,wide,true,true,true)==authored);
            assert(cinematic_lens::lensInput(lens,10,wide,true,true,false)==wide);
        }
    }
    settings[0]=1;rsz::hCS(camera,settings);
    assert(dim(camera,0x160)==2560 && dim(camera,0x164)==1440 && rsz::ana==0.f);
    std::puts("PASS extracted hCS, desktop preservation, aspect fallback, HUD and cinematic lens");
}
'''
cpp = args.out / 'render_aspect.cpp'
exe = cpp.with_suffix('.exe')
cpp.write_text(program)
subprocess.run([str(args.compiler), '-std=c++17', '-O2', '-static', '-I' + str(root / 'mod/src'),
                str(cpp), '-o', str(exe)], check=True)
subprocess.run([str(exe)], check=True)
