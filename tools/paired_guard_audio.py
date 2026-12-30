"""Check native-only blade audio and the distinct physical shield sound at real gain and position."""
from pathlib import Path
import argparse,subprocess
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument("--compiler",required=True,type=Path)
parser.add_argument("--output",required=True,type=Path)
args=parser.parse_args()
out=args.output.resolve()
out.mkdir(exist_ok=True,parents=True)
src=Path(__file__).resolve().parents[1]/"mod/src"
host=(src/"gotvr.cpp").read_text("utf8")
def part(a,b):
    start=host.index(a)
    return host[start:host.index(b,start)]
code=r"""
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <atomic>
#include "shield_impact.h"
using u64=uint64_t;using u32=uint32_t;using u8=unsigned char;
static u64 tick=1000;
#define GetTickCount64() tick
static void logf(const char*,...){}
static u8 actors[4]{};
static bool g_playFlat=false;
static std::atomic<u64> g_simTicks{1};
namespace rigidst{static std::atomic<u64> bladeAt{0};static float tip[3]{},guard[3]{};}
namespace fp{static std::atomic<u64> rigEpoch{7};static u8* heroPtr(){return actors;}}
namespace cbt{
static u64 deliveringStroke=0;
namespace eg {static float vol=.3f;}
namespace sfx{static float vol=1.f;}
namespace gtr{namespace r6{static bool g_bfxVrHook=true;}}
}
namespace vrin {static bool manualThird(){return false;}}
static bool activityBody(){return false;}
struct Post{u64 object=0;float at=0,gain=0;u32 id=0;};
static Post objects[256],scheduled[16];
static int accepted,refused,locations,registered;
static bool retire,refuse,rejectPositions;
static u64 hero;
namespace aud {
static bool read(float*){return false;}
static void toAudio(const float* w,float* t){for(int i=0;i<3;++i)t[i]=w[i];}
static auto setPos=+[](u64 o,float* v){
    ++locations;
    if(retire||rejectPositions){retire=false;return 2;}
    objects[o&255].at=v[6];return 1;
};
}
static auto pReg=+[](u64 o,const char*){++registered;objects[o&255].object=o;return 1;};
static auto pVol=+[](u64 o,u64,float g){objects[o&255].gain=g;return 1;};
static bool on=true,ok=true,oPost=true;
static std::atomic<u64> g_muteJinUntil{0};
static bool ourSndAudible(u64,u64){return true;}
static u64 jinWeaponObj(){return hero;}
static u32 postRaw(u32 event,u64 obj){
    if(refuse){++refused;return 0;}
    auto &r=scheduled[accepted++];r=objects[obj&255];r.object=obj;r.id=event;return accepted;
}
"""
code+=part("static const u64 OBJ_SHEATH =", "static std::atomic<u32> evDraw")
code+=part("static bool ours(u64 o)", "static void hitLearnTick();")
code+=part("static bool place(u64 obj, const float *w) {", "static void ensure() {")
assert "queueSilentClash" not in host and "gotvr_sword_contact" not in host
assert "droppedGuardCue" not in host
code+=r"""
#include "shield_audio_game.inc"
int main(){
    unsigned cases=0;
    assert(guardCue(0x02862143u)); // Native block posts are still recognized.
    for(int actorsInSweep:{1,2,3,4})for(bool quiet:{false,true})for(bool denied:{false,true})
    for(bool stale:{false,true})for(bool missing:{false,true}){
        ++cases;tick+=400;
        cbt::eg::vol=quiet?.3f:.6f;hero=missing?0:7331;
        accepted=refused=0;refuse=denied;
        for(int i=0;i<actorsInSweep;++i){
            const float p[3]={float(30*i+11),0,20};
            retire=stale;
            u32 cue=0;
            auto id=playShieldClash({actors+i,7,1000u+cases,tick,2},p,cue);
            assert(cue==0xe0c92435u && bool(id)==!denied);
            if(!id)continue;
            auto &r=scheduled[id-1];
            assert(r.id==cue && ours(r.object) && r.at==p[0]);
            assert(std::abs(r.gain-(quiet?.5f:1.f))<.001f);
            for(int j=0;j<i;++j)assert(scheduled[j].object!=r.object);
        }
        assert(accepted+refused==actorsInSweep);
        assert(accepted==(denied?0:actorsInSweep));
    }
    printf("PASS %u shield sweeps with no substituted sword sound\n",cases);
}
"""
cpp=out/"guard_audio.cpp";exe=out/"guard_audio.exe"
cpp.write_text(code,encoding="utf8")
subprocess.run([args.compiler/"clang++.exe","-std=c++17","-O1","-static","-I"+str(src),cpp,"-o",exe],check=True)
subprocess.run([exe],check=True)
