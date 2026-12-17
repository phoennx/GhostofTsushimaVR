"""Drive the deployed mounted grip routing with the real bow holster and native pad bits."""
import argparse
import subprocess
from pathlib import Path

parser = argparse.ArgumentParser()
parser.add_argument("--compiler", type=Path, required=True)
parser.add_argument("--output", type=Path, required=True)
args = parser.parse_args()
root = Path(__file__).resolve().parents[1]
source = (root / "mod/src/vrinput.h").read_text(encoding="utf-8")
start = source.index("    if (ridingNow) {\n        // Use the bow's exact calibrated reach")
# The following tutorial branch has changed several times. Extract the
# complete mounted block itself rather than depending on its next sibling.
end = source.index("\n    }", start)+len("\n    }")
assert "horseCharge.step(" in source[start:end] and "g.wButtons|=XB_LB" in source[start:end]
assert source.index("bowSys.step(bi, bowCfg, bo)") < start < source.index("finishActionStick(g,now,earlyRight);", start)
assert "if (!ridingNow || !live || ctxFlat || childCinematic || choiceActive || activityBody()) horseCharge={};" in source
assert "ridingNow ? leftGripMask & ~(u32)XB_LB : leftGripMask" in source
test = r'''
#include <atomic>
#include <cassert>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include "bow.h"
#include "input_context.h"
using WORD=unsigned short; using u32=unsigned; constexpr WORD XB_LB=0x100;
struct {float q[4]={0,0,0,1};} head;
struct {float squeeze=0;} hd[2];
struct {WORD wButtons;} g;
static bool ridingNow=true,hv=true;
static u32 leftGripMask=0;
static std::atomic<int> bowHeld{},thrHeld[2]{},thrRightOnHilt{},thrLeftFree{1};
static input_context::HorseCharge horseCharge;
static bow::In bi{};static bow::Cfg bowCfg;
static void logf(const char*,...){}
static bool poll(float grip,WORD existing=0) {
    hd[0].squeeze=grip;g.wButtons=existing;
''' + source[start:end] + r'''
    assert((g.wButtons & ~XB_LB)==(existing & ~XB_LB));
    return (g.wButtons&XB_LB)!=0;
}
int main() {
    bi.valid[0]=true;bi.headQ[3]=1;bi.head[1]=1.70f;
    auto out=[](){bi.hand[0][0]=-.12f;bi.hand[0][1]=1.35f;bi.hand[0][2]=-.32f;};
    auto shoulder=[](){bow::shoulder(bi,bowCfg,0,bi.hand[0]);};
    out();assert(!poll(1));assert(!poll(0));assert(poll(.9f));
    for(int i=0;i<500;++i)assert(poll(.7f,0x40)); // Raw held LB, even while game time is frozen.
    assert(poll(.45f));assert(!poll(.1f));
    shoulder();assert(!poll(1));out();assert(!poll(1));assert(!poll(0));assert(poll(1));
    shoulder();assert(!poll(1,0x140));out();assert(!poll(1)); // Mid-charge entry cancels, and cannot resume itself.
    assert(!poll(0));shoulder();
    bow::Sys bow;bow::Out result;bi.allowed=bi.haveBow=true;
    bi.grip[0]=0;bow.step(bi,bowCfg,result);
    bi.grip[0]=1;bow.step(bi,bowCfg,result);assert(bow.bowSt==bow::B_HELD);
    bowHeld=result.aimHold;assert(!poll(1));out();assert(!poll(1));
    bi.grip[0]=0;bow.step(bi,bowCfg,result);bowHeld=result.aimHold;assert(!bowHeld);
    assert(!poll(0));assert(poll(1));bi.valid[0]=false;assert(!poll(1));bi.valid[0]=true;assert(!poll(1));
    assert(!poll(0));thrHeld[0]=1;assert(!poll(1));thrHeld[0]=0;assert(!poll(1));
    assert(!poll(0));thrRightOnHilt=1;thrLeftFree=0;assert(!poll(1));thrLeftFree=1;assert(!poll(1));
    assert(!poll(0));leftGripMask=0x1000;assert(!poll(1,0x1000));leftGripMask=XB_LB;
    assert(!poll(0));assert(poll(1));shoulder();assert(!poll(1));out();assert(!poll(1));
    horseCharge={};ridingNow=false;assert(!poll(1));assert(poll(1,0x100));
    puts("PASS mounted poll: held LB through frozen time, released input, exact bow holster, invalid tracking, gear and remaps");
}
'''
args.output.mkdir(parents=True, exist_ok=True)
cpp = args.output / "mounted-charge.cpp"
exe = args.output / "mounted-charge.exe"
cpp.write_text(test, encoding="utf-8")
subprocess.run([str(args.compiler / "clang++.exe"), "-std=c++17", "-O2", "-static",
                "-I", str(root / "mod/src"), str(cpp), "-o", str(exe)], check=True)
subprocess.run([str(exe)], check=True)
