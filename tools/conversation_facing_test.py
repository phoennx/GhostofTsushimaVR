"""Offline first-person dialogue test using the production shot, turn and pose code."""
from pathlib import Path
import argparse
import subprocess

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler', type=Path, required=True)
a = p.parse_args()
root = Path(__file__).resolve().parents[1]
source = (root / 'mod/src/gotvr.cpp').read_text(encoding='utf-8')
controls = (root / 'mod/src/vrinput.h').read_text(encoding='utf-8')


def block(start, text=source):
    begin = text.index(start)
    end = text.index('{', begin) + 1
    depth = 1
    while depth:
        depth += (text[end] == '{') - (text[end] == '}')
        end += 1
    return text[begin:end]


code = r'''
#include <atomic>
#include <cstdio>
#include "render_tracking.h"
#include "scene_transition.h"
#include "scripted_activity.h"
#include "view_turn.h"
using u64=uint64_t;
struct Config {bool level=true,headPos=true;float unitsPerM=100;}g_cfg;
struct Body {bool bodyStillDown=true;}g_fp;
static GvPose g_ref{};
static const float kC[3][3]={{0,-1,0},{0,0,1},{-1,0,0}};
static std::atomic<int> m_yaw{0},g_jinMode{1},g_gameCamView{0},g_zPhase{0};
static std::atomic<unsigned> g_manualBodyCenter{1},g_consumedLocalOrigin{1},g_renderEpoch{1};
static std::atomic<bool> g_flatRender{false},g_cineCur{false},g_mythStandoff{false},g_afw{false},
    m_recenterYaw{false},g_manualCenterRequested{false};
static bool g_playFlat=false,g_sceneFaceLb=true,activity=false,healthy=true;
static float g_sceneFaceLbDeg=25;
static bool activityBody(){return activity;}
static void logf(const char*,...){}
namespace fp {
static scene_transition::FirstPersonShot firstPersonShot;
static bool activeNow=true;
static unsigned char oldActor,loadedActor;
static auto hero=&oldActor,player=&oldActor;
static auto heroPtr(){return player;}
static std::atomic<int> rigKind{655};
static std::atomic<u64> rigEpoch{77},nodeYawAt{0};
static std::atomic<float> nodeYawDeg{90},speedMs{0};
}
namespace vrin {
static view_turn::State viewTurn;
static std::atomic<bool> sceneFacingPending{false},headingReset{false};
static std::atomic<u64> turnAt{0};
static std::atomic<float> gameYaw{0};
static int captures=0;
static void moveCapture(int delay){if(delay==150)++captures;}
static bool gameplayFacingReady(){return healthy;}
@TURN@
}
@POSE@
static scene_transition::CinematicYaw cinematicYaw;
static void nativeCamera(bool cineCur){
    @CAMERA@
}
static void commit(bool cineCur,bool cut,uintptr_t registration=0,bool valid=true){
    scripted_activity::Observation o{};o.scene=registration;o.valid=valid;
    const auto kind=cut?scripted_activity::Cutscene:scripted_activity::None;
    @COMMIT@
}
static GvPose pose(float yaw,float pitch=0.f){
    const float y=yaw*.00872664626f,x=pitch*.00872664626f;
    GvPose p{};p.q[0]=cosf(y)*sinf(x);p.q[1]=sinf(y)*cosf(x);
    p.q[2]=-sinf(y)*sinf(x);p.q[3]=cosf(y)*cosf(x);return p;
}
static int count=0,failed=0;
static void check(bool ok,const char* name){
    ++count;if(!ok && failed++<10)printf("FAIL %s\n",name);
}
static bool closeYaw(float a,float b){return fabsf(std::remainder(a-b,360.f))<.001f;}
enum Route {Native,Alternate,Warped};
struct Scene {
    Route route;
    float camera,hold;
    bool rect=true,ev=true,fl=false,title=false,third=false,nativeCutscene=false,sceneHud=false;
    bool tracking=true,liveRect=true;
    unsigned origin=1,epoch=1;
    int validateRig=0;
    bool consumed=false;
    Scene(Route r=Native,float head=0,float orbit=0):route(r),camera(orbit),hold(vrin::wrap180(head-orbit-25.f)){
        g_afw=r==Warped;g_zPhase=r==Native?0:-1;
        g_ref=pose(29);g_jinMode=1;g_sceneFaceLbDeg=25;fp::nodeYawDeg=90;fp::speedMs=0;
        fp::firstPersonShot={};fp::rigEpoch=77;fp::rigKind=655;
        fp::hero=fp::player=&fp::oldActor;
        vrin::turnAt=0;vrin::sceneFacingPending=false;vrin::headingReset=false;vrin::captures=0;
        vrin::gameYaw=camera;vrin::viewTurn.restore({hold,47.f});
    }
    float draw(u64 time,int eye=0,float look=0,float pitch=0,u64 sample=0){
        const u64 nowMs=1000+time;
        const bool rectLb=rect;
        const auto hero=fp::heroPtr();
        fp::nodeYawAt=sample?sample:nowMs;
@OBSERVE@
        if(validateRig){fp::hero=fp::player;fp::rigKind=validateRig;validateRig=0;++fp::rigEpoch;}
        if(consumed)vrin::sceneFacingPending=false;
        struct Packet {int phase;unsigned epoch;struct {bool valid;unsigned localOrigin;GvPose head;}tracking;};
        const Packet pk{route==Native?0:eye,epoch,{tracking,origin,pose(54.f+look,pitch)}};
        const bool vr=true,right=route==Native&&eye;
        auto GetTickCount64=[&](){return nowMs;};
        float buffer[0x6b4/4]{};buffer[0x6a4/4+3]=liveRect?.80f:1.f;
        const auto cb=reinterpret_cast<const unsigned char*>(buffer);
        float gm[16]{},hdSnap,turnSnap;const float angle=camera*.01745329252f;
        gm[0]=cosf(angle);gm[1]=sinf(angle);gm[4]=-gm[1];gm[5]=gm[0];gm[10]=gm[15]=1;
        vrin::turnSnapshot(hdSnap,turnSnap);
        if(route!=Alternate)hdSnap=render_tracking::anchorHold(hold,47.f,turnSnap);
@COMPOSE@;
@RENDER@
        GvPose e=pk.tracking.head;e.p[0]=eye?.032f:-.032f;
        float world[16];compose(&e,world);
        return atan2f(world[1],world[0])*57.2957795f;
    }
    void begin(){draw(0);draw(75);}
    bool untouched()const{
        const auto state=vrin::viewTurn.read();
        return !vrin::captures&&!vrin::headingReset&&!vrin::sceneFacingPending&&
            closeYaw(state.turn,47)&&closeYaw(state.hold,hold);
    }
};
int main(){
    // First two cases reconstruct adjacent camera-offset / body samples
    // from the inn and the next mode-7 handoff. They are not a pose capture.
    struct Take{float head,actor,camera,expected;};
    for(const auto route:{Native,Alternate,Warped})
    for(const auto t:{Take{10.3f,20.f,158.3f,10.3f},Take{175.2f,-168.3f,-113.8f,175.2f},
                      Take{-80.f,65.f,-81.f,65.f},Take{165.f,-155.f,126.f,-155.f},
                      Take{-61.7f,-14.1f,117.3f,-14.1f},
                      Take{35.8f,42.1f,139.8f,35.8f},Take{-168.3f,-128.8f,11.7f,-128.8f}}){
        Scene s(route,t.head,t.camera);fp::nodeYawDeg=t.actor;s.begin();
        const bool moved=t.head!=t.expected;
        check(s.untouched(),"wait for the native heading to settle");
        if(route!=Warped)check(closeYaw(s.draw(160,1),t.head)&&s.untouched(),"no right or frozen eye turn");
        const int first=route==Warped;
        check(closeYaw(s.draw(180,first),t.expected),"tracked centre and authored heading");
        check(closeYaw(s.draw(181,1-first),t.expected),"matching opposite eye");
        check(closeYaw(s.draw(400,0,47),t.expected+47),"unrestricted head look");
        check(closeYaw(s.draw(700,0,-65),t.expected-65),"one shot only");
        auto view=vrin::viewTurn.read();
        check(closeYaw(view.turn,47+t.expected-t.head)&&closeYaw(view.hold,s.hold+t.expected-t.head),
              "turn and hold published together");
        check(vrin::captures==int(moved)&&vrin::headingReset==moved&&!vrin::sceneFacingPending,
              "no deferred gameplay recenter");
    }
    // A new first-person conversation began 16 ms after mode 6 ended.
    // The old scene remained on screen through the fade. Previously the
    // generic exit alignment moved a nearly aligned view by about 150 deg.
    for(const auto route:{Native,Alternate,Warped})
    for(const int rig:{634,655})for(const int mode:{1,9}){
        Scene s(route,58.3f,-95.3f);fp::rigKind=rig;g_jinMode=mode;
        fp::nodeYawDeg=54.3f;nativeCamera(true);s.sceneHud=true;
        s.draw(0);s.draw(234);s.draw(370);
        check(s.untouched(),"committed native shot keeps the camera");
        nativeCamera(false);s.sceneHud=false;
        fp::speedMs=20.7f;s.draw(391);fp::speedMs=0;s.draw(406);s.draw(490);
        check(s.untouched(),"new rect avoids the reverse-camera exit turn");
        check(closeYaw(s.draw(560),58.3f)&&s.untouched(),"aligned handoff stays aligned");
        check(closeYaw(s.draw(670,0,-60),-1.7f)&&s.untouched(),"free look after the handoff");
        s.rect=false;s.draw(700);s.rect=true;
        fp::nodeYawDeg=125;nativeCamera(true);s.sceneHud=true;s.draw(760);
        nativeCamera(false);s.sceneHud=false;s.draw(775);s.draw(865);
        check(closeYaw(s.draw(945),125)&&vrin::captures==1&&!vrin::sceneFacingPending,
              "next-tick handoff uses the new actor once");
    }
    for(int reason=0;reason<9;++reason) {
        Scene s;nativeCamera(true);s.sceneHud=true;
        if(reason==0)g_jinMode=6;              // original scene's bars
        if(reason==1)s.nativeCutscene=true;  // a registered camera
        s.draw(0);s.draw(60);g_jinMode=1;
        if(reason==2)++g_manualBodyCenter;
        if(reason==3)vrin::turnAt=1080;
        if(reason==4)g_manualCenterRequested=true;
        if(reason==5)s.rect=false;
        if(reason==6)++fp::rigEpoch;
        if(reason==7)s.fl=true;
        nativeCamera(false);s.sceneHud=false;s.nativeCutscene=false;
        const u64 end=reason==8?915:150;s.draw(end);g_manualCenterRequested=false;
        const bool ordinary=reason<2 || reason>=5;
        check(vrin::sceneFacingPending==ordinary,"only a surviving fresh rect can take the exit");
        vrin::sceneFacingPending=false;s.fl=false;s.draw(end+80);s.draw(end+160);
        check(s.untouched(),"no late turn on veto, recenter, input or expiry");
    }
    {Scene s;s.sceneHud=true;s.draw(0);s.sceneHud=false;s.draw(20);s.draw(100);s.draw(200);
     check(s.untouched(),"incoming native HUD alone never grants an entry");}
    {Scene s;s.draw(0);nativeCamera(true);s.sceneHud=true;s.draw(30);
     nativeCamera(false);s.sceneHud=false;s.draw(80);s.draw(180);s.draw(280);
     check(vrin::sceneFacingPending&&!vrin::captures,"native takeover within a rect keeps normal exit");}
    // The child-training world published a new hero before the first
    // letterbox tick. Rig validation followed UI on that same tick.
    for(const auto route:{Native,Alternate,Warped})for(const int rig:{634,655})for(bool later:{false,true}){
        Scene s(route,67.9f,96);fp::nodeYawDeg=-10.3f;fp::speedMs=27042.3f;
        fp::player=&fp::loadedActor;vrin::sceneFacingPending=true;
        if(later){fp::rigKind=0;fp::activeNow=false;s.draw(0);fp::activeNow=true;}
        s.validateRig=rig;s.draw(later?12:0);fp::speedMs=0;s.draw(15);s.draw(90);
        check(s.untouched(),"fresh living pose takes just the outstanding load alignment");
        check(closeYaw(s.draw(175),-10.3f)&&vrin::captures==1,
            "late rig binding faces the current actor in the new shot");
        check(closeYaw(s.draw(225,0,35),24.7f),"new hero keeps free head look");
    }
    for(int reason=0;reason<9;++reason){
        Scene s;fp::player=&fp::loadedActor;vrin::sceneFacingPending=reason!=0;
        s.validateRig=reason==1?713:634;s.consumed=reason==2;s.rect=reason!=3;
        s.tracking=reason!=4 && reason!=5;s.sceneHud=reason==6;healthy=reason!=7;
        g_manualCenterRequested=reason==8;s.draw(0);g_manualCenterRequested=false;
        if(reason==5)fp::player=&fp::oldActor;
        s.tracking=true;s.sceneHud=false;s.draw(reason==4?155:25);s.draw(160);s.draw(250);
        check(!vrin::captures,"no late turn from an unrelated load, invalid rig or lost pose");
        const bool expected=reason!=0 && reason!=2 && reason!=8;
        check(vrin::sceneFacingPending==expected,"leave generic load handling intact");
        healthy=true;
    }
    {Scene s;fp::player=&fp::loadedActor;vrin::sceneFacingPending=true;
     s.validateRig=634;s.tracking=false;s.draw(0);++fp::rigEpoch;s.tracking=true;
     s.draw(30);s.draw(100);s.draw(200);
     check(!vrin::captures&&vrin::sceneFacingPending,"rig changed while the first load pose was unavailable");}
    {Scene s;fp::speedMs=2.4f;s.begin();s.draw(180);fp::speedMs=.1f;fp::nodeYawDeg=-65;
     s.draw(240);s.draw(340);check(s.untouched(),"walking approach retains heading until standing");
     check(closeYaw(s.draw(420),-65),"settle the destination heading after walking");}
    {Scene s;fp::speedMs=3.f;s.begin();s.draw(180,0,0,-55);fp::speedMs=0;
     s.draw(300);s.draw(400);s.draw(500);check(s.untouched(),"downward hold while walking cancels the shot");}
    {Scene s;s.begin();s.rect=false;s.draw(95);check(s.untouched(),"brief first-person shot expires on exit");
     s.rect=true;s.draw(110);s.draw(200);
     check(closeYaw(s.draw(300),90),"fresh shot after brief rect exit");
     s.rect=false;s.draw(320);s.rect=true;fp::nodeYawDeg=-30;s.draw(330);s.draw(420);
     check(closeYaw(s.draw(530),-30)&&vrin::captures==2,"consecutive stable shots each get one decision");}
    {Scene s;s.rect=false;fp::speedMs=4.3f;
     for(int time=0;time<1800;time+=50)s.draw(time,0,30);
     check(s.untouched(),"ordinary gameplay speech grants no camera ownership");}
    // Neither bars nor an intervening render is necessary to recognize a
    // committed native or registered scene. A bridge retains free head look.
    for(bool registered:{false,true}){
        cinematicYaw={};commit(!registered,registered);
        auto yaw=[](float head){return cinematicYaw.step(true,true,head,70,1,9)+head;};
        check(closeYaw(yaw(40),0),"non-letterbox cinematic opens on the authored shot");
        commit(true,true);check(closeYaw(yaw(70),30),"second classifier must not recenter");
        commit(registered,!registered);check(closeYaw(yaw(80),40),"overlapping owners retain one entry");
        commit(false,false);commit(!registered,registered); // world flat between shots
        check(closeYaw(yaw(-85),0),"new camera with no rendered exit or cut serial");
        check(closeYaw(yaw(-55),30),"new scene keeps relative head movement");
    }
    {cinematicYaw={};commit(false,true,0x2930);
     auto yaw=[](float head){return cinematicYaw.step(true,true,head,40,3,8)+head;};
     check(closeYaw(yaw(30),0),"first registered shot");
     commit(false,true,0x3930,false);check(closeYaw(yaw(65),35),"torn registration cannot rearm the view");
     commit(false,true,0x3930);check(closeYaw(yaw(65),0),"new verified registration without gameplay gap");
     commit(false,true,0x3930);check(closeYaw(yaw(40),-25),"continuous registration preserves head look");}
    {Scene s;g_jinMode=7;s.begin();s.draw(220);s.draw(470);check(s.untouched(),"mode 7 retains control");
     g_jinMode=0;s.draw(500);g_jinMode=1;s.draw(516);s.draw(620);
     check(closeYaw(s.draw(710),90),"mode 7 releases to stable mode 1");}
    {Scene s;s.begin();fp::nodeYawDeg=130;s.draw(180);s.draw(260);
     check(s.untouched()&&closeYaw(s.draw(360),130),"wait out actor turn");}
    {Scene s;fp::nodeYawDeg=179;s.begin();fp::nodeYawDeg=-179;
     check(closeYaw(s.draw(175),-179),"settling crosses the yaw seam");}
    {Scene s;s.begin();s.draw(190,0,0,-55);s.draw(300);
     check(s.untouched(),"look-down hold survives lifting the head");}
    {Scene s;s.begin();s.draw(190,0,0,89);
     check(s.untouched(),"near-vertical head cannot supply yaw");}
    {Scene s;s.begin();vrin::turnAt=1120;vrin::userTurn(-45);
     check(closeYaw(s.draw(190),-45)&&vrin::captures==0,"manual stick turn wins");}
    {Scene s;s.begin();++g_manualBodyCenter;s.draw(190);check(s.untouched(),"completed recenter wins");}
    {Scene s;s.begin();++fp::rigEpoch;s.draw(190);s.draw(400);check(s.untouched(),"rig replacement cancels");}
    {Scene s;s.begin();s.draw(200,0,0,0,1075);s.draw(300,0,0,0,1075);s.draw(950);
     check(s.untouched(),"stale node and expiry");}
    {Scene s;s.begin();s.tracking=false;s.draw(120);s.tracking=true;s.draw(195);s.draw(285);
     check(s.untouched(),"tracking interruption breaks the settling interval");
     check(closeYaw(s.draw(380),90),"fresh tracking can complete this entry");}
    {Scene s;s.begin();s.tracking=false;s.draw(220);s.tracking=true;s.draw(901);
     check(s.untouched(),"late tracking cannot turn gameplay");}
    {Scene s;s.begin();s.origin=2;s.draw(200);s.origin=1;s.epoch=2;s.draw(220);
     check(s.untouched(),"tracking origin and render epoch must match");}
    {Scene s;s.begin();s.liveRect=false;s.draw(200);s.liveRect=true;s.draw(220);
     check(s.untouched(),"camera dropped the bars before rendering");}
    {Scene s;s.begin();g_sceneFaceLbDeg=100;s.draw(200);check(s.untouched(),"configured threshold");}
    {Scene s;g_sceneFaceLb=false;s.begin();s.draw(200);g_sceneFaceLb=true;s.draw(300);
     check(s.untouched(),"setting disabled at entry");}
    for(int reason=0;reason<14;++reason){
        Scene s;s.ev=reason!=0;s.rect=reason!=1;s.fl=reason==2;s.title=reason==3;s.third=reason==4;
        s.nativeCutscene=reason==5;s.sceneHud=reason==6;g_cineCur=reason==7;g_mythStandoff=reason==8;
        activity=reason==9;g_gameCamView=reason==10?3:0;g_playFlat=reason==11;
        g_manualCenterRequested=reason==12;g_jinMode=reason==13?15:1;
        s.begin();s.draw(190);check(s.untouched(),"other owners veto entry");
        g_cineCur=false;g_mythStandoff=false;activity=false;g_gameCamView=0;g_playFlat=false;g_manualCenterRequested=false;
    }
    printf("First-person conversations: %d checks, %d failures\n",count,failed);return failed?1:0;
}
'''

parts = {
    'CAMERA': block('if(cineCur!=(g_cineCur.load()!=0))'),
    'COMMIT': source[source.index('cinematicYaw.commit('):].split(';', 1)[0] + ';',
    'TURN': '\n'.join(block(key, controls) for key in (
        'static float wrap180(', 'static void userTurn(', 'static void turnSnapshot(')),
    'POSE': '\n'.join(block(key) for key in (
        'static inline bool tickSimulated(', 'static void rotateZ(', 'static void quatMat(', 'static void poseLocal(')),
    'OBSERVE': block('// First-person conversations keep'),
    'COMPOSE': block('auto compose =', source[source.index('static scene_transition::CinematicYaw cinematicYaw;'):]),
    'RENDER': block('if(vr && fp::firstPersonShot.pending()'),
}
for key, body in parts.items():
    code = code.replace('@' + key + '@', body)

out = root / 'build/conversation-facing-check'
out.mkdir(parents=True, exist_ok=True)
cpp = out / 'test.cpp'
cpp.write_text(code, encoding='utf-8')
exe = cpp.with_suffix('.exe')
subprocess.run([str(a.compiler / 'clang++.exe'), '-std=c++17', '-static', '-I' + str(root / 'mod/src'),
                str(cpp), '-o', str(exe)], check=True)
raise SystemExit(subprocess.run([str(exe)]).returncode)
