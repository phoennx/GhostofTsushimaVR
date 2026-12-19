"""Test actual virtual-pad output against the native child heavy tap acknowledgement."""
import argparse
from pathlib import Path
import subprocess

ROOT=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler',type=Path,required=True)
p.add_argument('--source',type=Path,default=ROOT/'mod/src/gotvr.cpp')
p.add_argument('--output',type=Path,default=ROOT/'build/training-heavy-pad-check')
a=p.parse_args()
s=a.source.read_text()

def function(needle):
    begin=s.index(needle);i=s.index('{',begin);depth=1;j=i+1
    while depth:
        depth+=(s[j]=='{')-(s[j]=='}');j+=1
    return s[begin:j]

input_source=(ROOT/'mod/src/vrinput.h').read_text()
first=input_source.index('static u32 forcedButtons(u64 now,u64 guardEnd)')
last=input_source.index('static void forcePress(',first)
forced_fns=input_source[first:last]
filter_fn=function('static u32 filterTap(u32 force,u64 now)')
pad_fn=function('static bool padImpl(DWORD, u8 *st, bool realOk)')
flat_fn=function('static bool padFlatCtx(bool flatRender, int blockReason)')
cpp=r'''
#include <windows.h>
#include <xinput.h>
#include <atomic>

// Dormant observer dependency; the tutorial fixture tests its real implementation.
namespace tutorial_trace {
struct RawInput {bool valid=false,live=false;unsigned active=0,buttons[2]{};unsigned long long samples=0,age=0,readAt=0;float axes[4]{};};
static thread_local RawInput raw;static std::atomic<unsigned>serial{0};static bool active(){return false;}
}
template<class...T>static void tutorialTracePad(T&&...){}
template<class...T>static void promptPhysicalPad(T&&...){}template<class...T>static void cutsceneSkipPad(T&&...){}

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "training_thrust.h"
using u8=unsigned char;using u32=uint32_t;using u64=uint64_t;
static u64 clockNow=1050;static u64 GetTickCount64Mock(){return clockNow;}
#define GetTickCount64 GetTickCount64Mock
static std::atomic<int> g_flatRender{0},g_activityMode{0};
static bool scripted=false,cinematic=false;static bool activityBody(){return scripted;}static bool ladderBody(){return false;}
namespace scripted_activity {enum{Haiku=4};}
namespace ladder_policy {static bool blockMovement(bool activity,bool){return activity;}}
namespace ui {static std::atomic<int> downTp{0},hwTp{0};static int reason=0;static int fpBlockReason(){return reason;}}
static bool g_playFlat=false;
namespace vrin {
constexpr u32 XB_X=0x4000,XB_Y=0x8000,XB_LB=0x100;
static std::atomic<u32>forceMask{XB_Y};static std::atomic<u64>forceFrom{1000},forceUntil{1090},nForced{7};
static std::atomic<u64>guardButtonUntil{0},guardButtonReadUntil{0};
ACTUAL_FORCED
static bool trainingCinematic(){return cinematic;}
static bool manualThird(){return false;}
static void filterChoiceSticks(XINPUT_GAMEPAD&,const XINPUT_GAMEPAD&){}
static bool cinematicInput(){return cinematic;}
static bool build(XINPUT_GAMEPAD &v,bool){v={};return true;}
static XINPUT_GAMEPAD last{};static DWORD packet=0;
struct XS{DWORD packet;XINPUT_GAMEPAD g;};
static std::atomic<unsigned> deliveredInput{0};
}
namespace fp {static std::atomic<int> rigKind{634};}
namespace cbt {namespace trainingNative {
static std::atomic<u64> trainingPadSerial{0};
static training_thrust::Context owner{10,9,true};
static training_thrust::Context context(){return owner;}
static bool paidRelease(training_thrust::Context,u64,u64){return false;} // Its native mode selection has a dedicated test.
static training_thrust::Tap heavyTap;static int lock;
static void AcquireSRWLockShared(int*){}static void ReleaseSRWLockShared(int*){}
ACTUAL_FILTER
}}
namespace vrin {
ACTUAL_FLAT
ACTUAL_PAD
}
static void check(bool ok,const char*why){if(!ok){std::fprintf(stderr,"FAIL %s\n",why);std::exit(1);}}
static void reset(bool acknowledged){
 using namespace cbt::trainingNative;
 owner={10,9,true};clockNow=1050;cinematic=scripted=false;g_flatRender=0;ui::reason=0;
 vrin::forceMask=vrin::XB_Y;vrin::forceFrom=1000;vrin::forceUntil=1090;vrin::nForced=7;
 heavyTap={};heavyTap.begin(owner,7,1000,1090);
 if(acknowledged)check(heavyTap.launch(owner,1030,7,training_thrust::Tap::startAction),"native heavy acknowledges current tap");
}
static WORD output(WORD real=0){vrin::XS out{};out.g.wButtons=real;check(vrin::padImpl(0,(u8*)&out,real!=0),"pad remains connected");return out.g.wButtons;}
int main(){using namespace vrin;using namespace cbt::trainingNative;
 reset(true);check(!(output()&XB_Y),"acknowledged child heavy must release synthetic Y in actual pad output");
 reset(false);check(output()&XB_Y,"unacknowledged heavy retains its bounded press");
 reset(true);forceMask=XB_X;check(output()&XB_X,"light X is never filtered");
 reset(true);forceMask=XB_LB;check(output()&XB_LB,"defensive LB unchanged");
 reset(true);forceMask=XB_Y|XB_LB;check((output()&(XB_Y|XB_LB))==(XB_Y|XB_LB),"combined defense unchanged");
 reset(true);owner.training=false;check(output()&XB_Y,"adult heavy unchanged");
 reset(true);++owner.epoch;check(output()&XB_Y,"different actor epoch cannot own acknowledgement");
 reset(true);nForced=8;check(output()&XB_Y,"different native input serial unchanged");
 reset(false);heavyTap={};forceUntil=1400;clockNow=1200;check(output()&XB_Y,"charged thrust hold unchanged");
 reset(true);nForced=8;forceUntil=1400;clockNow=1080;check(output()&XB_Y,"old heavy acknowledgement cannot release fresh thrust");
 reset(true);check(output(XB_Y)&XB_Y,"real controller Y remains independent of synthetic tap");
 reset(false);clockNow=1100;check(!(output()&XB_Y),"expired press stays released");
 reset(false);cinematic=true;check(!output()&&!forceUntil,"cinematic entry still cancels synthetic input");
 reset(false);g_flatRender=1;check(!output()&&!forceUntil,"flat menu still cancels synthetic input");
 reset(false);scripted=true;check(!output(),"scripted activity still blocks synthetic input");
 puts("PASS actual pad and filter: acknowledged child heavy released, light/adult/defense/thrust/real input and context gates preserved");
}
'''.replace("ACTUAL_FORCED",forced_fns).replace('ACTUAL_FILTER',filter_fn).replace('ACTUAL_FLAT',flat_fn).replace('ACTUAL_PAD',pad_fn)
a.output.mkdir(parents=True,exist_ok=True)
cpp_path=a.output/'actual.cpp';exe=a.output/'actual.exe';cpp_path.write_text(cpp)
compiler=a.compiler/'clang++.exe' if a.compiler.is_dir() else a.compiler
subprocess.run([str(compiler),'-std=c++17','-O2','-static','-I',str(ROOT/'mod/src'),str(cpp_path),'-o',str(exe)],check=True)
result=subprocess.run([str(exe)],capture_output=True,text=True)
(a.output/'result.txt').write_text(result.stdout+result.stderr)
print(result.stdout+result.stderr,end='')
raise SystemExit(result.returncode)
