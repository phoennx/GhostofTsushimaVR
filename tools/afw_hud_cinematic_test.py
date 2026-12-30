"""Use the real AFW projection choice, cinematic panel and theatre/menu placement."""
import argparse
from pathlib import Path
import subprocess

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--compiler',type=Path,required=True)
parser.add_argument('--out',type=Path,required=True)
args=parser.parse_args()
root=Path(__file__).resolve().parents[1]
src=root/'mod/src'
host=(src/'host.cpp').read_text(encoding='utf-8')
game=(src/'gotvr.cpp').read_text(encoding='utf-8')
# Replay the game's actual map-exit overlay, camera policy and lazy-follow code.
def uiRegion(start,end):
    i=game.index(start)
    return game[i:game.index(end,i)]
cineRoute=uiRegion('static bool cinePanelFor(','static bool layerOn()')
cinemaRule=uiRegion('static std::atomic<bool> afwPausePanel{','static void amax(std::atomic<int>')
follow=uiRegion('static u32 wOrigin=0;', 'static void placeWorld(')
pause=uiRegion('        const bool suppress = policy.suppressCutouts', '        const bool cutoutsChanged')
resume=uiRegion('        // On returning from the map,','        if (S) {   // v9: the host places')
flags=uiRegion('    if (!(fa > 0.3f)) uf = mode.load() == M_CINEMA','    if (hudHidden.load()')
args.out.mkdir(exist_ok=True,parents=True)
cc=args.compiler/'clang++.exe' if args.compiler.is_dir() else args.compiler

def between(begin,end,after=''):
    i=host.index(begin,host.index(after))
    return host[i:host.index(end,i)]

placement=between('static XrPosef qPose{};', '// v11 (BUG-69)')
aspect=between('static float theatreAspect(', 'static void prepareSparkProjection(')
view=between('static bool fullUiView(', 'struct LeadRec')
cinema=between('            how = "FULL VIEW (cinematic)";','        } else {\n            if (uiFlags & GV_UI_ACTIVITY)')
menu=between('    if (!theatre) qPlaced = false;','        const bool fitted=obsScreen.matches')
grid=between('                    const auto *leftLens=(const float*)&v[0].fov','                    if (afw::warp(c, ring, e, A, B, shaderDst')
assert 'memcpy(shown[e].fov, afw::trace[e].dfov, 16)' in host
assert 'x.fovB,warpFov,layerView' in host
assert host.index('XrView uiDisplayViews[2]={v[0],v[1]}')<host.index('if (views && g_symFov) symF(v);')
t=r'''
#include <openxr/openxr.h>
#include "afw_hud.h"
#include "afw_source_view.h"
#include "afw_grid.h"
#include "afw_nasal.h"
#include "afw_visibility_xr.h"
#include "uiquad.h"
#include "spectator_view.h"
#include <chrono>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cmath>
using u32=uint32_t;
static GvShared data{},*S=&data;
static XrSpace local=(XrSpace)(uintptr_t)1,viewSp=(XrSpace)(uintptr_t)2;
static float g_uiFullDist=2;
struct Shown {bool valid=true;u32 flags=0;GvPose pose{};float fov[4]{},imgFov[4]{},dNear=.05f;};
static Shown shown[2]{};
static XrView uiDisplayViews[2]{};
static void logf(const char*,...){}
''' + placement + aspect + view + r'''
static XrCompositionLayerQuad render(bool afwHudMode,bool g_uiFullShared=true,bool valid=true){
    struct {u32 fence;}afwUi{valid?100u:0u};
    XrCompositionLayerQuad uq{XR_TYPE_COMPOSITION_LAYER_QUAD},uq2{XR_TYPE_COMPOSITION_LAYER_QUAD};
    const XrCompositionLayerBaseHeader* layers[2]{};u32 nLayers=0;
    const bool views=true;
    float w=0,h=0;const char* how=nullptr;
''' + cinema + r'''
    assert(w>0 && h>0 && how && layers[0]==(XrCompositionLayerBaseHeader*)&uq);
    if(g_uiFullShared){assert(nLayers==1 && uq.eyeVisibility==XR_EYE_VISIBILITY_BOTH);}
    else{assert(nLayers==2 && uq.eyeVisibility==XR_EYE_VISIBILITY_LEFT &&
                uq2.eyeVisibility==XR_EYE_VISIBILITY_RIGHT);}
    return uq;
}
static XrCompositionLayerQuad map(bool theatre,bool headOk,const XrPosef& head,u32 flags){
    struct {u32 w=2280,h=2432;XrSwapchain sc=(XrSwapchain)(uintptr_t)5;}eyeSc[2];
    XrCompositionLayerQuad ql{XR_TYPE_COMPOSITION_LAYER_QUAD};
    struct {XrPosef pose;} hl{head};
    shown[0].flags=flags;
''' + menu + r'''
    }
    return ql;
}
using namespace spectator;
static Q quat(XrQuaternionf q){return {q.x,q.y,q.z,q.w};}
static V3 vec(XrVector3f v){return {v.x,v.y,v.z};}
static constexpr float rad=3.141592653589793f/180.f;
namespace afw { static bool psoR3Guard=true; }
static afw::visibility::Provider afwLens;
namespace spectator_host {
    static struct {bool view=true;} connection;
    static struct {bool native=true;bool single()const{return native;}} req;
}
static bool afwHandoffAllowed(){return true;}
static void viewsFor(float cant,float yaw,bool negate,int source,bool common,bool mismatch=false,int block=0,bool reflected=false){
    XrView v[2]{};
    Q head{0,sinf(yaw/2),0,cosf(yaw/2)};
    for(int e=0;e<2;e++){
        auto& a=v[e];
        const float angle=yaw+(e?-cant:cant)*rad;
        const float sign=e&&negate?-1.f:1.f;
        a.pose.orientation={0,sinf(angle/2)*sign,0,cosf(angle/2)*sign};
        auto p=rot(head,{e?.033f:-.033f,0,0});
        a.pose.position={p.x+.34f,p.y+1.67f,p.z-.21f};
        a.fov={(e?-40:-54)*rad,(e?54:40)*rad,44*rad,-55*rad};
        uiDisplayViews[e]=a;
        const float packed[4]={reflected?(e?-50.75f:-57.f)*rad:-1.15f,
                              reflected?(e?57.f:50.75f)*rad:1.15f,1.06f,-1.07f};
        memcpy(shown[e].imgFov,packed,16);
        memcpy(shown[e].fov,packed,16);
        shown[e].flags=0;
    }
    const int e=1-source;
    auto& best=shown[e];auto& sa=shown[source];
    const u32 flA=reflected?GV_SLOT_AFW_VIEW_GRID:0u,flB=flA;
    if(mismatch)best.imgFov[1]-=.003f;
    const bool views=true,r3m3=true,g_afwMatchGrid=common,g_afwCopyOwn=true,late=false,hsp=false;
    const u32 texW=2274,texH=2432;struct {u32 w,h;}h{texW,texH};
    // Evaluate the live scissor policy alongside the actual projection.
    // Single-eye recording permits the guard. A stereo request must disable it.
    spectator_host::req.native=block!=1;
    const bool viewsD=true,g_symFov=false,obsCapturePresent=block==2,layOpen=false;
    const bool g_afwMirrorNativeOnly=block!=3,presentationHold=false,transitionRead=true;
    const bool headOk=true,originTimeValid=true;
    struct {bool fixedEye=false;}lateContext;
    struct {int phase=0;}transition;
    struct {int predictedDisplayTime=1;}fs;
    int target=2;
    XrView vd[2]={v[0],v[1]};
    const auto& p=v[e].pose;
    const GvPose afwDst3{{p.orientation.x,p.orientation.y,p.orientation.z,p.orientation.w},
                         {p.position.x,p.position.y,p.position.z}};
''' + grid + r'''
    assert(matched==(common&&!mismatch));
    if(matched)assert(!memcmp(warpFov,best.imgFov,16));
    else assert(!memcmp(warpFov,&v[e].fov,16));
    if(matched && !block)assert(e ? nasal<0 : nasal>0);
    else assert(!nasal);
    memcpy(shown[e].fov,warpFov,16);
}
static int outside(const XrCompositionLayerQuad& q){
    int missed=0;
    for(const auto& eye:uiDisplayViews){
        const Q screen=inv(quat(q.pose.orientation));
        const auto offset=rot(screen,sub(vec(eye.pose.position),vec(q.pose.position)));
        const XrFovf& f=eye.fov;
        for(float x:{f.angleLeft,f.angleRight})for(float y:{f.angleUp,f.angleDown}){
            auto ray=rot(screen,rot(quat(eye.pose.orientation),{tanf(x),tanf(y),-1}));
            assert(ray.z<0);
            const auto hit=add(offset,mul(ray,-offset.z/ray.z));
            missed+=fabsf(hit.x)>.5f*q.size.width || fabsf(hit.y)>.5f*q.size.height;
        }
    }
    return missed;
}
static bool equal(const XrCompositionLayerQuad& a,const XrCompositionLayerQuad& b){
    return a.space==b.space && !memcmp(&a.pose,&b.pose,sizeof a.pose) && !memcmp(&a.size,&b.size,sizeof a.size);
}
static void transitions(){
    S->hudDown=3;S->theaterDist=3;S->theaterWidth=3.2f;S->theaterHeight=.1f;
    S->dispAspect=16.f/9;
    XrPosef h{{0,0,0,1},{.2f,1.6f,-.12f}};
    int restores=0;
    for(int source:{0,1})for(int round=0;round<48;round++){
        viewsFor(3,.21f,false,source,true);
        const auto initial=render(true);
        auto entered=map(true,true,h,GV_SLOT_FLAT|GV_SLOT_THEATER);
        assert(entered.space==local && entered.eyeVisibility==XR_EYE_VISIBILITY_BOTH);
        assert(fabsf(entered.size.height-1.8f)<1e-6f);
        auto moved=h;moved.position.x+=.12f;
        assert(equal(entered,map(true,true,moved,GV_SLOT_FLAT|GV_SLOT_THEATER)));
        auto video=map(true,true,moved,GV_SLOT_THEATER|GV_SLOT_CROP169);
        assert(video.subImage.imageRect.extent.height==2280*9/16);
        assert(!memcmp(&entered.pose,&video.pose,sizeof entered.pose));
        auto noTrack=map(true,false,moved,GV_SLOT_THEATER|GV_SLOT_FLAT);
        assert(noTrack.space==viewSp && !qPlaced);
        auto resumed=map(true,true,moved,GV_SLOT_THEATER|GV_SLOT_FLAT);
        assert(resumed.pose.position.x==moved.position.x && resumed.space==local);
        ++S->theaterRecenter;
        assert(equal(entered,map(true,true,h,GV_SLOT_THEATER|GV_SLOT_FLAT)));
        map(false,true,h,0);assert(!qPlaced);
        viewsFor(3,.21f,false,1-source,false);
        const auto back=render(true);
        assert(equal(back,initial));++restores;
    }
    printf("PASS %d menu/map to AFW restores, RECENTER, untracked, movie crop and native-aspect alternation\n",restores);
}
static void invalid(){
    float q[4]={0,0,0,1},r[4]={0,.05f,0,sqrtf(.9975f)};
    float p[2][3]={{-.032f,1.6f,0},{.032f,1.6f,0}},f[2][4]={{-.91f,.75f,.84f,-.95f},{-.75f,.91f,.84f,-.95f}};
    float out[3]={7,8,9},w=5,h=6;
    for(float* field:{&q[0],&r[1],&p[0][1],&p[1][2],&f[0][0],&f[1][2]}){
        float saved=*field;*field=NAN;
        assert(!uiq::cantedFull(q,r,p,f,2,1.04f,out,w,h));*field=saved;
        assert(out[0]==7 && w==5 && h==6 && q[3]==1);
    }
    f[1][1]=f[1][0];assert(!uiq::cantedFull(q,r,p,f,2,1.04f,out,w,h));
    f[1][1]=.91f;
    assert(!uiq::cantedFull(q,r,p,f,0,1.04f,out,w,h));
    assert(!uiq::cantedFull(q,q,p,f,2,1.04f,out,w,h));
    assert(out[0]==7 && out[1]==8 && out[2]==9 && w==5 && h==6);
}

#include "presentation_policy.h"
#include <atomic>
namespace pauseTest{
using u64=uint64_t;
static int g_cinePanel=0,g_cineHudOnly=1;
static struct {bool follow=true;float followDeg=30.f,followSpeed=50.f,hudDist=1.6f,hudDown=3;} g_ui;
static struct {bool afwRender=true;}g_cur;
static u64 tick=0;
static float yawOf(const float* q){return 2*atan2f(q[1],q[3]);}
namespace ui{
    static constexpr int M_HUD=presentation::Hud,M_TITLE=presentation::Title,M_CINEMA=presentation::Cinema;
    static std::atomic<int> mode{},cine{},camCut{},sceneBars{},placeReq{},hudDeg{55};
    static struct {bool on;float P[3],w;}wp{};
''' + cineRoute + cinemaRule + r'''
#define GetTickCount64() tick
''' + follow + r'''
#undef GetTickCount64
static u32 select(float fa=0){
    u32 uf=0;
''' + flags + r'''
    return uf;
}
}
static bool keepIntact(bool fl,bool pz,bool third,bool activity,bool sceneNoCut){
    const auto policy=presentation::decide({fl,false,third,false,false,false});
    auto activityBody=[&]{return activity;};
''' + pause + r'''
    return suppress;
}
static u32 step(u64 nowMs,bool pz=false,bool nativeCutscene=false,bool hitFlash=false,bool intact=false,
                bool third=false,bool title=false){
    const u64 pauseUntil=1000;
    tick=5000+nowMs;
    auto policy=presentation::decide({pz,title,third,nativeCutscene,false,nowMs<pauseUntil||hitFlash});
    ui::camCut=policy.cutsceneCamera;
    const int m=policy.mode;
    const bool suppress=policy.suppressCutouts||intact;
''' + resume + r'''
    ui::mode=m;
    return pz?0:ui::select();
}
static void heading(float yaw){
    S->head.q[1]=sinf(.5f*yaw);
    S->head.q[3]=cosf(.5f*yaw);
}
void check(){
    S->poseValid=1;S->afwOn=1;int cases=0;
    // December 16. Pause > options over 3D when the user disables theatre.
    // A prior world marker and health bar must not be extracted from these
    // images. Normal gameplay resumes immediately, even after a long pause.
    for(int i=0;i<64;++i){
        bool fl=i&1,pz=i&2,third=i&4,activity=i&8,scene=i&16,afw=i&32;
        S->afwOn=afw;
        const auto policy=presentation::decide({fl,false,third,false,false,false});
        assert(keepIntact(fl,pz,third,activity,scene)==(policy.suppressCutouts||activity||scene||(afw&&pz)));
    }
    for(int t=0;t<1800;++t)
        assert(keepIntact(false,t>=90&&t<1710,false,false,false)==(t>=90&&t<1710));
    puts("PASS AFW theatre-off pause and options, no suppression leaking to world HUD");
    // VDXR ticks 4611625, 4612015 and 4612625. The scene-only
    // detector expires 390 ms after an unpause, before the overlay.
    for(int hz:{60,72,75,80,90,100,120,144,165,180,240})for(bool room:{false,true}){
        g_ui.follow=room;
        const u32 panel=room?GV_UI_WORLD:GV_UI_HEAD;
        step(0,true);ui::sceneBars=1;heading(-.173f);
        assert(step(0)==panel);
        float start=ui::wYaw;
        for(int t=1;t<=hz;++t){
            const u64 ms=(1000*t)/hz;
            ui::sceneBars=ms<390;
            heading(-.173f+.016f*t/hz);
            assert(step(ms)==panel);
            assert(!room||(ui::wp.on && ui::wYaw==start));++cases;
        }
        assert(ui::mode==ui::M_HUD && !ui::afwPausePanel);
        if(room){++S->theaterRecenter;step(1005);assert(ui::wYaw!=start);}
    }
    g_ui.follow=true;
    for(int bits=0;bits<1024;++bits){
        bool afw=bits&1,scene=bits&2,bar=bits&4,paused=bits&8,camera=bits&16,hit=bits&32;
        bool intact=bits&64,third=bits&128,title=bits&256,render=bits&512;
        S->afwOn=1;g_cur.afwRender=true;ui::cine=0;step(0,true);
        ui::sceneBars=1;assert(step(0)==GV_UI_WORLD);
        S->afwOn=afw;g_cur.afwRender=render;ui::sceneBars=scene;ui::cine=bar;
        auto flag=step(500,paused,camera,hit,intact,third,title);
        const bool full=ui::mode==ui::M_CINEMA && (bar||!(camera||scene));
        const bool held=afw&&render&&!bar&&!paused&&!camera&&!hit&&!intact&&!third&&!title;
        assert(ui::afwPausePanel==held);
        assert(flag==(paused?0:full&&!held?GV_UI_FULL:GV_UI_WORLD));
        assert(ui::select(.91f)==0);
    }
    S->afwOn=1;g_cur.afwRender=true;ui::cine=0;
    for(int old=0;old<2;++old){
        g_cineHudOnly=!old;
        step(0,true);ui::sceneBars=0;
        assert(step(0)==GV_UI_FULL && step(999)==GV_UI_FULL && step(1000)==GV_UI_WORLD);
        step(0,true);ui::sceneBars=1;
        assert(step(0)==(old?GV_UI_FULL:GV_UI_WORLD));
        ui::cine=1;assert(step(888)==GV_UI_FULL && !ui::afwPausePanel);
        ui::cine=0;
    }
    g_cineHudOnly=1;
    printf("PASS %d map-exit samples, screen/room, no second recenter, 1024 AFW, native, movie, camera, fade and hit transitions\n",cases);
}
}
int main(){
    pauseTest::check();
    int cases=0,legacy=0,parallel=0;
    for(int hz:{60,72,75,80,90,100,120,144,165,180,240})for(int i=0;i<hz;++i)
    for(float cant:{0.f,2.f,4.f,5.f,8.f,10.f}){
        const float yaw=1.12f*sinf(6.28f*i/hz);
        viewsFor(cant,yaw,i&1,0,true);
        auto left=render(true),base=render(false);
        for(int source:{0,1})for(int block:{0,1,2,3}){
            viewsFor(cant,yaw,i&1,source,true,false,block);
            assert(equal(left,render(true)));
            if(!cant)for(bool changed:{false,true}){
                viewsFor(cant,yaw,i&1,source,true,changed,block,true);
                assert(equal(left,render(true)));
            }
        }
        viewsFor(cant,yaw,i&1,0,true);
        assert(equal(base,render(true,true,false)));
        if(!cant){assert(equal(base,left));++parallel;}
        legacy+=outside(base);assert(!outside(left));
        viewsFor(cant,yaw,i&1,1,false);
        assert(equal(left,render(true)));
        viewsFor(cant,yaw,i&1,1,true,true);
        assert(equal(left,render(true)));
        auto override=render(true,false),prior=render(false,false);
        assert(equal(override,prior));++cases;
    }
    assert(legacy>0 && parallel>0);
    printf("PASS %d cinematic poses, %d parallel views bit-identical, 11 rates, matched grid, runtime fallback and asymmetric lenses. Old %d outer corner misses, new 0\n",cases,parallel,legacy);
    invalid();transitions();
}
'''
cpp=args.out/'afw_hud_cinematic.cpp'
exe=cpp.with_suffix('.exe')
cpp.write_text(t,encoding='utf-8')
subprocess.run([cc,'-std=c++17','-O2','-static',cpp,'-I'+str(src),'-I'+str(root/'deps/openxr/include'),'-o',exe],check=True)
subprocess.run([exe],check=True)
