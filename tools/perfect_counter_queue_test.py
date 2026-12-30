"""Check the actual counter queue and wounded receiver offline, using mock actors."""
import argparse
from pathlib import Path
import subprocess

src = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--compiler", type=Path, required=True)
parser.add_argument("--output", type=Path, required=True)
args = parser.parse_args()
args.output.mkdir(parents=True, exist_ok=True)


def active(path):
    return (src / path).read_text(encoding="utf-8")


def block(source, first, last):
    start = source.index(first)
    return source[start:source.index(last, start)]


fx = active("mod/src/fragment_game.inc")
# Reuse the hostile, message pool, release and controller doubles. The player
# stands 100 cm from the target. Test both immediate and delayed callbacks.
body = active("tools/wounded_contact_test.cpp").split("int main(){")[0]
body = body.replace("p[0]=100;p[1]", "p[0]=0;p[1]")
body = body.replace("++events;if(unload)", "++events;if(deferDeath)return;if(unload)")
body = body.replace("static bool activity=false", "static bool deferDeath=false;static bool activity=false")
body += '''
#include <algorithm>
#include "fragment_runtime.h"
namespace fp{
static std::atomic<int> gameDrawn{1};
// This fixture owns no render surfaces. Count maintenance on every
// simulation tick, including a tick with an empty fragment queue.
static unsigned bloodTicks=0;
static void maintainCombatBlood(){++bloodTicks;}
}
static std::atomic<u64> g_simTicks{1};
namespace part_view{static void prime(){} static bool needsPrime(){return false;}namespace timing{static int simulation=0;}}
namespace activity_sample{struct Measure{Measure(int){}};}
static int poses=1,draws=0;
static bool blocked=false;
namespace fragments{
using namespace death_fx;
static std::atomic<bool> enabled{true};

static void AcquireSRWLockExclusive(int*){}
static void AcquireSRWLockShared(int*){}
static void ReleaseSRWLockExclusive(int*){}
static void ReleaseSRWLockShared(int*){}
static const char* exclusion(bool=false){return blocked?"unsafe":nullptr;}
static bool allowed(bool=false){return !blocked;}
static void advance(){}
static void receiveStandoffs(){}
static Victim identity(int i){return {(Address)reg[i],0x60000,(Address)hero,fp::rigEpoch.load(),regGen[i]};}
static void outcome(int,u32,u64,const char*,const Receipt&,const Match&,int=-1){}
static void snapshot(Receipt& r,int,u32){
    if(!poses){r.rejection="skeleton";return;}
    r.targets.add(Part::Right,{100,0,-8},{100,0,12});
}
struct Reader {
    int number(Address addr){assert(addr==(Address)npc+0x3dfc);return state;}
    template<class T>T get(Address addr,T){assert(addr==(Address)npc+0x1974);return T(hp);}
}mem;
using SRWLOCK=int;
#define SRWLOCK_INIT 0
'''
body += block(fx,"struct Pending {","static const char* exclusion").replace('StandoffEvent events','StandoffEvent standEvents')
# The counter mock has no presented fragment or haptic receiver. Keep the
# real accent storage and reset. Poll behavior has a separate feedback test.
body += block(fx,"struct Accent {","static Victim identity")
body += "static void pollAccent(){assert(nAccents==0);}\n"
body += block(fx,"static bool prepareCounter(","static void nativeDeath(")
body += '''
static int make(Pending&p){
    assert(state==3 && hp==0 && p.match.part==Part::Right && poses);
    assert(p.receipt.perfectCounter);
    ++draws;return Presentation::Shown;
}
'''
body += fx[fx.index("static void drain(const melee::Core&"):]
body += '''
int main(){
    using namespace fragments;
    *(float*)(npc+0x1970)=200;
    const auto pass=physicalStroke.load();
    const auto gen=regGen[0];
    enum Scenario {
        Wounded, Ordinary, AlreadyDead, MissingRig, SceneReset, Nonlethal, Released,
        NoSettlement, SlotReuse, HeroChange, Expired, OtherSource, BlockedBefore,
        MissingProof, LateWound, DelayedDeath, BlockedAfter, BudgetFull,
        TargetGone, HealthRecovered, NewScene, ScenarioCount
    };
    int total=0;
    for(int hz:{24,30,36,45,60,72,80,90,120,144,165,240})
    for(int kind=0;kind<3;kind++) // cut, thrust, assisted riposte
    for(int mode=0;mode<ScenarioCount;mode++){
        ++total;
        // Each scenario starts from a separate actor and receipt.
        fp::rigEpoch=4;regGen[0]=gen;reg[0]=npc;tick=8000;
        blocked=false;deferDeath=mode==DelayedDeath;unload=mode==Released;
        state=1;hp=40.f;events=contacts=cues=releases=draws=0;
        receipt=pass;poses=mode!=MissingRig;
        budget={};count=0;sample[0]={};consumed=cancelled=0;
        const bool perfect=mode!=Ordinary;
        const char* src=perfect?"katana (perfect-parry counter)":"katana";
        float point[]={100,0,0,0,0,0};
        bool prepared=false;
        if(mode==BudgetFull)for(int i=0;i<8;++i)budget.used(tick);
        if(mode==BlockedBefore)blocked=true;
        if(perfect)prepared=prepareCounter(0,gen,pass,kind==2?nullptr:point,tick);
        else{
            snapshot(sample[0],0,gen);sample[0].when=tick;sample[0].victim=identity(0);
            sample[0].stroke=pass;sample[0].contactPose=1;
        }
        assert(prepared==(perfect&&mode!=BlockedBefore));
        tick+=15;state=mode==AlreadyDead?3:mode==LateWound?1:2;hp=mode==Nonlethal?5.f:0.f;
        if(mode==SlotReuse)++regGen[0];
        if(mode==HeroChange)++fp::rigEpoch;
        if(mode==Expired)tick+=200;
        if(mode==MissingProof)prepared=false;
        if(mode==BlockedAfter)blocked=true;
        landed(0,npc,gen,pass,src,mode==OtherSource,40.f,hp,kind==1,prepared);
        if(mode==SceneReset)++cancelled;
        if(mode==NoSettlement)receipt=0;
        if(mode==TargetGone)reg[0]=nullptr;
        if(mode==HealthRecovered)hp=3.f;
        if(mode==NewScene)++fp::rigEpoch;
        for(int i=0;i<6;i++){
          const auto before=fp::bloodTicks;
          ++g_simTicks;drain(core,pass);
          assert(fp::bloodTicks==before+1);
          if(i==0 && mode==LateWound)state=2;
          if(i==1 && mode==DelayedDeath)state=3;
          tick+=int(1000.f/hz+.5f);
        }
        const int sent=(mode==Wounded || mode==MissingRig || mode==Released ||
                        mode==LateWound || mode==DelayedDeath || mode==BudgetFull);
        const int visuals=(mode==Wounded || mode==AlreadyDead || mode==LateWound ||
                           mode==DelayedDeath || mode==BudgetFull);
        if(events!=sent || draws!=visuals || count!=0 || releases!=sent){
          printf("error hz%d mode%d kind%d sent %d (%d) visuals %d (%d) count %d released %d\\n",
            hz,mode,kind,events,sent,draws,visuals,count,releases);return 3;
        }
        assert(!nKills && !nStrikes && !cues && !contacts && !injecting && !delivery);
    }
    printf("PASS %d production callback/queue/release scenarios over 12 rates\\n",total);
}
'''
cpp = args.output / "counter-queue.cpp"
exe = args.output / "counter-queue.exe"
cpp.write_text(body, encoding="utf-8")
subprocess.run([str(args.compiler), "-std=c++17", "-O2", "-static",
                "-I", str(src / "tools"), "-I", str(src / "mod/src"),
                str(cpp), "-o", str(exe)], check=True)
subprocess.run([str(exe)], check=True)
