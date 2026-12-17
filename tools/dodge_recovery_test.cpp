#include "../mod/src/dodge_recovery.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>

namespace {
using namespace dodge_recovery;
int jin, other;
constexpr Time scene=17, cooldown=700, flank=3000;

void cleanDodge() {
    // Duel #4. Use the mode edge as the press. The trace sampled the
    // sidestep 47 ms later and had a 4819 ms tracker clock offset.
    constexpr Time press=403807609, exit=403808140, touch=403808578;
    Cycle c;
    c.mode(&jin,scene,1,16,press);
    c.launch(&jin,scene,sidestepId,press,press+47);
    assert(c.owns(&jin,scene));
    for(Time brush : {403807687u,403807718u}) {
        assert(c.protectedAt(brush,cooldown));
        assert(!c.opening(press,brush,brush,0,0,cooldown,flank));
    }
    c.mode(&jin,scene,16,1,exit);
    assert(c.recovered && c.exit==exit);
    // A swing at 403808296 missed. Only the subsequent physical contact
    // gets evaluated, using its own pass even if delivery is delayed.
    constexpr Time pass=403813341, tracker=touch+4819;
    const Time began=beganAt(pass,tracker,touch);
    assert(began==403808522 && began<403808546); // recognized 32 ms before contact
    assert(beganAt(pass,tracker+47,touch+47)==began);
    assert(!c.opening(press,touch,pass,0,0,cooldown,flank));
    assert(c.opening(press,touch,began,0,0,cooldown,flank));
    for(Time hurt : {press,press+31,exit,touch-1,touch}) {
        assert(!c.opening(press,touch,began,hurt,0,cooldown,flank));
        assert(!c.opening(press,touch,began,0,hurt,cooldown,flank));
    }
    assert(c.opening(press,touch,began,press-1,press-1,cooldown,flank));
    assert(!c.opening(press+1,touch,began,0,0,cooldown,flank));
    assert(!c.opening(0,touch,began,0,0,cooldown,flank));
    assert(!c.opening(press,touch,exit-1,0,0,cooldown,flank));
    assert(!c.opening(press,touch,touch+1,0,0,cooldown,flank));
    assert(!c.opening(press,touch,0,0,0,cooldown,flank));
    assert(!c.opening(press,press+699,exit,0,0,cooldown,flank));
    assert(c.opening(press,press+700,exit,0,0,cooldown,flank));
    assert(c.opening(press,exit+999,exit+990,0,0,cooldown,flank));
    assert(!c.opening(press,exit+1000,exit+990,0,0,cooldown,flank));
    assert(!c.opening(press,touch,began,0,0,cooldown,touch-press));
    assert(c.opening(press,touch,began,0,0,cooldown,touch-press+1));
}

void interrupted(Time press,Time reaction,Time damage,Time back) {
    // Duel #1 and #5. Both attacker reactions preceded real damage by 31 ms.
    Cycle c;
    c.launch(&jin,scene,sidestepId,press,press);
    c.mode(&jin,scene,1,16,press);
    assert(damage-reaction==31 && c.protectedAt(reaction,cooldown));
    c.mode(&jin,scene,16,0,damage);
    c.mode(&jin,scene,0,17,damage);
    c.launch(&jin,scene,sidestepId,press,damage+1); // duplicate for the same press
    c.mode(&jin,scene,17,16,back);
    c.mode(&jin,scene,16,1,back);
    assert(c.exit==damage && !c.recovered);
    assert(!c.opening(press,back+100,back+50,0,0,cooldown,flank));
    // Even if the injury modes were lost and health was restored before
    // contact, the recorded loss alone must veto this otherwise clean exit.
    Cycle missed;
    missed.launch(&jin,scene,sidestepId,press,press);
    missed.mode(&jin,scene,16,1,back);
    assert(missed.opening(press,back+100,back+50,0,0,cooldown,flank));
    assert(!missed.opening(press,back+100,back+50,damage,0,cooldown,flank));
}

void ownershipAndRoll() {
    constexpr Time press=9000;
    Cycle c;
    c.mode(&jin,scene,1,16,press);
    c.launch(&jin,scene,0xd4d2e52b1ed5e4eeULL,press,press);
    c.mode(&jin,scene,16,1,press+500);
    assert(!c.press && !c.protectedAt(press+100,cooldown));
    assert(!c.opening(press,press+800,press+750,0,0,cooldown,flank));
    c.launch(nullptr,scene,rollId,press,press);
    c.launch(&jin,scene,rollId,0,press);
    c.launch(&jin,scene,rollId,press,press-1);
    c.launch(&jin,scene,rollId,press,press+401);
    assert(!c.press);
    c.launch(&jin,scene,rollId,press,press+400);
    assert(c.owns(&jin,scene) && !c.owns(&other,scene) && !c.owns(&jin,scene+1));
    assert(!c.protectedAt(press-1,cooldown));
    c.mode(&jin,scene,16,1,press+399);
    c.mode(&jin,scene,1,16,press+410);
    c.mode(&other,scene,16,1,press+500);
    c.mode(&jin,scene+1,16,1,press+600);
    c.mode(&jin,scene,16,16,press+700);
    assert(!c.exit && c.protectedAt(press+950,cooldown));
    assert(!c.opening(press,press+950,press+900,0,0,cooldown,flank));
    Cycle lost=c;
    assert(lost.protectedAt(lost.start+1999,cooldown));
    assert(!lost.protectedAt(lost.start+2000,cooldown));
    assert(!lost.opening(press,press+2500,press+2450,0,0,cooldown,flank));
    lost.mode(&jin,scene,16,1,lost.start+actionTimeout);
    assert(!lost.recovered && !lost.opening(press,press+2500,press+2450,0,0,cooldown,flank));
    c.mode(&jin,scene,16,1,press+1100);
    assert(!c.protectedAt(press+1100,cooldown));
    assert(c.opening(press,press+1200,press+1150,0,0,cooldown,flank));
    c.mode(&jin,scene,1,16,press+1175);
    assert(!c.opening(press,press+1200,press+1150,0,0,cooldown,flank));
    const Time next=press+1300;
    c.launch(&jin,scene,sidestepId,next,next+20);
    c.launch(&jin,scene,rollId,next,next+90);
    assert(c.press==next && c.start==next+20 && !c.exit && !c.recovered);
    c.mode(&jin,scene,16,1,next+20);
    assert(!c.recovered); // zero-duration exit
}

void clocks() {
    assert(!beganAt(0,100,200) && !beganAt(101,100,200));
    assert(!beganAt(1,101,100) && !beganAt(1,102,100));
    assert(beganAt(100,100,200)==200);
    // Quantize events to the first available frame at different alignments.
    // Separate tracker origins cover both signs of clock skew and 32-bit wrap.
    constexpr Time tickOrigin=(Time{1}<<32)-600;
    for(Time hz : {60,72,80,90,100,120,144,165,180,240}) {
        for(Time phase=0;phase<1000;phase+=25) {
            auto frame=[&](Time ms) {
                const Time n=(ms*hz+999-phase)/1000;
                return (n*1000+phase)/hz;
            };
            const Time press=tickOrigin+frame(0), exit=tickOrigin+frame(531);
            const Time begin=frame(913), touch=frame(969);
            Cycle c;
            c.launch(&jin,scene,sidestepId,press,tickOrigin+frame(47));
            c.mode(&jin,scene,16,1,exit);
            for(Time origin : {tickOrigin-4819,tickOrigin,tickOrigin+4819,Time{1}<<35}) {
                const Time began=beganAt(origin+begin,origin+touch,tickOrigin+touch);
                assert(began==tickOrigin+begin);
                assert(c.opening(press,tickOrigin+touch,began,0,0,cooldown,flank));
                const Time early=beganAt(origin+frame(500),origin+touch,tickOrigin+touch);
                assert(!c.opening(press,tickOrigin+touch,early,0,0,cooldown,flank));
            }
        }
    }
}
} // namespace

int main() {
    cleanDodge();
    interrupted(403798484,403798765,403798796,403799609);
    interrupted(403811703,403812015,403812046,403812406);
    ownershipAndRoll();
    clocks();
    std::puts("PASS dodge recovery, duel contacts 1/4/5, roll, owner and scene, health veto, clocks at 60-240 Hz");
}
