"""Simulate feedback on the game clock and the independent VR pulse clock."""
import argparse
import os
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--compiler", type=Path, required=True, help="llvm-mingw bin folder or clang++.exe")

parser.add_argument("--out", type=Path, default=root / "build/fragment_feedback")
args=parser.parse_args()
out=args.out.resolve()
out.mkdir(exist_ok=True,parents=True)
source=root / "mod/src/fragment_game.inc"
mod=source.read_text(encoding="utf-8-sig")
vr=(source.parent / "vrinput.h").read_text(encoding="utf-8-sig")
def grab(s,a,b):
    start=s.index(a)
    return s[start:s.index(b,start)]

cpp=r'''
#include <atomic>
#include <cmath>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include "dismemberment.h"

using death_fx::Victim;
using Address=uintptr_t;
using u64=uint64_t;
using u32=uint32_t;
static u64 tick;
static u64 GetTickCount64(){return tick;}
static Victim v{0x101,0x202,0x303,10,2};
static void* reg[8]={};
static Victim identity(int i){return i==1?v:Victim{};}
static int payload;
static u64 burstAt;
static bool fault=false;
static int callbacks=0;
namespace death_fx {
struct Calls {static int bind(Address,int){return 1;}};
static u64 jointName(Part p){return 113+int(p);}
}
static Address g_base=1;
static int mem=1,layout=1;
static unsigned consumed;
static std::atomic_uint cancelled;
static bool enabled,dual,spray;
static int rumbleMs=180;
static float rumble;
static bool allowed(bool){return enabled;}
namespace fp {
static void* model=nullptr;
static void* modelOf(void*){return model;}
}
struct Presentation {
    int m,a,l;
    Address addr,actor,def,model;
    bool send,paint;
    death_fx::Match hit{};
    u64 jointKey=0;
    Address firstEmitter=0;
    bool emitted=false;
    void afterSpray(Address emitter){
        assert(send && !paint && def==v.definition && actor==v.actor);
        assert(emitter==0x773 && firstEmitter==emitter && jointKey==death_fx::jointName(hit.part));
        ++payload;burstAt=tick;emitted=true;
    }
};
static int gotvr_fragment_call(int(*f)(void*),void* p){++callbacks;return fault?-1:f(p);}
namespace swd{static bool swingStab(int){return dual;}}
struct State {
    bool inActive=true;long inSeq=0,hapPulseSeq[2];float hapLevel[2];
    struct {long sequence;}pulseClock[2];float hapPulseAmp[2];u32 hapPulseMs[2];
} state;
static State *S=&state;
template<class F>static bool gvRead(long *p,F f){if(*p&1)return false;f();return true;}
namespace vrin{
static u64 nowMs(){return tick+2017;}
static u64 holdUntil[2],nHeldPulses;
static float holdAmp[2];
static int count[2];
static u64 last[2];static float peak[2];
static float hapLevelAt(int h,u64){return holdAmp[h];}
static void pulse(int h,float amp,u32 ms,bool,bool,bool,bool* published,bool confirmed){
    assert(confirmed && amp>0 && amp<=1 && ms>0);
    S->pulseClock[h].sequence=0x40000000;S->hapPulseMs[h]=ms;S->hapPulseAmp[h]=amp;
    if(published)*published=true;
    peak[h]=amp;++count[h];last[h]=tick;++S->hapPulseSeq[h];
}
''' + grab(vr,'static float heldNextAmp[','static void pulseGrab(') + r'''
}
#define logf(...) ((void)0)
''' + grab(mod,'struct Accent {','static void consumeResets() {') + grab(mod,'static int extraSpray(','static void advance()')+ r'''
#undef logf
static void reset(){
    nAccents=0;enabled=true;dual=true;rumble=.9f;rumbleMs=70;spray=true;
    payload=0;burstAt=0;tick=10000;S=&state;state={};
    cancelled=consumed=99;
    fp::model=&state;
    for(int h=0;h<=1;++h){
        vrin::count[h]=0;vrin::last[h]=0;
        vrin::holdUntil[h]=vrin::heldNextUntil[h]=0;
        vrin::holdAmp[h]=vrin::heldNextAmp[h]=0;
    }
}
static void push(int pass=1,Address emitter=0x773){
    accent(v,1,pass,Address(&state),death_fx::Part::Left,emitter,true);
}
static void at(u64 dt){tick=10000+dt;pollAccent();}
static unsigned cases=0;
static void realTime(int hz,u64 prev,bool two){
    reset();dual=two;
    if(prev){
        vrin::holdUntil[1]=vrin::nowMs()+prev;
        vrin::holdAmp[1]=1;
    }
    push();push();
    assert(nAccents==1);
    for(int i=0;i<=hz;++i)at((1000*i+hz/2)/hz);
    assert(!nAccents && payload==1 && burstAt>=10062 && burstAt<=10117);
    assert(vrin::count[1]==(prev?1:2) && vrin::count[0]==(two?2:0));
    assert(vrin::last[1]>=10054+(prev?prev:62) && vrin::last[1]<10105+(prev?prev:62));
    assert(vrin::peak[1]==1.f && vrin::holdUntil[1]==vrin::last[1]+2017+90);
    if(two)assert(vrin::last[0]==vrin::last[1] && vrin::peak[0]==.94f &&
                  vrin::holdUntil[0]==vrin::last[0]+2017+80);
    ++cases;
}
int main(){
    for(int hz:{20,24,30,32,36,40,45,48,50,60,72,75,80,90,96,100,110,120,144,165,200,240})
        for(int prev:{0,140,180,200,280})
            for(bool dual:{false,true})realTime(hz,prev,dual);
    reset();push(0);assert(!nAccents);
    reset();for(int j=1;j<=6;++j)push(j);assert(nAccents==4);
    reset();push();++v.generation;at(76);at(124);assert(!nAccents && !payload && vrin::count[1]==1);
    reset();push();++cancelled;at(63);assert(!nAccents && !payload);
    reset();push();enabled=false;at(68);assert(!nAccents && !payload);
    reset();push();fp::model=nullptr;at(68);assert(!nAccents && !payload);
    reset();push();++state.pulseClock[1].sequence;at(67);at(126);assert(vrin::count[1]==1);
    reset();push();enabled=false;at(67);enabled=true;at(126);assert(!nAccents && vrin::count[1]==1);
    reset();push();++state.hapPulseSeq[1];at(67);at(126);assert(payload==1 && vrin::count[1]==1);
    reset();push();vrin::holdUntil[1]+=240;at(69);at(124);assert(payload==1 && vrin::count[1]==1);
    reset();push();dual=false;at(64);at(120);assert(vrin::count[0]==1 && vrin::count[1]==2);
    reset();push();at(400);assert(!nAccents && !payload && vrin::count[1]==1);
    reset();push();at(120);at(254);assert(!payload && vrin::count[1]==2);
    reset();push();spray=false;at(64);at(120);assert(!payload && vrin::count[1]==2);
    reset();push(1,0);at(64);at(120);assert(!payload && vrin::count[1]==2);
    reset();rumble=0;push();at(80);assert(payload==1 && !vrin::count[1]);
    reset();state.inSeq=1;push();at(64);at(120);assert(payload==1 && !vrin::count[1]);
    reset();state.inActive=false;push();at(64);at(120);assert(payload==1 && !vrin::count[1]);
    reset();rumbleMs=0;push();at(64);at(120);assert(payload==1 && !vrin::count[1] && !vrin::count[0]);
    reset();rumble=.25f;rumbleMs=35;push();at(70);at(105);
    assert(vrin::peak[1]==.325f && vrin::peak[0]<.325f && vrin::holdUntil[1]==vrin::nowMs()+45);
    reset();push();dual=false;at(70);dual=true;at(124);assert(vrin::count[0]==1 && vrin::count[1]==2);
    reset();push();at(75);fp::model=nullptr;at(125);assert(vrin::count[1]==1);
    reset();push();state.inActive=false;at(75);state.inActive=true;at(125);assert(vrin::count[1]==1);
    reset();push();rumble=0;at(75);rumble=1;at(125);assert(vrin::count[1]==1);
    reset();push();at(70);at(170);assert(vrin::count[1]==1 && vrin::count[0]==1);
    reset();S=nullptr;push();at(75);assert(payload==1 && !nAccents);
    reset();fault=true;int n=callbacks;push();at(64);assert(!payload && callbacks==n+1);
    reset();fault=false;push();at(64);assert(!payload && callbacks==n+1);
    std::printf("PASS %u rate/hand/hold replays and guard cases\n",cases);
}
'''
compiler = args.compiler.resolve()
if compiler.is_dir():
    compiler /= "clang++.exe"
harness = out / "fragment_feedback_test.cpp"
exe = out / "fragment_feedback_test.exe"
harness.write_text(cpp, encoding="utf-8")
env = dict(os.environ, TEMP=str(out), TMP=str(out))
subprocess.run([compiler, "-std=c++17", "-O2", "-static", "-I", source.parent,
                harness, "-o", exe], cwd=out, env=env, check=True)
subprocess.run([exe], cwd=out, env=env, check=True)

# Run those same game functions through the production writer, mixer and
# OpenXR consumer. The action calls terminate in the offline recorder.
host, setup = (root/"tools/xrinput_haptics_test.cpp").read_text(encoding="utf-8").split("int main() {", 1)
stubs=grab(cpp,'using death_fx::Victim;', 'struct State {').replace('static u64 tick;', 'static u64& tick=clockMs;')
production = host + r'''
#include <atomic>
#include <cassert>
#include "dismemberment.h"
#include "impact_feedback.h"
#include "contact_feedback.h"
namespace replay {
namespace death_fx {using ::death_fx::Part;using ::death_fx::Victim;using ::death_fx::Match;}
''' + stubs + r'''
namespace vrin {
static u64 nowMs(){return clockMs;}
''' + grab(vr,'static float contactLevelAt(int h, u64 now);','static float wrap180(') + r'''
}
''' + grab(cpp,'#define logf(', 'static void reset(){') + r'''
static unsigned cases;
struct Sample { unsigned impact,confirm;bool two;unsigned stall=0; };
static void runCut(Sample hit,unsigned hz,unsigned xr,unsigned phase,float mult) {
    ::reset();
    nAccents=0;enabled=true;dual=hit.two;rumble=.9f;rumbleMs=70;spray=true;
    consumed=cancelled=11;fp::model=&shared;xin::hapMult=mult;
    const auto start=clockMs;
    const bool counter=hit.impact==280;
    const auto contact=impact_feedback::contact(hit.impact==200,rumble,rumbleMs);
    for(int h=0;h<=1;++h){
        vrin::holdUntil[h]=vrin::heldNextUntil[h]=0;vrin::holdAmp[h]=0;
        vrin::gameLv[h]=0;
        if(!h && !hit.two && !counter)continue;
        if(hit.impact)vrin::pulseHeld(h,counter||h?1.f:.8f*contact.amp,
            counter?(h?280:240):(h?contact.rightMs:contact.leftMs),nullptr,true);
    }
    unsigned next=hit.confirm,frame=0,display=phase,view=0;
    unsigned count[2]{},duration[2]{};
    u64 lastStop[2]{},arrival[2]{};
    for(unsigned t=0;t<=600;++t){
        clockMs=start+t;
        if(!(t%14)){S->padPollMs=clockMs;vrin::hapHoldTick(clockMs);}
        if(t==hit.confirm)accent(v,1,1,Address(&shared),death_fx::Part::Left,0x773,counter);
        if(t==next){
            if(t>=hit.confirm+hit.stall)pollAccent();
            next=hit.confirm+(1000*++frame+hz/2)/hz;
        }
        if(t!=display)continue;
        display=phase+(1000*++view+xr/2)/xr;
        const long seen[2]={xin::hapSeen[0],xin::hapSeen[1]};
        run(clockMs);
        for(const auto& event:events){
            const int h=event.hand;
            if(event.stop){lastStop[h]=clockMs;continue;}
            CHECK(mult>0);
            if(xin::hapSeen[h]==seen[h])continue;
            ++count[h];
            if(count[h]!=2)continue;
            arrival[h]=event.at;
            duration[h]=unsigned(event.duration/1000000);
            const u64 due=start+(hit.impact?hit.impact:62u)+54;
            CHECK(clockMs>=due && clockMs<=due+52+34);
            CHECK(lastStop[h] && lastStop[h]<clockMs);
            CHECK(duration[h]>=(h?56u:46u) && duration[h]<=(h?90u:80u));
            CHECK(std::fabs(event.amplitude-fminf(1.f,(h?1.f:.94f)*mult))<.0001f);
            CHECK((S->pulseClock[h].sequence&0x40000000)!=0);
        }
    }
    CHECK(!nAccents && !xin::hapOn[0] && !xin::hapOn[1]);
    CHECK(count[1]==(mult>0?2u:0u));
    CHECK(count[0]==(mult>0?(hit.two?2u:unsigned(counter)):0u));
    if(hit.two && mult>0)CHECK(arrival[0]==arrival[1]);
    ++cases;
}
static void interference(float level,unsigned ms,bool held,bool confirmed,bool expected){
    ::reset();nAccents=0;enabled=true;dual=true;rumble=.9f;rumbleMs=70;spray=false;
    consumed=cancelled=11;fp::model=&shared;xin::hapMult=1;
    const auto start=clockMs;
    for(int h=0;h<=1;++h){
        vrin::holdUntil[h]=vrin::heldNextUntil[h]=0;
        vrin::pulseHeld(h,h?1.f:.8f,140,nullptr,true);
    }
    run(start);clockMs=start+78;
    accent(v,1,1,Address(&shared),death_fx::Part::Left,0,false);
    clockMs=start+140;vrin::hapHoldTick(clockMs);pollAccent();run(clockMs);
    clockMs=start+156;
    if(held)vrin::pulseHeld(1,level,ms,nullptr,confirmed);
    else vrin::pulse(1,level,ms,true,false,false,nullptr,confirmed);
    run(clockMs);CHECK(S->hapPulseSeq[1]==2);
    clockMs=start+194;vrin::hapHoldTick(clockMs);pollAccent();run(clockMs);
    applied(0,.94f,80);
    CHECK(S->hapPulseSeq[1]==(expected?3:2));
    if(expected)applied(1,1.f,90);
    CHECK(!nAccents);
}
}
int main(){
''' + setup.split('    reset();u64 start=',1)[0] + r'''
    for(bool held:{false,true}){
        replay::interference(.35f,30,held,false,true);
        replay::interference(.6f,50,held,false,true);
        replay::interference(.7f,60,held,false,true);
        replay::interference(.3f,40,held,true,false);
        replay::interference(.75f,45,held,false,false);
        replay::interference(.4f,120,held,false,false);
    }
    // Ordinary hits, two-hand counters, a one-hand counter with its own
    // original off-hand motor, and a long simulation tick after a native cut.
    for(replay::Sample hit: {replay::Sample{280,110,true},{140,110,true},{280,78,false},
            {280,78,true},{140,78,true},{140,32,true,130},{140,15,true},{140,20,false},
            {200,32,true},{0,0,true},{0,0,false}}){
        for(unsigned hz:{20,30,45,60,72,90,120})
        for(unsigned xr:{30,45,60,72,90,120})
        for(unsigned phase:{0,3,8})
        for(float mult:{0.f,.35f,1.f,2.f})replay::runCut(hit,hz,xr,phase,mult);
    }
    std::printf("PASS %u cut-to-OpenXR replays across %u display frames\n",replay::cases,frames);
}
'''
harness=out/"fragment_delivery_test.cpp"
exe=out/"fragment_delivery_test.exe"
harness.write_text(production,encoding="utf-8")
subprocess.run([compiler,"-std=c++17","-O2","-static","-I",source.parent,
                "-I",root/"deps/openxr/include",harness,"-o",exe],cwd=out,env=env,check=True)
subprocess.run([exe],cwd=out,env=env,check=True)
