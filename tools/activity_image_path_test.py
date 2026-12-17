from pathlib import Path
import sys,subprocess,argparse
p=argparse.ArgumentParser(description="Replay the game and host activity HUD decisions without an OpenXR session.")
p.add_argument('--compiler',required=True,type=Path)
p.add_argument('--out',type=Path)
args=p.parse_args()
root=Path(__file__).resolve().parents[1]
src=root/'mod/src'
out=args.out or root/'build'/'activity-frame'
out.mkdir(exist_ok=True,parents=True)
game=(src/'gotvr.cpp').read_text(encoding='utf-8')
host=(src/'host.cpp').read_text(encoding='utf-8')
def segment(t,a,b):
    start=t.index(a)
    return t[start:t.index(b,start)]
observe=segment(game,'static std::atomic<u64> springMarks','static u32 uiFlagsWanted();')
title=segment(game,'static bool titleWorld(', 'static bool flatRaw()')
titleOrigin=segment(game,'const float titleDx=cp[0]', 'ui::practiceTitle =')
titleProbe=segment(game,'const float titleD2 = titleDx', 'ui::loadingTick = loading')
flags=segment(game,'struct ActivityFrame {','} // namespace ui')
publish=segment(game,'if (uiK >= 0) { GvSlot &us = S->ui[uiK]', 'gvWriteEnd(&us.seq); }')+'gvWriteEnd(&us.seq); }'
pick=segment(host,'Shown uiPick{}; u32 uiFlags = 0;', 'static u32 fgFrame = 0;')
place=segment(host,'if (uiFlags & GV_UI_ACTIVITY) {','} else if (uiFlags & GV_UI_WORLD) {')+'}'
assert game.index('activityFlags(frame,pk,choice)')<game.index('::wui::publish(uiK, frame)')<game.index('GvSlot &us = S->ui[uiK]')
assert 'if (!ui::cutoutsBlocked(frame) && wOn' in game
assert game.index('memcpy(activityView.forward,gm,12)') < game.index('const bool soV =') < game.index('tz + 12, &activityView);')
assert 'uq.eyeVisibility = XR_EYE_VISIBILITY_BOTH;' in host
assert 'if (intactHud || (uiFlags & GV_UI_FULL))' in host
test=r'''
#include "gotvr_shared.h"
#include "activity_ui.h"
#include "particle_fov.h"
#include "afw_hud.h"
#include "scripted_activity.h"
#include <cstdio>
#include <atomic>
#include <cassert>
#include <initializer_list>
#include <cstring>
using u32=uint32_t;using u64=uint64_t;
static GvShared storage{},*S=&storage;
static bool g_playFlat=false,fade=false,sub=false;
static u32 fr=1;static u64 now=409813562;
#define GetTickCount64() (::now)
#include "haiku_timing.h"
static u32 frameCtr(){return fr;}
static void logf(const char*,...){}
std::atomic<int> g_activityMode{scripted_activity::None},g_flatRender{0};
std::atomic<u64> g_activityAt{0};
struct FramePkt{u32 frame=0,epoch=7; bool valid=true,flat=false; struct {u32 localOrigin=3,valid=1; GvPose head{{0,0,0,1},{0,1.5f,0}};}tracking;};
namespace wmap{std::atomic<bool>frameAnchor{true};}
namespace afwanc{
struct Anc{float o[3]{},L[9]{0,0,-100,-100,0,0,0,100,0};};
static Anc sample{};
static activity_ui::View view{{1,0,0},{0,0,1},.563f};
bool get(u32 f,Anc& a,activity_ui::View *v){
    if(f!=fr)return false;
    a=sample;*v=view;return true;
}
}
namespace rsz {std::atomic<float>ana{16.f/9};std::atomic<int>want{0};}
namespace wui{void captureCanvas(u32){}}
namespace ui{
enum {M_HUD,M_TITLE,M_CINEMA,M_FLAT};
std::atomic<bool>pausedTick{},titleTick{},loadingTick{},practiceTitle{},afwTitleHud{},suppressCutouts{true};
std::atomic<int>worldMode{2},mode{M_HUD},theaterMode{};
std::atomic<u64>cutoutBlockFrame[32];
struct Flag{u32 frame,flags;}; Flag ring[32],uiRing[32];
bool movie=false,blocked=false;
bool movieNow(){return movie;}bool flat(){return blocked;}
bool layerOn(){return !blocked;}
u32 uiFlagsWanted(bool& noMarkers){noMarkers=false;return fade?0u:mode==M_CINEMA?GV_UI_FULL:GV_UI_HEAD;}
bool subsOnHud(u32 flags){return flags&&sub;}
float rawFade[8]{};char* g_base=(char*)rawFade;
constexpr int RVA_FADE=0;
bool crop=false;int flatPosts=0,rdHidden=0,thrHudFrames=0;
std::atomic<float>hudDeg{55};
namespace vrin{bool thrHudNow(){return false;}}
static int questions=0;
static void rememberSpring(bool question){if(question)++questions;}
''' + title + observe + flags + r'''
}
namespace psysfov { static particle_fov::AuthoredFov authored; }
static bool titleImage(uintptr_t titleCamera,float fov,int wm,float x=5904,float y=3491,float z=17158){
    const float cp[3]={x,y,z};
    ''' + titleOrigin + titleProbe + r'''
    return ui::afwTitleHud.load();
}
static void checkTitleImage(){
    // Both observed title lenses, before and after loading a save. With
    // theatre off the live scalar may already be our culling coverage.
    constexpr uintptr_t camera=0x512fc00;
    for(bool afw:{false,true})for(float lens:{.789f,.718f,.69f,.70f,.80f,.9f,1.2f})
    for(float coverage:{1.71f,2.174f,2.44f}){
        S->afwOn=afw;
        psysfov::authored.remember(camera,lens,coverage);
        const bool match=afw && lens>.7f && lens<.8f;
        assert(titleImage(camera,coverage,2)==match);
        assert(titleImage(camera,lens,2,5907,3490)==match);
        assert(!titleImage(camera,coverage,1));
        assert(!titleImage(camera,coverage,0));
        assert(!titleImage(camera,coverage,2,6207,3490));
        assert(!titleImage(camera,coverage,2,5907,3790));
        assert(!titleImage(camera,coverage,2,5907,3490,17458));
        assert(!titleImage(camera,coverage,2,5907,3490,NAN));
        assert(!titleImage(camera+16,coverage,2));
        assert(!titleImage(camera,coverage+.001f,2));
        assert(!titleImage(0,lens,2));
        S=nullptr;assert(!titleImage(camera,coverage,2));S=&storage;
        psysfov::authored.forget(camera);
        assert(!titleImage(camera,coverage,2));
        assert(titleImage(camera,lens,2)==match);
    }
    S->afwOn=0;ui::afwTitleHud=false;
    puts("PASS AFW menu image ownership for authored and widened lenses");
}
constexpr int uiK=1;
void store(FramePkt pk,u32 ufExpect){
    const u32 frame=fr,afwHudGen=0;const u64 v=123;
    activity_ui::Canvas choice{};
    const u32 choiceFlags=ui::activityFlags(frame,pk,choice);
    assert(choiceFlags==ufExpect);
    if(ufExpect&GV_UI_ACTIVITY)assert(ui::cutoutBlockFrame[frame&31]==u64(frame)+1);
    auto& ws=S->wui[uiK];gvWriteBegin(&ws.seq);
    ws.frame=frame;S->wuiLocalOrigin[uiK]=pk.tracking.localOrigin;
    auto& m=S->wuiSpace[uiK];m.epoch=pk.epoch;m.frame=frame;m.valid=1;
    memcpy(m.basis,afwanc::sample.L,36);memcpy(m.origin,afwanc::sample.o,12);
    gvWriteEnd(&ws.seq);
''' + publish + r'''
}
struct Shown{
    bool valid=false; u32 frame=0,epoch=7,localOrigin=3,tex=0,flags=0,ancOk=1;
    u64 fence=0;GvPose raw{{0,0,0,1},{}},imgPose=raw;
};
namespace r3m{
afwm::Pose P(const GvPose &g){afwm::Pose p;memcpy(&p,&g,sizeof p);return p;}
static afwm::Anc target={{},{0,0,-100,-100,0,0,0,100,0},true};
static int lookups=0;
afwm::Anc An(const Shown&){++lookups;return target;}
}
int tests=0;
void check(int afwA,int delta,bool shouldShow,int fault=0,const afwm::Pose *expected=nullptr) {
    bool useGame=true,originTimeValid=fault!=2;u32 displayOrigin=fault==1?13:3;
    LONG imageEpoch=fault==3?8:7,uiGenOpen=3;
    u64 done=fault==4?120:123;
    struct{bool sc=true,broken=false;}uiSc;
    bool uiTex[GV_UITEX]={true,true,true};
    Shown pick[2]{};afw_hud::Readers afwHudReaders{};
    const bool afwHold=fault==9; // a retained AFW projection cannot receive new HUD pixels
    if(fault==5)S->wui[uiK].frame++;
''' + pick + r'''
    afwHudReaders.retire(*S,0); // placement only, no GPU commands
    if(fault==5)S->wui[uiK].frame--;
    Shown shown[2]{};auto &s=shown[afwA>=0?afwA:0];s.valid=true;s.frame=fr+delta;
    if(expected && afwA>=0){
        // A delayed AFW image may already have a different publication pose.
        s.raw.p[0]=.03f;s.imgPose.p[0]=.28f;
        if(uiFlags&GV_UI_SPRING){
            s.imgPose.q[1]=.5f;s.imgPose.q[3]=.8660254f;
            s.imgPose.p[1]=-.1f;
        }
    }
    const int lookups=r3m::lookups;
    if(fault==6)s.epoch++;
    if(fault==7)s.localOrigin++;
    if(fault==8)s.flags=GV_SLOT_THEATER;
    bool wPlaced=true;const char *how="";
    struct {int space=0;struct {struct{float x,y,z;}position;struct{float x,y,z,w;}orientation;}pose;
        struct {float width,height;}size;}uq; const int local=2;float w=0,h=0;
''' + place + r'''
    assert((uq.space==local)==shouldShow);
    if(shouldShow){
        assert(w>1 && h>.5f && !wPlaced && fabsf(w/h-16.f/9)<.0001f);
        if((uiFlags&GV_UI_HAIKU) && afwanc::view.fixed.width>0){
            assert(fabsf(uq.size.width-afwanc::view.fixed.width)<.0001f);
            assert(fabsf(uq.size.height-afwanc::view.fixed.height)<.0001f);
        }
        if(expected){
            const auto &p=uq.pose.position; const auto &q=uq.pose.orientation;
            const float received[4]={q.x,q.y,q.z,q.w};
            assert(fabsf(p.x-expected->p[0])<.001f && fabsf(p.y-expected->p[1])<.001f && fabsf(p.z-expected->p[2])<.001f);
            assert(afwm::qAngDeg(received,expected->q)<.01f);
            assert(r3m::lookups==lookups+((uiFlags&GV_UI_HAIKU)?1:0));
        }else{
            assert(fabsf(uq.pose.position.x)<.001f);
            assert(fabsf(uq.pose.position.z+(uiFlags&GV_UI_HAIKU?8.f:1.6f))<.001f);
        }
        assert(!(uiFlags&(GV_UI_HEAD|GV_UI_FULL|GV_UI_NOPANEL)));
    }
    ++tests;
}
int main(){
    checkTitleImage();
    S->wuiOn=1;S->hudDist=1.6f;S->uiGen=3;
    FramePkt pk{}; const u32 haiku=GV_UI_WORLD|GV_UI_INTACT|GV_UI_HAIKU;
    const u32 spring=GV_UI_WORLD|GV_UI_INTACT|GV_UI_SPRING;
    // Off-theatre AFW pause and title must protect their own pixels. Verify
    // that the next ordinary frame can extract the wrist readout again.
    ui::suppressCutouts=false;
    for(int m=0;m<16;++m){
        S->afwOn=!!(m&1);ui::pausedTick=!!(m&2);ui::afwTitleHud=!!(m&4);ui::movie=!!(m&8);
        const bool protect=(m&1)&&(m&6)&&!(m&8);
        ++fr;pk.frame=fr;ui::endPost();
        const u32 expected=GV_UI_HEAD|(protect?GV_UI_INTACT|GV_UI_AFW_PAUSE:0u);
        assert(ui::uiFlagsOf(fr)==expected);
        assert((ui::cutoutBlockFrame[fr&31]==u64(fr)+1)==protect);
        ui::movie=ui::pausedTick=ui::afwTitleHud=false;
        ++fr;pk.frame=fr;ui::endPost();
        assert(ui::uiFlagsOf(fr)==GV_UI_HEAD && !ui::cutoutBlockFrame[fr&31]);
        assert(ui::uiFlagsOf(fr-1)==expected);
    }
    S->afwOn=0;ui::suppressCutouts=true;
    for(int hz:{30,45,60,72,80,90,100,120,144,165}){
        ui::blocked=false;ui::mode=ui::M_HUD;ui::worldMode=2;ui::pausedTick=false;
        g_activityMode=scripted_activity::Haiku;
        pk.tracking.head.p[0]=0;
        for(int i=0;i<8;++i){
            ++fr;pk.frame=fr;now+=1000/hz;g_activityAt=now;
            ui::endPost();store(pk,haiku);
            for(int eye:{-1,0,1}){
                for(int d=-5;d<=5;d++)check(eye,d,abs(d)<=3);
                for(int fault=1;fault<=8;fault++)check(eye,0,false,fault);
            }
            pk.tracking.head.p[0]+=.02f;
        }
        // The scenery projection still needs both anchor and AFW transforms.
        // Move the native image 40 cm forward, 20 cm right and 10 cm up.
        r3m::target.o[0]=40;r3m::target.o[1]=-20;r3m::target.o[2]=10;
        for(int eye:{-1,0,1}){
            const afwm::Pose target{{0,0,0,1},{-.2f+(eye>=0?.25f:0.f),1.4f,-7.6f}};
            check(eye,0,true,0,&target);
        }
        r3m::target.o[0]=r3m::target.o[1]=r3m::target.o[2]=0;
        // Haiku cut crossing two AFW phases with one frame ID, as captured.
        // Only the stale placement is suppressed. The next chart must draw.
        r3m::target.o[0]=1186.f;
        const afwm::Pose native{{0,0,0,1},{0.f,1.5f,3.86f}};
        check(-1,0,true,0,&native);
        for(int eye:{0,1})check(eye,0,false);
        r3m::target.o[0]=0;
        for(int eye:{0,1})check(eye,0,true);
        // A fixed stage chart must reach the host even with optional
        // per-frame world anchors disabled.
        wmap::frameAnchor=false;
        const afwm::Pose chart{{0,.258819f,0,.965926f},{.65f,1.62f,-7.25f}};
        afwanc::view.fixed={chart,3.2f,1.8f};
        ++fr;pk.frame=fr;now+=1000/hz;g_activityAt=now;
        ui::endPost();store(pk,haiku);check(-1,0,true,0,&chart);
        // In the third verse two waits inside the game tick outlasted
        // the activity timestamp. The host should still get the fixed
        // 6.88 x 3.87 m chart, even when the native camera uses .335 rad.
        const float oldFov=afwanc::view.vertical;
        afwanc::view.vertical=.335f;
        afwanc::view.fixed={chart,16.f*.242f*16.f/9.f,16.f*.242f};
        for(int stall:{503,512}){
            ++fr;pk.frame=fr;now+=1000/hz;g_activityAt=now;
            {
                haiku_timing::Tick tick(true);
                now+=stall;
                ui::endPost();
            }
            // Present can run after the game thread leaves that tick.
            store(pk,haiku);
            for(int eye:{-1,0,1}){
                auto expected=chart;
                if(eye>=0)expected.p[0]+=.25f;
                check(eye,0,true,0,&expected);
                check(eye,0,false,7);
            }
        }
        // The old ownership timestamp alone cannot keep a later frame
        // in the activity, even when the previous chart is still available.
        ++fr;pk.frame=fr;ui::endPost();store(pk,GV_UI_HEAD|GV_UI_INTACT);
        check(-1,0,false);
        afwanc::view.vertical=oldFov;g_activityAt=now;
        afwanc::view.fixed={};wmap::frameAnchor=true;
        ui::worldMode=0;ui::blocked=true; ++fr;pk.frame=fr;ui::endPost();store(pk,0);
        now+=63;ui::worldMode=2;ui::blocked=false;++fr;pk.frame=fr;ui::endPost();store(pk,haiku);
        ui::pausedTick=true;++fr;pk.frame=fr;ui::endPost();store(pk,GV_UI_HEAD|GV_UI_INTACT);
        S->afwOn=1;
        ++fr;pk.frame=fr;ui::endPost();
        ui::pausedTick=false; // present catches up after resume
        store(pk,GV_UI_HEAD|GV_UI_INTACT|GV_UI_AFW_PAUSE);
        assert(S->ui[uiK].flags==(GV_UI_HEAD|GV_UI_INTACT|GV_UI_AFW_PAUSE));
        ++fr;pk.frame=fr;ui::endPost();store(pk,haiku);
        ui::pausedTick=true;fade=true;
        ++fr;pk.frame=fr;ui::endPost();store(pk,0);
        S->afwOn=0;fade=false;
        g_activityMode=scripted_activity::Cutscene;ui::pausedTick=false;
        ui::mode=ui::M_CINEMA;pk.tracking.head.p[0]=0;
        ++fr;pk.frame=fr;ui::endPost();store(pk,GV_UI_FULL);
        for(int i=0;i<7;i++){
            ++fr;pk.frame=fr;now+=1000/hz;sub=i==4;
            if(i==0)ui::springSeen();
            ui::endPost();if(i==3)ui::springSeen();
            store(pk,i==6?GV_UI_FULL:(spring|(sub?GV_UI_SUBS:0u)));
            check(-1,0,i!=6);pk.tracking.head.p[0]+=.02f;
        }
        // The heading can be drawn just once. The script keeps asking
        // for a choice as the bath camera pans and the body shifts. Move
        // both the game image and the host scene across a full ring wrap.
        const auto oldView=afwanc::view;
        const auto oldScene=r3m::target;
        afwm::Pose fixed{{0,0,0,1},{0,1.5f,-1.6f}};
        for(int i=0;i<40;++i){
            ++fr;pk.frame=fr;now+=1000/hz;
            const float a=i*.07f,c=cosf(a),d=sinf(a);
            afwanc::sample={{i*7.f,i*2.f,-i*1.f},{100*d,0,-100*c,-100*c,0,-100*d,0,100,0}};
            afwanc::view={{c,d,0},{0,0,1},.32f+.02f*i};
            r3m::target.o[0]=-i*4.f;r3m::target.o[1]=10;r3m::target.o[2]=i*3.f;
            pk.tracking.head={{0,sinf(.5f*a),0,cosf(.5f*a)},{.02f*i,1.5f-.01f*i,.02f*i}};
            if(i==0)pk.tracking.head={{.258819f,0,0,.965926f},{0,1.5f,0}};
            if(i==16){
                ++S->theaterRecenter;
                pk.tracking.head={{0,.70710678f,0,.70710678f},{.2f,1.32f,-.13f}};
                fixed={{0,.70710678f,0,.70710678f},{-1.4f,1.32f,-.13f}};
            }
            const int before=ui::questions;
            if(i==0)ui::springSeen();
            else if(i%4==0)ui::springPoll();
            ui::endPost();
            if(i%4==2)ui::springPoll();
            assert(ui::questions==before+(i%2==0));
            store(pk,spring);
            for(int eye:{-1,0,1}){
                check(eye,i%3-1,true,0,&fixed);
                check(eye,4,false);
            }
            if(!i)for(int fault=1;fault<=9;++fault)check(-1,0,false,fault);
        }
        afwanc::sample={};afwanc::view=oldView;r3m::target=oldScene;
        pk.tracking.head={{0,0,0,1},{0,1.5f,0}};
        const int before=ui::questions;
        ui::subtitleDraw=true;ui::springPoll();ui::subtitleDraw=false;
        assert(ui::questions==before);
        ++fr;pk.frame=fr;now+=121;ui::endPost();store(pk,GV_UI_FULL);
        // A script poll alone can open the next question. The old camera
        // and recentered head position cannot leak into this new lock.
        ++fr;pk.frame=fr;now+=1000/hz;ui::springPoll();ui::endPost();store(pk,spring);
        check(-1,0,true);
        for(int i=0;i<7;i++){
            ++fr;pk.frame=fr;ui::pausedTick=i==0;ui::loadingTick=i==1;
            ui::titleTick=i==2;ui::movie=i==3;S->wuiOn=i!=4;fade=i==5;g_playFlat=i==6;
            const int prior=ui::questions;
            ui::springPoll();
            // Movies and author fades are filtered at publication. The
            // remaining cases must reject the script poll itself as well.
            if(i!=3 && i!=5)assert(ui::questions==prior);
            ui::springSeen();ui::endPost();store(pk,fade?0u:GV_UI_FULL);
        }
        g_playFlat=false;
    }
    std::printf("activity image path PASS: %d actual-source host submissions incl. both AFW source eyes, paired rendering, haiku rebasing, spring heading and script polling, camera motion, recenter, pause, stale data and origin changes\n",tests);
}
'''
cpp=out/'activity_image_path.cpp'
cpp.write_text(test,encoding='utf-8')
exe=out/'activity_image_path.exe'
subprocess.run([args.compiler/'clang++.exe','-std=c++17','-static','-I',src,cpp,'-o',exe],check=True)
subprocess.run([exe],check=True)
