"""Compile the real INI, hold/release and Start paths without opening the game."""
import argparse
import subprocess
from pathlib import Path
from tempfile import TemporaryDirectory

root = Path(__file__).resolve().parents[1]
arg = argparse.ArgumentParser(description=__doc__)
arg.add_argument("--compiler", type=Path, required=True)
arg.add_argument("--output", type=Path, required=True)
a = arg.parse_args()
a.output.mkdir(parents=True, exist_ok=True)
source = (root/"mod/src/vrinput.h").read_text(encoding="utf-8")


def section(start, stop):
    at = source.index(start)
    return source[at:source.index(stop, at)]


cpp = r"""
#include <windows.h>
#include <xinput.h>
#include <initializer_list>
#include <atomic>
#include <cstring>
#include <cassert>
#include <cstdio>
#include "item_wheel_selection.h"
#include "manual_third_person.h"
#include "vive_wand_input.h"
using u32=unsigned;
using u64=unsigned long long;
static void logf(const char*,...){}
"""
cpp += section("// ---------- outputs ----------", "static const int NWHEEL") + "static const int NWHEEL=8;\n"
cpp += section("struct Cfg {", "static Cfg cfg;") + "static Cfg cfg;\n"
cpp += section("static void loadCfg(const wchar_t *ini) {", """    str("turn", "snap",""") + "}\n"
cpp += section("struct Wheel {", "// 0.18.28 a chord")
cpp += section("static void apply(u32 m, XINPUT_GAMEPAD &g, float analog);", "// 0.18.1 overlay")
cpp += section("static bool wheelPrevious", "static u64 actionStickUntil")
cpp += r"""
enum{GV_BTN_PRIMARY=1,GV_BTN_SECONDARY=2,GV_BTN_MENU=4,GV_BTN_STICK=8};
struct Hand {u32 buttons=0;float trigger=0,squeeze=0;};
static Wheel wheel;
static manual_third_person::CarriedHand carried[2];
static bool assnXHeld=false,promptXHeld=false,chainXHeld=false;
static bool blowOnCfg=false,blowgunOn=false;static std::atomic<u64> rangedChosenAt{0};
static std::atomic<bool> bowHeld{},ghostLock{},sheathTriggerReserved{};
static bool vive=false;
static std::atomic<int> thrHeld[2]{},gwTestKind{};
static u64 gwL2Until=0;
static bool aimedReleaseBusy(u64){return false;}
"""
cpp += section("static bool pouchOwnsSelection(", "// A quick release can arrive")
cpp += r"""
static int nWheelOpen=0,nWheelPick=0,nHaptic=0,nAnim=0;
static struct {bool on=false;void xPress(u64){assert(false);}}blowSel;
static void animHold(int type){++nAnim;}
static void recenterView(){assert(false);}
static void pulse(int,float,int){++nHaptic;}
static bool fistWait(int){return false;}
static XINPUT_GAMEPAD poll(u64 now,u32 left,float x=0,float y=0,bool ctxFlat=false,bool freshInput=true,u32 right=0){
    XINPUT_GAMEPAD g{}; Hand hd[2]={{left},{right}},physical[2]={hd[0],hd[1]};
    bool live=true,atHead[2]{},trigFist[2]{};float rs[2]={x,y};
"""
cpp += section("    for(unsigned h=0;h<2;++h){\n        if(live&&freshInput)carried", "    const bool padOnly=manualThird();")
cpp += r"""
    vive_wand::Click wandClick[2]{};
    if(vive && (hd[0].buttons&GV_BTN_STICK)){
        wandClick[0]=vive_wand::Click::centre;
        hd[0].buttons=(hd[0].buttons&~GV_BTN_STICK)|GV_BTN_PRIMARY;
    }
    auto btn=[&](int h,u32 bit){return (hd[h].buttons&bit)!=0;};
    if(ctxFlat) {
        wheel={};wheelPrevious=false;wheelNeedsRelease=true;
"""
cpp += section("        if (btn(0, GV_BTN_PRIMARY)) apply(cfg.menuLPrimary", "        return true;")
cpp += "        return g;\n    }\n"
cpp += section("    // ---- item wheel: the control", "    { const u64 sq = extReqSeq.load();")
cpp += r"""
    return g;
}
int wmain(int argc,wchar_t**argv){
    assert(argc==2);
    const auto load=[&](const char* text){
        FILE *f=_wfopen(argv[1],L"wb");assert(f);
        fprintf(f,"[controls]\r\n%s",text);fclose(f);loadCfg(argv[1]);
    };
    auto stock=[]{
        assert(cfg.nWheel==4 && cfg.wheel[2].m==XINPUT_GAMEPAD_START);
        assert(!strcmp(cfg.wheelName[2],"Game menu") && !strcmp(cfg.wheelName[3],"Play flute"));
        assert(cfg.wheel[0].m==XB_RIGHT && cfg.wheel[1].m==XB_LEFT);
        assert(cfg.wheel[3].m==(XB_RIGHT|OX_RSL|OX_ANIM));
    };
    load("");stock();
    load("wheel_count=5\r\nwheel_1=down\r\nwheel_5=recenter\r\n");stock();
    load("controls_wheel_v=1\r\nwheel_count=3\r\nwheel_1_name=Camera\r\n");
    assert(cfg.nWheel==3 && !strcmp(cfg.wheelName[0],"Camera"));
    load("controls_wheel_v=1\r\nwheel_count=3\r\nwheel_3=up\r\n");
    assert(cfg.nWheel==3 && cfg.wheel[2].m==XB_UP);
    load("controls_wheel_v=1\r\nwheel_count=4\r\nwheel_4=recenter\r\nwheel_4_name=Home\r\n");
    assert(cfg.nWheel==4 && cfg.wheel[3].m==OX_RECENTER && !strcmp(cfg.wheelName[3],"Home"));
    load("controls_wheel_v=1\r\nwheel_count=3\r\nwheel_3=dpad_right+rs_left+anim\r\n");stock();
    const auto X=GV_BTN_PRIMARY;
    for (const int rate : {60,72,80,90,120,144}) {
        const u64 t=100000*rate;
        int before=nWheelPick;
        for(int i=0;i<rate/2;i++){
            assert(!poll(t+1000*i/rate,X,0,-.96f).wButtons);
        }
        assert(wheel.open && wheel.sel==2);
        int pulses=nHaptic;
        assert(poll(t+500,X).wButtons==XB_START && nWheelPick==before+1);
        assert(!wheel.open && nHaptic==pulses+1 && !nAnim);
        assert(poll(t+500,X,0,0,false,false).wButtons==XB_START && nWheelPick==before+1);
        assert(!poll(t+501,X,0,0,true,false).wButtons);
        assert(!poll(t+510,X,0,0,true).wButtons);
        assert(!poll(t+1500,X,0,0,true).wButtons);
        assert(!poll(t+1510,0,0,0,true).wButtons);
        assert(poll(t+1520,X,0,0,true).wButtons==XB_X);
        poll(t+1550,0);
        assert(!poll(t+1600,X).wButtons && poll(t+1670,0).wButtons==XB_DOWN);
        poll(t+2000,X);poll(t+2400,X,0,-1);
        assert(wheel.open && !poll(t+2410,0).wButtons && !wheel.open);
        assert(nWheelPick==before+1);
    }
    u64 t=16000000;
    for(int i:{0,1,3}) {
        poll(t,X);poll(t+400,X,i==1?1.f:i==3?-1.f:0.f,i==0?1.f:0.f);
        assert(wheel.open && wheel.sel==i);
        assert(poll(t+415,X).wButtons==(i==1?XB_LEFT:XB_RIGHT));
        if(i==3)assert(poll(t+550,X).sThumbRX==-32767 && nAnim==1);
        poll(t+1000,0);t+=2000;
    }
    vive=true;poll(t,GV_BTN_STICK);poll(t+310,GV_BTN_STICK,0,-1);
    assert(poll(t+320,GV_BTN_STICK).wButtons==XB_START);
    assert(!poll(t+340,GV_BTN_STICK,0,0,true).wButtons);
    poll(t+350,0,0,0,true);assert(poll(t+380,GV_BTN_STICK,0,0,true).wButtons==XB_X);
    vive=false;poll(t+400,0);t+=1000;
    assnXHeld=true;poll(t,X);poll(t+500,X,0,-1);assert(!wheel.open && !poll(t+520,X).wButtons);
    assnXHeld=false;poll(t+540,0);
    t+=600;chainXHeld=true;poll(t,X);poll(t+500,X,0,-1);assert(!wheel.open && !poll(t+520,X).wButtons);
    chainXHeld=false;poll(t+540,0);
    t+=1000;bowHeld=true;blowOnCfg=true;thrHeld[1]=1;
    poll(t,X);assert(!poll(t+65,0).wButtons && !wheel.tapMask && !blowgunOn);
    bowHeld=false;blowOnCfg=false;thrHeld[1]=0;
    load("controls_wheel_v=1\r\nleft_primary=none\r\nright_primary=wheel\r\n");stock();
    poll(t+600,0,0,0,false,true,X);poll(t+940,0,0,-1,false,true,X);
    assert(poll(t+950,0,0,0,false,true,X).wButtons==XB_START);
    assert(carried[1].buttons==X && !carried[0].buttons);
    assert(poll(t+951,X,0,0,true,false,X).wButtons==XB_X);
    puts("PASS four game actions, default/legacy/custom profiles, Start carry across menu, heal, cancel, contextual X, remap and 60-144 Hz");
}
"""
test = a.output/"item-wheel.cpp"
exe = a.output/"item-wheel.exe"
test.write_text(cpp, encoding="utf-8")
subprocess.run([str(a.compiler/"clang++.exe"), "-std=c++17", "-O2", "-static", "-municode", "-I", str(root/"mod/src"),
                str(test), "-o", str(exe)], check=True)
with TemporaryDirectory(dir=a.output) as tmp:
    subprocess.run([str(exe), str((Path(tmp)/"wheel.ini").resolve())], check=True)
