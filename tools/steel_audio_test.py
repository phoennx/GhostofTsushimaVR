"""Replay the .266 guard contacts with the real audio delivery code and a recording Wwise adapter."""
import argparse
from pathlib import Path
import subprocess

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--compiler", type=Path, required=True)
parser.add_argument("--output", type=Path, required=True)
args = parser.parse_args()
src = Path(__file__).resolve().parents[1] / "mod/src"
out = args.output.resolve()
out.mkdir(exist_ok=True, parents=True)
host = (src/"gotvr.cpp").read_text(encoding="utf-8")

def part(start, stop):
    begin = host.index(start)
    return host[begin:host.index(stop,begin)]

assert "const ObserveSteel steelEvent(ev,obj);" in host and "steelEvent.result(playing);" in host
assert "steelResults.record(" in part("static void nativeDefenseEvidence(", "static u64 lastNativeParry(")
assert "ksnd::steelTick(tn);" in part("static void bfxTick() {", "static u8 *hInst(")
code=r"""
#include <cstdint>
#include <cstring>
#include <cassert>
#include <cmath>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include "shield_impact.h"
#include "combat_contact_identity.h"
using u64=uint64_t;using u32=uint32_t;using u8=unsigned char;
static u64 now=0;
#define GetTickCount64() ::now
static u8 enemies[5]{};
static bool g_playFlat=false;
static std::atomic<bool> g_flatRender{false};
static std::atomic<u64> g_simTicks{6},g_muteJinUntil{};
static bool ourSndAudible(u64,u64){return false;}
static bool activityBody(){return false;}
static struct{int xr=4;float unitsPerM=100;}g_cfg;
static int locks=0;
static void AcquireSRWLockShared(int*){++locks;}
static void ReleaseSRWLockShared(int*){--locks;}
static void logf(const char*,...){assert(!locks);}
namespace fp{
static u8 *node=enemies;
static u8 *heroPtr(){return node;}
static std::atomic<u64> rigEpoch{12};
static std::atomic<int> rigKind{655};
}
namespace vrin{static bool manualThird(){return false;}}
namespace rigidst{static std::atomic<u64> bladeAt{5};static float guard[3]{180,0,0},tip[3]{240,0,0};}
namespace shield_gadget{enum Grip{Unknown=0,Separate=1,Pole=2};}
namespace combat_style {static bool classic(){return false;}}
namespace cbt{
static combat_contact::DefenseHistory steelResults;
static std::atomic<unsigned> steelHead{0};
struct AttackBookGuard{AttackBookGuard(){++locks;}~AttackBookGuard(){--locks;}};
static u64 regBornAt[5]{1,1,1,1,1};
static u32 regGen[5]{4,2,2,2,4};
static int g_parryImpact=1;
static int regIdx(const u8* actor){for(int i=0;i<5;++i)if(actor==enemies+i)return i;return -1;}
static int enemyGripRole(u8* actor,bool){assert(!locks);int i=regIdx(actor);return i>0&&i<4?2:1;}
namespace eg {static float vol=.6f;}
namespace gtr{namespace r6{
static int guardEffectsLock=0;static std::atomic<u64> guardWatchUntil{0};
static blade_clash::GuardContacts guardEffects;static blade_clash::GuardKey spawningGuard;
}}
}
static unsigned calls=0,accepted=0,refusals=0,positionFailures=0,registers=0;
static u32 cues[32768]{};static float xs[32768]{},point,gain;
static u64 object=0;
namespace aud {
static std::atomic<u64> jObj[32]{},jSeen[32]{},jParked[32]{};static std::atomic<u8*> jOwner[32]{};
static std::atomic<int> selfOn{1},on{1};static bool selfUse(){return true;}
static bool hiddenSwordEmitter(int joint){return joint==591;}
static int jinJointOf(u64 obj){return obj==12?591:-2;}
static std::atomic<u64> headMs{1};
static bool read(float*h){memset(h,0,16*sizeof(float));h[12]=150;h[0]=1;return true;}
static void toAudio(const float *w,float *a){memcpy(a,w,3*sizeof(float));}
static auto setPos=+[](u64 obj,const float *t){
    assert(!locks);
    if(positionFailures){--positionFailures;return 2;}
    object=obj;point=t[6];return 1;
};
}
namespace ksnd{
"""
code+=part("static const u64 OBJ_SHEATH =", "static std::atomic<u32> evDraw")
code+=part("static bool ours(u64 o)", "static void hitLearnTick();")
code+=part("static bool place(u64 obj, const float *w) {", "static void ensure() {")
code+=r"""
#include "steel_audio_observer.inc"
static auto pReg=+[](u64 obj,const char*){assert(!locks && steelEmitter(obj));++registers;return 1;};
static auto pVol=+[](u64 obj,u64,float vol){assert(!locks && obj==object);gain=vol;return 1;};
static auto resetSwingListeners=+[](u64 obj){assert(!locks && steelEmitter(obj));return 1;};
static void copyWeaponAudioContext(u64 source,u64 target){assert(!locks && source==12 && steelEmitter(target));}
static u64 jinWeaponObj(){return 12;}
static bool ok=true,on=true,oPost=true;
static u32 postRaw(u32 cue,u64 obj){
    assert(!locks && steelEmitter(obj) && ours(obj) && obj==object && !shield_impact::emitter(obj,OBJ_SHIELD));
    assert(gain>0 && gain<=1 && (cue==0x02862143u || cue==0x25b59548u));
    ++calls;if(refusals){--refusals;return 0;}
    cues[accepted]=cue;xs[accepted]=point;return ++accepted;
}
#include "steel_audio_game.inc"
}
using namespace ksnd;
using namespace cbt::gtr::r6;
static void step(u64 at){now=aud::headMs=at;steelTick(at);}
static void incoming(int i,u64 first,u64 at,int result,u64 attack=0xf6aebc0e00d5a4ee){
    cbt::steelResults.record({enemies+i,enemies+i,12,attack,first,at,34,cbt::regGen[i],u32(first),result});
    cbt::steelHead=cbt::steelResults.head;
}
static auto& guard(int i,u64 stroke,u64 at,bool visual=true){
    const blade_clash::GuardKey k{enemies+i,12,stroke,at,cbt::regGen[i]};
    guardEffects.confirm(k,at,visual);guardWatchUntil=at+85;
    auto &r=*guardEffects.find(k);r.hasPoint=true;r.point[0]=200.f+i;
    return r;
}
static constexpr unsigned pole=0x25b59548u,sword=0x02862143u;
int main(){
    struct Case{int i;u64 at,stroke;};
    // E001.2, E002.2 including the 27.5 -> 0 break, E007.2.
    Case hits[]={{1,519308546,519315525},{2,519318859,519325844},{2,519319750,519326556},
        {2,519321093,519328195},{2,519322234,519329348},{3,519371734,519378761},{3,519372375,519379278}};
    for(const auto &v:hits){
        const unsigned prev=accepted;
        auto &r=guard(v.i,v.stroke,v.at);
        r.native=r.nativeAudio=v.stroke%2;r.visualPending=!r.native;
        step(v.at);step(v.at+31);assert(accepted==prev);
        step(v.at+47);step(v.at+62);step(v.at+115);step(v.at+170);
        assert(accepted==prev+1 && cues[prev]==pole && xs[prev]==200.f+v.i);
    }
    // Three incoming receipts that never reached the old VFX-driven timer.
    for(const auto &v:{Case{3,519373453,519372343},Case{0,519425796,519425468},Case{4,519450562,519449187}}){
        const unsigned prev=accepted;
        incoming(v.i,v.stroke,v.at,v.i==3?11:9);
        step(v.at+46);step(v.at+94);step(v.at+125);step(v.at+178);
        assert(accepted==prev+1 && cues[prev]==(v.i==3?pole:sword) && xs[prev]==210);
    }
    printf("PASS seven .266 enemy guards including guard depletion, three skipped incoming timers, spatial delivery\n");
    unsigned total=0;
    for(int hz:{20,24,30,36,45,60,72,80,90,100,120,144,165,180,240})
    for(int outcome:{9,10,11})for(int mode=0;mode<14;++mode){
        u64 t=now+500;
        unsigned before=accepted;
        step(t);
        if(mode==7)guard(0,t-31,t,false); // dropped contact
        else if(mode==8)guard(1,t-40,t).plateHandled=true;
        else if(mode==9)guard(1,t-40,t).plateSound=271;
        else if(mode==10)incoming(2,0,t,outcome); // unowned result
        else incoming(2,t-250,t,outcome);
        if(mode==5)refusals=1;
        if(mode==6)positionFailures=1;
        if(mode==11)cbt::eg::vol=0;
        if(mode==12)fp::rigKind=652;
        if(mode==13)cbt::regGen[2]++;
        step(t);
        if(mode==1 || mode==2 || mode==3 || mode==4){
            now=t+78;
            if(mode==3){g_muteJinUntil=now+100;aud::jObj[0]=aud::jParked[0]=12;aud::jOwner[0]=fp::node;aud::jSeen[0]=now;}
            ObserveSteel event(mode==4?0xe0c92435u:pole,mode==3?12:501);
            event.result(mode==2?0:9);
            g_muteJinUntil=0;aud::jParked[0]=0;
        }
        for(int i=1;i*1000/hz<260;++i)step(t+i*1000/hz);
        if(accepted!=before+unsigned(mode<=6 && mode!=1))fprintf(stderr,"failure mode %d hz %d outcome %d count %d\n",mode,hz,outcome,accepted-before);
        assert(accepted==before+unsigned(mode<=6 && mode!=1));
        fp::rigKind=655;cbt::eg::vol=.6f;++total;
    }
    printf("PASS %u timing, native, hidden, refused, disabled, training, recycled, plate and drop controls\n",total);
    u64 t=now+501;
    unsigned before=accepted;
    incoming(1,t-230,t,9);incoming(1,t-230,t+3,10);incoming(1,t-230,t+8,11);
    incoming(4,t-225,t+12,10);
    step(t+15);
    now=t+17;
    ObserveSteel event(sword,111);
    step(t+103);assert(accepted==before);
    event.result(774);
    step(t+107);step(t+115);
    assert(accepted==before+1 && cues[before]==pole);
    t+=1000;before=accepted;
    guard(0,t-322,t);guard(1,t-322,t);
    step(t);step(t+47);step(t+77);
    assert(accepted==before+2 && xs[before]!=xs[before+1]);
    t+=1000;before=accepted;
    incoming(1,t-300,t,9);step(t+13);step(t+210);
    guard(1,t+300,t+304);step(t+309);fp::rigEpoch=13;step(t+351);
    assert(accepted==before);
    printf("PASS native in flight, result promotion, overlapping actors, duplicate delivery, stale and scene changes\n");
}
"""
cpp,exe=out/"steel_audio.cpp",out/"steel_audio.exe"
cpp.write_text(code,encoding="utf8")
subprocess.run([args.compiler/"clang++.exe","-std=c++17","-O2","-static","-I"+str(src),cpp,"-o",exe],check=True)
subprocess.run([exe],check=True)
