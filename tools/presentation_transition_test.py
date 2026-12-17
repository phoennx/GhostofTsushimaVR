"""Actual producer publication and host ownership/repeat boundaries, without XR/GPU."""
import argparse,re,subprocess
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler',type=Path,required=True)
p.add_argument('--game-source',type=Path,default=ROOT/'mod/src/gotvr.cpp')
p.add_argument('--host-source',type=Path,default=ROOT/'mod/src/host.cpp')
p.add_argument('--output',type=Path,default=ROOT/'build/presentation-transition-check')
a=p.parse_args();g=a.game_source.read_text();h=a.host_source.read_text()
def function(s,name):
 start=s.index(name);i=s.index('{',start);depth=1;j=i+1
 while depth:depth+=(s[j]=='{')-(s[j]=='}');j+=1
 return s[start:j]
new='static void publishPresentationTransition(' in g
publisher=function(g,'static void publishPresentationTransition(') if new else 'static void publishPresentationTransition(){}'
if new:
 start=g.index('    bool transitionBlocked=');blocked=g[start:g.index(';',start)+1]
 extra=next(x for x in g.splitlines() if 'transitionBlocked=transitionBlocked ||' in x)
 start=g.index('    // Coalesce only the observed world0-only');observe=g[start:g.index('    publishPresentationTransition();',start)+len('    publishPresentationTransition();')]
 packet=next(x for x in g.splitlines() if 'g_presentationTransition.packet(g_cur.epoch)' in x)
else:
 blocked='bool transitionBlocked=false;';extra=observe=''
 packet=next(x for x in g.splitlines() if 'if(S)InterlockedExchange(&S->renderEpoch,(LONG)g_cur.epoch);' in x)
if '    // A world0-only cinematic bridge' in h:
 start=h.index('    // A world0-only cinematic bridge');end=h.index('    for(const auto &p:pick)',start)
 choose=h[start:end].replace('    static presentation_transition::Host presentationState;','')
 ss=h.index('    presentation_transition::Record transition{};');snapshot=h[ss:h.index('    static LONG priorEpoch=0;',ss)]
else:choose='const bool presentationHold=false;';snapshot='const u32 imageEpoch=S->renderEpoch;'
start=h.index('    for(const auto &p:pick)');end=h.index('    // v7 UI layer:',start);leases=h[start:end]
start=h.index('    const bool fgNative =');end=h.index('    const bool uiFresh =',start);repeat=h[start:end]
skip=next(x for x in h.splitlines() if 'if (!acq[e]) { if (!fgRepeat)' in x)
shown=next(x for x in h.splitlines() if x.startswith('struct Shown {'))
if 'presentationRectValid' not in shown:shown=shown.replace('struct Shown {','struct Shown { int32_t presentationRect[4]{};bool presentationRectValid=false;')
bump=(('static void bumpRenderEpoch(bool publish=true);\n'+function(g,'static void bumpRenderEpoch(bool publish)')) if new else function(g,'static void bumpRenderEpoch()'))
cs=g.index('static void currentPacket()');ss=g.index('    if(haveSettings && memcmp(previous,settings,sizeof settings))',cs);se=g.index('    FramePkt &r =',ss);settings_commit=g[ss:se]
crop_start=h.index('            const int32_t *k = ',h.index('pv[e].subImage.swapchain = use->sc;'))
crop_end=h.index('            if (depShown[e].valid',crop_start)
crop=h[crop_start:crop_end]
if new:publisher=publisher.replace('if(commitEpoch)InterlockedExchange(&S->renderEpoch,(LONG)g_renderEpoch.load());','if(commitEpoch)InterlockedExchange(&S->renderEpoch,(LONG)g_renderEpoch.load()); if(probeArmed)publicationProbe();')
cpp=r'''
#include <cwchar>
#include <cstdio>
#include <cstring>
#include <atomic>
#include "gotvr_shared.h"
#include "native_candidate_lease.h"
#include "render_policy.h"
#include "theatre_surface.h"
#include <openxr/openxr.h>
using u32=uint32_t;using u64=uint64_t;
static GvShared storage{},*S=&storage;static LONG texGen=1;
struct Fence {u64 completed=0;u64 GetCompletedValue(){return completed;}}gpu;
static Fence *ownFence=&gpu;
#include "host_image_leases.inc"
static u64 fakeNow=1000;
static DWORD fakeThread=1;static std::atomic<DWORD> t_tick{1};
#define GetTickCount64() fakeNow
#define GetCurrentThreadId() fakeThread
static int failures,acquisitions,resets,copies;
static void logf(const char*,...){}
static void check(bool yes,const char*s){if(!yes){++failures;std::printf("FAIL: %s\n",s);}}
static bool probeArmed=false;static int probeWitness=0;static void publicationProbe();
static presentation_transition::Producer g_presentationTransition;
static presentation_transition::Host presentationState;
struct Config{int xr=4;}g_cfg;
static bool g_zSF=true,g_playFlat=false,fresh=true;
static std::atomic<int> g_zLive{1},g_afw{0},g_jinMode{1},g_activityMode{0};
static std::atomic<u32> g_renderEpoch{7};static std::atomic<u32> g_consumedLocalOrigin{2};
struct UIConfig{bool theater=true,flatRender=true;}g_ui;
namespace scripted_activity{constexpr int Cutscene=1;}
namespace fp{static uintptr_t hero=99;static void*heroPtr(){return (void*)hero;}}
namespace ui {
static std::atomic<bool> pausedTick{false};static bool movie=false;
static std::atomic<int> theaterMode{0},worldMode{2};static float scales[28];
static bool movieNow(){return movie;}static float scaleOf(int i){return scales[i];}
}
static bool hostFresh(){return fresh;}
struct Packet{bool valid=true,nativePair=true,flat=false;u32 epoch=7;}g_cur;
''' + publisher+bump+r'''
static void decide(bool loading=false,bool black=false,bool title=false) {
 const int wm=ui::worldMode.load();
'''+blocked+extra+observe+r'''
}
static void packet(u32 epoch){g_cur.epoch=epoch;g_renderEpoch=epoch;
'''+packet+r'''
}
static void settingsChange(bool unrelated){
 u32 previous[12]{},settings[12]{};settings[unrelated?4:3]=1;bool haveSettings=true;
'''+settings_commit+r'''
}
namespace render_bridge {
static bool active=true,requested=true;static int configuredMultiplier=2;
struct Config{int frameGen=3;}cfg;
static u32 previousFrame[2]={100,100};
static void reset(){++resets;previousFrame[0]=previousFrame[1]=0;}
}
static void captureScheduling(bool){}
// This fixture exercises the normal, non-recording presentation path.
// Native repeat tests exercise the live consumer and cache transitions.
static const u32 obsMaxLayers=16;
static bool obsNeedsPicture(u64){return false;}
struct InactiveConsumer { template<class T> bool matches(const T&,LONG) const{return false;} };
static InactiveConsumer obsScreen;
struct Chain{bool everReleased=true,broken=false;u32 w=2208,h=2208;};
static bool acquire(Chain&,u32&){++acquisitions;return true;}
''' +shown+r'''
static void publicationProbe(){
 presentation_transition::Record copy{};u32 epoch=0;
 const bool coherent=gvRead(&S->presentationSeq,[&]{epoch=S->renderEpoch;copy=S->presentationTransition;});
 check(!coherent,"reader cannot observe new epoch with old transition during publication");++probeWitness;
}
static XrRect2Di cropFor(Shown (&shown)[2],bool presentationHold,int e){
 Chain chain;Chain *use=&chain;XrCompositionLayerProjectionView pv[2]{};pv[e].subImage.imageRect={{0,0},{2208,2208}};
'''+crop+r'''
 return pv[e].subImage.imageRect;
}
struct Result{bool held,repeat,publish,allow;};
static Result host(Shown (&shown)[2],Shown (&pick)[2],bool useGame=true,bool gameFresh=true,
                   bool originTimeValid=true,bool released=true) {
 borrowed_images::begin();
 const u32 displayOrigin=S->hostRecenterSeq;
 Chain eyeSc[2];eyeSc[0].everReleased=eyeSc[1].everReleased=released;Chain *ch[2]={&eyeSc[0],&eyeSc[1]};const int afwA=-1;
 const bool afwHold=false; // Native bridge cases start without a previous AFW projection.
 acquisitions=resets=copies=0;
'''+snapshot+choose+leases+r'''
 const bool fgGuides=pick[0].epoch==imageEpoch&&pick[1].epoch==imageEpoch;
 const u64 fgNow=fakeNow,fgFrameAt=fakeNow;u32 idx[2]{};bool acq[2]{}; // selected fresh pair's producer heartbeat
'''+repeat+r'''
 struct{bool valid=true;}depShown[2];
 for(int e=0;e<2;++e){
'''+skip+r'''
   ++copies;
 }
 return {presentationHold,fgRepeat,fgPublish,render_policy::nativeFg(render_bridge::requested,fgNative,S->afwOn!=0,fgFlat,gameFresh&&useGame)};
}
static void reset(){
 std::memset(S,0,sizeof(*S));S->texGen=texGen=1;S->renderEpoch=7;S->hostRecenterSeq=2;
 S->mode=4;S->imagesOk=1;S->nativeFgPace=2;S->displayRefreshMilliHz=72000;
 for(auto &x:borrowed_images::entries)x={};gpu.completed=0;
 g_presentationTransition={};presentationState={};probeArmed=false;probeWitness=0;g_cur={};g_renderEpoch=7;g_consumedLocalOrigin=2;
 fakeNow=1000;fakeThread=1;g_cfg.xr=4;g_zSF=true;g_zLive=1;g_afw=0;g_playFlat=false;fresh=true;
 g_jinMode=1;g_activityMode=0;g_ui={};fp::hero=99;
 ui::pausedTick=false;ui::movie=false;ui::theaterMode=0;ui::worldMode=2;
 for(auto &x:ui::scales)x=1;
 render_bridge::active=render_bridge::requested=true;render_bridge::configuredMultiplier=2;render_bridge::cfg.frameGen=3;
 render_bridge::previousFrame[0]=render_bridge::previousFrame[1]=100;
}
static void arm(){decide();fakeNow=1010;ui::worldMode=0;decide();packet(8);g_cur.valid=false;g_cur.flat=true;}
static void images(Shown (&shown)[2],Shown (&pick)[2]){
 for(int e=0;e<2;++e){auto &s=shown[e];s={};s.valid=true;s.frame=100;s.epoch=7;s.localOrigin=2;
  s.source.gen=1;s.presentationRectValid=true;s.presentationRect[2]=s.presentationRect[3]=2208;s.tex=e*3;s.fence=10;s.flags=GV_SLOT_NATIVE;s.guideCutSerial=4;
  s.pose.q[3]=1;s.pose.p[0]=float(e);s.fov[0]=-.7f;
  pick[e]=s;pick[e].tex=e*3+1;pick[e].fence=11;pick[e].epoch=8;pick[e].frame=102;pick[e].flags=GV_SLOT_FLAT|GV_SLOT_THEATER;
 }
 borrowed_images::begin();for(auto &s:shown){check(borrowed_images::take(s.tex),"prior source lease");borrowed_images::use(s.tex,true);}
 borrowed_images::submitted(20);borrowed_images::begin();for(auto &s:pick)check(borrowed_images::take(s.tex),"pending flat source lease");
}
int main(){
 // 23:38 report: an established shot entered world 0, returned as Jin mode 2
 // 15 ms later, then went flat for a genuine load. The host saw flat/native/
 // flat within 63 ms. The old shot is only displayable until the new pair or deadline.
 for(bool priorShot:{false,true}){
  reset();S->displayRefreshMilliHz=90000;fakeNow=2026890;g_jinMode=priorShot?6:1;decide();
  fakeNow=2026906;ui::worldMode=0;decide();packet(8);g_cur.valid=false;g_cur.flat=true;
  Shown shown[2],pick[2];images(shown,pick);
  fakeNow=2026921;ui::worldMode=2;g_jinMode=2;decide();packet(9);
  fakeNow=2026937;
  const Result first=host(shown,pick);
  check(first.held==priorShot,"world 2 returns to mode 2: keep only an established outgoing cutscene");
  if(priorShot){
   check(first.repeat&&!first.publish&&!copies&&!acquisitions,"short cutscene gap repeats released color only");
   fakeNow=2026984;for(auto &s:pick){s=shown[&s-pick];s.frame=104;s.epoch=9;s.fence=12;s.guideCutSerial=5;}
   const auto ready=host(shown,pick);check(!ready.held&&ready.publish&&copies==2,"new shot's complete native pair wins immediately");
   fakeNow=2027000;ui::worldMode=1;decide(true);check(!S->presentationTransition.phase,"real load cancels the transition");
  }
 }
 // Owner80320: world gap640, native return671, withheld warm-up703/718,
 // consumer observes734. Three producer opportunities expired724 before that
 // consumer poll. The usable pair's exact GPU-ready time was not recorded.
 for(int mode:{1,2,3})for(int finish=0;finish<3;++finish){
  reset();render_bridge::cfg.frameGen=mode;fakeNow=619461625;decide();
  fakeNow=619461640;ui::worldMode=0;decide();packet(8);g_cur.valid=false;g_cur.flat=true;
  Shown shown[2],pick[2];images(shown,pick);fakeNow=619461656;
  check(host(shown,pick).held,"captured transition enters existing released-image hold");
  const auto deadline=S->presentationTransition.deadlineMs;
  check(deadline==619461752,"fixed budget includes one consumer observation opportunity at72Hz");
  fakeNow=619461671;ui::worldMode=2;g_jinMode=6;decide();packet(9);
  for(u64 at:{619461703ull,619461718ull,619461734ull}){
   fakeNow=at;pick[0]=shown[0];pick[1]=shown[1];const auto r=host(shown,pick);
   check(r.held&&r.allow&&r.repeat&&!r.publish&&!copies&&!acquisitions,"withheld warm-up and captured734 consumer poll preserve route without fresh endpoint");
  }
  check(S->presentationTransition.deadlineMs==deadline,"confirmation and consumer repeats cannot renew deadline");
  if(finish==0){for(auto &x:pick){x.epoch=9;x.frame=104;x.fence=12;x.guideCutSerial=5;}
   const auto r=host(shown,pick);check(!r.held&&r.publish&&copies==2,"fresh pair always wins during corrected boundary");}
  if(finish==1){ui::pausedTick=true;decide();pick[0]=shown[0];pick[1]=shown[1];
   check(!host(shown,pick).held&&!S->presentationTransition.phase,"real pause immediately cancels additional opportunity");}
  if(finish==2){fakeNow=deadline;decide();pick[0]=shown[0];pick[1]=shown[1];
   check(!host(shown,pick).held&&!pick[0].valid,"no pair at absolute deadline refuses stale recapture");
   check(borrowed_images::owns(0)&&borrowed_images::owns(3),"deadline never releases unfinished source GPU leases");}
 }
 for(int mode:{1,2,3}){
  reset();arm();render_bridge::cfg.frameGen=mode;Shown shown[2],pick[2];images(shown,pick);fakeNow=1020;
  const auto r=host(shown,pick);
  check(S->presentationTransition.phase==presentation_transition::worldGap,"actual producer publishes explicit world0 reason");
  check(r.held&&r.repeat&&r.allow&&!r.publish&&acquisitions==0&&copies==0,"transition keeps enabled provider without fresh image/guide endpoints");
  check(resets==1&&!render_bridge::previousFrame[0],"real guide history retired at presentation bridge");
  S->content[0]=0;S->content[1]=300;S->content[2]=2208;S->content[3]=1608;
  const auto rect=cropFor(shown,r.held,0);check(rect.offset.y==0&&rect.extent.height==2208,"held image keeps its original submitted rectangle despite new cinematic crop");
  check(pick[0].frame==100&&pick[0].pose.p[0]==shown[0].pose.p[0]&&pick[1].pose.p[0]==shown[1].pose.p[0],"original frame and rendered poses retained");
  check(borrowed_images::owns(0)&&borrowed_images::owns(3),"old pair remains owned while GPU unfinished");
  check(!borrowed_images::owns(1)&&!borrowed_images::owns(4),"unused flat claims returned without early GPU release");
  const u64 deadline=S->presentationTransition.deadlineMs;
  fakeNow=1030;ui::worldMode=2;g_jinMode=6;decide();packet(9);
  check(S->presentationTransition.deadlineMs==deadline,"scene confirmation cannot extend fixed deadline");
  pick[0]=shown[0];pick[1]=shown[1];check(host(shown,pick).held,"confirmed return bridges existing cut warm-up gap");
  for(auto &s:pick){s.epoch=9;s.frame=104;s.fence=12;s.guideCutSerial=5;}
  const auto n=host(shown,pick);check(!n.held&&!n.repeat&&n.publish&&copies==2,"fresh new epoch/cut wins and publishes new guide pair");
 }
 {reset();arm();const auto from=S->presentationTransition.fromEpoch;probeArmed=true;settingsChange(false);probeArmed=false;
  check(probeWitness==1&&S->renderEpoch==9&&S->presentationTransition.epoch==9&&S->presentationTransition.fromEpoch==from,"actual settings boundary atomically commits only presentation epoch change");
  settingsChange(true);check(!S->presentationTransition.phase,"unrelated camera/settings epoch cancels permission");
 }
 {reset();arm();bumpRenderEpoch();check(!S->presentationTransition.phase&&S->renderEpoch==9,"actual recenter epoch immediately cancels hold");}
 {reset();arm();probeArmed=true;packet(9);probeArmed=false;
  check(probeWitness==1&&S->renderEpoch==9&&S->presentationTransition.epoch==9,"actual packet commits epoch and descriptor under one seqlock");
 }
 {reset();arm();Shown shown[2],pick[2];images(shown,pick);pick[0]=shown[0];pick[1]=shown[1];
  gvWriteBegin(&S->presentationSeq);S->renderEpoch=9;fakeNow=1020;
  const auto r=host(shown,pick);check(!r.held&&!pick[0].valid&&!pick[1].valid,"torn permission cannot recapture old epoch as a new native endpoint");
  gvWriteEnd(&S->presentationSeq);
 }
 // Each actual uiDecide reason is an immediate refusal, independent of whether
 // that reason is configured to display a theatre screen.
 for(int reason=0;reason<13;++reason){reset();arm();fakeNow=1020;
  if(reason==0)ui::pausedTick=true;if(reason==1)ui::movie=true;if(reason==2)ui::theaterMode=1;
  if(reason==3)ui::scales[7]=0;if(reason==4)ui::scales[8]=0;if(reason==5)ui::scales[9]=0;
  if(reason==9)ui::worldMode=1;if(reason==10)g_afw=1;if(reason==11)g_playFlat=true;if(reason==12)S->nativeFgPace=0;
  decide(reason==6,reason==7,reason==8);check(!S->presentationTransition.phase,"pause/movie/load/title/manual/AFW/nonFG cancel immediately");
 }
 for(u32 hz:{50000u,72000u,90000u,120000u,160000u}){
  reset();S->displayRefreshMilliHz=hz;arm();const auto d=S->presentationTransition.deadlineMs;
  check(d==1010+(8000000ull+hz-1)/hz && d-1010<=160,"four opportunities derive fixed deadline from measured refresh");
  fakeNow=d;decide();check(!S->presentationTransition.phase,"long world0 expires at fixed deadline");
  fakeNow++;decide();check(!S->presentationTransition.phase,"persistent gap cannot rearm without a new native context");
 }
 for(u32 hz:{0u,49999u,160001u,0xffffffffu}){reset();S->displayRefreshMilliHz=hz;arm();check(!S->presentationTransition.phase,"invalid refresh refuses hold");}
 {reset();decide();fakeNow=UINT64_MAX-5;ui::worldMode=0;decide();check(!S->presentationTransition.phase,"deadline overflow refused");}
 {reset();arm();auto before=S->presentationTransition;fakeThread=2;packet(9);check(S->presentationTransition.epoch==before.epoch,"other camera threads cannot publish descriptor");}
 for(int which=0;which<15;++which){reset();arm();Shown shown[2],pick[2];images(shown,pick);fakeNow=1020;
  if(which==0)S->presentationSeq|=1;if(which==1)S->renderEpoch=9;if(which==2)S->presentationTransition.gen=2;
  if(which==3)S->hostRecenterSeq=3;if(which==4)shown[1].frame++;if(which==5)shown[1].flags=GV_SLOT_FLAT;
  if(which==6)render_bridge::active=false;if(which==7)S->afwOn=1;if(which==8)S->mode=2;
  if(which==9)render_bridge::configuredMultiplier=3;
  if(which==12)shown[1].presentationRectValid=false;
  if(which==13){borrowed_images::entries[shown[1].tex].owned=false;}
  if(which==14)S->presentationTransition.deadlineMs=S->presentationTransition.startedMs+161;
  const auto r=host(shown,pick,true,true,which!=10,which!=11);check(!r.held,"torn/mismatched/foreign/non-native/unreleased state refused");
 }
 {reset();arm();Shown shown[2],pick[2];images(shown,pick);fakeNow=1020;check(host(shown,pick).held,"enter expiry fixture");
  pick[0]=shown[0];pick[1]=shown[1];fakeNow=S->presentationTransition.deadlineMs;
  const auto r=host(shown,pick);check(!r.held&&!pick[0].valid&&!pick[1].valid,"expired hold never recaptures old epoch as fresh");
  check(borrowed_images::owns(0)&&borrowed_images::owns(3),"expiry preserves unfinished source leases");
  gpu.completed=20;borrowed_images::retire();check(!borrowed_images::owns(0)&&!borrowed_images::owns(3),"expired sources retire only at GPU completion");
 }
 std::printf("actual producer/host transition publication, selection, acquire, guide retirement, leases: %d failures\n",failures);
 return failures?1:0;
}
'''
a.output.mkdir(parents=True,exist_ok=True);src=a.output/'fixture.cpp';exe=a.output/'fixture.exe';src.write_text(cpp)
compiler=a.compiler/'clang++.exe' if a.compiler.is_dir() else a.compiler
subprocess.run([str(compiler),'-std=c++17','-O2','-static','-I'+str(a.host_source.resolve().parent),'-I'+str(ROOT/'mod/src'),'-I'+str(ROOT/'deps/openxr/include'),str(src),'-o',str(exe)],check=True)
r=subprocess.run([str(exe)],capture_output=True,text=True);(a.output/'result.txt').write_text(r.stdout+r.stderr)
print(r.stdout+r.stderr,end='');raise SystemExit(r.returncode)
