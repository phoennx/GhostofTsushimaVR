// Drive the production gesture recognizer and game-thread consumer. Substitute
// only the native wipe boundary, effect delivery, and game/host inputs.
#include <atomic>
#include <cassert>
#include <cstdio>
#include <cstdarg>
#include <string>
#include <cstring>
#include <initializer_list>
#include "blade_blood.h"
#include "defense_recoil.h"
#include "wipe.h"
using u8=unsigned char;
using u32=uint32_t;
using u64=uint64_t;
using LONG=long;
using SRWLOCK=int;
#define SRWLOCK_INIT 0
void AcquireSRWLockShared(int*){} void ReleaseSRWLockShared(int*){}
void AcquireSRWLockExclusive(int*){} void ReleaseSRWLockExclusive(int*){}
u64 now=1000;
int thread=1;
u64 GetTickCount64(){return now;}
int GetCurrentThreadId(){return thread;}
std::atomic<int> t_tick{1},g_flatRender{0},g_freezeNow{0},g_zPhase{-1};
std::atomic<u32> g_renderEpoch{3},g_simTicks{1};
std::atomic<u64> g_drawnAt{1};
std::atomic<u64> g_stnBusyUntil{0},g_mythAnimUntil{0};
bool g_playFlat=false,activity=false;
bool activityBody(){return activity;}
u32 frameCtr(){return g_simTicks;}
struct{int xr=4;}g_cfg;
namespace game_layout{bool updated=true;}
namespace shade{bool active=true;bool gameplayNow(){return active;}}
namespace cbt{std::atomic<u64> g_defLast{0},g_touchHandAt{0};}
defense_recoil::Confirmations g_defenseConfirmations;
namespace vrin{
int pulses=0;bool third=false;bool manualThird(){return third;}
float amplitude=0;int duration=0;
void pulseHeld(int hand,float strength,int ms){assert(hand==1);amplitude=strength;duration=ms;++pulses;}
bool stickOverride=false;
bool actionStickBusy(u64){return stickOverride;}
std::atomic<int> bowHeld{0},thrHeld[2]{};
std::atomic<u64> guardButtonUntil{0};
}
namespace fbik{float dot3(const float*a,const float*b){return wipe::dot3(a,b);}
float len3f(const float*a){return wipe::len3(a);}}
namespace sword{constexpr int S_DRAWN=2;}
namespace katana_gadget{constexpr int handJoint=637,katanaSlot=7;}
struct GvHand{unsigned poseValid=21;float squeeze=1;};
struct Shared{int inSeq=0,inActive=1;LONG theaterRecenter=4;int64_t inTime=1000000000;GvHand hand[2];}shared,*S=&shared;
template<class F>bool gvRead(int*,F f){f();return true;}
alignas(16) u8 hero[32]{},blade[0x320]{},def[0x400]{};
template<class T>void store(u8 *base,size_t offset,T v){std::memcpy(base+offset,&v,sizeof v);}
static std::string journal;
void logf(const char* fmt,...){
    char line[1024];va_list ap;va_start(ap,fmt);std::vsnprintf(line,sizeof(line),fmt,ap);va_end(ap);
    journal+=line;journal+="\n";
}
namespace fp {
u8 *node=hero;u8*heroPtr(){return hero;}bool activeNow=true;
std::atomic<int> ridingNow{0},rigKind{655};std::atomic<u64> rigEpoch{7},wipeArmThrough{0};
struct Owner{u64 generation=7;bool matches(Owner b)const{return generation==b.generation;}};
Owner rigOwner(u8*,int){return {rigEpoch.load()};}
struct SwordPub{Owner owner;int state=2;bool onHilt=true,looseBlade=false,onSheath=false,twoHand=false;}publication;
int swordSnapshot(SwordPub&o){o=publication;return 0;}
struct{std::atomic<uintptr_t> entity{(uintptr_t)blade};bool onHand(u64){return true;}}katanaShared;
struct WipeArmSample{LONG sourceRecenter=-1;u8 *node=nullptr;u32 frame=0,epoch=0;u64 time=0,rig=0;float elbow[3]{},wrist[3]{},shoulder[3]{},steelGuard[3]{},steelTip[3]{};bool steelValid=false;wipe::Approach approach{};int64_t handTime=0;u64 simulation=0;};
WipeArmSample wipeArm;int wipeArmLock=0;
struct ArmPub{u32 sourceGripMask=3;int sourceRecenter=0;int64_t sourceTime=0;};
namespace frozen_render_pose{
u8 *katanaHero=hero;u64 katanaEpoch=7,katanaSeenTick=1;
struct{bool found=true;uintptr_t entity=(uintptr_t)blade;bool ok()const{return found;}}katanaSeen;
int socket=637;bool katanaStill(uintptr_t e,u8*h,int joint){return e==(uintptr_t)blade&&h==hero&&joint==socket;}
bool katanaRead(uintptr_t at,void*out,size_t n){if(!at)return false;std::memcpy(out,(void*)at,n);return true;}
}}
namespace swd{
u64 sceneSerial=1;int wipeOn=1;float g_wipeEnterCm=14,g_wipeLeaveCm=22,g_wipeCrossDeg=35;
struct{int state=2;bool onSheath=false;}sys;struct{bool releaseHome=true;float gripOff=.3f;}cfg;
namespace carry{struct{bool loose=false;}slide;}
bool twoHand=false,intentValid=true;int gripOk[]={1,1};float trigger[2]{};
struct{float x=0,y=0,z=0;}intentHands[2];float intentGripRotation[4]={0,0,0,1};
int sprayCount=0;
static void emitWipeSpray(uintptr_t actor,uintptr_t target){
    assert(actor==uintptr_t(hero) && target==uintptr_t(blade));
    ++sprayCount;
}
namespace native_wipe {
enum class Result { Unavailable, Clean, Changed, Unconfirmed };
struct Outcome {
    Result result=Result::Unavailable;
    bool flagKnown=false,wasDirty=false,wasVisible=false,flagCleared=false,spray=false,enabled=false;
};
// Script the response independently of renderer channels. A confirmed wipe
// consumes this item's stain, so another request sees a dry blade by default.
Outcome next;
static bool wet(uintptr_t target){
    assert(thread==t_tick && !g_freezeNow && g_zPhase<=0 && target==uintptr_t(blade));
    return next.result==Result::Changed && next.enabled;
}
int attempts=0,changes=0,spawnCalls=0;
bool attached=true;
static void stain(bool enabled=true){
    next={Result::Changed,true,true,true,true,false,enabled};
}
static bool spawn(uintptr_t target){
    assert(target==uintptr_t(blade));++spawnCalls;return attached;
}
template<class Spawn> static Outcome apply(uintptr_t target,Spawn fire){
    assert(thread==t_tick && !g_freezeNow && g_zPhase<=0 && target==uintptr_t(blade));
    ++attempts;
    auto out=next;
    if(out.result==Result::Changed){
        ++changes;
        if(out.enabled)out.spray=fire(target);
        next={Result::Clean,true};
    }
    return out;
}
}
#include "blade_clean_game.inc"
}

static void sample(float angle,float guardX,bool geometry=true,int64_t sourceTime=0,float wristZ=25.f){
    now+=10;++g_simTicks;S->inTime=sourceTime?sourceTime:int64_t(now*1000000);
    swd::intentGripRotation[1]=std::sin(angle*.5f);swd::intentGripRotation[3]=std::cos(angle*.5f);
    fp::ArmPub pose;pose.sourceTime=S->inTime;pose.sourceRecenter=S->theaterRecenter;
    auto& arm=fp::wipeArm;arm.sourceRecenter=pose.sourceRecenter;arm.node=hero;arm.frame=frameCtr();arm.simulation=g_simTicks;arm.time=now;arm.epoch=g_renderEpoch;arm.rig=fp::rigEpoch;
    arm.wrist[2]=wristZ;arm.shoulder[0]=-20;
    const float guard[]={guardX,0.f,0.f},tip[]={guardX+72,0.f,0.f};
    swd::cosmeticBladeGesture(pose,1,guard,tip,geometry,false);
}
static void fresh(){
    fp::frozen_render_pose::katanaSeenTick=g_simTicks;
    swd::drainCosmeticBladeGesture();
}
static void flick(){
    for(int i=0;i<35;++i)sample(0,-200);
    for(int i=1;i<=6 && !swd::pendingBladeCleanReady;++i)sample(i*.12f,-200);
    for(int i=0;i<12 && !swd::pendingBladeCleanReady;++i)sample(.72f,-200);
}
static void elbow(){
    for(float x:{-91.f,-78.f,-66.f,-45.f,-25.f,-10.f,-.1f})sample(0,x);
}
static void request(){
    ++S->inTime; // a distinct physical sample for each independent simulated request
    swd::pendingBladeClean={(uintptr_t)hero,(uintptr_t)blade,fp::rigEpoch,
                            (u64)S->inTime,now,g_renderEpoch,S->theaterRecenter,g_drawnAt.load()};
    swd::pendingBladeCleanReady=true;
}
int main(){

    namespace native=swd::native_wipe;
    using R=native::Result;
    store(blade,0x28,(uintptr_t)def);store(def,0x330,7);
    swd::sys.onSheath=true;fp::publication.onSheath=true;swd::trigger[0]=1;
    // No free-air snap can submit work, consume a stain or buzz the grip.
    swd::wipeOn=0;flick();fresh();assert(!fp::wipeArmThrough);
    swd::wipeOn=1;native::stain();
    for (bool held : {true,false}) {
        swd::sys.onSheath=fp::publication.onSheath=held;
        swd::trigger[0]=held?1.f:0.f;
        for (int hz : {30,36,45,60,72,75,80,90,100,120,144,165}){
            now+=250;
            const auto base=now;
            for(int i=0;i<2*hz;++i){
                const int ms=1000*i/hz;
                now=base+ms-10;
                const float a=.85f*std::fmin(1.f,std::fmax(0.f,((ms%600)-190)/78.f));
                sample(a,-200.f);
                assert(!swd::pendingBladeCleanReady);
                fresh();
            }
        }
    }
    assert(!native::attempts && native::next.wasDirty && !vrin::pulses && !native::spawnCalls && !swd::sprayCount);
    native::next={};
    swd::sys.onSheath=fp::publication.onSheath=true;swd::trigger[0]=1;
    now+=250;elbow();
    assert(swd::pendingBladeCleanReady&&native::attempts==0);
    // A late pose can finish the gesture immediately before a frozen eye tick.
    ++g_simTicks;g_freezeNow=1;swd::drainCosmeticBladeGesture();
    assert(swd::pendingBladeCleanReady&&native::attempts==0);
    g_freezeNow=0;g_zPhase=1;swd::drainCosmeticBladeGesture();
    assert(swd::pendingBladeCleanReady&&native::attempts==0);g_zPhase=0;
    // Pending work survives the second eye and a transient missing native group.
    fresh();assert(swd::pendingBladeCleanReady && native::attempts==1 && vrin::pulses==0);
    native::stain();now+=12;fresh();fresh();
    assert(!swd::pendingBladeCleanReady && native::attempts==2 && native::changes==1);
    assert(native::spawnCalls==1 && !swd::sprayCount && vrin::pulses==1);
    assert(vrin::amplitude==.27f && vrin::duration==54);
    now+=250;native::stain();native::attached=false;elbow();
    assert(swd::pendingBladeCleanReady);fresh();
    assert(native::changes==2 && native::spawnCalls==2 && vrin::pulses==2);
    assert(swd::sprayCount==1);
    native::attached=true;
    swd::sys.onSheath=false;fp::publication.onSheath=false;swd::trigger[0]=0;
    swd::wipeOn=0;elbow();flick();assert(!swd::pendingBladeCleanReady);
    native::stain();
    const int accepted=native::attempts;
    auto refuse=[&](){
        fresh();assert(native::attempts==accepted && vrin::pulses==2 && !swd::pendingBladeCleanReady);
    };
    now+=2100;swd::wipeOn=1;elbow();assert(swd::pendingBladeCleanReady);
    ++S->theaterRecenter;refuse();
    request();S->hand[1].squeeze=0;refuse();S->hand[1].squeeze=1;
    request();++g_simTicks;swd::drainCosmeticBladeGesture();assert(swd::pendingBladeCleanReady);
    ++g_renderEpoch;refuse();
    request();++fp::rigEpoch;refuse();--fp::rigEpoch;
    request();++g_drawnAt;refuse();
    request();vrin::third=true;refuse();vrin::third=false;
    request();shade::active=false;refuse();shade::active=true;
    request();activity=true;refuse();activity=false;
    request();fp::frozen_render_pose::socket=592;refuse();fp::frozen_render_pose::socket=637;
    request();fp::publication.looseBlade=true;refuse();fp::publication.looseBlade=false;
    request();fp::publication.state=0;refuse();fp::publication.state=2;
    request();fp::rigKind=634;refuse();fp::rigKind=655;
    request();S->inActive=0;refuse();S->inActive=1;
    request();now+=101;refuse();S->inTime=now*1000000;
    request();store(def,0x330,25);refuse();store(def,0x330,7);
    request();fp::publication.twoHand=true;refuse();fp::publication.twoHand=false;
    request();fp::publication.onHilt=false;refuse();fp::publication.onHilt=true;
    request();fp::publication.owner.generation++;refuse();fp::publication.owner.generation--;
    request();fp::ridingNow=1;refuse();fp::ridingNow=0;
    request();fp::frozen_render_pose::katanaSeen.found=false;refuse();fp::frozen_render_pose::katanaSeen.found=true;
    request();S->hand[1].poseValid=0;refuse();S->hand[1].poseValid=21;
    request();S->inTime+=100000001;refuse();
    request();--S->inTime;refuse();
    request();swd::pendingBladeClean.blade++;refuse();
    request();swd::pendingBladeClean.actor++;refuse();
    request();g_playFlat=true;refuse();g_playFlat=false;
    request();game_layout::updated=false;refuse();game_layout::updated=true;
    request();thread=2;swd::drainCosmeticBladeGesture();
    assert(native::attempts==accepted && swd::pendingBladeCleanReady);
    thread=1;fresh();assert(native::changes==3 && native::spawnCalls==3);
    request();fresh();assert(native::changes==3 && vrin::pulses==3);
    assert(native::spawnCalls==3 && swd::sprayCount==1 && vrin::amplitude==.27f && vrin::duration==54);
    swd::wipeOn=1;
    auto mustIgnore=[&](){now+=2100;flick();assert(!swd::pendingBladeCleanReady);};
    swd::trigger[0]=1;mustIgnore();swd::trigger[0]=0;
    swd::sys.onSheath=true;swd::trigger[1]=1;mustIgnore();swd::trigger[1]=0;
    swd::twoHand=true;mustIgnore();swd::twoHand=false;
    swd::sys.state=3;mustIgnore();swd::sys.state=2;
    now+=2100;
    for(int i=0;i<35;++i)sample(0,-200);
    for(int i=1;i<=8;++i){swd::intentHands[1].x+=4.f;sample(i*.12f,-200);}
    for(int i=0;i<12;++i)sample(.96f,-200);
    assert(!swd::pendingBladeCleanReady&&native::changes==3);
    // A free-air wrist motion cannot substitute for missing sleeve geometry.
    now+=2500;swd::sys.onSheath=false;swd::wipeOn=true;
    swd::intentHands[1].x=0;native::stain();native::attached=false;
    sample(0,-200,false);
    for(int i=1;i<=7;++i)sample(i*.12f,-200,false);
    for(int i=0;i<9;++i)sample(.84f,-200,false);
    assert(!swd::pendingBladeCleanReady);fresh();
    assert(native::changes==3 && swd::sprayCount==1 && native::next.wasDirty);
    now+=250;elbow();assert(swd::pendingBladeCleanReady);fresh();
    assert(native::changes==4 && swd::sprayCount==2);
    native::attached=true;
    // Rest the middle of the blade across the proximal forearm, then rub axially.
    now+=500;native::stain();
    for(int k=0;k<=13 && !swd::pendingBladeCleanReady;++k){
        // Rendered steel moves across the visible arm. The attack proxy
        // is elsewhere and unavailable; cleaning has to use the skin sample.
        fp::wipeArm.steelValid=true;
        fp::wipeArm.steelGuard[0]=-43.f+k;fp::wipeArm.steelTip[0]=29.f+k;
        sample(0,-200,false);
    }
    fp::wipeArm.steelValid=false;
    assert(swd::pendingBladeCleanReady);fresh();
    assert(native::changes==5 && native::spawnCalls==5 && swd::sprayCount==2);
    // Replayed attack-tail timing from the owner's run: the strike's follow-through
    // turns the wrist back 266 ms after contact. Neither this nor a later snap cleans it.
    now+=2200;swd::wipeOn=true;
    for(int i=0;i<35;++i)sample(0,-200);
    cbt::g_touchHandAt=now;
    for(int i=0;i<15;++i)sample(0,-200);
    for(int i=1;i<=6;++i)sample(i*.12f,-200);
    for(int i=0;i<9;++i)sample(.72f,-200);
    assert(!swd::pendingBladeCleanReady);
    now+=2500;flick();assert(!swd::pendingBladeCleanReady);fresh();
    // Terminal failures and ownership changes during a retry are silent.
    const int pulses=vrin::pulses,spawns=native::spawnCalls,sprays=swd::sprayCount;
    native::next={R::Unavailable};
    request();fresh();assert(swd::pendingBladeCleanReady);
    auto attempts=native::attempts;
    S->hand[1].squeeze=0;fresh();S->hand[1].squeeze=1;
    assert(!swd::pendingBladeCleanReady && native::attempts==attempts);
    request();fresh();assert(swd::pendingBladeCleanReady);
    ++g_drawnAt;native::stain();fresh();
    assert(!swd::pendingBladeCleanReady && native::changes==5);
    native::next={R::Unavailable};request();fresh();
    now+=84;fresh();assert(swd::pendingBladeCleanReady);
    now+=1;fresh();assert(!swd::pendingBladeCleanReady);
    native::next={R::Unconfirmed};request();fresh();
    assert(!swd::pendingBladeCleanReady && vrin::pulses==pulses && native::changes==5);
    assert(swd::sprayCount==sprays && native::spawnCalls==spawns);

    // A successful wipe while blood effects are disabled has no fallback.
    native::attached=false;native::stain(false);request();
    const auto completed=swd::pendingBladeClean;fresh();
    assert(native::changes==6 && vrin::pulses==pulses);
    assert(native::spawnCalls==spawns && swd::sprayCount==sprays);
    // Replaying a completed physical sample cannot consume the next stain.
    native::stain();native::attached=true;attempts=native::attempts;
    swd::pendingBladeClean=completed;swd::pendingBladeCleanReady=true;fresh();
    assert(!swd::pendingBladeCleanReady && native::attempts==attempts && native::next.wasDirty);
    request();fresh();
    assert(native::changes==7 && native::spawnCalls==spawns+1 && swd::sprayCount==sprays);
    assert(vrin::pulses==pulses+1 && native::next.result==R::Clean);
    std::puts("PASS native wipe retries, unavailable and unconfirmed outcomes, attached or fallback spray, effects disabled, duplicate delivery and fresh stain");
    // The game can poll a candidate parry on successive frames without ever
    // committing it. It did so while the owner was flicking before release.
    now+=2200;swd::wipeOn=1;
    for(int i=0;i<6;++i){cbt::g_defLast=now;sample(0,-200);}
    for(int i=1;i<=6;++i){cbt::g_defLast=now;sample(i*.12f,-200);}
    for(int i=0;i<9 && !swd::pendingBladeCleanReady;++i){cbt::g_defLast=now;sample(.72f,-200);}
    assert(!swd::pendingBladeCleanReady);fresh();
    now+=2200;const auto impact=now;
    g_defenseConfirmations.record(1,2,3,fp::rigEpoch,now-600,impact,10);
    for(int i=0;i<4;++i)sample(0,-200);
    for(int i=1;i<=6;++i)sample(i*.12f,-200);
    for(int i=0;i<9;++i)sample(.72f,-200);
    assert(!swd::pendingBladeCleanReady);
    g_defenseConfirmations.record(1,2,3,fp::rigEpoch,impact-600,impact+400,10);
    assert(g_defenseConfirmations.recentImpact(fp::rigEpoch,impact+500,500));
    assert(!g_defenseConfirmations.recentImpact(fp::rigEpoch,impact+501,500));
    assert(!g_defenseConfirmations.recentImpact(fp::rigEpoch+1,impact+50,500));
    std::puts("PASS no free-air cleaning during or after defense, original committed impact duration preserved");
    now+=2100;swd::wipeOn=1;
    for(float x:{-91.f,-78.f,-66.f,-45.f})sample(0,x);
    const auto validPose=S->inTime;
    sample(0,-.1f,true,validPose-5000000);
    assert(!swd::pendingBladeCleanReady);
    for(float x:{-25.f,-10.f,-.1f})sample(0,x);
    assert(swd::pendingBladeCleanReady);fresh();
    now+=250;
    for(float x:{-91.f,-78.f,-66.f,-45.f})sample(0,x);
    const auto obscuredAt=S->inTime;
    for(int i=0;i<15;++i)sample(0,-45.f,true,obscuredAt);
    sample(0,-.1f);
    assert(!swd::pendingBladeCleanReady);
    now+=250;elbow();assert(swd::pendingBladeCleanReady);fresh();
    ++S->theaterRecenter;
    int64_t newClock=50000000;
    for(float x:{-91.f,-78.f,-66.f,-45.f,-25.f,-10.f,-.1f})sample(0,x,true,newClock+=10000000);
    assert(swd::pendingBladeCleanReady);fresh();
    std::puts("PASS an out-of-order elbow pose and lost input interval cannot finish an old wipe; a new tracked wipe succeeds after reacquisition and after recentering onto an earlier source clock");
    now+=2100;elbow();assert(swd::pendingBladeCleanReady);fresh();
    ++fp::rigEpoch;fp::publication.owner=fp::rigOwner(hero,655);
    fp::frozen_render_pose::katanaEpoch=fp::rigEpoch;newClock=30000000;
    for(int i=0;i<16;++i)sample(0,-200,true,newClock+=10000000);
    for(int i=1;i<=6;++i)sample(i*.12f,-200,true,newClock+=10000000);
    for(int i=0;i<7 && !swd::pendingBladeCleanReady;++i)sample(.72f,-200,true,newClock+=10000000);
    assert(!swd::pendingBladeCleanReady);fresh();
    for(float x:{-91.f,-78.f,-66.f,-45.f,-25.f,-10.f,-.1f})sample(0,x,true,newClock+=10000000);
    assert(swd::pendingBladeCleanReady);fresh();
    std::puts("PASS rig clock restart preserves sleeve contact and rejects free-air snaps");
    // An input focus transition invalidates even a recently cached arm pose.
    now+=2200;swd::wipeOn=1;
    S->inActive=0;flick();assert(!swd::pendingBladeCleanReady);
    attempts=native::attempts;fresh();assert(!fp::wipeArmThrough && native::attempts==attempts);
    S->inActive=1;native::stain();now+=2200;flick();
    assert(!swd::pendingBladeCleanReady && fp::wipeArmThrough>now);fresh();
    assert(native::attempts==attempts && native::next.wasDirty);
    elbow();assert(swd::pendingBladeCleanReady);fresh();
    assert(native::attempts==attempts+1 && native::changes==8);
    // Neither the old downward-angle cutoff nor the old hard 10 cm cap
    // should veto an otherwise deliberate short pull on the rendered arm.
    now+=500;swd::wipeOn=1;native::stain();
    fp::wipeArm.steelValid=true;fp::wipeArm.wrist[1]=21.f;
    fp::wipeArm.steelGuard[1]=fp::wipeArm.steelTip[1]=10.f;
    fp::wipeArm.steelGuard[2]=fp::wipeArm.steelTip[2]=8.f;
    for(int k=0;k<=18;++k){
        fp::wipeArm.steelGuard[0]=-43.f+7.4f*k/18;
        fp::wipeArm.steelTip[0]=29.f+7.4f*k/18;
        sample(0,-200,false,0,-14.f);
    }
    assert(swd::pendingBladeCleanReady);fresh();
    assert(native::changes==9);
    fp::wipeArm.steelValid=false;fp::wipeArm.wrist[1]=0.f;
    std::puts("PASS short 7.4 cm pull at 12 cm axis gap with a downward-sloping rendered forearm");
    // A self contact pins the displayed grip. A real stroke on the same
    // tracked arm still counts. Repeating an old palette or reaching
    // through a far barrier does not.
    for(int mode=0;mode<3;++mode){
        now+=250;native::stain();auto& arm=fp::wipeArm;
        arm.steelValid=true;arm.steelGuard[0]=-35;arm.steelTip[0]=37;
        arm.steelGuard[1]=arm.steelTip[1]=mode==1?30.f:7.f;
        arm.steelGuard[2]=arm.steelTip[2]=8.f;
        for(int k=0;k<25;++k){
            const float shift=k*.68f;
            float sh[]={-22,0,0},el[]={0,0,0},w[]={0,0,25};
            float guard[]={-40+shift,6,8},tip[]={32+shift,6,8};
            arm.approach.set(sh,el,w,guard,tip,1.f);
            if(!k || mode!=2)arm.handTime=int64_t(now)*1000000;
            sample(0,-200,false);
            if(swd::pendingBladeCleanReady)break;
        }
        assert(swd::pendingBladeCleanReady==(mode==0));
        if(!mode){fresh();assert(native::changes==10);}
        arm.approach={};arm.steelValid=false;arm.handTime=0;
    }
    std::puts("PASS constrained visible grip, synchronized forearm stroke, distant barrier, stale palette");
    // Exercise the production producer and consumer with a live physics
    // update followed by either a zero-clock AER replay or a native partner.
    for(int hz:{30,36,45,60,72,75,80,90,100,120,144,165}){
        int onset=-1;
        for(int pass=0;pass<4;++pass){
            const int stereo=pass%2;
            const bool bloody=pass<2;
            int lastPulse=-1,firstPulse=-1,emitted=0;
            now+=300;
            const u64 base=now;
            const int before=native::changes;
            if(bloody)native::stain();else native::next={R::Clean,true};
            int fired=-1;
            for(int i=0;i<=hz;++i){
                const int ms=i*1000/hz;
                const int prev=vrin::pulses;
                now=base+ms;++g_simTicks;
                g_zPhase=stereo?0:-1;g_freezeNow=0;
                fp::ArmPub ap;ap.sourceRecenter=S->theaterRecenter;
                ap.sourceTime=S->inTime=int64_t(now)*1000000;
                auto &arm=fp::wipeArm;
                arm.sourceRecenter=ap.sourceRecenter;arm.time=now;arm.node=hero;
                arm.rig=fp::rigEpoch;arm.epoch=g_renderEpoch;
                arm.simulation=g_simTicks-1;
                arm.handTime=ap.sourceTime-1000000000/hz;
                arm.frame=stereo?frameCtr()+1:frameCtr()-2;
                arm.steelValid=true;arm.wrist[2]=25;
                const float x=-41.f+18.f*std::fmax(0.f,std::fmin(1.f,(ms-150)/250.f));
                arm.steelGuard[0]=x;arm.steelTip[0]=x+72;
                arm.steelGuard[1]=arm.steelTip[1]=5;
                arm.steelGuard[2]=arm.steelTip[2]=7;
                float none[3]{};
                swd::cosmeticBladeGesture(ap,1,none,none,false,false);
                if(swd::pendingBladeCleanReady){assert(fired==-1);fired=ms;}
                g_zPhase=stereo?1:-1;g_freezeNow=!stereo;
                // A recomputed partner may see an unavailable blade. It
                // cannot reset or consume the original gesture.
                swd::cosmeticBladeGesture(ap,1,none,none,false,true);
                fresh();assert(native::changes==before+(bloody && fired>=0 && fired<ms) && vrin::pulses==prev);
                g_zPhase=stereo?0:-1;g_freezeNow=0;fresh();
                if(vrin::pulses!=prev){
                    assert(vrin::pulses==prev+1 && bloody && ms>150 && ms<=440);
                    assert(vrin::duration==54 && vrin::amplitude<=.27f);
                    if(firstPulse<0)firstPulse=ms;
                    lastPulse=ms;++emitted;
                }
            }
            assert(native::changes==before+int(bloody) && fired>0);
            if(bloody)assert(firstPulse>0 && firstPulse<fired && lastPulse>fired && emitted>=3 && emitted<=10);
            else assert(!emitted);
            if(!stereo)onset=fired;else assert(onset==fired);
        }
    }
    std::puts("PASS synchronized right-hand sleeve rumble with moving wet steel only, including the tail of the same pass");
    assert(!wipe::currentArm(9,11,1000000000,1000000001));
    assert(!wipe::currentArm(12,11,1000000000,1000000001));
    assert(!wipe::currentArm(10,11,1000000000,1100000001));
    assert(!wipe::currentArm(10,11,1000000000,999999999));
    assert(!wipe::currentArm(10,11,0,1000000000));
    fp::wipeArm.handTime=0;fp::wipeArm.steelValid=false;
    std::puts("PASS AER and native: equal elbow completion time, one delivery and no partner reset at 12 rates");
    // Each recognized gesture has a native disposition. Blocked and subthreshold
    // attempts produce a bounded summary even when every sample is refused.
    // Logged approach was .3 cm from the tracked arm and 3.4 cm away
    // on the skin. Hold the drawn blade still to exercise collision clipping.
    for(int clipped=0;clipped<2;++clipped){
        now+=300;native::stain();auto &arm=fp::wipeArm;
        arm.steelValid=true;arm.steelGuard[1]=arm.steelTip[1]=3.4f;
        arm.steelGuard[2]=arm.steelTip[2]=-6.f;arm.wrist[1]=0;
        const int before=native::changes;int delivered=0;
        for(int i=0;i<=50;++i){
            const float shift=std::fmin(12.f,i*.62f);
            float sh[]={-20,0,0},el[]={0,0,0},w[]={0,0,-25};
            float g[]={-35+shift,.3f,-6},tip[]={37+shift,.3f,-6};
            arm.steelGuard[0]=-35.f+(clipped?0:shift);arm.steelTip[0]=arm.steelGuard[0]+72;
            if(clipped)arm.approach.set(sh,el,w,g,tip,1);
            sample(0,-200,false,0,-25.f);
            if(swd::pendingBladeCleanReady){fresh();++delivered;}
        }
        assert(delivered==1 && native::changes==before+1);
        arm.approach={};arm.steelValid=false;
    }
    std::puts("PASS low-arm surface contact with 0.3cm tracking vs 3.4cm visible separation both constrained and free");
    now+=101;swd::twoHand=true;
    for(int k=0;k<825;++k)sample(0,-200);
    swd::twoHand=false;swd::sys.state=0;sample(0,-200);
    assert(journal.find("wrist flick")==std::string::npos);
    for(const char* key:{"recognized forearm wipe; queued","forearm wipe native wipe group=removed",
            "tracking origin changed","katana slot","lost tracking","native appearance group unavailable",
            "native appearance removal not confirmed","native wipe group=already hidden","observations=",
            "native wipe group=already hidden visibleBefore=0 dirtyBefore=0 flagReset=0 bloodEnabled=-1 attachedSpray=0",
            "closestPre=touch","closestDrawn=touch",
            "dirtyBefore=1 flagReset=1 bloodEnabled=1 attachedSpray=1","bloodEnabled=0 attachedSpray=0",
            "blocked_by=other-item"})
        assert(journal.find(key)!=std::string::npos);
    std::puts("PASS no wrist cleaning at 12 rates, sleeve rub, focus recovery, bounded diagnostics");
    std::puts("PASS scabbard-held sleeve wipe, frozen eye, release, expiry, recenter, owner and slot validation");
}
