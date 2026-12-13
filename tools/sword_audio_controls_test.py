"""Check the launcher's Audio controls against real INI and Wwise adapter code, without a game."""
from pathlib import Path
import argparse
import re
import subprocess

root=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler',type=Path,required=True)
p.add_argument('--source',type=Path,default=root/'mod/src/gotvr.cpp')
p.add_argument('--output',type=Path,default=root/'build/sword-audio-controls-check')
a=p.parse_args();s=a.source.read_text(encoding='utf-8')
catalog=(root/'launcher/ui/catalog.js').read_text()
keys=[('sound_swing_gain','3','0.60'),('sound_swing_heavy_volume','2','0.75'),
      ('sword_draw_sheathe_volume_percent','100','100'),('sword_collision_volume_percent','100','100')]
for key,maximum,default in keys:
 row=catalog[catalog.index("G('"+key+"',"):]
 row=row[:row.index('}),')+3]
 assert f"id: '{key}'" in row and "category: 'Audio'" in row and "type: 'range'" in row
 assert f"min: 0, max: {maximum}," in row and f"fallback: '{default}'" in row
 assert ("displayDivisor: .01" in row)==key.startswith('sound_swing')
assert "Object.assign({file: 'gotvr', section: 'gotvr', key}, o)" in catalog

def block(needle):
 pos=s.index(needle);end=s.index('{',pos)+1;depth=1
 while depth:
  depth+=(s[end]=='{')-(s[end]=='}');end+=1
 return s[pos:end]
def setting(key,pattern):
 return next(l.strip() for l in s.splitlines() if key in l and pattern in l)
code=r'''
#include <windows.h>
#include <atomic>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <filesystem>
#include <string>
#include <vector>
#include "sword.h"
#include "sword_whoosh_motion.h"
#include "ini.h"
using u64=uint64_t;using u32=uint32_t;
static u64 clockNow=5000;
#define GetTickCount64() clockNow
static void logf(const char*,...){}
static std::atomic<u32> evDraw{11},evSheathe{12},evSwing{13},evSwingH{14},lastLight{};
static std::atomic<u64> g_ourSndObj{},g_ourSndUntil{},g_muteJinUntil{},g_whooshAt{},g_nRumbleOwnWhoosh{},g_nDrawQuiet{},g_sheathedAt{},g_autoSheatheWin{},g_drawFlipAt{};
static std::atomic<int>g_whooshLoud{};static int g_ctOn=0;
static std::atomic<u64> nOwnThroughMute{},nSnapSnd{},nDraw{},nSheathe{},nSwing{},nPause{},nSwingRefused{},nSwingCool{},nOnJin{},nSwingRealBypass{},nRumbleWhoosh{},nRumbleNoWhoosh{},nGameSheatheMuted{};
static const u64 OBJ_SHEATH=100,OBJ_SW[2]={101,102},OBJ_WHOOSH[2]={105,106};
enum{K_DRAW=1,K_SHEATHE=2};static std::atomic<u32>*kEv(int k){return k==K_DRAW?&evDraw:&evSheathe;}static const char *kName(int k){return k==K_DRAW?"draw":"sheath";}
static float onsetSpeed=2.5f,fullSpeed=5.f,heavyVol=.75f,minTravelCm=12,fullTravelCm=50,realSpeed=4,realTravelCm=35,minVolFrac=.5f,swingGain=.3f,drawSheathGain=1;
static int swingSndCooldownMs=450;static bool ok=true,on=true;static u64 native=700;
struct Call{int kind;u64 object,par;float f;};static std::vector<Call> calls;static bool refuse=false;
static void ensure(){}
static int resetMock(u64 object){calls.push_back({6,object,0,0});return 1;}static auto resetSwingListeners=resetMock;
static int seekMock(u32 event,u64 object,int time,bool marker,u32 id){
 if(event!=0x8481183bu || (object!=OBJ_WHOOSH[0] && object!=OBJ_WHOOSH[1]) || time!=50 || marker || !id)std::abort();
 calls.push_back({7,object,id,float(time)});return 1;
}static auto seekSwingVoice=seekMock;
static u64 jinWeaponObj(){return native;}
static bool place(u64 obj,const float*){calls.push_back({1,obj,0,0});return true;}
static void copyWeaponAudioContext(u64 source,u64 target){calls.push_back({2,source,target,0});}
static void vol(u64 obj,u64 dest,float v){calls.push_back({3,obj,dest,v});}static auto pVol=vol;
static void act(int action,u32 id,int ms,int curve){calls.push_back({5,id,(u64)ms,float(action+curve)});}
static auto pAct=act;
struct Posted {u32 id;void* cookie;void (*ended)(u32,const void*);};
static std::vector<Posted> voices;
static unsigned refuseNext=0;static bool synchronousEnd=false;
static u32 oPost(u32 ev,u64 obj,u32 flags,void*cb,void*cookie,u32,void*,u32){
 calls.push_back({4,obj,ev,0});
 if(refuseNext){--refuseNext;return 0;}
 if(refuse)return 0;
 if(!cb)return 123;
 if(flags!=1||!cookie)std::abort();
 const u32 id=static_cast<u32>(1000+voices.size());
 voices.push_back({id,cookie,reinterpret_cast<void(*)(u32,const void*)>(cb)});
 if(synchronousEnd)voices.back().ended(1,&cookie);
 return id;
}
static u32 setS[4][8]{};static int nSet[4]{};static SRWLOCK setLk=SRWLOCK_INIT;
@PICK@
@REFUSED@
static bool whooshLoud(bool h,bool r,bool w){return h||r||w;}
static std::atomic<u64> g_simTicks{100};
static std::atomic<int> g_vrKatanaDrawn{1};
namespace rigidst { static std::atomic<u64> bladeAt{100};static float guard[3]{},tip[3]{0,0,1}; }
struct GvPose {float q[4]{0,0,0,1},p[3]{};};
struct GvHand { unsigned poseValid=5;GvPose grip; };
static void relativeHand(GvHand&,int){}
struct Shared{unsigned poseSeq{},hostRecenterSeq=1,poseValid=1,inSeq{},inActive=1;int64_t inTime{};GvHand hand[2];GvPose head;};
static Shared shared,*S=&shared;
template<class F>bool gvRead(unsigned*,F f){f();return true;}
namespace fp { static std::atomic<int>rigKind{655}; static std::atomic<u64>rigEpoch{1}; }
namespace cbt{
 static int swingAsk=0;static float speed=0;static bool tracking=true;
 static u64 qpcMs(){return clockNow;}
 static std::atomic<u64> physicalStroke{500};static struct{bool heavyReady(){return false;}}intent;
 static bool rawMode=false;struct XTip{float p[3];u64 ms;float hp[3];};
 static XTip xt[64]{};static int xtW{},xtN{};static u64 xtAt{},trainingAxisEpoch{};
 static float trainingAxisXR[3]{};static u32 xtOrigin{};static bool xtOriginKnown{};
 @XT@
 static bool xtMotion(u64 now,float window,float &net,float &path,float &avg){
  if(rawMode)return fromTipHistory(now,window,net,path,avg);
  if(now!=clockNow||window!=24.f)std::abort();
  net=speed*2.4f;path=net*1.1f;avg=speed*1.1f;return tracking;
 }
}
static struct{int xr=4;} g_cfg;static bool g_playFlat=false;static std::atomic<int> g_flatRender{0};
namespace fp{static bool activeNow=true;static std::atomic<bool> armsReady{true};static struct{int hand;}armsD[2]={{536},{561}};}
namespace vrin{static bool manualThird(){return false;}static std::atomic<bool> bowHeld{false};}
namespace aud{static int ownerJoint=591;static int jinJointOf(u64 obj){return obj==native?ownerJoint:-1;}}
namespace emitterTest {
 using u8=unsigned char;
 namespace fp{using ::fp::armsD;static u8 actor[2]{};static u8 *node=actor;}
 namespace aud{
 @EMITTER@
 }
 @SELECT@
}
static bool ours(u64 obj){return obj==OBJ_SHEATH||obj==OBJ_SW[0]||obj==OBJ_SW[1];}
static bool sheathedSwordJoint(int j,bool bow){return j==591||j==592||(j==637&&!bow);}
static std::atomic<int>g_cineCur{0};static std::atomic<u64>nativeLightAt{0};
@NATIVE@
@VOLFNS@
@VOICE@
@TICK@
@SWING@
@DISPATCH@
namespace ksnd {using ::onsetWhoosh;using ::onsetSpeed;using ::minTravelCm;using ::dispatchSwingSound;}
namespace ksnd { @CONTROLLER@ }
namespace atk { enum { E_SWING=1 }; }
static std::atomic<u64>g_drawnAt{0};static std::atomic<int>g_onSheathNow{0};
static bool drawQuiet(u64,u64,bool stowed){return stowed;}
static void gameAudioStep(int ev){
 float guardW[3]{},tipW[3]{0,1,0};
 @GAMESTEP@
}
static u32 gamePost(u32 ev,u64 obj){u32 n=0;void *ext=nullptr;
@HIDDEN@
 return oPost(ev,obj,0,nullptr,nullptr,0,nullptr,0);
}
static bool find(int kind,u64 obj,u64 par=0,float v=0){
 return std::any_of(calls.begin(),calls.end(),[&](const auto &c){return c.kind==kind&&c.object==obj&&c.par==par&&std::fabs(c.f-v)<.0001f;});
}
static size_t count(int kind){return std::count_if(calls.begin(),calls.end(),[&](const auto&c){return c.kind==kind;});}
static unsigned checks=0;
static void check(bool b,const char*m){++checks;if(!b){std::fprintf(stderr,"FAIL %s\n",m);std::exit(1);}}
int wmain(int argc,wchar_t**argv){
 if(argc!=6)return 2;
 const float gripAxes[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
 // These fixtures normally use a katana pointed down the grip forward axis.
 @FITINIT@

 const wchar_t*ini=argv[1];float lightExpected=(float)_wtof(argv[2]),heavyExpected=(float)_wtof(argv[3]);int draw=_wtoi(argv[4]);native=_wtoi(argv[5])?700:0;
 {
  namespace et=emitterTest;
  et::aud::noteJin(101,637,et::fp::node);
  clockNow+=20;et::aud::noteJin(102,637,et::fp::node);
  check(et::jinWeaponObj()==102,"prefer current emitter on the same joint");
  ++et::fp::node;check(!et::jinWeaponObj(),"actor replacement retires stale context");
  for(unsigned i=0;i<90;++i){++clockNow;et::aud::noteJin(200+i,561,et::fp::node);}
  check(et::jinWeaponObj()==289,"emitter table stays live after more than 32 replacements");
  clockNow+=1600;check(!et::jinWeaponObj(),"expired native object cannot mute fresh draws");
 }
 auto narrow=[](const wchar_t*s){std::wstring t(s);return std::string(t.begin(),t.end());};
 // Persistence uses the same byte-level patcher that backs the launcher's Save action.
 const auto patch=ini::patch("[gotvr]\r\nsound_v=1\r\nunrelated=unchanged\r\n",
   {{"sound_swing_gain",narrow(argv[2])},{"sound_swing_heavy_volume",narrow(argv[3])},
    {"sword_draw_sheathe_volume_percent",narrow(argv[4])}});
 check(patch.ok && patch.text.find("unrelated=unchanged")!=std::string::npos,"launcher preserves neighboring entries");
 {std::ofstream out(std::filesystem::path(ini),std::ios::binary);out<<patch.text;}
 wchar_t w[32],b[32];@MIGRATE@
 @LIGHTREAD@
 @LIGHTGAIN@
 @HEAVYREAD@
 @DRAWREAD@
 check(std::fabs(lightExpected-swingGain)<.0001f && std::fabs(heavyExpected-heavyVol)<.0001f &&
       std::fabs(draw*.01f-drawSheathGain)<.0001f,"real legacy migration and INI reader preserve launcher volume");
 float at[]{1,2,3};
 g_muteJinUntil=clockNow+1800;g_autoSheatheWin=clockNow+1800;
 if(native){check(!gamePost(11,native)&&!gamePost(12,native)&&!gamePost(99,native),"hidden native draws/put-aways remain muted on Jin");}
 check(gamePost(99,222)==123,"unrelated game audio is audible");calls.clear();
 swordTick(sword::S_SHEATHED,0,at);swordTick(sword::S_DRAWING,3,at);
 const u64 drawObj=(draw==100 && native)?native:OBJ_SHEATH;
 const bool original=draw==100 && native;
 check(draw?find(4,drawObj,11):!count(4),"physical draw uses selected emitter, zero sends nothing");
 check(!native||!find(3,native,~0ull,draw*.01f),"the slider never alters Jin's shared game-object volume");
 if(draw && !original){check(find(3,OBJ_SHEATH,~0ull,draw*.01f),"private sheath receives requested volume");if(native)check(find(2,native,OBJ_SHEATH),"private sheath inherits native context");}
 check((g_ourSndObj.load()!=0)==original,"only original full-volume native playback opens its own short emitter exception");
 swordTick(sword::S_DRAWN,40,at);calls.clear();clockNow+=200;
 swordTick(sword::S_SHEATHING,20,at);
 check(draw?find(4,drawObj,12):!count(4),"physical sheathe matches the draw route");
 if(native)check(!gamePost(12,native),"even a concurrently running physical event cannot unmute a hidden game post");
 if(original){
   swordTick(sword::S_SHEATHED,0,at);const u64 old=native;native=0;calls.clear();clockNow+=30;
   swordTick(sword::S_DRAWING,4,at);
   check(find(4,OBJ_SHEATH,11) && !g_ourSndUntil && !g_ourSndObj,"fallback draw releases the old hidden native emitter");
   calls.clear();clockNow+=30;swordTick(sword::S_DRAWING,8,at);
   check(!find(1,old),"fallback draw never moves the prior native weapon emitter");native=old;
   swordTick(sword::S_DRAWN,40,at);calls.clear();clockNow+=120;
   swordTick(sword::S_SHEATHING,40,at);swordTick(sword::S_SHEATHED,0,at);
   check(count(4)==1&&find(4,old,12),"frame gap at sheathe completion posts once");
   calls.clear();clockNow+=120;refuseNext=1;
   swordTick(sword::S_DRAWING,0,at);swordTick(sword::S_DRAWN,40,at);
   check(count(4)==2&&find(4,old,11)&&find(4,OBJ_SHEATH,11)&&find(6,OBJ_SHEATH)&&!g_ourSndObj,
         "rejected native emitter retries the private listener and closes the exception");
   calls.clear();clockNow+=120;
   swordTick(sword::S_SHEATHED,0,at);swordTick(sword::S_DRAWING,2,at);swordTick(sword::S_DRAWN,40,at);
   check(count(4)==2&&!count(5),"instant sheathe rings out independently of the next draw");
 }
 calls.clear();clockNow+=1000;
 const bool l=swing(9,false,at,60,true);
 check(l==(lightExpected>0) && (l?count(4)==1:count(4)==0),"light mute prevents posting, positive gain posts");
 if(l)check(find(3,OBJ_WHOOSH[0],~0ull,lightExpected)||find(3,OBJ_WHOOSH[1],~0ull,lightExpected),"full-speed light gain");
 calls.clear();clockNow+=1000;
 const bool h=swing(2,true,at,5,true);
 check(h==(heavyExpected>0) && (h?count(4)==1:count(4)==0),"heavy mute prevents posting, positive gain posts");
 if(h)check(find(3,OBJ_WHOOSH[0],~0ull,heavyExpected*speedBlend(2.f,5.f))||find(3,OBJ_WHOOSH[1],~0ull,heavyExpected*speedBlend(2.f,5.f)),"heavy onset uses swing speed and its own slider");
 auto sample=[&](float speed,unsigned step){
  clockNow+=step;++g_simTicks;rigidst::bladeAt=g_simTicks.load();cbt::speed=speed;liveSwingTick();
 };
 for(bool heavy:{false,true}){
  const float cap=heavy?heavyExpected:lightExpected;
  if(cap<=0)continue;
  for(int hz:{30,45,72,90,120}){
   clockNow+=1000;calls.clear();
   check(swing(2.5f,heavy,at,40,true),"physical swing starts");
   const auto voice=voices.back();const u64 obj=OBJ_WHOOSH[swingVoice.slot];const auto started=clockNow;
   check(find(6,obj) && (!native || find(2,native,obj)),"new stroke has current listeners and native weapon context");
   auto track=[&](float speed,unsigned duration){
    const unsigned ms=(unsigned)std::lround(1000.0/hz);
    for(unsigned t=0;t<duration;){const auto step=std::min(ms,duration-t);sample(speed,step);t+=step;}
   };
   const float initial=swingVoice.gain;
   track(5.f,96);
   const float fast=swingVoice.gain;
   check(fast>initial && fast>.99f*cap && fast<=cap && count(4)==1,"same one-shot grows to its slider at full speed");
   track(1.f,84);
   check(swingVoice.playing==voice.id && swingVoice.gain<fast*.24f && swingVoice.gain>0,"same playing ID gets quieter before stop");
   if(!heavy){
    const auto beforeReacceleration=swingVoice.gain;
    track(4,50);
    std::printf("tail gain %d Hz, before %.4f after %.4f on the same playing ID\n",hz,beforeReacceleration,swingVoice.gain);
    if(@FITTED@)check(swingVoice.gain<=beforeReacceleration+.0001f,"late change of direction cannot cause a second audible attack on the same voice");
   }
   const auto quietAt=clockNow;
   track(0,90);
   check(!swingVoice.playing && find(5,voice.id,30,4) && clockNow-quietAt==90,"stopped motion schedules a short audible fade");
   track(5,50);check(count(4)==1,"a faded sample never restarts when hand moves");
   check(!find(3,OBJ_SW[0],~0ull,1)&&!find(3,OBJ_SW[1],~0ull,1),"no hit or audition fallback receives a swing update");
   check(std::all_of(calls.begin(),calls.end(),[&](const auto &c){return c.kind!=3||c.object==obj;}),"every gain update stays on the same private swing emitter");
   check(clockNow>started,"time advanced");
  }
  check(swing(5,heavy,at,50,true),"next swing has its own voice");const auto first=voices.back();
  clockNow+=10;check(swing(4,heavy,at,50,true),"back-to-back swing accepted");const auto second=voices.back();
  check(find(5,first.id,25,4),"replaced voice fades by its own playing ID");
  clockNow+=10;check(swing(5,heavy,at,50,true),"same object reused after a second swing");const auto third=voices.back();
  first.ended(1,&first.cookie);sample(4,11);check(swingVoice.playing==third.id,"late end callback cannot affect slot reuse");
  third.ended(1,&third.cookie);calls.clear();sample(5,11);check(!swingVoice.playing&&calls.empty(),"natural end releases updates without touching another sound");
  clockNow+=10;check(swing(5,heavy,at,50,true),"tracking loss fixture starts");const auto lost=voices.back();
  cbt::tracking=false;sample(0,10);cbt::tracking=true;check(find(5,lost.id,32,4)&&!swingVoice.playing,"tracking loss fades promptly");
  clockNow+=10;check(swing(5,heavy,at,50,true),"sheath fixture starts");const auto stowed=voices.back();
  g_vrKatanaDrawn=0;sample(0,10);g_vrKatanaDrawn=1;check(find(5,stowed.id,32,4)&&!swingVoice.playing,"putting away the blade fades only its whoosh");
  check(swing(5,heavy,at,50,true),"menu transition starts in gameplay");const auto menu=voices.back();
  g_flatRender=1;sample(0,10);g_flatRender=0;check(find(5,menu.id,32,4)&&!swingVoice.playing,"menu transition releases swing immediately");
  synchronousEnd=true;clockNow+=10;check(swing(5,heavy,at,50,true),"instantaneous event accepted");
  synchronousEnd=false;calls.clear();sample(4,10);check(!swingVoice.playing&&calls.empty(),"end during PostEvent cannot resurrect a finished sound");
  clockNow+=10;check(swing(5,heavy,at,50,true),"stalled game fixture starts");const auto stall=voices.back();
  sample(4,250);check(!swingVoice.playing&&find(5,stall.id,32,4),"late game tick never revives an old swing");
  refuseNext=1;clockNow+=10;check(swing(5,heavy,at,50,true)&&swingVoice.playing==voices.back().id,"refused post retries on the second object");
  refuseNext=2;clockNow+=10;check(!swing(5,heavy,at,50,true)&&!swingVoice.playing,"two refusals leave no phantom voice");
 }
 if(lightExpected>0) {
  clockNow+=1000;calls.clear();
  const auto before=nSwing.load();
  auto route=[&](bool onset,bool recognized,u64 stroke,float sp,float travel) {
   if(@QUALIFIED@)return dispatchSwingSound(true,recognized,false,stroke,sp,sp,at,travel,8000+stroke,false);
   return dispatchSwingSound(onset,recognized,false,stroke,sp,sp,at,travel);
  };
  check(route(true,true,10,5,50) && count(4)==1,"same frame onset and rumble post one authored event");
  const auto first=voices.back();
  sample(5,20);
  check(route(false,true,11,5,50) && count(4)==2 && voices.back().id!=first.id,"new stroke inside 400 ms always gets a new event");
  const auto next=swingVoice.playing;
  check(swingVoice.gain+swingTails[1-swingVoice.slot].remaining(clockNow)<=lightExpected+.0001f,"overlapping full-power change respects light gain ceiling at replacement");
  if(!@BEFORE@){
   float privateBus[2]{};unsigned starts=0;
   for(const auto &c:calls)for(int slot=0;slot<2;++slot)if(c.object==OBJ_WHOOSH[slot]){
    if(c.kind==3)privateBus[slot]=c.f;
    if(c.kind==4 && ++starts==2)
     check(privateBus[slot]>=.49f*lightExpected && privateBus[0]+privateBus[1]<=lightExpected+.0001f,
           "the actual Wwise calls give a retrigger nonzero headroom before it starts");
   }
  }
  for(int ms=0;ms<30;++ms){
   sample(8,1);
   check(swingVoice.playing==next && swingVoice.sentGain+swingTails[1-swingVoice.slot].remaining(clockNow)<=lightExpected+.001f,"two live voices stay within slider during crossfade");
  }
  clockNow+=1000;calls.clear();
  check(route(true,false,12,2.9f,25),"quiet early onset posts");
  const auto early=voices.back();sample(5,20);
  check(route(false,true,12,5,50) && count(4)==1 && swingVoice.playing==early.id,"recognition uses matching live quiet onset exactly once");
  sample(5,20);
  check(route(false,true,13,5,50) && count(4)==2,"following distinct stroke never borrows a previous confirmation");
  clockNow+=1000;calls.clear();
  check(route(true,false,14,5,50),"onset starts for completed-voice case");const auto ended=voices.back();
  ended.ended(1,&ended.cookie);clockNow+=16;
  check(route(false,true,14,5,50) && count(4)==(@QUALIFIED@?1u:2u),"a repeated report for a verified pass cannot restart its completed sound");
  clockNow+=1000;calls.clear();
  check(route(true,false,15,2.9f,25),"another early onset");clockNow+=16;
  check(route(false,true,16,5,50) && count(4)==2,"a different stroke cannot borrow a provisional onset");
  clockNow+=1000;calls.clear();
  refuseNext=2;const auto nOld=nSwing.load();
  check(!route(true,false,17,2.9f,25) && nSwing.load()==nOld,"two failed posts count zero played sounds");
  clockNow+=16;
  check(route(true,false,17,2.9f,25) && nSwing.load()==nOld+1,"failed post does not consume the next quiet onset's cooldown");
  check(nSwing.load()-before==(@QUALIFIED@?8u:9u),"sound counters match actual successful posts across the routed sequence");
  const u32 stockLight[]={0x3fc489ed,0x54729ff4,0x8b26d5fd,0x703e4048,0x853e5023,0x43f6252c,0x46410a8d,0xdd32780e};
  std::copy(stockLight,stockLight+8,setS[0]); nSet[0]=8;
  for(int hz:{45,72,90,120}){
   clockNow+=1200;cbt::xtDiscard();cbt::rawMode=true;++S->hostRecenterSeq;calls.clear();
   const auto origin=clockNow;
   int packetEvery=1; bool skipPalette=false;
   auto publish=[&](int frame,int ev){
    clockNow=origin+static_cast<u64>(std::lround(frame*1000.0/hz));
    if(frame%packetEvery==0)S->inTime=static_cast<int64_t>(clockNow*1000000);
    cbt::xtPush();++g_simTicks;if(!skipPalette)rigidst::bladeAt=g_simTicks.load();liveSwingTick();gameAudioStep(ev);
   };
   auto pose=[&](double angle,int frame,int ev){
    auto &h=S->hand[1];h.grip.q[0]=static_cast<float>(std::sin(angle*.5));h.grip.q[3]=static_cast<float>(std::cos(angle*.5));
    publish(frame,ev);
   };
   int i=0;for(;i<hz/4;++i)pose(-.35,i,0);
   const int half=static_cast<int>(std::lround(hz*.12));
   for(int leg=0;leg<8;++leg)for(int j=1;j<=half;++j) {
     const double x=static_cast<double>(j)/half;
     const double angle=leg%2 ? .35-.7*x : -.35+.7*x;
     pose(angle,i++,0);
   }
   const auto events=count(4);
   size_t playable=0,zero=0;float privateGain[2]{},lowest=1e6f;
   for(const auto &c:calls)for(int slot=0;slot<2;++slot)if(c.object==OBJ_WHOOSH[slot]){
     if(c.kind==3)privateGain[slot]=c.f;
     else if(c.kind==4){if(c.par==(@QUALIFIED@?0x8481183bu:0xdd32780eu))++playable;if(privateGain[slot]<.0001f)++zero;lowest=std::min(lowest,privateGain[slot]);}
   }
   std::printf("fixed wrist %d Hz: 8 alternating passes, %zu posts, %zu verified light, %zu zero-gain; min gain %.4f\n",hz,events,playable,zero,lowest);
   if(!@BEFORE@)check(events==8&&playable==8&&!zero&&lowest>0,"one audible authored light per angular wrist pass");
   for(int k=0;k<hz/2;++k)pose(-.35+(k%2?.012:-.012),i++,0);
   check(count(4)==events,"subthreshold jitter at rest produces no whoosh");
   if(!@BEFORE@){
    g_onSheathNow=1;
    for(int k=0;k<hz/2;++k)pose(std::sin(k*.35)*.8,i++,k%3==0);
    g_onSheathNow=0;
    check(count(4)==events,"hidden draw/sheath rejects sounds even if attack input arrives");
   }
   S->hostRecenterSeq++;cbt::xtDiscard();
   for(int k=0;k<hz/3;++k)pose(-.35,i++,0);
   calls.clear();
   for(int leg=0;leg<8;++leg){++cbt::physicalStroke;
    for(int j=1;j<=half;++j){
     const double angle=(leg%2?1:-1)*(.35-.7*j/half);
     const int first=std::max(1,half/5);
     pose(angle,i++,j==first||j==first+1?atk::E_SWING:0);
    }
   }
   std::printf("fixed wrist %d Hz, eight passes with early+duplicate game recognitions: %zu posts\n",hz,count(4));
   if(!@BEFORE@)check(count(4)==8,"early and duplicate game reports do not mask or multiply real passes");
   ++S->hostRecenterSeq;cbt::xtDiscard();
   for(int k=0;k<hz/3;++k)pose(0,i++,0);
   calls.clear();
   for(int leg=0;leg<8;++leg)for(int j=1;j<=half;++j) {
    S->hand[1].grip.p[1]=(leg%2 ? 1.f-j/static_cast<float>(half) : j/static_cast<float>(half))*.48f;
    pose(0,i++,0);
   }
   std::printf("translating hand %d Hz: eight vertical passes, %zu posts\n",hz,count(4));
   if(!@BEFORE@)check(count(4)==8,"eight straight vertical hand movements give eight swings");
   S->hand[1].grip.p[1]=0.f;
   auto quiet=[&](){
    ++S->hostRecenterSeq;cbt::xtDiscard();S->hand[1]=GvHand{};S->head=GvPose{};
    for(int k=0;k<hz/3;++k)pose(0,i++,0);
    calls.clear();
   };
   auto reg=[&](){++cbt::physicalStroke;return atk::E_SWING;};
   // Count actual audio posts while following a connected tip path. Combat can
   // report several notifications during the same audible cut.
   struct Waypoint { float x,y,seconds; };
   auto trace=[&](std::initializer_list<Waypoint> points) {
    quiet();
    for(const auto &end:points) {
     const float x=S->hand[1].grip.p[0],y=S->hand[1].grip.p[1];
     const int frames=std::max(1,int(std::lround(hz*end.seconds)));
     for(int k=1;k<=frames;++k) {
      const float t=k/float(frames);
      S->hand[1].grip.p[0]=x+(end.x-x)*t;
      S->hand[1].grip.p[1]=y+(end.y-y)*t;
      publish(i++,k%3==0?reg():0);
     }
    }
    return count(4);
   };
   check(trace({{0,.60f,.15f},{.39f,.39f,.11f},{.74f,.26f,.11f}})==1,
         "changing direction mid-cut without returning along it plays one sound");
   check(trace({{.76f,0,.12f},{.78f,.19f,.07f},{.99f,-.11f,.085f}})==1,
         "a sideways wrist correction and follow-through during a forward slash share one voice");
   check(trace({{.32f,0,.105f},{.01f,.02f,.105f}})==2,
         "a deliberate short return still plays after a short incoming cut");
   quiet();
   const int arcFrames=int(std::lround(.34*hz));
   for(int leg=0;leg<2;++leg)for(int k=1;k<=arcFrames;++k){
    const double t=double(k)/arcFrames;
    pose(3.4*(leg?1.-t:t),i++,0);
   }
   check(count(4)==2,"a long curved slash followed by a real curved return has two voices");
   check(trace({{.57f,0,.16f},{.58f,.006f,.15f},{1.f,.06f,.14f}})==1,
         "a brief near-stop followed by the rest of the cut stays one sound");
   check(trace({{.57f,0,.16f},{.64f,.012f,.4f},{1.05f,.08f,.14f}})==1,
         "slow forward progress lasting longer than the rest timeout is still one cut");
   check(trace({{.5f,0,.12f},{.56f,.04f,.13f},{.51f,.07f,.07f},
                {.85f,.35f,.10f},{1.03f,.44f,.06f}})==1,
         "a short backward adjustment at the speed minimum stays one sound");
   check(trace({{.57f,0,.16f},{.02f,.22f,.16f}})==2,
         "a deliberate diagonal return cut still gets its own sound");
   check(trace({{.57f,0,.16f},{.57f,0,.36f},{1.05f,.03f,.14f}})==2,
         "two same-direction cuts separated by rest get separate sounds");
   quiet();
   for(int k=0;k<int(hz*.40);++k){
    const float t=k/float(hz);
    S->hand[1].grip.p[1]+=(t>.15f && t<.25f ? .7f:3.7f)/hz;
    publish(i++,k%3==0?reg():0);
   }
   std::printf("nonuniform single slash %d Hz: %zu post(s)\n",hz,count(4));
   if(@FRESHXR@)check(count(4)==1,"one uninterrupted cut with a 100 ms slower middle stays one sound");
   for(int loss=0;loss<3;++loss){
    quiet();
    const int frames=int(std::lround(.55*hz));
    for(int j=1;j<=frames;++j){
     const double t=j/double(frames),seconds=j/double(hz);
     const double a=3.45*(1.-std::pow(1.-t,1.6));
     const bool gap=seconds>.14 && seconds<.23;
     if(loss==1 && gap){++i;continue;}
     S->hand[1].poseValid=loss==2 && gap ? 1:5;
     pose(a,i++,0);
    }
    std::printf("one progressively slowing stroke %d Hz, interruption %d: %zu posts\n",hz,loss,count(4));
    if(@GAPOWNERSHIP@)check(count(4)==1,"a slowing stroke retains one physical sound through a short tracking interruption");
   }
   for(int longGap=0;longGap<2;++longGap){
    quiet();
    const int leg=std::max(4,int(std::lround(.17*hz)));
    for(int k=1;k<=leg;++k)pose(1.4*k/leg,i++,0);
    i+=int(std::lround((longGap?.34:.09)*hz));
    if(longGap){
     for(int k=0;k<=leg;++k)pose(1.4*k/leg,i++,0);
    }else{
     for(int k=0;k<=leg;++k)pose(1.4*(1.-k/double(leg)),i++,0);
    }
    if(@GAPOWNERSHIP@)check(count(4)==2,"a genuine reversal after a short loss or a new stroke after a long loss remains audible");
   }
   for(int variant=0;variant<3;++variant){
    quiet();
    packetEvery=variant==2 && hz>=90?3:1;
    skipPalette=variant==2;
    while(i%packetEvery)pose(0,i++,0);
    const int duration=int(std::round(hz*(variant==1?.58:.43)));
    float peak=0;int live=0;
    for(int k=0;k<=duration*4;++k){
     if(i%packetEvery==0){
      const double t=6.283185307179586*k/duration;
      S->hand[1].grip.p[0]=float(.065*std::sin(t));
      S->hand[1].grip.p[1]=float(.29*(1.-std::cos(t)));
     }
     publish(i++,0);
     if(swingVoice.playing){peak=std::max(peak,swingVoice.sentGain);++live;}
    }
    std::printf("rounded passes %d Hz case %d: %zu/8, light voice alive %d ticks, peak %.3f, sought %zu\n",hz,variant,count(4),live,peak,count(7));
    if(@FRESHXR@){
     check(count(4)==8,"eight rounded deliberate strokes play once each");
     check(count(7)==8 && peak>0,"accepted stock voice starts after quiet lead exactly once");
     if(variant==2)check(live>duration,"live hand motion sustains light sound through gaps in the rendered sword palette");
    }
    packetEvery=1;skipPalette=false;
   }
   quiet();
   for(int k=0;k<hz;++k)pose((k%4<2?.08:-.08),i++,k%2?0:reg());
   const auto tiny=count(4);if(@QUALIFIED@)check(tiny==0,"rapid 9 degree wrist adjustments cannot become light sounds under changing combat IDs");
   quiet();
   for(int k=0;k<hz/3;++k)pose(3.4*(k+1)/(hz/3),i++,reg());
   const auto arc=count(4);if(@QUALIFIED@)check(arc==1,"one uninterrupted 195-degree slash stays one voice across late/different recognition IDs");
   const auto recoverSteps=hz*2;
   for(int k=0;k<recoverSteps;++k)pose(3.4*(1.-(k+1.)/recoverSteps),i++,k%3==0?reg():0);
   const auto slow=count(4)-arc;if(@QUALIFIED@)check(slow==0,"slow return to ready cannot play an extra whoosh");
   quiet();
   for(int k=0;k<hz/2;++k){
    const double angle=2.*(k+1)/(hz/2);
    auto &h=S->hand[1];h.grip.q[1]=S->head.q[1]=std::sin(angle*.5);h.grip.q[3]=S->head.q[3]=std::cos(angle*.5);
    S->head.p[0]=.9f*static_cast<float>(k)/hz;
    h.grip.p[0]=S->head.p[0]+.21f*std::cos(angle);h.grip.p[2]=-.21f*std::sin(angle);
    publish(i++,k%2?0:reg());
   }
   const auto turn=count(4);if(@QUALIFIED@)check(turn==0,"a rigid sword carried while turning and walking makes no sound");
   quiet();
   for(int k=0;k<hz/2;++k){S->hand[1].grip.p[0]=k%3==1?1.26f:0.f;pose(0,i++,reg());}
   const auto jumps=count(4);if(@QUALIFIED@)check(jumps==0,"outward and returning tracking jumps reject the whole sample");
   quiet();S->hand[1].poseValid=1;
   for(int k=0;k<hz/2;++k)pose(std::sin(k*.45)*1.2,i++,reg());
   const auto lost=count(4);if(@QUALIFIED@)check(lost==0,"valid but untracked hand cannot issue sound");
   S->hand[1].poseValid=5;S->head=GvPose{};
   std::printf("physical gates %d Hz: small %zu, long arc %zu, slow recovery %zu, body turn %zu, jumps %zu, inferred %zu\n",hz,tiny,arc,slow,turn,jumps,lost);
   // The last owner session logged an 11-degree difference between the calibrated rail
   // and the alternative joint rail. This replays the saved fit, not an unrecorded pose.
   quiet();
   @OWNERFIT@
   const int ownerLeg=std::max(4,int(std::lround(hz*.14)));
   for(int leg=0;leg<4;++leg)for(int k=1;k<=ownerLeg;++k){
     auto &h=S->hand[1];const double t=k/double(ownerLeg),angle=1.18*(leg%2?1.-t:t);
     h.grip.q[0]=0;h.grip.q[1]=.258819f*std::sin(angle*.5);
     h.grip.q[2]=-.965926f*std::sin(angle*.5);h.grip.q[3]=std::cos(angle*.5);
     publish(i++,0);
   }
   std::printf("saved grip rotation %d Hz: %zu/4 wrist cuts\n",hz,count(4));
   if(@FITTED@)check(count(4)==4,"real saved adult grip can turn about an oblique wrist axis");
   @FITINIT@
   const auto longPass=trace({{.56f,0,.35f}});
   const auto drift=trace({{.56f,0,.65f}});
   std::printf("committed travel %d Hz: moderate %zu slow reposition %zu\n",hz,longPass,drift);
   if(@FITTED@)check(longPass==1 && drift==0,"a full moderate slash qualifies while slowly returning to ready stays silent");
   // A single stale predicted timestamp halfway through a long cut must not
   // grant the remainder of the very same cut a new serial number.
   quiet();
   for(int k=0;k<=hz/3;++k){
     S->hand[1].grip.p[0]=1.55f*k/float(hz/3);
     if(k==hz/6){
        clockNow=origin+static_cast<u64>(std::lround(i*1000.0/hz));S->inTime-=23000000;gameAudioStep(0);++i;
     } else publish(i++,0);
   }
   std::printf("out-of-order tracking %d Hz: %zu posts\n",hz,count(4));
   if(@FITTED@)check(count(4)==1,"an older pose delivered mid-slash cannot replay its remaining half");
   for(int support=0;support<=1;++support){
    auto fit=[&](bool across){
      @FITBODY@
    };
    quiet();fit(true);
    // Local blade along +X; a Z-axis wrist cut moves the model, rolling about X does not.
    auto alternate=[&](bool zAxis){
      const auto start=count(4);
      const int frames=std::max(4,int(std::lround(hz*.15)));
      for(int leg=0;leg<4;++leg)for(int k=1;k<=frames;++k){
        const double t=k/double(frames),angle=1.1*(leg%2?1.-t:t);
        auto &h=S->hand[1];h.grip.q[0]=zAxis?0:std::sin(.5*angle);
        h.grip.q[2]=zAxis?std::sin(.5*angle):0;h.grip.q[3]=std::cos(.5*angle);
        publish(i++,k%3?0:reg());
      }
      return count(4)-start;
    };
    const auto cuts=alternate(true);quiet();const auto rolls=alternate(false);
    std::printf("fitted sword axis %d Hz, support %d: %zu/4 true cuts, %zu/0 axial rolls\n",hz,support,cuts,rolls);
    if(@FITTED@)check(cuts==4 && rolls==0,"only movement of the actual fitted blade can create swing sounds");
    quiet();fit(false);
   }
   cbt::rawMode=false;
  }
  const u32 installedList[]={0x3fc489ed,0x54729ff4,0x8b26d5fd,0x703e4048,0x853e5023,0x43f6252c,0x46410a8d,0xdd32780e};
  std::memcpy(setS[0],installedList,sizeof installedList);nSet[0]=8;
  clockNow+=200;refuseNext=2;calls.clear();
  check(!swing(6,false,at,55,true),"two rejected private posts give no phantom swing");
  clockNow+=120;calls.clear();
  check(swing(6,false,at,55,true) && find(4,OBJ_WHOOSH[swingVoice.slot],0x8481183bu),
        "after transient refusals the next real stroke still posts the isolated stock light container");
  nSet[0]=0;
  if(@FRESHXR@){
   clockNow+=1000;calls.clear();const u64 baseline=900000;
   noteNativeLight(0xdd32780e,native,0);noteNativeLight(0x12345678,native,12);
   noteNativeLight(0xdd32780e,981,12);g_cineCur=1;noteNativeLight(0x8481183b,native,52);g_cineCur=0;
   check(!claimNativeLight(clockNow),"unknown actors, rejected sounds, cutscenes and other events cannot cover a physical swing");
   if(native){
    aud::ownerJoint=fp::armsD[1].hand;
    noteNativeLight(0x8481183b,native,14);
    const auto earlier=count(4);
    check(dispatchSwingSound(true,true,false,99,4,4,at,55,baseline-1,true)&&count(4)==earlier,
          "a native primary on Jin's resolved sword hand supplies exactly one sound");
    clockNow+=100;aud::ownerJoint=fp::armsD[0].hand;noteNativeLight(0xdd32780e,native,14);
    check(!claimNativeLight(clockNow),"the other hand cannot cover the physical sword");
    aud::ownerJoint=fp::armsD[1].hand;fp::armsReady=false;noteNativeLight(0xdd32780e,native,14);fp::armsReady=true;
    check(!claimNativeLight(clockNow),"unresolved hand calibration cannot cover the physical sword");
    aud::ownerJoint=591;
    noteNativeLight(0xdd32780e,native,15);
    check(dispatchSwingSound(true,true,false,100,4,4,at,55,baseline,true)&&count(4)==0,"native attack first: reuse its accepted sword sound");
    clockNow+=100;
    check(dispatchSwingSound(true,true,false,101,4,4,at,55,baseline+1,true)&&count(4)==1,"the next independent stroke still plays");
    const auto privateId=voices.back().id;
    clockNow+=17;noteNativeLight(0x8481183b,native,777);liveSwingTick();
    check(!swingVoice.playing && !calls.empty() && calls.back().kind==5 && calls.back().object==privateId &&
       calls.back().par==10,"native attack second: retire only the mod's already-playing ID");
    noteNativeLight(0x8481183b,native,778);clockNow+=90;
    check(!claimNativeLight(clockNow),"old native notification cannot mask a later swing");
    clockNow+=500;
    check(dispatchSwingSound(true,true,false,102,4,4,at,55,baseline+2,true),"first of two fast physical swings plays");
    const auto oldVoice=voices.back();
    clockNow+=60;noteNativeLight(0x8481183b,native,779);
    if(oldVoice.ended)oldVoice.ended(1,&oldVoice.cookie);
    clockNow+=45;liveSwingTick();
    const auto posts=count(4);
    check(dispatchSwingSound(true,true,false,103,4,4,at,55,baseline+3,true)&&count(4)==posts+1,
      "a delayed native report for the preceding completed voice cannot consume a second physical cut");
   }
  }
 }
 if(h && @FRESHXR@){
  const u64 stroke=clockNow+1000, pass=10000000;
  clockNow+=1000;calls.clear();
  check(dispatchSwingSound(false,true,true,stroke,4,4,at,45),"recognized heavy can play with no audio pass");
  clockNow+=150;
  check(!dispatchSwingSound(false,true,true,stroke,4,4,at,45) && count(4)==1,
        "repeat recognition of one heavy cannot post another voice without an audio pass");
  check(!dispatchSwingSound(true,true,true,stroke,4,4,at,45,pass) && count(4)==1,
        "late audio pass cannot replay the already heard heavy");
  if(l)check(dispatchSwingSound(true,false,false,stroke,5,0,at,60,pass,true) && count(4)==2,
             "a later physical light still plays even if combat reports its previous heavy ID");
  check(dispatchSwingSound(false,true,true,stroke+1,4,4,at,45),"fresh recognized heavy has its own voice");
  check(dispatchSwingSound(false,true,true,0,4,4,at,45),"missing combat ID does not silence a legitimate heavy");
  check(dispatchSwingSound(false,true,true,0,4,4,at,45),"unknown IDs cannot identify two heavies as the same stroke");
  refuse=true;
  check(!dispatchSwingSound(false,true,true,stroke+2,4,4,at,45),"refused heavy posts cannot claim a stroke");
  refuse=false;
  check(dispatchSwingSound(false,true,true,stroke+2,4,4,at,45),"the same heavy may retry after a refused post");
 }
 std::printf("%u checks: light %.2f, heavy %.2f, draw %d percent, native weapon emitter %d\n",checks,lightExpected,heavyExpected,draw,native!=0);
}
'''
hidden=block('static u32 hPost(u32 ev,')
hidden=hidden[hidden.index('    if (g_cfg.xr == 4'):hidden.index('    const bool learnedGuard=')]
assert 'ksnd::liveSwingTick();' in s[s.index('static void tick() {   // game thread, after the'):s.index('    if(vrin::manualThird()){',s.index('static void tick() {   // game thread, after the'))]
for tag,value in {
 'FITTED':'true' if 'audioBladeFit.set(' in s else 'false',
 'OWNERFIT':'audioBladeFit.set(1,false,gripAxes,{-.975934f,-.118483f,.182216f},{-.975934f,-.118483f,.182216f});' if 'audioBladeFit.set(' in s else '',
 'FITINIT':'audioBladeFit.set(1,false,gripAxes,{-1,0,0},{-1,0,0});' if 'audioBladeFit.set(' in s else '',
 'FITBODY':('const sword_whoosh_motion::Point neutral{-1,0,0},side{0,1,0};'
            'const auto primary=across&&!support?side:neutral,steered=across?side:neutral;'
            'audioBladeFit.set(1,support && across,gripAxes,primary,steered);') if 'audioBladeFit.set(' in s else '(void)across;',
 'CONTROLLER':block('static sword_whoosh_motion::Pass controllerPass(') if 'controllerPass(' in s else '',
 'QUALIFIED':'true' if 'controllerPass(' in s else 'false',
 'GAPOWNERSHIP':'true' if a.source.resolve()==(root/'mod/src/gotvr.cpp').resolve() or 'tracker.pauseTracking()' in s else 'false',
 'FRESHXR':'true' if 'sampleTime=S->inTime' in s else 'false',
 'NATIVE':block('static void noteNativeLight(')+'\n'+block('static bool claimNativeLight(') if 'static void noteNativeLight(' in s else 'static void noteNativeLight(u32,u64,u32){} static bool claimNativeLight(u64){return false;}',
 'PICK':block('static u32 pickSet('),
 'REFUSED':block('static void refusedLight('),
 'XT':'\n'.join(block(n) for n in ('static void xtDiscard()','static bool xtCurrent()','static void xtPush()'))
     +'\n'+block('static bool xtMotion(').replace('static bool xtMotion(','static bool fromTipHistory(',1),
 'BEFORE': 'false' if 'static sword_whoosh_motion::Tracker bladeAudio;' in s else 'true',
 'GAMESTEP':s[s.rfind('            {',0,s.index('static sword_whoosh_motion::Tracker bladeAudio;')) if 'static sword_whoosh_motion::Tracker bladeAudio;' in s else s.index('            {   // 0.19.55 (owner:'):s.index('            if (ev & atk::E_SWING) cap::swingSeen();')],
 'VOLFNS':'\n'.join(block(n) for n in ('static bool onsetWhoosh(','static float speedBlend(','static float swingVol(','static float volFloor(','static bool realSwing(','static int snapSound(')),
 'VOICE':s[s.index('struct SwingVoice {'):s.index('static void copyWeaponAudioContext(u64 source,u64 target);')],
 'TICK':block('static void swordTick(int state,'),
 'EMITTER':s[s.index('static std::atomic<u64> jObj[32]'):s.index('static int jinJointOf(u64 id)')],
 'SELECT':block('static bool weaponJoint(int j)')+'\n'+block('static u64 jinWeaponObj()'),
 'SWING':block('static bool swing(float speedMs,'),
 'DISPATCH':block('static bool dispatchSwingSound('),
 'HIDDEN':hidden,'MIGRATE':block('if (GetPrivateProfileIntW(L"gotvr", L"sound_v", 0, ini) < 2)'),
 'LIGHTREAD':setting('L"sound_swing_gain"','GetPrivateProfileStringW(L"gotvr", L"sound_swing_gain", L"0.60"'),
 'LIGHTGAIN':setting('swingGain = fmaxf','swingSndCooldownMs'),
 'HEAVYREAD':setting('L"sound_swing_heavy_volume"','heavyVol = fmaxf'),
 'DRAWREAD':setting('sword_draw_sheathe_volume_percent','drawSheathGain=std::clamp'),
}.items():code=code.replace('@'+tag+'@',value)
out=a.output.resolve();out.mkdir(parents=True,exist_ok=True)
src=out/'actual.cpp';src.write_text(code);exe=out/'actual.exe'
compiler=a.compiler/'clang++.exe' if a.compiler.is_dir() else a.compiler
subprocess.run([str(compiler),'-std=c++17','-O2','-static','-municode','-I'+str(a.source.parent),'-I'+str(root/'mod/src'),'-I'+str(root/'launcher/src'),str(src),'-o',str(exe)],check=True)
for i,args in enumerate([('0','0',0,1),('0.30','0.75',100,1),('0.25','1.25',34,1),('3','2',100,0),('0','1',27,0),('0.7','0',0,0)]):
 subprocess.run([str(exe),str(out/f'case-{i}.ini'),*map(str,args)],check=True)
print('PASS Audio controls, native mute, isolated Wwise swing rise/fall/stop at 30/45/72/90/120 Hz, retrigger, tracking loss, and end callbacks.')

