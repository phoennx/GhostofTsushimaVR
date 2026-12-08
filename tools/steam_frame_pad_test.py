"""Exercise the actual manual third-person gamepad loop with independent OpenXR profile discovery."""
from pathlib import Path
import argparse, subprocess, tempfile

root=Path(__file__).resolve().parents[1]
ap=argparse.ArgumentParser(description=__doc__)
ap.add_argument('--compiler',required=True,type=Path)
ap.add_argument('--input-source',type=Path,default=root/'mod/src/vrinput.h')
args=ap.parse_args()
v=args.input_source.read_text()
constants=v[v.index('enum : u32 {'):v.index('struct Out {')]
i=v.index('    if(padOnly){',v.index('    everActive = true; nActive++;'))
loop=v[v.index('        // Use the unmodified controller samples.',i):v.index('        g.bLeftTrigger=camera.consume?',i)]
cpp=r"""
#include <windows.h>
#include <xinput.h>
#include <cstdio>
#include <initializer_list>
#include <cstring>
#include "gotvr_shared.h"
#include "manual_third_person.h"
#include "vive_wand_input.h"
using u32=uint32_t;
@CONSTANTS@
static GvShared shared{},*S=&shared;
static manual_third_person::MenuChord padMenu;
static WORD buttons(u32 l,u32 r){
    GvHand physical[2]{};physical[0].buttons=l;physical[1].buttons=r;
    vive_wand::Click wandClick[2]{};
    XINPUT_GAMEPAD g{};uint64_t now=100;
    @LOOP@
    return g.wButtons;
}
int main(){
    int failures=0,n=0;
    auto expect=[&](WORD actual,WORD wanted){++n;if(actual!=wanted){
        ++failures;std::printf("%d: got %x, expected %x\n",n,actual,wanted);
    }};
    auto native=[](u32 raw,u32 alias){return GV_BTN_FRAME_PAD|(raw<<16)|alias;};
    for(u32 other:{0u,(u32)GV_BTN_FRAME_PAD}){
        expect(buttons(native(XB_UP,GV_BTN_SECONDARY),other),XB_UP);
        expect(buttons(native(XB_DOWN,GV_BTN_PRIMARY),other),XB_DOWN);
        expect(buttons(native(XB_LEFT,GV_BTN_SECONDARY),other),XB_LEFT);
        expect(buttons(native(XB_RIGHT,GV_BTN_SECONDARY),other),XB_RIGHT);
        expect(buttons(native(XB_BACK,GV_BTN_MENU),other),XB_BACK);
        expect(buttons(native(XB_LB,0),other),XB_LB);
        expect(buttons(other,native(XB_RB,0)),XB_RB);
        expect(buttons(other,native(XB_X,GV_BTN_SECONDARY)),XB_X);
        expect(buttons(other,native(XB_Y,GV_BTN_SECONDARY)),XB_Y);
        expect(buttons(other,native(XB_START,0)),XB_START);
    }
    expect(buttons(GV_BTN_PRIMARY,native(XB_Y,GV_BTN_SECONDARY)),XB_X|XB_Y);
    expect(buttons(native(XB_LEFT,GV_BTN_SECONDARY),GV_BTN_PRIMARY),XB_LEFT|XB_A);
    expect(buttons(GV_BTN_SECONDARY,GV_BTN_SECONDARY),XB_Y|XB_B);
    expect(buttons(GV_BTN_MENU,0),0);
    expect(buttons(native(XB_UP,GV_BTN_SECONDARY),0),XB_UP);
    expect(buttons(0,0),0);
    expect(buttons(GV_BTN_MENU,0),0);
    expect(buttons(0,0),XB_START);
    std::printf("Steam Frame manual pad: %d of %d checks passed\n",n-failures,n);
    return failures!=0;
}
"""
compiler=args.compiler/'clang++.exe' if args.compiler.is_dir() else args.compiler
with tempfile.TemporaryDirectory() as tmp:
    src=Path(tmp)/'test.cpp';exe=src.with_suffix('.exe')
    src.write_text(cpp.replace('@CONSTANTS@',constants).replace('@LOOP@',loop))
    subprocess.run([str(compiler),'-std=c++17','-O2','-static','-I',str(root/'mod/src'),str(src),'-o',str(exe)],check=True)
    raise SystemExit(subprocess.run([str(exe)]).returncode)
