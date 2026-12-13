"""Replay the actual solver-output publication, motor mailbox and spatial audio admission."""
from pathlib import Path
import argparse
import subprocess

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--compiler", type=Path, required=True)
parser.add_argument("--output", type=Path)
args = parser.parse_args()
root = Path(__file__).resolve().parents[1]
output = args.output or root / "build/contact-output-ownership"
output.mkdir(parents=True, exist_ok=True)
cc = args.compiler / "clang++.exe"
folder = root / "mod/src"
vr=(folder/'vrinput.h').read_text()
game=(folder/'contact_game.inc').read_text()
def block(source, start):
    opening = source.index(start)
    cursor = source.index("{", opening) + 1
    depth = 1
    while depth:
        depth += (source[cursor] == "{") - (source[cursor] == "}")
        cursor += 1
    return source[opening:cursor]

sections=['static float contactLevelAt(int h, u64 now) {','static void pulse(int h,',
          'static void contactFeedbackFrame(int h,','static void contactFeedbackTick(u64 now,']
code=r'''
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <cstring>
#include "contact_sound.h"
using u32=uint32_t;using u64=uint64_t;
struct Clock{volatile LONG sequence=0;u32 issuedMs=0;};
struct Shared{Clock pulseClock[2];volatile LONG hapPulseSeq[2]{};float hapPulseAmp[2]{},hapLevel[2]{};u32 hapPulseMs[2]{};} shared,*S=&shared;
static u64 clockMs;static float ordinary[2]{};
static u64 nowMs(){return clockMs;}
static void gvWriteBegin(volatile LONG*p){InterlockedIncrement(p);}
static void gvPulseWriteEnd(volatile LONG*p,bool,bool=false){InterlockedIncrement(p);}
namespace vrin{
static SRWLOCK contactFeedbackLock=SRWLOCK_INIT;
static contact_feedback::BatchGate contactGate[2];static contact_feedback::Envelope contactPending[2],contactFloor[2],contactScrape[2];static bool contactCancel[2]{};
static float hapLevelAt(int h,u64 now);
'''
for prefix in sections:code+='\n'+block(vr,prefix)
code+='''
static float hapLevelAt(int h,u64 now){return fmaxf(ordinary[h],contactLevelAt(h,now));}
}
#include "contact_service.h"
#include "scenery_strike.h"
#include "scenery_probe.h"
namespace contact_control {static contact_service::Service service;}
'''
code+=block(game,'struct SlowInterval {')+';\nstatic SlowInterval lowInterval;\n'
code+='''
struct HandResult{contact_feedback::Contact contacts[16];unsigned count=0;};
struct Output{bool valid[2]{true,true};HandResult contact[2];};
struct Frame{bool support=true;unsigned holder=1;};
struct Accepted{bool accepted=true;};
static void publish(Frame frame,Output output,u64 now,u64 epoch,bool accepted=true){
    Accepted applied{accepted};u64 time=now*1000000;clockMs=now;
'''
code+=block(game[game.index('// A valid clear body pose still primes'):],'for(int h=0;h<2;++h){')
code+=r'''
    const bool allowed[2]{true,true};if(!lowInterval.replay)vrin::contactFeedbackTick(now,allowed);
}
static int failed;
static void verify(bool good,const char*label){printf("%s %s\n",good?"PASS":"FAIL",label);if(!good)failed++;}
static bool closeEnough(float a,float b){return fabsf(a-b)<.00001f;}
static void reset(){
   shared={};lowInterval={};ordinary[0]=ordinary[1]=0;
   for(int h=0;h<2;h++){vrin::contactGate[h].reset();vrin::contactPending[h].reset();vrin::contactFloor[h].reset();vrin::contactScrape[h].reset();vrin::contactCancel[h]=false;contact_sound::pending[h]={};}
   contact_sound::lastBlade={};
}
int main(){
    HANDLE event=CreateEventW(nullptr,FALSE,FALSE,nullptr);contact_sound::wake.store(event);
    using namespace contact_feedback;using K=contact_material::Kind;
    Contact hit{17,{-1,.8f,0},{},{1,0,0}};hit.shownSlide=.8f;hit.sound=K::Wood;hit.position={1,2,3};
    for(unsigned support=0;support<2;support++){
        reset();Frame frame;Output initial,joined;publish(frame,initial,1000,1);
        auto hand=hit;hand.handImpact=hand.handDrag=true;
        hand.supportPalmImpact=hand.supportPalmDrag=support;
        for(auto& result:joined.contact){result.count=1;result.contacts[0]=hand;}
        publish(frame,joined,1011,1);
        const int touched=support?0:1;
        verify(shared.hapPulseSeq[touched]==1 && shared.hapPulseSeq[1-touched]==0,"joined palm bumps only its own motor");
        verify(contact_sound::pending[touched].gain>0 && !contact_sound::pending[1-touched].gain &&
               contact_sound::pending[touched].position.y==2,"one hand sound at physical contact on the proper lane");
        for(int t=1022;t<=1211;t+=11)publish(frame,joined,t,1);
        verify(shared.hapLevel[touched]>.02f && shared.hapLevel[1-touched]==0,"only sliding palm gets sustained drag");
    }
    reset();Frame frame;Output first,both;publish(frame,first,2000,2);
    for(auto& result:both.contact){result.count=1;result.contacts[0]=hit;}
    publish(frame,both,2011,2);
    verify(shared.hapPulseSeq[0]==1&&shared.hapPulseSeq[1]==1,"shared two-handed steel reaches both motors");
    int voices=0;for(auto& e:contact_sound::pending)if(e.gain>0)voices++;
    verify(voices==1,"one shared sword sound at its contact point");
    for(int kind=0;kind<3;kind++){
        reset();Frame one{false,1};Output empty,c;publish(one,empty,3000,3);
        clockMs=3002;
        if(kind==0){ordinary[1]=.90f;vrin::pulse(1,.90f,100);}
        if(kind==1){vrin::pulse(1,1.f,18);}
        if(kind==2){vrin::pulse(1,.04f,100);}
        c.contact[1].count=1;c.contact[1].contacts[0]=hit;publish(one,c,3010,3);
        if(kind==0)verify(shared.hapPulseSeq[1]==1&&shared.hapPulseMs[1]==100,"quiet contact preserves an ongoing stronger grab/game cue");
        if(kind==1)verify(shared.hapPulseSeq[1]==1&&shared.hapPulseMs[1]==18,"short stronger ordinary pulse survives a longer weak contact");
        if(kind==2)verify(shared.hapPulseSeq[1]==2&&closeEnough(shared.hapPulseAmp[1],impact(1).amplitude),"stronger physical impact can replace weaker ordinary cue");
    }
    reset();Frame one{false,1};Output empty,c;publish(one,empty,4000,4);
    c.contact[0].count=1;c.contact[0].contacts[0]=hit;publish(one,c,4011,4,false);
    verify(!shared.hapPulseSeq[0]&&!shared.hapPulseSeq[1]&&!contact_sound::pending[0].gain,"rejected IK has no sound or rumble");
    reset();Output touched;publish(one,empty,5000,5);
    touched.contact[1].count=1;touched.contact[1].contacts[0]=hit;
    lowInterval.replay=true;publish(one,touched,5011,5);publish(one,touched,5022,5);
    verify(lowInterval.count[1]==1&&!shared.hapPulseSeq[1]&&!contact_sound::pending[1].gain,
           "two intermediate touches accumulate one contact without playing early");
    lowInterval.replay=false;lowInterval.final=true;publish(one,empty,5033,5);
    verify(shared.hapPulseSeq[1]==1&&!shared.hapPulseSeq[0]&&contact_sound::pending[1].gain>0,
           "the final pose plays the intermediate contact once on the correct hand");
    contact_sound::wake.store(nullptr);CloseHandle(event);
    return failed?1:0;
}
'''
assert "c.supportPalmImpact=c.supportPalmDrag=p.supportPalm;" in (folder / "contact_constraints.h").read_text()
cpp = output / "output-replay.cpp"
exe = output / "output-replay.exe"
cpp.write_text(code)
subprocess.run([cc, "-std=c++17", "-O2", "-static", "-I", folder, cpp,
                "-lole32", "-luuid", "-o", exe], check=True)
subprocess.run([exe], check=True)
