"""Drive the real assassination offer reader and the game's X/Y pad output at the recorded times."""
import argparse
import subprocess
from pathlib import Path

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--compiler", type=Path, required=True)
parser.add_argument("--output", type=Path, required=True)
args = parser.parse_args()
args.output.mkdir(parents=True, exist_ok=True)
header = (root / "mod/src/vrinput.h").read_text()


def section(start, stop):
    first = header.index(start)
    return header[first:header.index(stop, first)]


cpp = r'''
#include <windows.h>
#include <atomic>
#include "chain_prompt.h"
static std::atomic<uint64_t> c_present{12};
static std::atomic<int> g_jinMode{16};
#include <cassert>
#include <cstdio>
#include <initializer_list>
using u64=unsigned long long;using u32=unsigned;
static u64 clockNow=1;
#define GetTickCount64() clockNow
static void logf(const char*,...){}
static bool inThird=false;
static bool manualThird(){return inThird;}
static std::atomic<int> bowHeld{};
static std::atomic<u64> animUntil{},raisedUntil{},travUntil{};
static int animations=0;static void animHold(int){++animations;animUntil=clockNow+2500;}
'''
cpp += section("static std::atomic<u64> forceFrom", "// 0.18.63 (review)")
cpp += section("static std::atomic<u64> lSecAt", "// 0.22.120 an input")
impl=(root/"mod/src/gotvr.cpp").read_text(encoding="utf-8")
pose=impl.index("static bool animationOwnsPose(u64 now) {")
cpp+="\nnamespace vrin { using ::chainOwnsPose; }\n"+impl[pose:impl.index("\n}",pose)+2]+"\n"
cpp += r'''
enum {GV_BTN_PRIMARY=1,GV_BTN_SECONDARY=2,XB_X=0x4000,XB_Y=0x8000,C_LPRIMARY=0,C_LSECONDARY=1,
      OX_WHEEL=1,OX_HUD=2,OX_RECENTER=4,OX_ANIM=8,OX_ANIMS=16};
struct Pad{unsigned wButtons=0;};struct Map{unsigned m;};
static struct{Map out[2]{{0},{XB_X}},menuLSecondary{XB_Y};}cfg;
static void apply(unsigned mask,Pad&g){g.wButtons|=mask;}
static bool stanceY(){return false;} static bool stSwHeld=false,promptXHeld=false,promptYHeld=false,mode7=false;
static std::atomic<u64> nPromptXY{},nYQuiet{};
static unsigned buttons=0;static bool btn(int,unsigned bit){return (buttons&bit)!=0;}
static bool useAnimNow(bool flat){return mode7 && !flat;}
static unsigned build(bool ctxFlat=false,bool quietLeftSecondary=true) {
    bool lsecAssn=false,consumedAssnY=false,selectionY=false;Pad g;
    {
'''
cpp += section("        const bool xNow = btn(0, GV_BTN_PRIMARY); static bool xW",
               " if (btn(0, GV_BTN_MENU)) apply(cfg.out[C_LMENU].m, g);")
cpp += r'''
    return g.wButtons;
}
struct Character{uint16_t code,index;};
static bool draw(const char16_t *s){
    Character chars[128]{};int n=0;
    for(;*s;++s){assert(n<128);chars[n++]={uint16_t(*s),uint16_t(*s>=0xf000 ? 0x8001 : 1)};}
    if(!chain_prompt::displayed(chars,n))return false;
    observeChainPrompt(clockNow,c_present,g_jinMode);
    return true;
}
int main(){
    constexpr u64 victim=0x1000,second=0x2000,third=0x3000;
    clockNow=80962812;
    assert(armGuardButton(clockNow,clockNow+60));
    publishAssnOffers(victim,0,0,clockNow+300,0);
    assert(guardCancelled(clockNow+60) && !guardButtonUntil.load());
    assert(!armGuardButton(clockNow,clockNow+61) && !guardButtonUntil.load());
    assert(!guardInputReserved(clockNow+300));
    // Explicit X must still reach the game even when a helper was cancelled.
    buttons=GV_BTN_PRIMARY;assert(build()==XB_X && assnPressTarget==victim && animations==0);
    assassinationLaunch(kAssassinationAction,clockNow);
    assert(animations==1);
    buttons=0;++clockNow;assert(build()==0);
    clockNow=80963578;chainUntil=chainAfterKill(clockNow,lSecAt,3500);assert(chainUntil>clockNow);
    clockNow=80966343;publishAssnOffers(0,0,0,0,0);buttons=GV_BTN_SECONDARY;
    assert(build(false,false)==0 && animations==1 && !assnChainPressAt.load());
    clockNow+=1500;assert(build(false,false)==0 && animations==1); // cannot leak a held Y after the timer expires
    buttons=0;build();
    clockNow+=5000;buttons=GV_BTN_SECONDARY;mode7=true;assert(build()==XB_Y);
    mode7=false;assert(build(false,false)==0); // Y cannot carry out of the interaction
    buttons=0;build();buttons=GV_BTN_SECONDARY;assert(build(true)==XB_Y);buttons=0;build();
    clockNow+=20;beginAssn(victim,clockNow,false);const u64 first=clockNow;
    ++clockNow;publishAssnOffers(victim,victim,first,clockNow+500,clockNow+500);
    buttons=GV_BTN_SECONDARY;assert(build(false,false)==0);buttons=0;build();
    publishAssnOffers(second,second,first-1,clockNow+500,clockNow+500);
    buttons=GV_BTN_SECONDARY;assert(build()==0);buttons=0;build();
    ++clockNow;publishAssnOffers(second,second,first,clockNow+500,clockNow+500);
    assert(!draw(u"\uf239")&&!draw(u"\uf30b Heavy Attack")&&!draw(u"Assassinate")&&!draw(u"Kunai Assassinate"));
    assert(!draw(u"Unlock Chain Assassinate now"));
    buttons=GV_BTN_SECONDARY;assert(build(false,false)==0);buttons=0;build();
    assert(draw(u"\uf30b CHAIN ASSASSINATE"));
    buttons=GV_BTN_SECONDARY;assert(build()==XB_Y && assnChosenTarget==second && animations==1);
    assassinationLaunch(0x9d4803325e4956beULL,clockNow);
    assert(animations==1 && chainOwnsPose(clockNow));
    ++clockNow;assert(build()==XB_Y);publishAssnOffers(0,0,0,0,0);assert(build(false,false)==0);
    buttons=0;build();++clockNow;buttons=GV_BTN_SECONDARY;assert(build()==0);
    buttons=0;build();publishAssnOffers(third,third,assnPressAt,clockNow,clockNow);
    buttons=GV_BTN_SECONDARY;assert(build()==0);buttons=0;build();
    publishAssnOffers(third,third,assnPressAt,clockNow+500,clockNow+500);
    ++clockNow;assert(draw(u"Assassinate \uf271 Chain Assassinate"));
    buttons=GV_BTN_SECONDARY;assert(build()==XB_Y && assnChosenTarget==third);
    buttons=0;build();
    // Alternate binding: hold Square only while that target is still visible. A double tap may wait for a real second target.
    assnX=0;clockNow+=6000;publishAssnOffers(victim,0,0,clockNow+300,0);
    buttons=GV_BTN_SECONDARY;assert(build()==XB_X);++clockNow;assert(build()==XB_X);
    buttons=0;build();clockNow+=130;publishAssnOffers(0,0,0,0,0);
    buttons=GV_BTN_SECONDARY;assert(build(false,false)==0);
    buttons=0;++clockNow;assert(build()==0);
    clockNow+=60;publishAssnOffers(second,second,assnPressAt,clockNow+300,clockNow+300);
    assert(draw(u"Chain Assassinate"));
    assert(build()==XB_Y && assnChosenTarget==second);++clockNow;assert(build()==XB_Y);
    publishAssnOffers(0,0,0,0,0);++clockNow;assert(build()==0);
    // The game temporarily owns the arms/camera. The ordinary quick-attack
    // mask can be false, but the configured chain-only button remains quiet.
    assnX=1;beginAssn(0,0,false);clearChainPrompt();buttons=0;build();
    buttons=GV_BTN_SECONDARY;assert(build(false,false)==0);
    buttons=0;build();chainOnlyY=false;buttons=GV_BTN_SECONDARY;assert(build(false,false)==XB_X);
    buttons=0;build();chainOnlyY=true;
    // Dec 13. X on a marked hostile, confirmed kill, then one close plain
    // marker after the kill. Even a current poll of that marker is not Y.
    assnX=1;clearChainPrompt();buttons=0;build();
    clockNow=195537859;beginAssn(0,0,false);
    publishAssnOffers(victim,0,0,clockNow+300,0);
    buttons=GV_BTN_PRIMARY;assert(build()==XB_X);buttons=0;build();
    const auto before=nChainY.load(),press=assnPressAt.load(),face=assnChainPressAt.load();
    const int arms=animations;
    clockNow=195538546;chainUntil=chainAfterKill(clockNow,press,3500);
    clockNow=195539578;publishAssnOffers(second,second,press,clockNow+300,clockNow+300);
    assert(!readAssnOffers(clockNow).chain);
    clockNow=195539703;g_jinMode=1;
    clockNow=195540125;publishAssnOffers(second,second,press,clockNow+300,clockNow+300);
    assert(!draw(u"\uf30a Assassinate"));buttons=GV_BTN_SECONDARY;
    assert(build(false,false)==0 && assnPressAt==press && nChainY==before && assnChainPressAt==face && animations==arms);
    // No late activation while Y is held through a new genuine offer.
    ++clockNow;assert(draw(u"Chain Assassinate"));assert(build(false,false)==0);
    buttons=0;build();++clockNow;g_jinMode=16;assert(!readAssnOffers(clockNow).chain);
    assert(draw(u"\uf082 Chain Assassinate"));c_present+=3;assert(!readAssnOffers(clockNow).chain);
    assert(draw(u"Chain Assassinate"));clockNow+=100;assert(!readAssnOffers(clockNow).chain);
    assert(draw(u"Chain Assassinate"));clearChainPrompt();assert(!readAssnOffers(clockNow).chain);
    // Direct chain opener on a fresh target. A plain marker cannot sustain a
    // held Triangle once the specific cue goes away, or restart the press.
    clockNow+=6000;publishAssnOffers(victim,0,0,clockNow+300,0);g_jinMode=1;
    assert(draw(u"\uf271 Chain Assassinate"));buttons=GV_BTN_SECONDARY;assert(build()==XB_Y);
    ++clockNow;assert(build()==XB_Y);
    c_present+=3;assert(build(false,false)==0);
    ++clockNow;assert(draw(u"Chain Assassinate"));assert(build(false,false)==0);
    buttons=0;build();buttons=GV_BTN_SECONDARY;assert(build(false,false)==0);
    // Real Dec 13 chain. First native Y opened a different animation, then
    // the game removed the text and used clock 22 during target selection.
    // Reproduce ALL 13 attempts, the intervening X and the late Y. Some
    // frames don't have a target marker. No invented turn or timeout.
    buttons=0;build();beginAssn(0,0,false);clearChainPrompt();
    constexpr u64 start=197617578,dead=197619093,action=0x9d4803325e4956beULL;
    g_jinMode=4;clockNow=start;chainUntil=0;
    publishAssnOffers(victim,0,0,clockNow+300,0);
    assert(draw(u"Chain Assassinate"));
    buttons=GV_BTN_SECONDARY;assert(build()==XB_Y);
    g_jinMode=16;
    auto tick=[&](u64 t,float scale,bool hidden=false,bool reset=false) {
        clockNow=t;++c_present;tickChainSelection(t,start,scale,hidden,reset);
    };
    tick(start,1.f);buttons=0;build();publishAssnOffers(0,0,0,0,0);clearChainPrompt();
    tick(start+60,.1f);assert(!readAssnOffers(clockNow).selecting); // kill required
    tick(dead,1.f);chainKilled(victim,clockNow,action,start);
    chainUntil=chainAfterKill(clockNow,start,3500);
    assert(!readAssnOffers(clockNow).selecting);
    tick(197619750,.883333f);tick(197619890,.1f);
    const u64 sent=nChainY.load();
    const u64 presses[]={197621140,197622484,197622906,197623140,197623328,197623593,197623796,
                         197624468,197624671,197624843,197625734,197626109,197626359};
    for(int i=0;i<13;i++) {
        if(i==7) {
            tick(197624140,.1f);
            publishAssnOffers(third,0,start,clockNow+300,0);
            buttons=GV_BTN_PRIMARY;assert(build()==0 && chainXHeld && assnPressAt==start);
            buttons=0;build();assert(!chainXHeld);
        }
        tick(presses[i],.1f);
        const u64 m=i==0 ? second : i<3 ? 0 : third;
        publishAssnOffers(m,i==0?m:0,start,m?clockNow+300:0,i==0?clockNow+300:0);
        assert(readAssnOffers(clockNow).selecting);
        buttons=GV_BTN_SECONDARY;assert(build(false,false)==XB_Y);
        assert(assnChosenTarget==victim && assnChainPressAt==start);
        ++clockNow;assert(build()==XB_Y);
        buttons=0;assert(build()==0);
    }
    assert(nChainY==sent+13);
    tick(197626406,.25625f);buttons=GV_BTN_SECONDARY;assert(build(false,false)==0);
    buttons=0;build();tick(197626500,1.f);tick(197626609,1.f);
    buttons=GV_BTN_SECONDARY;assert(build(false,false)==0 && nChainY==sent+13);
    buttons=0;build();tick(197626650,.1f);assert(!readAssnOffers(clockNow).selecting);
    puts("PASS native Dec 13 opener, all 13 follow-up presses including marker gaps and X, rejected after selector closed");
    // A second accepted kill can open the final choice in the same mode.
    // Check independent attempts at low frame rates and all headset speeds.
    const int rates[]={20,30,45,60,72,80,90,120,144};
    for(int hz:rates){
        clockNow+=10000;const u64 t=clockNow,dt=(1000+hz-1)/hz;
        auto frame=[&](float scale=0.1f,bool hide=false,bool reset=false) {
            clockNow+=dt;++c_present;tickChainSelection(clockNow,t,scale,hide,reset);
        };
        buttons=0;build();clearChainPrompt();chainUntil=0;
        beginAssn(victim,t,false);chainKilled(victim,t+1,action,t);frame();assert(!readAssnOffers(clockNow).selecting);
        beginAssn(victim,t,true);
        chainKilled(third,t+2,action,t-1);frame();assert(!readAssnOffers(clockNow).selecting);
        frame(1.f);chainKilled(victim,clockNow,action,t);
        buttons=GV_BTN_SECONDARY;assert(build()==0);
        frame();assert(build()==0); // held before the offer, no spontaneous strike
        buttons=0;build();frame();buttons=GV_BTN_SECONDARY;assert(build()==XB_Y);
        frame(.42f);assert(build(false,false)==0); // release on the rising edge
        frame(1.f);chainKilled(second,clockNow,0,t);
        frame(1.f);frame();assert(readAssnOffers(clockNow).selecting && build(false,false)==0);
        buttons=0;build();frame();buttons=GV_BTN_SECONDARY;assert(build(false,false)==XB_Y);
        frame(.1f,true);assert(build(false,false)==0);
        frame();assert(build(false,false)==0);
        buttons=0;build();frame();
        assert(!readAssnOffers(clockNow+151).selecting);
        frame();g_jinMode=1;buttons=GV_BTN_SECONDARY;assert(build(false,false)==0);
        buttons=0;build();frame();g_jinMode=16;frame();assert(!readAssnOffers(clockNow).selecting);
        beginAssn(victim,clockNow,true);chainKilled(victim,clockNow,action,clockNow);frame();
        assert(readAssnOffers(clockNow).selecting);frame(.1f,false,true);
        frame();assert(!readAssnOffers(clockNow).selecting);
        beginAssn(victim,clockNow,true);chainKilled(victim,clockNow,action,clockNow);frame();
        tickChainSelection(clockNow,t+1,.1f,false,false);
        assert(!readAssnOffers(clockNow).selecting); // re-entry into the same numbered mode
    }
    // Dec 15. A real hostile marker, 11.3 m away and 6 m below,
    // may provide an owner even while the ordinary two-marker scan is empty.
    assert(chain_prompt::belowPlayer(-600,1130,2));
    assert(!chain_prompt::belowPlayer(-600,1130,1));
    assert(!chain_prompt::belowPlayer(-600,1130,-1));
    assert(!chain_prompt::belowPlayer(-3,1130,2));
    assert(!chain_prompt::belowPlayer(300,1130,2));
    assert(!chain_prompt::belowPlayer(-600,2501,2));
    for(int hz:rates){
        const u64 dt=(1000+hz/2)/hz;
        clockNow+=6000;buttons=0;build();g_jinMode=1;
        clearChainPrompt();beginAssn(0,0,false);chainUntil=0;
        publishAssnOffers(0,0,0,0,0,victim,clockNow+300);
        assert(!readAssnOffers(clockNow).first);
        assert(armGuardButton(clockNow,clockNow+60));
        observeActions(clockNow,c_present,g_jinMode,true,false);
        assert(!guardButtonUntil.load() && guardInputReserved(clockNow));
        ++c_present;clockNow+=dt;
        assert(readAssnOffers(clockNow).first==victim && !readAssnOffers(clockNow).chain);
        buttons=GV_BTN_SECONDARY;assert(build(false,false)==0);
        buttons=0;build();
        buttons=GV_BTN_PRIMARY;assert(build()==XB_X);
        buttons=0;build();
        clockNow+=6000;clearChainPrompt();beginAssn(0,0,false);
        assert(draw(u"\uf30b CHAIN ASSASSINATE"));
        assert(!readAssnOffers(clockNow).first && !readAssnOffers(clockNow).chain);
        publishAssnOffers(0,0,0,0,0,second,clockNow+300);
        ++c_present;clockNow+=dt;
        assert(readAssnOffers(clockNow).chain==second);
        buttons=GV_BTN_SECONDARY;assert(build()==XB_Y);
        ++c_present;clockNow+=dt;
        assert(build()==(dt>=50?0:XB_Y));
        c_present+=3;assert(build(false,false)==0);
        buttons=0;build();
        beginAssn(0,0,false);assert(draw(u"Chain Assassinate"));
        g_jinMode=7;assert(!readAssnOffers(clockNow).first);
        clearChainPrompt();g_jinMode=1;assert(!readAssnOffers(clockNow).first);
        publishAssnOffers(0,0,0,0,0,second,clockNow);
        observeActions(clockNow,c_present,1,true,true);
        assert(!readAssnOffers(clockNow).first && !readAssnOffers(clockNow).chain);
        clearChainPrompt();
    }
    // Dec 15. During a combat dodge an interaction anchor happened to be
    // nearest a hostile. An unlabelled guess must not own the X or the arms.
    clockNow=371482437;g_jinMode=16;buttons=0;build();beginAssn(0,0,false);clearChainPrompt();
    const int holds=animations;
    publishAssnOffers(victim,0,0,clockNow+300,0,0,0,true);
    assert(!readAssnOffers(clockNow).first && guardInputReserved(clockNow));
    buttons=GV_BTN_PRIMARY;assert(build()==0 && !assnXHeld && !assnPressAt.load());
    buttons=0;build();observeActions(clockNow,c_present,16,true,false);
    buttons=GV_BTN_PRIMARY;assert(build()==XB_X && assnXHeld && animations==holds);
    buttons=0;build();
    assassinationLaunch(0xa1d1449af2a95cf1ULL,clockNow);
    assassinationLaunch(0x82c9ecb17be316f9ULL,clockNow+94);
    assassinationLaunch(0x096c2dfb4a13f724ULL,clockNow+200);
    assassinationLaunch(kAssassinationAction,clockNow+501);
    assert(animations==holds && !assnArmsRequested.load());
    // Prompt loss at the next tick does not invalidate an accepted button.
    for(int delta:{0,16,109}) {
        clockNow+=1000;g_jinMode=1;clearChainPrompt();beginAssn(0,0,false);
        publishAssnOffers(victim,0,0,clockNow+300,0);
        buttons=GV_BTN_PRIMARY;assert(build()==XB_X);
        buttons=0;build();publishAssnOffers(0,0,0,0,0);
        const int beforeLaunch=animations;
        assassinationLaunch(kAssassinationAction,clockNow-1);
        assert(animations==beforeLaunch);
        assassinationLaunch(delta==109?0x08d8c77cee5bda6fULL:kAssassinationAction,clockNow+delta);
        assassinationLaunch(kAssassinationAction,clockNow+delta);
        assert(animations==beforeLaunch+1);
    }
    const int confirmed=animations;
    beginAssn(victim,clockNow,false,true);beginAssn(0,0,false);
    assassinationLaunch(kAssassinationAction,clockNow);
    beginAssn(victim,clockNow,false,true);build(true);assassinationLaunch(kAssassinationAction,clockNow);
    beginAssn(victim,clockNow,false,true);bowHeld=1;assassinationLaunch(kAssassinationAction,clockNow);
    bowHeld=0;inThird=true;beginAssn(victim,clockNow,false,true);assassinationLaunch(kAssassinationAction,clockNow);
    inThird=false;assert(animations==confirmed && !assnArmsRequested.load());
    puts("PASS inferred prompt, rejected X, native launches, stale presses and ownership resets");

    // Dec 15. A different opener landed a native kill 1453 ms after Y,
    // yet the arms stayed in VR. Two full sequences, no generic mode-16
    // fallback and no fresh short hold for every tick in the selector.
    for(u64 opener:{0xe13223d55f00779aULL,0x9d4803325e4956beULL}) for(int hz:rates){
        const int base=animations;
        clockNow=373613718;g_jinMode=1;buttons=0;build();
        clearChainPrompt();beginAssn(0,0,false);chainUntil=0;
        const u64 pressed=clockNow,dt=(1000+hz-1)/hz;
        publishAssnOffers(victim,0,0,clockNow+300,0);
        assert(draw(u"Chain Assassinate"));
        buttons=GV_BTN_SECONDARY;assert(build()==XB_Y && assnPressTarget==victim);
        g_jinMode=16;
        assassinationLaunch(0xa1d13458236f7621ULL,pressed);
        assassinationLaunch(opener,pressed-1);
        assert(animations==base && !chainOwnsPose(pressed));
        assassinationLaunch(opener,pressed);
        assassinationLaunch(opener,pressed+1);
        assert(animations==base && !assnArmsRequested.load() && animationOwnsPose(pressed));
        buttons=0;build();publishAssnOffers(0,0,0,0,0);clearChainPrompt();
        auto sample=[&](u64 offset,float scale,bool hidden=false) {
            clockNow=pressed+offset;
            ++c_present;tickChainSelection(clockNow,pressed,scale,hidden,false);
        };
        sample(100,1.f);
        chainKilled(second,pressed+120,opener,pressed-1);
        sample(150,.1f);assert(animationOwnsPose(clockNow) && !readAssnOffers(clockNow).selecting);
        sample(1453,1.f);chainKilled(opener==0xe13223d55f00779aULL?victim:second,clockNow,opener,pressed);
        sample(2110,.892f);assert(chainOwnsPose(clockNow));
        for(u64 i=2110+dt;i<3672;i+=dt){
            sample(i,.1f);assert(chainOwnsPose(clockNow));
        }
        assert(!chainOwnsPose(clockNow+151));
        sample(3672,.1f);buttons=GV_BTN_SECONDARY;assert(build()==XB_Y && animations==base && animationOwnsPose(clockNow));
        sample(3703,.275f);buttons=0;build();assert(!readAssnOffers(clockNow).selecting && chainOwnsPose(clockNow));
        sample(4344,1.f);chainKilled(third,clockNow,0x1801e8b0af73727cULL,pressed+3688);
        sample(5094,.892f);sample(6266,.1f);
        buttons=GV_BTN_SECONDARY;assert(build()==XB_Y && animations==base && animationOwnsPose(clockNow));
        sample(6485,.269f);buttons=0;build();
        sample(6985,1.f);chainKilled(0x4455,clockNow,0xa1d13458236f7621ULL,pressed+6453);
        sample(9000,1.f,true);assert(!chainOwnsPose(clockNow));
        sample(9100,1.f);assert(chainOwnsPose(clockNow));
        bowHeld=1;assert(!chainOwnsPose(clockNow));bowHeld=0;
        inThird=true;assert(!chainOwnsPose(clockNow));inThird=false;
        g_jinMode=1;assert(!chainOwnsPose(clockNow));
        sample(9235,1.f);g_jinMode=16;assert(!chainOwnsPose(clockNow));
        assert(animations==base && !animationOwnsPose(clockNow));
        // A cancelled chain cannot leave a generic 2.5 s hold. Other owners
        // of the body (traversal, flute, stance) must still get their turns.
        clockNow+=500;
        beginAssn(victim,clockNow,true,true);
        assassinationLaunch(opener,clockNow);
        tickChainSelection(clockNow,clockNow,1.f,false,false);
        assert(animationOwnsPose(clockNow));
        g_jinMode=1; clockNow+=50;
        tickChainSelection(clockNow,clockNow,1.f,false,false);
        assert(!animationOwnsPose(clockNow));
        g_jinMode=16;assert(!animationOwnsPose(clockNow));
        beginAssn(victim,clockNow,true,true);
        assassinationLaunch(opener,clockNow);
        animUntil=clockNow+300;
        tickChainSelection(clockNow,clockNow,1.f,false,true);
        assert(!chainOwnsPose(clockNow) && animationOwnsPose(clockNow));
        assert(!animationOwnsPose(clockNow+300) && animations==base);
        animUntil=0;
    }
    // The chain-only variant must not take VR ownership on plain X,
    // on an expired press or after flat/menu takeover.
    const int beforeChainReject=animations;
    beginAssn(victim,clockNow+10,false,true);
    assassinationLaunch(0xe13223d55f00779aULL,clockNow+10);
    beginAssn(victim,clockNow+20,true,true);
    assassinationLaunch(0xe13223d55f00779aULL,clockNow+521);
    beginAssn(victim,clockNow+600,true,true);build(true);
    assassinationLaunch(0xe13223d55f00779aULL,clockNow+600);
    assert(animations==beforeChainReject && !assnArmsRequested.load());
    puts("PASS both chain openers, selector gaps, final recovery and VR ownership resets at 20-144 Hz");
    puts("PASS prompted air X/Y, lower enemy, false offers, expiry, mode and guard cancellation");
    puts("PASS 20-144 Hz selection, third target, no repeats on hold, pause, stale/changed action, unrelated slow motion, scene reset");
    puts("PASS actual X/Y output incl. Dec 13 marker-only replay, explicit chain, menu, world use, mode, scene, time, frame and held-release checks");
}
'''
test = args.output / "assassination-offer.cpp"
exe = args.output / "assassination-offer.exe"
test.write_text(cpp)
subprocess.run([str(args.compiler / "clang++.exe"), "-std=c++17", "-O2", "-static","-I",str(root/"mod/src"), str(test), "-o", str(exe)], check=True)
subprocess.run([str(exe)], check=True)
