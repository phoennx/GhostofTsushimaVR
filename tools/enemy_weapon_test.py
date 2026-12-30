"""Replay the production enemy weapon solver against synthetic joint palettes."""
import argparse
import os
from pathlib import Path
import subprocess


root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--compiler", type=Path, required=True, help="llvm-mingw bin directory or clang++.exe")
parser.add_argument("--source", type=Path, default=root / "mod/src/gotvr.cpp")
parser.add_argument("--out", type=Path, default=root / "build/enemy-weapon")
args = parser.parse_args()
source = args.source.resolve()
game = source.read_text(encoding="utf-8")
out = args.out.resolve()
out.mkdir(parents=True, exist_ok=True)


def production(start, stop):
    first = game.index(start)
    end = game.index(stop, first + len(start))
    return f'\n#line {game.count(chr(10), 0, first) + 1} "gotvr.cpp"\n{game[first:end]}\n'


# Exposure to the real pose reader, rig discovery, cache, axis choice,
# near-hand validation and observation. Equipment reads are fixture inputs.
cpp = r'''
#include "combat_style.h"
#include "melee.h"
#include "shield_gadget.h"
#include "adult_intercept.h"
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

using u8=unsigned char;
using u32=std::uint32_t;
using u64=std::uint64_t;
using melee::V3;

static void logf(const char*,...) {}
static u64 GetTickCount64(){return 100;}
static bool g_playFlat=false;
namespace fp {
    static constexpr int JOINT_CAP=1024;
    static std::atomic<u64> rigEpoch{5};
    static std::atomic<int> rigKind{655};
    static int nJ=655;
    struct Arm {int hand=561,el=553,sh=551;};
    static Arm armsD[2]{};
    static u8* modelOf(u8* p){return p;}
}
struct Actor {
    alignas(16) u8 data[0x300]{};
    alignas(16) float joints[fp::JOINT_CAP+1][16]{};
    int role=0,count=0;
    bool mapped=true;
    shield_gadget::PoleLine line{};
    float* joint(int n){return joints[n+1];}
    void set(int n,float x,float y,float z){
        float* j=joint(n);
        j[12]=x;j[13]=y;j[14]=z;
    }
    void fingers(int hand,float x,float y,float z){
        for(int i=-2;i<=1;++i)set(hand+i,x,y,z);
    }
    void reset(int cnt){
        role=0;count=cnt;mapped=true;line={};
        auto *ptr=joints[0];
        const int n=cnt+1;
        std::memcpy(data+0x278,&ptr,sizeof ptr);
        std::memcpy(data+0x280,&n,sizeof n);
        std::memset(joints,0,sizeof joints);
        for(int i=0;i<cnt;++i){
            joint(i)[0]=joint(i)[5]=joint(i)[10]=joint(i)[15]=1;
            set(i,float(i),0,0); // prevent accidental four-root runs
        }
    }
    void load(int n){
        reset(n);
        fingers(544,40,60,110);
        fingers(579,40,0,110);
        set(571,15,-28,110); // upper-arm landmark on these enemy rigs
        set(573,15,0,110);
        set(648,40,0,110);
    }
};
static Actor actors[2];
static int regIdx(u8 *p){return p==actors[0].data?0:p==actors[1].data?1:-1;}
static bool readable(const void* p,size_t n){
    for(const auto &a:actors){
        if(p==a.data+0x278 && n<=16)return true;
        if(p==a.joints[0] && n<=size_t(a.count+1)*64)return a.mapped;
    }
    return false;
}
static bool rdF3(u8 *p,float *v){
    v[0]=v[1]=v[2]=0;
    return regIdx(p)>=0;
}
struct Log {
    uintptr_t actor=0;
    int count=0;
    float separation=-1;
    void note(uintptr_t p,int n,float s){actor=p;count=n;separation=s;}
};
static Log enemyLog[2];
struct Recoil {
    uintptr_t actor=0;
    V3 a{},b{};
    void observe(uintptr_t p,u64,u64,V3 start,V3 end){actor=p;a=start;b=end;}
} g_recoilEnemy;
// 0 unknown, 1 verified one-handed or separate offhand, 2 long weapon.
static int verifiedJoint=-1;
static int enemyForearm(u8*,const float*,int,int){return verifiedJoint;}
static int queries=0;
static int enemyGripRole(u8 *p,bool /*knownOnly*/,shield_gadget::PoleLine *line,u64=0,bool=false){
    ++queries;
    int i=regIdx(p);
    if(line && i>=0)*line=actors[i].line;
    return i>=0?actors[i].role:0;
}
'''
cpp += production("static float enemyBladeCm =", "// 0.18.72 (session 26:")
cpp += production("static u64 ebWhy[6]", "// 0.19.51 (v60 WEAPON/total:")
cpp += production("static bool enemyBlade(u8 *en, melee::V3 &a, melee::V3 &b,", '#include "adult_intercept_game.inc"')
cpp += r'''
#line 1 "enemy_weapon_cases.cpp"
static int checks=0,failures=0;
static bool near(V3 a,V3 b){return melee::len(melee::sub(a,b))<.01f;}
static void expect(bool ok,const char* name,int count,int role){
    ++checks;
    if(!ok){
        std::printf("FAIL %s, joints=%d role=%d\n",name,count,role);
        ++failures;
    }
}
static void hit(Actor &a,const char *name,V3 start,V3 end,bool spear=false,bool known=false){
    V3 p{},q{};
    const u64 before=ebSpear;
    g_recoilEnemy={};
    auto &log=enemyLog[regIdx(a.data)];
    log={};
    const bool found=enemyBlade(a.data,p,q,known);
    const bool observed=g_playFlat ? !g_recoilEnemy.actor :
        g_recoilEnemy.actor==(uintptr_t)a.data && near(g_recoilEnemy.a,p) && near(g_recoilEnemy.b,q);
    bool ok=found && observed && near(p,start) && near(q,end) && ebSpear==before+unsigned(spear) &&
            log.actor==(uintptr_t)a.data &&
            log.count==a.count && (spear && !a.line.slot ? log.separation>25.f : log.separation==0.f);
    expect(ok,name,a.count,a.role);
    if(!ok)std::printf("  found=%d start=(%.0f,%.0f,%.0f) end=(%.0f,%.0f,%.0f) two-handed=%d\n",
                      found,p.x,p.y,p.z,q.x,q.y,q.z,ebSpear!=before);
}
int main(){
    Actor &a=actors[0], &b=actors[1];
    V3 p{},q{};
    constexpr V3 h{40,0,110}, blade{130,0,110}, pole{190,0,110};
    for(int n:{652,653,654,656}){
        a.load(n);
        b.load(n);
        const auto before=ebWhy[0];
        expect(!enemyBlade(a.data,p,q,true) && ebWhy[0]==before,"unknown layout stays undiscovered on read-only probe",n,0);
        // The layout cache is shared. A flat or training observation must
        // not leak that route's elbow choice into an adult VR fight.
        if(n==653){
            fp::rigKind=634;
            hit(a,"training-first layout discovery",h,{40,150,110},true);
            fp::rigKind=655;
        }
        hit(a,"empty offhand on +Y",h,blade);
        a.role=1;
        hit(a,"shield on +Y",h,blade);
        const auto prior=queries;
        for(bool flat : {false,true}){
            fp::rigKind=flat?655:634;
            g_playFlat=flat;
            hit(a,"non-adult-VR hand inference unchanged",h,{40,150,110},true);
            a.set(571,40,-40,110);
            a.set(648,105,0,110);
            hit(a,"non-adult-VR fallback unchanged",h,{40,90,110});
            a.set(571,15,-28,110);
            a.set(648,40,0,110);
        }
        fp::rigKind=655;
        g_playFlat=false;
        expect(queries==prior,"no equipment scan during training or flat",n,a.role);
        hit(a,"adult after flat and training",h,blade);
        a.fingers(544,100,0,110);
        hit(a,"left weapon coincident with +X",h,blade);
        // Same count, distinct actors. Neither actor owns the other's role.
        b.role=2;
        b.fingers(544,100,0,110);
        hit(b,"physical +X polearm",h,pole,true);
        hit(a,"offhand after polearm on a second actor",h,blade);
        b.role=0;
        hit(b,"unknown conventional +X grip",h,pole,true);
        // Reuse the actor address and layout with different equipment.
        ++fp::rigEpoch;
        a.load(n);
        a.role=2;
        hit(a,"verified +Y polearm after reuse",h,{40,150,110},true);
        a.role=1;
        hit(a,"offhand shield after reuse",h,blade);
        a.role=0;
        hit(a,"unknown after reuse",h,blade,false,true);
        a.fingers(544,40,0,170);
        hit(a,"empty offhand on +Z",h,blade);
        a.role=2;
        hit(a,"verified vertical polearm",{40,0,170},{40,0,20},true);
        a.fingers(544,40,20,110);
        hit(a,"polearm hands too close",h,blade);
        a.fingers(544,40,125,110);
        hit(a,"polearm hands too far",h,blade);
        a.fingers(544,40,60,110);
        a.set(648,105,0,110);
        hit(a,"polearm socket outside hand",h,blade);
        a.role=0;
        // The shoulder-to-hand distance exceeds the old 60 cm rejection
        // limit. Only joint 573 gives the 25 cm elbow-to-hand segment.
        a.set(571,-29,-15,110);
        hit(a,"shoulder must not invalidate the forearm",h,blade);
        a.set(571,40,-40,110);
        hit(a,"missing socket falls back to elbow",h,blade);
        a.set(648,40,0,110);
        a.joint(648)[0]=0.f;
        hit(a,"zero socket axis still uses elbow",h,blade);
        a.joint(648)[0]=-1.f;
        hit(a,"socket points into body",h,blade);
        // Local +X means the weapon axis regardless of actor facing.
        a.fingers(579,0,40,110);
        a.fingers(544,-60,40,110);
        a.set(573,0,15,110);
        a.set(648,0,40,110);
        a.joint(648)[0]=a.joint(648)[5]=0.f;
        a.joint(648)[1]=1.f;
        a.joint(648)[4]=-1.f;
        hit(a,"rotated sword and empty side hand",{0,40,110},{0,130,110});
        a.fingers(544,0,100,110);
        hit(a,"rotated axial grip",{0,40,110},{0,190,110},true);
        a.role=1;
        hit(a,"rotated shield on weapon axis",{0,40,110},{0,130,110});
        a.fingers(579,210,0,110);
        expect(!enemyBlade(a.data,p,q),"detached hand rejected",n,0);
    }
    // A slot-48 thrust can be one-handed. In particular its point is
    // not another 90 cm from the hand along joint 648's local X.
    for(int n:{652,653,654,656}){
        a.load(n);
        a.role=2;
        a.fingers(544,13,52,140);
        a.line={h,{40,141.73f,110},48};
        hit(a,"measured thrust with trailing free hand",h,a.line.tip,true);
        hit(a,"same cached thrust in native contact query",h,a.line.tip,true,true);
        // A chest-level transverse guard at 119 cm is out of the old
        // estimate's reach. Use production contact math, no larger radius.
        const melee::V3 hero{40,180,0},foe{0,0,0};
        auto crosses=[&](float y){
            int role=-2;
            if(!enemyBlade(a.data,p,q,true,&role))return false;
            bool slide=false;float gap=999;melee::V3 local{};
            return adult_intercept::touches({{0,y,110},{76,y,110}},{p,q},hero,foe,
                adult_intercept::Rules{100,10,24,60},false,local,slide,gap);
        };
        expect(crosses(119),"guard meets actual moving point",n,a.role);
        expect(!crosses(167),"guard beyond actual point stays clear",n,a.role);
        const auto count=queries;
        for(int other=0;other<3;++other){
            combat_style::useClassic=other==0;
            fp::rigKind=other==1?634:655;
            g_playFlat=other==2;
            hit(a,"other policies do not consume a new pole",h,blade);
        }
        expect(queries==count,"other policies leave equipment alone",n,a.role);
        g_playFlat=false;combat_style::useClassic=false;fp::rigKind=655;
        a.role=1;
        expect(!crosses(119),"unrelated weapon cannot spend that contact",n,a.role);
        a.role=2;
        a.line={};
        expect(!crosses(119),"invalid mount retains old fallback",n,a.role);
    }
    // Non-stock duelist. The forearm points in +Y while the held sword
    // crosses Jin in +X. The owner, mode and equipment must all agree.
    a.load(655);
    hit(a,"stock with the same joint count",h,blade);
    b.reset(655);
    b.fingers(539,40,60,110);b.fingers(570,40,0,110);b.set(562,40,-24,110);
    expect(!enemyBlade(b.data,p,q,true),"never use stock socket for a different actor",655,0);
    hit(b,"find non-stock layout after stock of the same count",h,{40,90,110});
    b.role=1;
    constexpr u64 key=0xdbf00989836b4bbfull;
    b.line={h,{124.79f,0,110},7,true,uintptr_t(b.data),key};
    auto guard=[&](const void *owner,u64 move,bool expected){
        int role=-2;
        const bool ok=enemyBlade(b.data,p,q,true,&role,owner,move);
        expect(ok && (expected ? role==3 && near(q,b.line.tip) :
               role!=3 && near(q,{40,90,110})),"single sword bound to its own incoming link",655,role);
    };
    guard(b.data,key,true);
    guard(a.data,key,false);
    guard(b.data,key-1,false);
    guard(nullptr,key,false);
    guard(b.data,0,false);
    b.line={};b.role=0;
    int role=-2;
    b.set(566,15,0,110);verifiedJoint=566;
    expect(enemyBlade(b.data,p,q,true,&role,b.data,key) && near(q,{130,0,110}),
           "use this actor's named forearm in the absence of a mounted line",655,role);
    hit(b,"outgoing attack estimator unchanged by defense",h,{40,90,110});
    b.set(566,40,0,110);guard(b.data,key,false);
    b.set(566,-400,0,110);guard(b.data,key,false);
    verifiedJoint=-1;
    hit(a,"restore stock layout from alternate of same count",h,blade);
    // Four adjacent joints alone do not prove a valid hand. An
    // unreadable owner or malformed forearm must not poison a joint count.
    b.reset(635);
    // A bad initial read can contain two separated four-joint clusters.
    b.fingers(539,40,60,110);
    b.fingers(578,300,0,110);
    b.set(570,270,0,110);
    expect(!enemyBlade(b.data,p,q),"wrong model hand rejected",635,0);
    b.reset(635);
    b.fingers(539,40,60,110);
    b.fingers(570,40,0,110);
    b.set(562,15,0,110);
    hit(b,"recover after hand check failed on guessed layout",h,blade);
    b.reset(636);
    b.fingers(539,40,60,110);
    b.fingers(578,40,0,110);
    b.set(570,40,0,110);
    expect(!enemyBlade(b.data,p,q),"guessed forearm too short",636,0);
    b.reset(636);
    b.fingers(539,40,60,110);
    b.fingers(570,40,0,110);
    b.set(562,15,0,110);
    hit(b,"recover after forearm check failed on guessed layout",h,blade);
    a.reset(641);
    a.fingers(539,40,60,110);
    a.fingers(570,40,0,110);
    a.set(562,15,0,110);
    hit(a,"first valid custom count",h,blade);
    b.reset(641);
    b.fingers(507,40,60,110);
    b.fingers(553,40,0,110);
    b.set(545,40,-24,110);
    hit(b,"second valid same count different actor",h,{40,90,110});
    hit(a,"first actor restored without stale second actor indices",h,blade);
    a.reset(642);
    a.fingers(539,40,60,110);
    a.fingers(570,40,0,110);
    a.set(562,15,0,110);
    hit(a,"pre-epoch valid custom count",h,blade);
    ++fp::rigEpoch;
    a.reset(642);
    a.fingers(507,40,60,110);
    a.fingers(553,40,0,110);
    a.set(545,40,-24,110);
    hit(a,"same count after actor address and model reuse",h,{40,90,110});
    // Layout detection cannot assume that all bodies share the common weapon layout.
    a.reset(637);
    a.fingers(539,40,60,110);
    a.fingers(570,40,0,110);
    a.set(562,40,-24,110);
    hit(a,"unknown rig uses its discovered forearm",h,{40,90,110});
    a.reset(638);
    a.fingers(507,40,60,110);
    a.fingers(553,40,0,110);
    a.set(545,15,0,110);
    hit(a,"second unknown rig uses its own forearm",h,blade);
    b.reset(639);
    expect(!enemyBlade(b.data,p,q),"unknown layout without hands",639,0);
    // Invalid pose reads cannot permanently classify a layout as missing.
    b.fingers(539,40,60,110);
    b.fingers(570,40,0,110);
    b.set(562,15,0,110);
    expect(!enemyBlade(b.data,p,q,true),"read-only probe does not unlock an unknown layout",639,0);
    hit(b,"partially loaded palette recovers",h,blade);
    b.mapped=false;
    expect(!enemyBlade(b.data,p,q),"unavailable pose after a good read",639,0);
    b.mapped=true;
    hit(b,"known layout recovers after unavailable pose",h,blade);
    expect(!enemyBlade(nullptr,p,q),"missing model",0,0);
    // Interleaved actors and more distinct layouts than the original
    // eight-entry cache. A regular probe may rediscover an evicted layout.
    for(int n=600;n<616;++n){
        a.reset(n);
        a.fingers(539,40,60,110);
        a.fingers(570,40,0,110);
        a.set(562,15,0,110);
        expect(!enemyBlade(a.data,p,q,true),"read-only probe cannot scan a new layout",n,0);
        hit(a,"layout beyond first eight",h,blade);
        hit(a,"cached probe on newest layout",h,blade,false,true);
        b.load(653);
        b.role=1;
        hit(b,"revisit shield rig after cache turnover",h,blade);
    }
    std::printf("Enemy weapon solver: %d checks, %d failures\n",checks,failures);
    return failures?1:0;
}
'''

fixture = out / "enemy-weapon.cpp"
exe = out / "enemy-weapon.exe"
fixture.write_text(cpp, encoding="utf-8")
compiler = args.compiler.resolve()
if compiler.is_dir():
    compiler = compiler / "clang++.exe"
env = dict(os.environ, TMP=str(out), TEMP=str(out))
subprocess.run([str(compiler), "-std=c++17", "-O2", "-static", "-I" + str(source.parent),
                str(fixture), "-o", str(exe)], check=True, env=env, cwd=out)
subprocess.run([str(exe)], check=True, env=env, cwd=out, timeout=30)
