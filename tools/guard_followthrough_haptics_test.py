"""Replay the recorded guarded strike through the production pulse writer and XR host."""
import argparse
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--compiler", type=Path, required=True)
args = parser.parse_args()
work = root / "build" / "guard-followthrough-haptics"
work.mkdir(parents=True, exist_ok=True)


def function(path, signature):
    text = (root / "mod/src" / path).read_text(encoding="utf-8")
    start = text.index(signature)
    return text[start:text.index("\n}", start) + 2]


host_fixture = (root / "tools/xrinput_haptics_test.cpp").read_text(encoding="utf-8").split("int main() {", 1)[0]
combat = (root / "mod/src/gotvr.cpp").read_text(encoding="utf-8")
begin = combat.index("namespace hapx {")
guard_schedule = combat[begin:combat.index("} // namespace hapx", begin) + len("} // namespace hapx")]
record_begin = combat.index("            if(S&&amp>0)for(int k=firstFeedbackContact;")
record_end = combat.index("            if (nr <=", record_begin)
record_contact = combat[record_begin:record_end]
fixture = host_fixture + r"""
#include <atomic>
#include "combat_contact_identity.h"
#include "blade_clash_policy.h"

namespace fixture {
using u8 = unsigned char;
static u8 actors[2]{};
static u8 *reg[2]={actors,actors+1};
static unsigned generation[2]={3,5};
static combat_contact::StrokeReceipts settled[2];
static std::atomic<u64> physicalStroke{7};
namespace fp { static std::atomic<int> rigKind{655}; }
namespace gtr {
static int attack=0;
static int phase(u8 *) { return attack; }
namespace r6 {
static blade_clash::GuardContacts guards;
static blade_clash::GuardKey key(int slot,u64 at) {return {reg[slot],1,physicalStroke.load(),at,generation[slot]};}
static bool guardedWeaponPass(int slot,u64) {auto *r=guards.find(key(slot,0));return r&&r->confirmed;}
}
}
static bool bladeClaimed(int slot,u64 stroke) {
    return settled[slot].claimed(generation[slot],stroke);
}
""" + function("gotvr.cpp", "static bool weaponCrossedAfterHit(") + r"""
static u64 nowMs() { return clockMs; }
static float contactLevelAt(int,u64) { return 0.f; }
""" + function("vrinput.h", "static void pulse(int h,") + r"""
namespace vrin {using fixture::pulse;}
""" + function("gotvr.cpp", "static void weaponCrossPulse(") + r"""
}
namespace vrin {
static void pulseHeld(int h,float amp,u32 ms) {
    fixture::pulse(h,amp,ms);
    S->hapLevel[h]=amp;
}
}
namespace recorded {
namespace fp {static std::atomic<u64> rigEpoch{1};}
namespace cbt {
static const int NR=2;static auto &reg=fixture::reg;static auto &regGen=fixture::generation;
struct Contact{int i;unsigned gen;u64 stroke,touchedAt;int kind=0;};static Contact q[4];static int qn=0;
namespace trainingNative {static int posted;static void notePhysicalCue(unsigned char*,u64,int,u64){++posted;}}
namespace gtr::r6 {static void touchedGuard(const blade_clash::GuardKey &key,unsigned hands){
    fixture::gtr::r6::guards.delivered(key,hands);}}
}
static void publish(int firstFeedbackContact,float amp,bool two,bool immediateChildCue=false,bool feedbackTrial=false,unsigned posted=0){
    const struct {unsigned hands;} live{posted};
""" + record_contact + r"""
}
}
#define GetTickCount64 fakeTick
""" + guard_schedule + r"""
#undef GetTickCount64

int main() {
    xin::ready=true; xin::profDirty=false; xin::set=(XrActionSet)(uintptr_t)4;
    xin::handPath[0]=1; xin::handPath[1]=2;
    for(int a=0;a<xin::A_N;++a) xin::act[a]=(XrAction)(uintptr_t)(100+a);
    xin::sSync=sync; xin::sBool=booleanState; xin::sFloat=scalar; xin::sVec2=vec;
    xin::sPose=pose; xin::sHapOn=apply; xin::sHapOff=stop;
    reset();
    const u64 start=clockMs;
    fixture::settled[0].settle(3,7);
    CHECK(fixture::weaponCrossedAfterHit(0) && !fixture::weaponCrossedAfterHit(1));
    ++fixture::generation[0]; CHECK(!fixture::weaponCrossedAfterHit(0)); --fixture::generation[0];
    ++fixture::physicalStroke; CHECK(!fixture::weaponCrossedAfterHit(0)); --fixture::physicalStroke;
    fixture::gtr::attack=1; CHECK(!fixture::weaponCrossedAfterHit(0));
    fixture::gtr::attack=2; CHECK(!fixture::weaponCrossedAfterHit(0)); fixture::gtr::attack=0;
    fixture::fp::rigKind=634; CHECK(!fixture::weaponCrossedAfterHit(0)); fixture::fp::rigKind=655;

    // Replay the real dual-hand impact and same-actor guard at +16. The native
    // game decides late, but the wearer has already received the physical hit.
    const auto k=fixture::gtr::r6::key(0,start);
    for(int h=0;h<2;++h) fixture::pulse(h,1.f,140);
    recorded::cbt::q[0]={0,k.generation,k.stroke,k.at};recorded::cbt::q[1]={1,33,k.stroke,k.at};
    recorded::cbt::qn=2;recorded::publish(0,1,true);CHECK(fixture::gtr::r6::guards.find(k)->hands==3);
    CHECK(recorded::cbt::trainingNative::posted==0);
    bool posted=false;fixture::pulse(1,1.f,140,false,false,false,&posted);
    recorded::publish(0,1,true,posted);CHECK(posted&&recorded::cbt::trainingNative::posted==1);
    fixture::pulse(1,.3f,30,true,false,false,&posted);recorded::publish(0,1,true,posted);
    CHECK(!posted&&recorded::cbt::trainingNative::posted==1);
    CHECK(!fixture::gtr::r6::guards.find(fixture::gtr::r6::key(1,start)));
    run(start);applied(0,1.f,140);applied(1,1.f,140);
    clockMs=start+16;hapx::play(hapx::EBLOCK,1.f,fixture::gtr::r6::guards.confirm(k,clockMs,true),16);
    run(clockMs);CHECK(events.empty()&&hapx::n==0);
    clockMs=start+109;fixture::weaponCrossPulse(0,1,1.f,90);fixture::weaponCrossPulse(0,0,.6f,70);
    run(clockMs);CHECK(events.empty());
    run(start+140);stopped(0);stopped(1);
    for(int i=0;i<4;++i){clockMs=start+142+300*i;hapx::poll(clockMs);fixture::weaponCrossPulse(0,1,1.f,90);
        run(clockMs);CHECK(events.empty());}
    // Same actor begins a real attacking move; an incidental crossing is no
    // longer assumed. Likewise, a different crossed enemy has its own response.
    fixture::gtr::attack=1;clockMs+=10;fixture::weaponCrossPulse(0,1,.7f,45);run(clockMs);applied(1,.7f,45);
    fixture::gtr::attack=0;clockMs+=50;fixture::weaponCrossPulse(1,0,.4f,55);run(clockMs);applied(0,.4f,55);
    // Without preceding contact output, the original impact deadline is still authoritative.
    reset();u64 fresh=clockMs;clockMs+=16;++fixture::physicalStroke;
    const auto next=fixture::gtr::r6::key(0,fresh);
    hapx::play(hapx::EBLOCK,.8f,fixture::gtr::r6::guards.confirm(next,clockMs,true),16);
    run(clockMs);applied(1,.8f,54);applied(0,.75f*.8f,39);
    S->hapLevel[0]=S->hapLevel[1]=0;run(fresh+55);stopped(0);run(fresh+70);stopped(1);
    clockMs=fresh+90;hapx::play(hapx::EBLOCK,1.f,fixture::gtr::r6::guards.confirm(next,clockMs,true),90);
    run(clockMs);CHECK(events.empty()&&hapx::n==0);
    // If only the primary hand received the original contact, complete the other hand once.
    reset();fresh=clockMs;++fixture::physicalStroke;const auto one=fixture::gtr::r6::key(0,fresh);
    fixture::pulse(1,1.f,140);recorded::cbt::q[1]={0,one.generation,one.stroke,one.at};recorded::publish(1,1,false);run(fresh);applied(1,1.f,140);
    clockMs+=16;hapx::play(hapx::EBLOCK,1.f,fixture::gtr::r6::guards.confirm(one,clockMs,true),16);
    run(clockMs);applied(0,.75f,39);CHECK(events.size()==1);
    reset();fresh=clockMs;hapx::play(hapx::BLOCK,1);run(fresh);applied(1,.6f,45);applied(0,.3f,35);
    reset();fresh=clockMs;hapx::play(hapx::PARRY,1);run(fresh);applied(1,.55f,50);applied(0,.45f,50);
    clockMs=fresh+85;hapx::poll(clockMs);run(clockMs);applied(1,1.f,90);applied(0,.8f,90);
    // Normal committed damage retains four 28ms impulses, every 55ms.
    reset();fresh=clockMs;for(int i=0;i<4;++i){clockMs=fresh+55*i;if(i==0)hapx::play(hapx::HIT,1.f);else hapx::poll(clockMs);
        run(clockMs);float amp=hapx::hitGain*(1.f-.12f*i);applied(0,amp,28);applied(1,amp,28);}
    reset();
    // Switching between one and two hands after the same confirmed guard may
    // change grip ownership, but it must not reissue either controller's impact.
    fresh=clockMs;++fixture::physicalStroke;auto held=fixture::gtr::r6::key(0,fresh);
    recorded::cbt::q[0]={0,held.generation,held.stroke,held.at};recorded::cbt::qn=1;
    recorded::publish(0,1,false);clockMs+=10;
    unsigned owed=fixture::gtr::r6::guards.confirm(held,clockMs,true);CHECK(owed==1);
    hapx::play(hapx::EBLOCK,1,owed,10);run(clockMs);applied(0,.75f,45);
    for(int i=0;i<3;++i){clockMs+=5;recorded::publish(0,1,i%2==0);CHECK(!fixture::gtr::r6::guards.confirm(held,clockMs,true));}
    reset();fresh=clockMs;++fixture::physicalStroke;auto delayed=fixture::gtr::r6::key(0,fresh);
    // The later guard really rumbles on both hands. An earlier guard resolved
    // within the 85ms window cannot subsequently truncate that newer pulse.
    clockMs+=25;++fixture::physicalStroke;auto newer=fixture::gtr::r6::key(0,clockMs);
    owed=fixture::gtr::r6::guards.confirm(newer,clockMs,true);CHECK(owed==3);
    hapx::play(hapx::EBLOCK,1,owed,0);run(clockMs);applied(1,1,70);applied(0,.75f,55);
    clockMs+=15;owed=fixture::gtr::r6::guards.confirm(delayed,clockMs,true);
    CHECK(!owed&&fixture::gtr::r6::guards.find(delayed)->visualPending);
    hapx::play(hapx::EBLOCK,1,owed,40);run(clockMs);CHECK(events.empty());
    // Paying one hand on a more recent contact leaves the other independently
    // eligible for an earlier unreported impact, inside its original deadline.
    reset();fresh=clockMs;++fixture::physicalStroke;delayed=fixture::gtr::r6::key(0,fresh);
    clockMs+=15;++fixture::physicalStroke;newer=fixture::gtr::r6::key(1,clockMs);
    fixture::gtr::r6::guards.delivered(newer,2);clockMs+=10;
    CHECK(fixture::gtr::r6::guards.confirm(delayed,clockMs,true)==1);
    reset();
    // A new threat still reports its own contact. A longer or stronger impulse adds feedback.
    clockMs+=20; fixture::pulse(1,.7f,150); run(clockMs); applied(1,.7f,150);
    clockMs+=10; fixture::pulse(1,.6f,60,fixture::weaponCrossedAfterHit(1));
    run(clockMs); applied(1,.6f,60);
    clockMs+=5; fixture::pulse(1,1.f,30,true); run(clockMs); applied(1,1.f,30);
    clockMs+=5; fixture::pulse(1,1.f,80,true); run(clockMs); applied(1,1.f,80);
    clockMs+=80; fixture::pulse(1,.6f,50,true); run(clockMs); applied(1,.6f,50);

    // The shared issue clock wraps after 49.7 days on Windows.
    clockMs=(u64(1)<<32)-30; fixture::pulse(1,1.f,200); run(clockMs); applied(1,1.f,200);
    clockMs+=55; fixture::pulse(1,.8f,60,true); run(clockMs); CHECK(events.empty());
    std::puts("PASS: guarded strike through actual publisher and host, one recorded contact, no guard tail, normal damage/parry cadences preserved");
}
"""
source = work / "replay.cpp"
source.write_text(fixture, encoding="utf-8")
exe = work / "replay.exe"
subprocess.run([args.compiler / "clang++.exe", "-std=c++17", "-O2", "-static",
                "-I" + str(root / "tools"), "-I" + str(root / "mod/src"),
                "-I" + str(root / "deps/openxr/include"), source, "-o", exe], check=True)
subprocess.run([exe], cwd=work, check=True)
