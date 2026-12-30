"""Execute the production VR tick dispatch against a fake engine and a counted clock."""
import argparse
from pathlib import Path
import subprocess


ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument('--compiler', type=Path, required=True)
args = ap.parse_args()
root = Path(__file__).resolve().parents[1]
src = root / 'mod/src'
s = (src / 'gotvr.cpp').read_text(encoding='utf-8')
start = s.index('static void hGameTickBody() {')
vr = s.index('    uiDecide();', start)
end = s.index('\n}', vr) + 2
tick = s[s.index('static inline bool tickSimulated('):].splitlines()[0]
# Leave frame caps, host back-pressure and offline input research outside the
# fixture. From uiDecide() through the last eye switch use the exact production
# code. The callbacks stand for work and enforce its order, not its outcome.
pre = r'''
#include <cassert>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <string>
#include "render_tracking.h"
#include "contact_stereo.h"
using u32=uint32_t; using u64=uint64_t;
static std::string order;
struct Game { u32 frame=0; float t[24]{}; } game;
static uintptr_t g_base=(uintptr_t)&game;
constexpr auto RVA_CLOCK=offsetof(Game,t), RVA_FRAMECTR=offsetof(Game,frame);
static u32 frameCtr(){ return game.frame; }
static std::atomic<int> g_flatRender{0},g_zLive{1},g_zVarI{0},g_zPhase{-1},g_afw{0},
    g_afwDebug{0},g_afwDepth{1},g_afwLateOff{0},g_renderEpoch{1};
static bool g_zSF,g_zVirt,g_lockGame,g_freezeNow,g_earlyPacketValid,g_thrRes,g_afwLatencyLog;
static int g_pairPhase,g_presetFor,g_afwFixedEye,g_afwAgree,g_renderSync,t_present,t_tick,g_gptIni;
static u32 g_simTicks,g_zTicks,g_frozenTicks;
static float g_aerTickDt;
struct Packet { int epoch; u32 frame; } g_earlyPacket;
struct Shared { int afwOn=0,depthOn=1,imagesOk=1,gameRefuse=0,afwDebug=0,afwAgree=0; } shared,*S=&shared;
static void uiDecide(){ order+="U"; }
static bool sceneStowNeeded(){return false;}
static bool hostFresh(){return true;}
static void zSwitch(u32,bool){}
static bool modeSwitchCut(bool started){return started;}
static void onModeSwitch(){g_renderEpoch++;g_earlyPacketValid=false;}
static void logf(const char*,...){}
static void presetForMode(int p){g_presetFor=p;}
static void zNote(u32,bool){}
static void waitPresented(u32){}
static void afwPace(){order+="P";}
static void prepareEarlyPose(bool native=false){
    assert(native==(g_zPhase==0));
    g_earlyPacket={g_renderEpoch.load(),frameCtr()+1u};
    g_earlyPacketValid=true; order+="T";
}
static void lowerGameThrowAim(){order+="L";}
namespace vrin { bool manualThird(){return false;} }
namespace fp { void snapRestore(){} namespace hlock { void frozenSet(){order+="F";} } }
namespace swd {void sceneBoundary(bool){order+="S";} void pauseContext(){order+="M";} }
namespace cbt {void tick(){order+="C";}}
namespace arrow {void tick(){order+="A";}}
namespace bowaim {void tick(){order+="B";} namespace gwfly {void tick(){order+="W";}}}
namespace thrk {void tick(){order+="H";}}
namespace thrr {void tick(){order+="D";}}
namespace afwt {
    static u64 tGameEnd,tEntry,preUs,perUs,perMax,nT,syncUs,paceUs,paceMax,gameUs,gameMax,cbtUs,arrUs,bowUs,thrUs;
    static u64 us(){static u64 clock=0;return ++clock;} static void mx(u64&,u64){}
}
namespace dlss {namespace jit { void beginAerNative(int,bool=false){} void tickStart(int){} void menuTick(int){} }}
namespace tsp {void begin(int){} void end(){}}
struct Latency { void tick(u32,int,u64,u64){} } g_afwLatency;
'''
callbacks = r'''
static void runNativeGameTick(){
    game.frame++;
    bool frozen=contact_stereo::frozenView(g_freezeNow,g_zPhase.load());
    assert(frozen==g_lockGame);
    if(!g_flatRender){
        assert(frozen != tickSimulated(g_pairPhase,g_afw,g_zPhase));
        assert(g_earlyPacketValid);
        assert(render_tracking::earlyOwns(g_earlyPacket.frame,game.frame,!g_afw));
    }
    for(int i:{2,6,14,18})assert((game.t[i]==0)==frozen);
    order+=frozen?"R":"G";
    if(g_zPhase==0){
        assert(contact_stereo::frozenView(false,1));
        assert(!tickSimulated(1,false,1));
    }
}
static void runVrTick() {
'''
# The expensive rescue poll is only necessary if the same-frame right tick
# can actually run. Exercise the two startup sites in their production order.
begin = s.index('    crash::start();')
middle = s.index('    if (MH_Initialize()', begin)
hook = s.index('z0::install(zi);', middle)
ready = s.index('      if (g_cfg.xr', hook)
assert ready < s.index('MH_EnableHook(MH_ALL_HOOKS);', middle)
assert 'const bool vrSF = g_cfg.xr == 4 && g_zSF && g_zPhase.load() == 0;' in s
watchdog = r'''
namespace crash { int starts; void start(){++starts;} }
namespace skinr { int rescueMs,starts; void start(){assert(rescueMs>0);++starts;} }
namespace z0 { void install(bool sf){g_zSF=sf;} }
static void boot() {
    for(int xr: {0,1,2,3,4}) for(int g_skinRescueMs: {0,1,7})
    for(bool g_afwIni: {false,true}) for(bool zi: {false,true}) {
        struct { int xr; } g_cfg{xr};
        crash::starts=skinr::starts=skinr::rescueMs=0; g_zSF=false;
''' + s[begin:middle] + s[hook:ready] + r'''
        assert(crash::starts==1);
        assert(skinr::starts==(xr==4 && g_skinRescueMs>0 && (!g_afwIni || zi)));
    }
}
'''
cases = watchdog + r'''
int main(){
    boot(); unsigned ticks=0;
    for(int hz: {60,72,75,80,90,100,110,120,144,165}) {
        game.frame=0xfffffff0u;
        for(float &v:game.t)v=1.f/hz;
        for(int mode:{0,1,2,3,1,0,2}) {
            g_zSF=mode==0; g_afw=mode>=2; g_afwFixedEye=mode==3;
            g_flatRender=1; order.clear(); runVrTick();
            assert(order=="USMGC" && S->afwOn==0 && g_pairPhase==0);
            g_flatRender=0;
            const u32 sim=g_simTicks, held=g_frozenTicks;
            for(int i=0;i<2*hz;++i){
                const bool partner=mode==1 && (i&1);
                assert(g_pairPhase==((mode==1||mode==2)?(i&1):0));
                order.clear();runVrTick();++ticks;
                assert(order==(partner?"USFR":mode>=2?"USPTLGCABHW":"USTLGCABHW"));
                assert(!g_freezeNow && !g_lockGame && S->afwOn==(mode>=2));
                for(float v:game.t)assert(v==1.f/hz);
            }
            assert(g_simTicks-sim==(u32)(mode==1?hz:2*hz));
            assert(g_frozenTicks-held==(u32)(mode==1?hz:0));
        }
    }
    printf("PASS VR game dispatch, %u engine ticks, menu returns, two-eye ownership and frame wrap\n",ticks);
}
'''
out = root / 'build/afw-cadence'
out.mkdir(parents=True,exist_ok=True)
cpp=out/'tick.cpp'
cpp.write_text(pre+tick+callbacks+s[vr:end]+cases, encoding='utf-8')
exe=cpp.with_suffix('.exe')
subprocess.run([str(args.compiler/'clang++.exe'),'-std=c++17','-O2','-static','-I',str(src),str(cpp),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)
