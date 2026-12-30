"""Compile native repeat logic and verify HUD and spectator invalidations."""
from pathlib import Path
import argparse,subprocess
root=Path(__file__).resolve().parents[1]
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--compiler',type=Path,required=True)
parser.add_argument('--out',type=Path,default=root/'build'/'native_hud_repeat_test')
a=parser.parse_args()
a.out.mkdir(exist_ok=True,parents=True)
cc=a.compiler/'clang++.exe' if a.compiler.is_dir() else a.compiler
s=(root/'mod/src/host.cpp').read_text(encoding='utf-8')
block=s[s.index('    const bool nativeRoom='):s.index('    u32 wrIdx = 0; const bool wrAcq =')]
commit=s[s.index('    if(cacheParts && (!mirrorOnly || headsetListQueued)'):s.index('    if (fgHistoryPlan.valid && XR_SUCCEEDED')]
finish=s[s.index('    const bool hudReleased='):s.index('    if (gaAcq) { release(gauge::sc);')]
wui=s[s.index('    u32 wrIdx = 0; const bool wrAcq ='):s.index('    { static u32 lastSeq = 0; u32 anyN')]
assert 'if (haveWorld && wuiSc.everReleased && !theatre && layerOk)' in s
assert 'if (haveWrist && wrist::sc.everReleased && !theatre && layerOk' in s
assert 'bool deferMirror=(nativeHudRepeat && reuseRoom) || reuseParts;' in s
assert s.index('if(reuseParts){') < s.index('world_ui_frame::point(')
# A retained XR texture must still get a validated map and a new scene placement.
assert s.index('if(uiFlags&GV_UI_ACTIVITY) {') < s.index('const bool afwActivityPixels=') < s.index('const bool reuseParts=')
assert s.index('(hudReleased || reuseHud)') < s.index('if (uiFlags & GV_UI_ACTIVITY) {') < s.index('activity_ui::toScene(')
t=r'''
#include <cstdlib>
#include <cstdio>
#include <cassert>
#include <cstring>
#include "native_hud_layers.h"
using u32=uint32_t;using u64=uint64_t;using XrSwapchain=int;
enum {XR_NULL_HANDLE=0,XR_SUCCESS=0};
enum {DXGI_FORMAT_R8G8B8A8_UNORM=28,DXGI_FORMAT_R8G8B8A8_UNORM_SRGB=29};
struct Chain{int rtv=1,sc=2,fmt=29;bool everReleased=true,broken=false;u32 w=2904,h=3104;};
namespace wrist {bool shownNow=false,cutNow=false;int mode=1,px[4]{};Chain sc;}
namespace first_steps_host {struct {bool active;}room;}
namespace render_bridge {bool active=false,requested=false;}
namespace key{bool ready=true,on=true,hurtOff=true;int psoFmt=29,srvGen=1;}
namespace spectator_host {
bool idle=true,demand=false,ready=false;
bool hudIdle(bool afw=false,bool* pending=nullptr){
    if(pending)*pending=afw && !idle && demand;
    return idle;
}
bool afwMirrorReady(const Chain&,const int*){return ready;}
}
namespace fx{bool active=false;bool hurtNow(u64){return active;}}
static GvShared state{},*S=&state;
#define GetTickCount64() 1ULL
static int acqN=0,releaseN=0,releaseFailure=0,acqFail=0;
bool acquire(Chain& c,u32&){if(!c.sc||c.broken||c.sc==acqFail)return false;acqN++;return true;}
bool release(Chain& c){releaseN++;return c.sc!=releaseFailure;}
bool wuiLook(GvShared::Wui*,unsigned){return false;}
bool tick(unsigned test,bool prime,unsigned wanted=0,bool afw=false,unsigned overrideFlags=0){
 static u64 afwFence=1000;
 if(prime)afwFence+=2; // test 27 publishes an intervening fence
 const bool afwHudMode=afw;
 struct {u64 fence;} afwUi{afw && test!=69 ? afwFence : 0ull};
 acqN=releaseN=0;
 u32 g_maxLayers=16,displayOrigin=1;
 bool originTimeValid=true,layerOk=true,theatre=false,headsetListQueued=true;
 int endResult=XR_SUCCESS;
 struct {bool shouldRender=true;}fs;
 first_steps_host::room.active=false;
 Chain wuiSc; wuiSc.sc=3;wrist::sc={};wrist::sc.sc=4;
 int rect[]={17,2137,701,235};memcpy(wrist::px,rect,sizeof rect);
 wrist::shownNow=test==0;
 wrist::cutNow=test==1;
 spectator_host::idle=test!=2 && !spectator_host::demand;
 fx::active=test==3;
 S->wui[0]={};S->wui[0].frame=100;S->wuiOn=1;S->mode=4;S->afwOn=0;
 S->wuiSpace[0]={}; S->wuiLocalOrigin[0]=1;
 if(test==4)S->wui[0].n=1;
 if(test==5)S->wui[0].seq=1;
 if(test==6)S->wui[0].frame++;
 if(test==7)S->afwOn=1;
 if(test==8)S->mode=2;
 bool fgNative=test!=9,fgContext=false,useGame=test!=10,gameFresh=test!=11,headOk=test!=12,reuseTheatre=false;
 bool acq[2]={test!=13,test!=14};
 int afwA=test==15?0:-1;
 u32 uiFlags=GV_UI_WORLD;
 if(test>=16&&test<=21)uiFlags|=1u<<(test-16);
 if(test==17)uiFlags=GV_UI_HEAD;
 bool hideRoomPanel=test==22;
 struct Eye{bool valid=true;u32 flags=0;}shown[2],pick[2];
 if(test==23)pick[1].flags=GV_SLOT_THEATER;
 if(test==24)shown[0].flags=GV_SLOT_FLAT;
 if(test==25)shown[1].valid=false;
 bool uiFresh=true,skipTheatreHud=false,presentationHold=false,fgFlat=test==26,fgRepeat=false;
 struct UI{u64 fence=29;u32 tex=0,frame=100;}uiPick;
 if(test==27)uiPick.fence++;
 if(test==28)uiPick.frame++;
 int uiGenOpen=1+(test==29),imageEpoch=1+(test==30);
 Chain uiSc;
 if(test==31)uiSc.sc=3;
 if(test==32)uiSc.everReleased=false;
 if(afw){
    fgNative=false;afwA=test==70 ? -1 : prime?0:1;
    S->afwOn=1;uiPick.fence=afwFence+(test==27);
    if(test==71)uiFlags=GV_UI_HEAD;
    if(test==72)render_bridge::active=true;
    if(test==73)reuseTheatre=true;
    if(test==76)uiFlags=GV_UI_WORLD|GV_UI_NOPANEL;
    if(test==77)uiFlags=GV_UI_HEAD|GV_UI_NOPANEL;
 }
 if(overrideFlags)uiFlags=overrideFlags;
 auto unchangedEye=[&](int e){return !afw && !prime&&test!=33+e;};
 const bool subsUp=uiFlags&GV_UI_SUBS,intactHud=uiFlags&GV_UI_INTACT;
 if(wanted){
    wrist::shownNow=wrist::cutNow=(wanted&1);
    auto &w=S->wui[0];
    auto &space=S->wuiSpace[0];
    space.epoch=1;space.frame=100;space.valid=1;space.worldMask=3;
    w.n=(wanted&2)?2:0;
    for(unsigned i=0;i<w.n;++i){
        w.e[i].kind=2+i;w.e[i].pos[0]=prime?1.f:.75f;
        int r[]={500,700+int(i)*200,420,60};memcpy(w.e[i].px,r,sizeof r);
    }
    switch(test){
    case 35:w.e[0].px[2]++;break;
    case 36:w.e[1].kind=1;break;
    case 37:w.e[1].kind=GV_WUI_INVESTIGATE;break;
    case 38:w.e[0].kind=8;break;
    case 39:w.e[1].kind=2;break;
    case 40:w.n=1;break;
    case 41:wrist::px[0]++;break;
    case 42:wrist::shownNow=false;break;
    case 43:wrist::cutNow=false;break;
    case 44:wrist::sc.sc=5;break;
    case 45:wuiSc.sc=6;break;
    case 46:wuiSc.broken=true;break;
    case 47:wrist::sc.broken=true;break;
    case 48:wuiSc.everReleased=false;break;
    case 49:wrist::sc.everReleased=false;break;
    case 50:S->wuiLocalOrigin[0]=3;break;
    case 51:displayOrigin=S->wuiLocalOrigin[0]=5;break;
    case 52:originTimeValid=false;break;
    case 53:++space.frame;break;
    case 54:space.epoch++;break;
    case 55:space.valid=0;break;
    case 56:space.worldMask=1;break;
    case 57:w.seq=2;break;
    case 58:first_steps_host::room.active=true;break;
    case 59:S->wuiOn=0;break;
    case 60:fs.shouldRender=false;break;
    case 61:headsetListQueued=false;break;
    case 62:endResult=1;break;
    case 63:layerOk=false;break;
    case 64:theatre=true;break;
    case 65:w.e[0].px[3]=0;break;
    case 66:w.e[0].px[1]=2700;w.e[0].px[3]=2000;break;
    case 67:w.n=GV_WUI_N+1;break;
    case 68:w.e[1].px[1]=-1;break;
    case 74:w.e[0].kind=1;w.e[1].kind=GV_WUI_INVESTIGATE;break;
    case 75:case 76:w.e[0].kind=4;w.e[1].kind=5;space.worldMask=0;break;
    case 77:w.e[0].kind=8;w.e[1].kind=10;space.worldMask=0;break;
    }
 }
 const bool focused=test!=101,cleanImageCalls=test!=102;
 const int texGen=15,texFmt=test==111 ? 24 : test==112 ? 10 : 28;
 const bool g_eyeBlit=test==113;S->texGen=test==114 ? 14 : 15;
 if(test==115){fgNative=false;afwA=-1;S->afwOn=0;}
 S->uiFmt=test==103 ? 27 : 28; if(test==104)uiSc.fmt=28;
 S->uiGen=uiGenOpen+int(test==105);
 key::ready=test!=106;key::srvGen=test==107 ? 2 : 1;
 key::on=key::hurtOff=test!=108;key::psoFmt=test==109 ? 28 : 29;
 if(test==110)headsetListQueued=false;
''' +block+wui+finish+commit+r'''
 if(mirrorOnly){
    assert(afw && spectator_host::demand && spectator_host::ready && !idleReuse && reuseParts);
    assert(mirrorWrist==(partsStamp.wrist?partsStamp.image.wrist:nullptr));
    if(mirrorWrist)assert(!memcmp(mirrorWrist,wrist::px,sizeof wrist::px));
 }
 assert(acqN==releaseN);
 if(reuseParts){
   assert(!uiAcq && !wuiAcq && !wrAcq && !acqN);
   assert(haveWrist==bool(wanted&1) && haveWorld==bool(wanted&2));
   if(haveWorld)assert(wuiN==2 && wuiE[0].pos[0]==.75f);
 }
 if(wanted && test==99 && prime && !acqFail)assert(acqN==1+bool(wanted&2)+bool(wanted&1));
 assert(reuseHud!=uiAcq);
 assert(!hiddenAtlas);
 return reuseHud;
}
int main(){
 for(unsigned which:{0,1,2,3}){
    spectator_host::demand=true;
    spectator_host::ready=false;
    assert(!tick(99,true,which,true));assert(!tick(99,false,which,true));
    spectator_host::ready=true;
    assert(!tick(99,true,which,true));assert(tick(99,false,which,true));
    assert(!tick(99,true,which,false));assert(!tick(99,false,which,false));
    for(int k=101;k<=109;++k){
       assert(!tick(99,true,which,true));assert(!tick(k,false,which,true));
    }
    for(int k=111;k<=114;++k){
       assert(!tick(99,true,which,true));assert(!tick(k,false,which,true));
    }
    assert(!tick(115,true,which,false));assert(!tick(115,false,which,false));
    assert(!tick(99,true,which,true));assert(tick(110,false,which,true));
    assert(!tick(99,false,which,true));
    for(unsigned flags:{unsigned(GV_UI_HEAD),unsigned(GV_UI_FULL),unsigned(GV_UI_WORLD|GV_UI_INTACT)}){
       assert(!tick(99,true,0,true,flags));assert(!tick(99,false,0,true,flags));
    }
    spectator_host::demand=false;spectator_host::ready=false;
 }
 puts("PASS AFW mirror demand, retained XR cuts, generation, HDR, AER, native, key and submission failures");

 for(unsigned k=0;k<35;++k){
  assert(!tick(99,true));
  assert(!tick(k,false));
 }
 for(unsigned hz:{60,72,75,80,90,100,120,144,165,180,240}){
  int repeated=0;
  for(unsigned i=0;i<2*hz;++i)repeated+=tick(99,(i&1)==0);
  assert(repeated==int(hz));
 }
 for(unsigned k=2;k<=68;k++){
    if(k==4 || (k>=61 && k<=64))continue;
    assert(!tick(99,true,3));
    assert(!tick(k,false,3));
 }
 for(int k=61;k<=64;++k){assert(!tick(k,true,3));assert(!tick(99,false,3));}
 for(int k=2;k<=4;++k){
    releaseFailure=k;assert(!tick(99,true,3));releaseFailure=0;assert(!tick(99,false,3));
    if(k>2){acqFail=k;assert(!tick(99,true,3));acqFail=0;assert(!tick(99,false,3));}
 }
 for(unsigned which:{1,2,3}){
   for(unsigned hz:{60,72,75,80,90,100,120,144,165,180,240}){
     unsigned refresh=0,saved=0;
     for(unsigned i=0;i<hz*3;++i){
        bool first=(i%4)==0;
        bool reused=tick(99,first,which);
        if(first)++refresh;
        saved+=reused;
        assert(reused!=first);
     }
     assert(saved==hz*3-refresh);
   }
 }
 for(unsigned kind:{99,71,74,75,76,77}){
   for(unsigned which:{0,1,2,3}){
     if((kind==76 || kind==77) && !(which&2))continue;
     for(unsigned hz:{60,72,75,80,90,100,120,144,165,180,240}){
       unsigned saved=0;
       for(unsigned i=0;i<2*hz;++i){
         bool reuse=tick(kind,(i&1)==0,which,true);
         assert(reuse==bool(i&1));saved+=reuse;
       }
       assert(saved==hz);
     }
   }
 }
 for(unsigned k:{76,77}){
    // Do not retain a previously visible HUD over an empty hidden atlas.
    assert(!tick(k,true,3,true));assert(tick(k,false,3,true));
    assert(!tick(k,true,1,true));assert(!tick(k,false,1,true));
 }
 for(unsigned k:{2,3,5,6,8,10,11,12,13,14,18,19,20,21,22,24,25,26,27,28,29,30,31,32,
                 35,36,37,38,39,40,41,42,43,44,45,46,47,48,49,50,51,52,53,54,55,57,58,59,60,
                 65,66,67,68,69,70,71,72,73}){
    assert(!tick(99,true,3,true));
    assert(!tick(k,false,3,true));
    render_bridge::active=false;
 }
 for(int k=61;k<=64;++k){assert(!tick(k,true,3,true));assert(!tick(99,false,3,true));}
 for(int k=2;k<=4;++k){
    releaseFailure=k;assert(!tick(99,true,3,true));releaseFailure=0;assert(!tick(99,false,3,true));
    if(k>2){acqFail=k;assert(!tick(99,true,3,true));acqFail=0;assert(!tick(99,false,3,true));}
 }
 // Intact AFW cinematic images have no split metadata. Both the full
 // panel and room/head-locked subtitles must follow the exact release.
 for(unsigned layout:{unsigned(GV_UI_FULL),unsigned(GV_UI_WORLD|GV_UI_INTACT),unsigned(GV_UI_HEAD|GV_UI_INTACT)}){
   for(unsigned flags:{layout,layout|GV_UI_SUBS,layout|GV_UI_AFW_PAUSE,layout|GV_UI_AFW_PAUSE|GV_UI_SUBS}){
      for(unsigned hz:{60,72,75,80,90,100,120,144,165,180,240}){
          for(unsigned i=0;i<2*hz;++i)
              assert(tick(99,(i&1)==0,0,true,flags)==bool(i&1));
      }
      for(unsigned fails:{2,3,8,10,11,12,13,14,22,24,25,26,27,28,29,30,31,32,69,70,72,73}){
          assert(!tick(99,true,0,true,flags));
          assert(!tick(fails,false,0,true,flags));
          render_bridge::active=false;
      }
      assert(!tick(99,true,0,true,flags));
      assert(!tick(99,false,0,true,flags^GV_UI_SUBS));
      assert(!tick(99,true,0,true,flags));
      assert(!tick(99,false,0,true,flags^GV_UI_AFW_PAUSE));
      assert(!tick(99,true,0,true,flags));
      assert(!tick(99,false,0,true));
      assert(!tick(99,true,0,true,flags));
      assert(!tick(99,false,0,true,flags|GV_UI_ACTIVITY));
      assert(!tick(99,true,0,true,flags));
      assert(tick(5,false,0,true,flags)); // untouched stale atlas never read
      releaseFailure=2;assert(!tick(99,true,0,true,flags));releaseFailure=0;
      assert(!tick(99,false,0,true,flags));
      assert(!tick(99,true,0,false,flags));assert(!tick(99,false,0,false,flags));
   }
 }
 for(unsigned type:{GV_UI_HAIKU,GV_UI_SPRING}){
    const unsigned f=GV_UI_WORLD|GV_UI_INTACT|type;
    for(unsigned flags:{f,f|GV_UI_SUBS}){
       for(unsigned hz:{60,72,75,80,90,100,120,144,165,180,240}){
           for(unsigned i=0;i<2*hz;++i)
               assert(tick(99,(i&1)==0,0,true,flags)==bool(i&1));
       }
       for(unsigned changed:{flags^GV_UI_SUBS,flags^GV_UI_ACTIVITY,flags^type,
                             flags|GV_UI_AFW_PAUSE,flags|GV_UI_ACTIVITY,flags|GV_UI_NOPANEL}){
          assert(!tick(99,true,0,true,flags));
          assert(!tick(99,false,0,true,changed));
       }
       for(unsigned invalid:{flags|GV_UI_AFW_PAUSE,flags|GV_UI_ACTIVITY,flags|GV_UI_NOPANEL,
                             flags^GV_UI_INTACT,flags^GV_UI_WORLD,flags|GV_UI_FULL}){
          assert(!tick(99,true,0,true,invalid));
          assert(!tick(99,false,0,true,invalid));
       }
       for(unsigned fails:{2,3,8,10,11,12,13,14,22,24,25,26,27,28,29,30,31,32,69,70,72,73}){
          assert(!tick(99,true,0,true,flags));
          assert(!tick(fails,false,0,true,flags));
          render_bridge::active=false;
       }
       releaseFailure=2;assert(!tick(99,true,0,true,flags));releaseFailure=0;
       assert(!tick(99,false,0,true,flags));
       assert(!tick(99,true,0,false,flags));assert(!tick(99,false,0,false,flags));
    }
 }
 puts("PASS AFW Haiku and hot spring exact-pixel repeats, flag changes, invalid maps and release failures at 11 rates");
 puts("PASS AFW full and intact HUD repeats with and without subtitles, projection changes, demand, failures, 11 refresh rates");
 puts("PASS AFW alternating scene, unchanged protected HUD pixels, new placements, 11 cadences and invalidation paths");
 puts("PASS real combat HUD reuse and placement with wrist, enemy bars, both, invalidations, release failures and 11 cadences");
 puts("PASS actual room-HUD eligibility, 35 invalidations, 11 cadences. Pending spectator, changing UI, damage, cuts and tracking transitions refresh the HUD.");
}
'''
cpp=a.out/'native_hud_repeat.cpp'
exe=cpp.with_suffix('.exe')
cpp.write_text(t,encoding='utf8')
subprocess.run([cc,'-O2','-std=c++17','-static',cpp,'-I'+str(root/'mod/src'),*[],'-o',exe],check=True)
subprocess.run([exe],check=True)
