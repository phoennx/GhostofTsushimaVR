"""Compile the live HUD-cache and quad-only OFXR eligibility checks."""
from pathlib import Path
import argparse,subprocess
ap=argparse.ArgumentParser()
ap.add_argument('--compiler',type=Path,required=True)
ap.add_argument('--out',type=Path,required=True)
a=ap.parse_args()
a.out.mkdir(parents=True,exist_ok=True)
root=Path(__file__).resolve().parents[1]
src=(root/'mod/src/host.cpp').read_text(encoding='utf8')
block=src[src.index('    bool emptyAtlas=false;'):src.index('    // The runtime keeps the last released swapchain')]
warm=src[src.index('    const bool warmTheatre ='):src.index('    render_bridge::control(fgNative,')]
code=r'''
#include <cassert>
#include <cstdio>
#include <cstdint>
using u32=uint32_t;using u64=uint64_t;
enum { GV_UI_HEAD=1, GV_UI_WORLD=2, GV_UI_FULL=4, GV_UI_NOPANEL=8, GV_UI_SUBS=16, GV_UI_INTACT=32, GV_SLOT_THEATER=1, GV_SLOT_FLAT=2 };
namespace wrist {bool shownNow;}
struct State {int wuiOn,mode; struct {int seq;unsigned frame,n;}wui[1];} state,*S=&state;
template<class F> bool gvRead(int* seq,F f){f();return !*seq;}
u64 GetTickCount64(){return 1;}
bool XR_SUCCEEDED(int result){return result>=0;}
int main(){
 unsigned skipped=0;
 for(unsigned i=0;i<1048576;i++){
 bool nativeRoom=false;
 bool fgContext=i&1,uiFresh=i&2,skipTheatreHud=i&4,presentationHold=i&8,fgFlat=i&16;
 unsigned uiFlags=(i>>5)&63;
 wrist::shownNow=i&2048;
 bool hideRoomPanel=i&4096;
 struct Eye{bool valid;u32 flags;}shown[2]={{!(i&8192),(i>>14)&1},{!(i&16384),(i>>14)&2}};
 struct{unsigned tex,frame;}uiPick={0,91};
 S->wuiOn=i&65536;S->wui[0]={int(i&131072),i&262144?92u:91u,i&524288};
''' +block+ r'''
 bool empty=(i&31)==3 && (uiFlags&55)==2 && !(i&(2048|8192|16384|32768)) && (!S->wuiOn || !(i&(131072|262144|524288)));
 assert(empty==emptyAtlas);
 assert((empty && (hideRoomPanel || uiFlags==10))==hiddenAtlas);skipped+=hiddenAtlas;
 }
 for(unsigned i=0;i<128;i++){
 bool theatre=i&1,fgProjection=i&2,presentationHold=i&4;S->mode=(i&8)?4:3;
 struct{u32 flags;}shown[1]={{i&16?2u:0u}};
 int endResult=i&32?-1:0;struct{bool shouldRender;}fs={bool(i&64)};
''' +warm+ r'''
 assert(warmTheatre==(i==89));
 }
 printf("PASS 1048576 HUD combinations (%u skips), 128 theatre/OFXR combinations\n",skipped);
}
'''
cpp=a.out/'intro.cpp'
exe=a.out/'intro.exe'
cpp.write_text(code)
subprocess.run([a.compiler/'clang++.exe','-O2','-std=c++17','-static',cpp,'-o',exe],check=True)
subprocess.run([exe],check=True)
