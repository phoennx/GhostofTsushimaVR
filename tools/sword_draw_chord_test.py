"""Production draw-chord stages, camera arbitration and final XInput merge.

This is an output-contract fixture, not proof that the game's current mission
permits drawing. Unrelated bow/throwable producers are excluded; final arbitration
is exercised after deliberately injecting their possible late right-stick values.
"""
import argparse
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler', type=Path, required=True)
p.add_argument('--source', type=Path, default=root/'mod/src/gotvr.cpp')
p.add_argument('--input-source', type=Path, default=root/'mod/src/vrinput.h')
a = p.parse_args()
s, v = a.source.read_text(), a.input_source.read_text()

def function(t, needle):
    b = t.index(needle)
    i = t.index('{', b)
    depth, j = 1, i+1
    while depth:
        depth += (t[j] == '{') - (t[j] == '}')
        j += 1
    return t[b:j]

external_start = v.index('    { const u64 sq = extReqSeq.load();')
turn_start = v.index('    // ---- turning:', external_start)
camera_start = v.index('    const bool gameCam =', turn_start)
kick_start = v.index('    bool kicking = false;', camera_start)
block_end = v.index('    bow::In bi{};', kick_start)
finish = v.index('    finishActionStick(g,now,earlyRight);', block_end)
assert external_start < turn_start < camera_start < kick_start < block_end < finish
external = v[external_start:turn_start]
camera = v[camera_start:v.index('    else if (bowHeld.load() && !stickBusy)', camera_start)]
arbitration = v[kick_start:block_end]
code = r'''
#include <atomic>

// Dormant observer dependency; the tutorial fixture tests its real implementation.
namespace tutorial_trace {
struct RawInput {bool valid=false,live=false;unsigned active=0,buttons[2]{};unsigned long long samples=0,age=0,readAt=0;float axes[4]{};};
static thread_local RawInput raw;static std::atomic<unsigned>serial{0};static bool active(){return false;}
}
template<class...T>static void tutorialTracePad(T&&...){}

#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include "ladder_policy.h"
#include "bow.h"
#include "scripted_activity.h"
#include "world_ui_pieces.h"
static std::atomic<uint64_t> lookUse{1},lookTgtUse{1},lookTgtConfirm{0},lookConfirmSeq{0};
#include "view_turn.h"
using u8=uint8_t;using u32=uint32_t;using u64=uint64_t;using DWORD=uint32_t;
using WORD=uint16_t;using SHORT=int16_t;using BYTE=uint8_t;
#define WINAPI
struct XINPUT_GAMEPAD{WORD wButtons;BYTE bLeftTrigger,bRightTrigger;SHORT sThumbLX,sThumbLY,sThumbRX,sThumbRY;};
static u64 clockNow=1000;static u64 GetTickCount64(){return clockNow;}
static bool activity=false,ladder=false,cinematic=false,focused=true;
static bool activityBody(){return activity;}static bool ladderBody(){return ladder;}
static std::atomic<int>g_activityMode{0},g_flatRender{0},g_gameCamView{0},g_mythStandoff{0};
namespace ui{static std::atomic<int> downTp{0},hwTp{0};static int fpBlockReason(){return 0;}}
static std::atomic<u64>nForced{0};namespace fp{static std::atomic<int>rigKind{655};}
namespace cbt{namespace trainingNative{static std::atomic<u64>trainingPadSerial{0};static u32 filterTap(u32 f,u64){return f;}}}
static void logf(const char*,...){}
static bool g_playFlat=false;
namespace vrin{
static void promptPhysicalPad(const XINPUT_GAMEPAD&){}
@CONSTANTS@
@WHEEL@
static Wheel wheel;
static bool chordNeedsTurnKick=false;static u64 gestUntil[2]{},gestStart[2]{},actionStickUntil=0,kickAt=0,chordTurnAt=0;
static u32 gestMask[2]{};static bool wheelPrevious=false,wheelNeedsRelease=false;
static u64 wheelPressedAt=0;
static std::atomic<u32>extReqMask{0};static std::atomic<u64>extReqSeq{0},nExt{0};
static u64 extSeen=0,extStart=0,extUntil=0;static u32 extMask=0;
static std::atomic<u64>bleedUntil{0},turnSeq{0},nKicks{0},nGameCamPolls{0},nBowSteer{0},nBlocked{0};
static std::atomic<u64>forceUntil{0},forceFrom{0},lookTgtAt{0};static std::atomic<u32>forceMask{0},blockMask{0};
static std::atomic<int>gameYawOk{1},bowHeld{0},bowWOk{0},gwFreezeView{0};
static std::atomic<float>gameYaw{0},bowYawW{0},bowPitchW{0},gamePitch{0},lookTgtYawW{0},lookTgtPitchW{0};
static float bowPitchSign=1;static bool catching=false,turnArmed=false;
static const bool lookAtNow=false;static std::atomic<int>headYawOk{0};static std::atomic<float>headYawNow{0},headPitchNow{0};static std::atomic<u64>nLookSteer{0};   // 27 Nov: the look-at mode's camera steering (not up in this check: the draw chord's stick ownership is what it holds)
static struct{bool on=false;}snap;static view_turn::State viewTurn;
static u32 packet=1;static XINPUT_GAMEPAD last{},physical{},late{};
static bool lateEnabled=false;
static bool trainingCinematic(){return cinematic;}
static bool manualThird(){return false;}
static void filterChoiceSticks(XINPUT_GAMEPAD&,const XINPUT_GAMEPAD&){}
static bool cinematicInput(){return cinematic;}
static void moveCapture(int){}
static float wrap180(float x){while(x>180)x-=360;while(x< -180)x+=360;return x;}
static std::atomic<u64>guardButtonUntil{0},guardButtonReadUntil{0};
@FORCED@
@REQUEST@
@AXIS@
static void apply(u32,XINPUT_GAMEPAD&,float);
@STAGED@
@APPLY@
@BUSY@
@CANCEL@
@FINISH@
static bool forcedStop=false,viewFresh=true;
static bool kunaiClockStopped(){return forcedStop;}
static bool frozenKunaiScene(){return viewFresh;}
static constexpr int THR_KUNAI_AMMO=18;
static int thrSelected(){return THR_KUNAI_AMMO;}
static std::atomic<int>thrAllowed{1};
static u64 lessonKunaiUntil=0;
static float lessonKunaiX=.6f,lessonKunaiY=.8f;
@LESSON_PRESS@
static bool selectionY=false;
static int bowOn=1;
static bow::CancelGate bowCancel;
static bool build(XINPUT_GAMEPAD&g,bool ctxFlat){
 g=physical;const u64 now=clockNow;
 // Context cancellation uses the actual helper. Native ownership and menu
 // mapping have separate whole-branch fixtures; neither executes the chord.
 if(ctxFlat||activity||cinematic||!focused){cancelContextActions();g={};return true;}
 const float rs[2]={physical.sThumbRX/32767.f,physical.sThumbRY/32767.f};
 const bool stickBusy=false,r3Quiet=false;
@EXTERNAL@
@CAMERA@
@ARBITRATION@
 if(lateEnabled){g.sThumbRX=late.sThumbRX;g.sThumbRY=late.sThumbRY;g.wButtons|=late.wButtons;g.bLeftTrigger=late.bLeftTrigger;}
 const bool thrOn=true,pouchDuel=false,hv=true,stTutR2=forcedStop;
 @LESSON_OUTPUT@
 finishActionStick(g,now,earlyRight);
 return true;
}
struct XS{DWORD packet;XINPUT_GAMEPAD g;};
static std::atomic<unsigned> deliveredInput{0};
@FLAT@
@MERGE@
}
using FG=u64(*)(u64,u64,u64,u64);using FARPROC=FG;
static bool realConnected=false;static vrin::XS realState{};
static u64 realGet(u64,u64 p,u64,u64){if(!realConnected)return 1167;memcpy((void*)p,&realState,sizeof realState);return 0;}
static FARPROC xreal(const char*){return realGet;}
static thread_local uint32_t g_vrPadReads=0;
static bool(*g_padHook)(DWORD,u8*,bool)=vrin::padImpl;
static bool(*g_padScript)(u8*)=nullptr;
static std::atomic<bool>g_freezeNow{false};static bool g_padHave[2][4]{};
static u8 g_padLast[2][4][16]{};static std::atomic<u64>g_heavyBtnAt{0};
@PROXY@
static void check(bool b,const char*s){if(!b){std::fprintf(stderr,"FAIL %s\n",s);std::exit(1);}}
static vrin::XS poll(u64 t,bool real=false,vrin::XS native={}){
 clockNow=t;realConnected=real;realState=native;
 check(XInputGetState(0,(u64)&native,0,0)==0,"actual XInput export/merge succeeds");return native;
}
static void reset(){
 using namespace vrin;cancelContextActions();physical={};late={};lateEnabled=false;
 activity=ladder=cinematic=false;focused=true;g_flatRender=0;g_gameCamView=0;
 blockMask=XB_X|XB_Y|OX_RT|OX_LT|XB_BACK|XB_UP;
 viewTurn.setHold(70);gameYawOk=1;bowHeld=0;gwFreezeView=0;forceMask=0;forceUntil=0;
}
int main(){
 using namespace vrin;
 reset();physical.wButtons=XB_X|XB_Y|XB_UP|XB_BACK;physical.bLeftTrigger=physical.bRightTrigger=255;
 selectionY=true;
 const auto follow=poll(940);
 check(follow.g.wButtons==XB_Y && !follow.g.bLeftTrigger && !follow.g.bRightTrigger,"chain selection only exempts Y through the XInput export");
 selectionY=false;
 const auto chainRelease=poll(958);
 check(!chainRelease.g.wButtons && follow.packet!=chainRelease.packet,"stale mapping stays blocked and game receives release");
 reset();requestChord(XB_RIGHT|OX_RSR);physical.sThumbLX=12000;physical.sThumbLY=22000;
 for(u64 d:{0ull,30ull,119ull,120ull,200ull,419ull,420ull,449ull,450ull,500ull}){
  physical.wButtons=XB_X|XB_Y|XB_BACK|XB_UP;physical.bLeftTrigger=physical.bRightTrigger=255;
  physical.sThumbLX=(SHORT)(12000-(int)d*10);physical.sThumbLY=(SHORT)(22000-(int)d*35);
  const auto x=poll(1000+d);const bool down=d<450,stick=d>=120&&d<420;
  check(((x.g.wButtons&XB_RIGHT)!=0)==down,"modifier survives attack blockmask and ends on time");
  check(x.g.sThumbRX==(stick?32767:0)&&x.g.sThumbRY==0,"lead/flick/tail survives catchup and final arbitration");
  check(!(x.g.wButtons&(XB_X|XB_Y|XB_BACK|XB_UP))&&!x.g.bLeftTrigger&&!x.g.bRightTrigger,"combat masks remain intact");
  check(x.g.sThumbLX==physical.sThumbLX&&x.g.sThumbLY==physical.sThumbLY,"movement remains mutable throughout draw");
 }
 check(nExt==1,"one request consumed exactly once");
 reset();requestChord(XB_RIGHT|OX_RSR);g_gameCamView=1;lateEnabled=true;late.sThumbRX=-28000;late.sThumbRY=23000;
 check(poll(2000).g.sThumbRX==0,"late producer cannot corrupt neutral modifier lead");
 check(poll(2130).g.sThumbRX==32767&&poll(2131).g.sThumbRY==0,"late producer cannot corrupt swipe");
 check(poll(2420).g.sThumbRX==0,"late producer cannot corrupt neutral modifier tail");
 reset();requestChord(XB_RIGHT|OX_RSR);poll(3000);auto neutralReal=poll(3130,true,{});
 check(neutralReal.g.sThumbRX==32767&&(neutralReal.g.wButtons&XB_RIGHT),"connected neutral real pad preserves chord");
 reset();requestChord(XB_RIGHT|OX_RSR);poll(4000);g_flatRender=1;poll(4050);g_flatRender=0;
 check(!(poll(4200).g.wButtons&XB_RIGHT),"menu cancels rather than replaying pending swipe");
 reset();requestChord(XB_RIGHT|OX_RSR);focused=false;poll(5000);focused=true;
 check(!(poll(5130).g.wButtons&XB_RIGHT),"focus loss cancels pending swipe");
 reset();requestChord(XB_RIGHT|OX_RSR);activity=true;poll(6000);activity=false;
 check(!(poll(6130).g.wButtons&XB_RIGHT),"native activity cancels pending swipe");
 reset();requestChord(XB_RIGHT|OX_RSR);poll(7000);check(poll(7130).g.sThumbRX==32767,"initial swipe");
 requestChord(XB_RIGHT|OX_RSR);const auto released=poll(7140);
 check(!(released.g.wButtons&XB_RIGHT)&&!released.g.sThumbRX&&!(poll(7140).g.wButtons&XB_RIGHT),"reissue has a release edge");
 check(poll(7141).g.wButtons&XB_RIGHT,"reissued lead");
 check(poll(7261).g.sThumbRX==32767,"new request supplies full fresh swipe");
 for(int hz:{30,45,60,72,80,90,120,144}){
  reset();viewTurn.setHold(0);requestChord(XB_RIGHT|OX_RSR);
  const auto before=nKicks.load(),seq=turnSeq.load();
  for(int tick=0;tick<=hz*2;tick++){
   const u64 ms=tick*1000/hz;auto out=poll(7500+ms);
   if(ms>=450)check(!out.g.sThumbRX && !out.g.sThumbRY && !kickAt,"no delayed turn after a hidden sword command");
  }
  check(nKicks==before && turnSeq==seq && !chordTurnAt,"sword does not impersonate a snap turn");
 }
 for(int at:{62,198,425}){
  reset();requestChord(XB_RIGHT|OX_RSR);poll(9000);lateEnabled=true;
  gwFreezeView=1;late.bLeftTrigger=255;
  auto take=poll(9000+at);
  check(take.g.bLeftTrigger==255&&!(take.g.wButtons&XB_RIGHT)&&!take.g.sThumbRX&&!take.g.sThumbRY,"equipment cancels pending modifier and both axes");
  late.wButtons=XB_LEFT;const auto choose=poll(9120+at);
  check((choose.g.wButtons&(XB_LEFT|XB_RIGHT))==XB_LEFT,"the bomb selection cannot send opposing D-pad directions");
  gwFreezeView=0;lateEnabled=false;
  check(!(poll(9140+at).g.wButtons&XB_RIGHT)&&!chordTurnAt&&!extUntil,"no stale action or turn kick");
 }
 reset();requestChord(XB_RIGHT|OX_RSR);poll(10000);lateEnabled=true;
 late.bLeftTrigger=255;late.wButtons=XB_RIGHT;
 const auto ranged=poll(10150);
 check(ranged.g.bLeftTrigger==255&&(ranged.g.wButtons&XB_RIGHT)&&!ranged.g.sThumbRX&&!ranged.g.sThumbRY&&!extUntil,"long bow keeps its own Right without a swipe");
 // Verify the final game-visible controller, including combat masks,
 // last action arbitration, physical pad merge and duplicated stereo read.
 reset();forcedStop=true;bowHeld=1;lateEnabled=true;late.bLeftTrigger=255;
 bowCancel.phase=bow::CancelGate::AimOff;
 const auto aimOff=poll(7810);
 check(!aimOff.g.bLeftTrigger && aimOff.g.bRightTrigger==255,"let-down drops aim before draw despite a late selector");
 bowCancel.phase=bow::CancelGate::BothOff;
 const auto bothOff=poll(7870);
 check(!bothOff.g.bLeftTrigger && !bothOff.g.bRightTrigger,"neither late stance nor aim survives cancellation");
 bowCancel={};
 const auto reAim=poll(7930);
 check(reAim.g.bLeftTrigger==255 && !reAim.g.bRightTrigger,"stance trigger stays off while holding the bow");
 reset();forcedStop=true;lessonKunaiUntil=8120;blockMask=XB_RB|OX_RT;
 physical.bRightTrigger=255;
 const auto nativeLesson=poll(8000,true,{});
 check(nativeLesson.g.wButtons==XB_RB&&!nativeLesson.g.bRightTrigger&&
   nativeLesson.g.sThumbLX>19000&&nativeLesson.g.sThumbLY>26000,"lesson L + RB reaches game without stance wheel");
 g_freezeNow=true;auto duplicate=poll(8001,true,{});g_freezeNow=false;
 check(!memcmp(&nativeLesson.g,&duplicate.g,sizeof nativeLesson.g),"same input on duplicate stereo read");
 physical.sThumbLX=-18000;physical.sThumbLY=-7000;
 const auto user=poll(8020);
 check(user.g.wButtons==XB_RB&&user.g.sThumbLX==-18000&&user.g.sThumbLY==-7000,"VR stick takes priority over release direction");
 physical={};forcedStop=false;const auto resumed=poll(8040);
 check(!resumed.g.wButtons&&!resumed.g.sThumbLX&&!resumed.g.sThumbLY,"no aim or RB on first thawed sample");
 forcedStop=true;check(!poll(8050).g.wButtons,"no repeated throw on renewed freeze");
 puts("PASS actual draw request/staging/camera arbitration/blockmask/final pad merge/XInput export: mutable locomotion, lead/flick/tail, late writes, native neutral merge, cancellation and repeat requests");
}
'''
parts = {'CONSTANTS':v[v.index('enum : u32 {'):v.index('struct Out {')],
         'WHEEL':function(v,'struct Wheel ')+ ';',
         'FORCED':function(v,'static u32 forcedButtons(u64 now,u64 guardEnd)'),
         'REQUEST':function(v,'static void requestChord('),
         'AXIS':function(v,'static SHORT axis('),
         'STAGED':function(v,'static void applyStaged(u32 m, u64 start, u64 until, u64 now, XINPUT_GAMEPAD &g) {'),
         'APPLY':function(v,'static void apply(u32 m, XINPUT_GAMEPAD &g, float analog ='),
         'BUSY':function(v,'static bool actionStickBusy('),
         'CANCEL':function(v,'static void cancelContextActions('),
         'FINISH':function(v,'static void finishActionStick('),
         'LESSON_PRESS':function(v,'static bool lessonKunaiPress('),
         'LESSON_OUTPUT':v[v.index('    if (bowOn && !ctxFlat && (bowCancel.phase'):v.index('    if (challengePulse &&',v.index('    if (bowOn && !ctxFlat && (bowCancel.phase'))],
         'EXTERNAL':external,'CAMERA':camera,'ARBITRATION':arbitration,
         'FLAT':function(s,'static bool padFlatCtx('),'MERGE':function(s,'static bool padImpl('),
         'PROXY':'\n'.join(function(s,n) for n in ['static u64 padGet(', 'extern "C" u64 WINAPI XInputGetState(', 'extern "C" u64 WINAPI Ord100('])}
for k,value in parts.items():code=code.replace('@'+k+'@',value)
out=root/'build/tests/sword-draw-chord';out.mkdir(parents=True,exist_ok=True)
cpp=out/'test.cpp';exe=out/'test.exe';cpp.write_text(code)
compiler=a.compiler/'clang++.exe' if a.compiler.is_dir() else a.compiler
subprocess.run([str(compiler),'-std=c++17','-O2','-static','-I',str(root/'mod/src'),str(cpp),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)
