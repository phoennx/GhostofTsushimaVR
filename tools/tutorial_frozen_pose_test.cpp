// Actual production wrapper + immutable-pose cache. No native game invocation.
#include <atomic>
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include "tutorial_frozen_pose.h"
#include "prologue_target_blade.h"
#include "katana_gadget.h"
#include "fingers.h"
namespace sword{enum State{S_SHEATHED,S_DRAWING,S_DRAWN,S_SHEATHING};}
using u8=uint8_t;using u32=uint32_t;using u64=uint64_t;
struct SRWLOCK{bool held=false;};
#define SRWLOCK_INIT {}
static bool TryAcquireSRWLockExclusive(SRWLOCK *p){if(p->held)return false;p->held=true;return true;}
static void ReleaseSRWLockExclusive(SRWLOCK *p){p->held=false;}
static void AcquireSRWLockShared(SRWLOCK*){}
static void ReleaseSRWLockShared(SRWLOCK*){}
static unsigned thread=1;
static unsigned GetCurrentThreadId(){return thread;}
static bool readable(const void *p,size_t){return p!=nullptr;}
static bool copyFault=false;static int gv_safe_copy(void*d,const void*s,size_t n){if(copyFault||!d||!s)return 0;std::memcpy(d,s,n);return 1;}
namespace vrin { static bool manual=false; static bool manualThird(){return manual;} }
namespace swd {static void drainCosmeticBladeGesture(){}}
static bool g_playFlat=false;
static struct{int xr=4;float unitsPerM=100.f;}g_cfg;
static std::atomic<bool>g_flatRender{false};
static std::atomic<bool>g_cineCur{},g_gameCamView{},g_mythStandoff{};
static std::atomic<int>g_freezeNow{0},g_zPhase{0};
static std::atomic<unsigned>t_tick{1},g_renderEpoch{10};
static std::atomic<u64>g_simTicks{1};
static bool g_zSF=true,g_zVirt=true;static std::atomic<u32>g_frameAhead{0},g_frameAheadThread{0};   // gotvr.cpp frameCtr: the coming tick's id at tick start
static u8 nativeImage[0x1200000]{};static u8 *g_base=nativeImage;
static constexpr unsigned RVA_FRAMECTR=16;
// logs counts the once-per-lesson "refreshed" line only; the 22 Nov reason lines (why Jin's binding was left alone) are counted apart.
// 22 Nov, third run: the katana's own lines (KATANA GADGET / TARGETING BLADE) are counted apart as well.
static unsigned logs=0,reasons=0,bladeLogs=0;static void logf(const char*format,...){if(std::strstr(format,"not refreshed"))++reasons;else if(std::strstr(format,"KATANA GADGET")||std::strstr(format,"TARGETING BLADE"))++bladeLogs;else ++logs;}
static u64 nowMs=5000;static u64 GetTickCount64(){return nowMs;}
enum{MH_OK};
static int MH_CreateHook(void*,void*,void**){return MH_OK;}
static const char*MH_StatusToString(int){return "ok";}
namespace prologue_targeting_game{static u64 active=1;static u64 generation(){return active;}}
namespace headwear{static unsigned posts=0;static void after(uintptr_t,const float*,u64,u32){++posts;}}
namespace fp {
static std::atomic<u64>maskUntil{};
// This fixture supplies a single slot-7 blade. No slot-41 cosmetic transform
// exists in this rig; leave that optional native dependency unavailable.
namespace hlock{
static bool finite(const fing::Aff &a){
    for(float v:a.R)if(!std::isfinite(v))return false;
    for(float v:a.t)if(!std::isfinite(v))return false;
    return true;
}
static const float *socket=nullptr;
static bool parentOf(const u8*,fing::Aff& a){
    if(!socket)return false;
    a=fing::fromPose(socket);return true;
}
static bool localFits(const fing::Aff&,const float*,const float*,const float*,int,float){return false;}
}
static constexpr unsigned JOINT_CAP=700;
alignas(16) static u8 actor[0x600]{},binding[0x80]{};
alignas(16) static float poses[2][655*16]{},worlds[656*16]{};
alignas(16) static u8 gadget[0x200]{},definition[0x340]{};
static u8 *node=actor;
static u8 *heroPtr(){return actor;}
static bool activeNow=true,activity=false;
static bool activityBody(){return activity;}
static std::atomic<int>rigKind{655};
static std::atomic<u64>rigEpoch{20};
static std::atomic<u32>hideFrame{2};
static int nJ=655;
static u32 currentFrame=2;
static u32 frameAheadSeen=0;
static u32 frameCtr(){const u32 ahead=g_frameAhead.load();if(ahead&&GetCurrentThreadId()==g_frameAheadThread.load()){frameAheadSeen=ahead;return currentFrame+ahead;}return currentFrame;}
static avatar_rig::Owner rigOwner(u8 *nd,int count){return{(uintptr_t)nd,rigEpoch.load(),count};}
struct HidePub{u8*node=nullptr;int head=-1,target=-1;};
static bool hideValid=true;
static bool hideSnapshot(HidePub&o){o={actor,0,1};return hideValid;}
struct ArmPub{struct{int ok=1;}ref;int64_t sourceTime=100;unsigned sourceGripMask=3;int ok[2]{1,1};};
static ArmPub apub[2];static SRWLOCK apubLock;static std::atomic<int>apubIdx{0};
struct SwordPub{avatar_rig::Owner owner;int state=sword::S_DRAWN;int gameBlade=637,joint=591,blade=592;float holdW[2]{};bool carrySheath=false,onHilt=false,looseBlade=false;u64 floorReturn=0;};
static std::atomic<int>homeOk{1},parState{1},hideGameBlade{0},gameDrawn{0};
static katana_gadget::Shared katanaShared;
static int swordState=sword::S_DRAWN;
static bool swordValid=true;
static int swordSnapshot(SwordPub &s){s.owner=rigOwner(actor,655);s.state=swordState;return swordValid?0:-1;}
static unsigned solves=0,calls=0;static float controller=4;
static const float *g_animPose=nullptr;static int g_animCnt=0;
static u8 *lastScene,*lastBinding,*lastMesh;static unsigned char lastMoving;
static void hideInPose(u8 *nd,float *pose){
    assert(nd==actor&&g_animPose&&g_animCnt==655);++solves;
    // Distinguish restoring a pristine pose from cumulative replay.
    pose[16+12]+=controller;pose[0]=pose[1]=pose[2]=0;
    worlds[638*16+12]=controller;pose[637*16+12]=controller;
}
// The animation producer is exercised by contact_game_test. Feed the actual
// pre-view consumer a completed sample and a native entity that is one pose late.
namespace defense_view{
struct Attachment{
    avatar_rig::Owner owner{};u64 simulation=0,impact=0,shownAt=0;u32 epoch=0;
    int root=-1;float wristCm=0,turnDeg=0;fing::Aff raw{},shown{};
};
static Attachment sample;
static bool readAttachment(Attachment &out,u64 now,u32 epoch){
    out=sample;return out.impact&&out.epoch==epoch&&now>=out.shownAt&&now-out.shownAt<120;
}
}
#include "tutorial_frozen_pose_game.inc"
static void native(u8*s,u8*b,u8*m,unsigned char moving){
    ++calls;lastScene=s;lastBinding=b;lastMesh=m;lastMoving=moving;
    assert(!frozen_render_pose::lock.held); // no observer lock across native work
    *(u32*)(b+0x18)=*(u32*)(g_base+RVA_FRAMECTR);
}
static void plain(float*p,float x){
    std::memset(p,0,655*64);
    for(unsigned j=0;j<655;++j)p[j*16]=p[j*16+5]=p[j*16+10]=p[j*16+15]=1;
    p[16+12]=x;
}
static void reset(){
    vrin::manual=false;
    using namespace frozen_render_pose;
    cache.reset();lock.held=false;entering=false;original=native;loggedGeneration=0;logs=0;
    trackingProducer=0;trackingEpoch=0;trackingTime=0;
    copyFault=false;bladeSetLocal=nullptr;swordState=sword::S_DRAWN;
    katanaPolicy.reset();katanaSeen={};katanaSeenTick=0;katanaEpoch=0;katanaHero=nullptr;katanaShared.publish({},-1,false,false,0);
    homeOk=1;parState=1;hideGameBlade=0;gameDrawn=0;nowMs=5000;
    std::memset(actor,0,sizeof actor);std::memset(binding,0,sizeof binding);
    *(u8**)(binding+0x68)=actor;
    *(float**)(actor+0x508)=poses[0];*(int*)(actor+0x510)=655;
    *(float**)(actor+0x520)=poses[1];*(int*)(actor+0x528)=655;
    actor[0x2da]=0;plain(poses[0],10);plain(poses[1],20);
    std::memset(worlds,0,sizeof worlds);for(unsigned j=0;j<656;++j)worlds[j*16]=worlds[j*16+5]=worlds[j*16+10]=worlds[j*16+15]=1;
    *(float**)(actor+0x278)=worlds;
    thread=1;g_playFlat=false;g_cfg.xr=4;g_flatRender=false;activeNow=true;activity=false;
    g_freezeNow=0;g_zPhase=0;
    rigKind=655;rigEpoch=20;g_renderEpoch=10;g_simTicks=1;hideFrame=currentFrame=2;
    nJ=655;hideValid=true;swordValid=true;apubIdx=0;apub[0]={};
    g_animPose=nullptr;g_animCnt=0;*(u32*)(g_base+RVA_FRAMECTR)=1;
    prologue_targeting_game::active=1;solves=calls=headwear::posts=0;controller=4;
}
static void captureBoth(){frozen_render_pose::capture(actor,poses[0],655,0);frozen_render_pose::capture(actor,poses[1],655,0);}
static void next(){++g_simTicks;++*(u32*)(g_base+RVA_FRAMECTR);currentFrame+=2;hideFrame=currentFrame;frozen_render_pose::trackingPublished(g_renderEpoch.load(),apub[0].sourceTime);}
static void call(){frozen_render_pose::registered((u8*)0x100,binding,(u8*)0x200,0xab);
    assert(lastScene==(u8*)0x100&&lastBinding==binding&&lastMesh==(u8*)0x200&&lastMoving==0xab);
    assert(g_animPose==nullptr&&g_animCnt==0);}
}
int main(){using namespace fp;using namespace fp::frozen_render_pose;
    reset();captureBoth();trackingPublished(10,100);next();vrin::manual=true;
    tickStart();call();assert(solves==0 && calls==1);
    reset();captureBoth();trackingPublished(10,100);call();assert(solves==0&&calls==1); // native producer wins
    next();call();assert(solves==1&&poses[0][28]==14&&poses[1][28]==20&&headwear::posts==1&&logs==1);
    controller=30;call();assert(solves==1&&poses[0][28]==14); // same logical producer
    ++currentFrame;hideFrame=currentFrame;call();assert(solves==1); // second-eye virtual frame
    next();call();assert(solves==2&&poses[0][28]==40&&logs==1); // immutable baseline, no accumulating 14+30
    --g_simTicks;trackingPublished(10,100);call();assert(solves==2); // rollback cannot replay an earlier solve
    ++g_simTicks;
    actor[0x2da]=1;next();call();assert(solves==3&&poses[1][28]==50&&poses[0][28]==40); // current slot only
    // Native callback returning the already edited buffer must not replace the baseline.
    capture(actor,poses[1],655,0);controller=1;next();call();assert(poses[1][28]==21);
    // Current native animation supersedes the retained snapshot.
    next();plain(poses[1],80);capture(actor,poses[1],655,0);call();assert(poses[1][28]==80);
    next();call();assert(poses[1][28]==81);
    // Revoked, unknown, stale and incompatible contexts leave all native calls intact.
    for(int negative=0;negative<15;++negative){
        reset();captureBoth();next();
        switch(negative){
        case 0:prologue_targeting_game::active=0;break;
        case 1:g_renderEpoch=11;break;
        case 2:rigEpoch=21;break;
        case 3:*(u8**)(binding+0x68)=actor+16;break;
        case 4:thread=2;break;
        case 5:g_flatRender=true;break;
        case 6:activity=true;break;
        case 7:trackingProducer=1;break;
        case 8:apub[0].sourceTime=99;break;
        case 9:apub[0].sourceGripMask=0;break;
        case 10:swordValid=false;break;
        case 11:lock.held=true;break;
        case 12:actor[0x2da]=2;break;
        case 13:g_freezeNow=1;break;
        case 14:g_zPhase=1;break;
        }
        // The busy-lock case must still call native, which is independent of
        // that other owner. Its stand-in only checks locks this wrapper acquired.
        if(negative==11)original=[](u8*s,u8*b,u8*m,unsigned char d){++calls;lastScene=s;lastBinding=b;lastMesh=m;lastMoving=d;};
        call();assert(solves==0&&calls==1&&poses[0][28]==10&&poses[1][28]==20);
    }
    reset();plain(poses[0],10);poses[0][0]=0;capture(actor,poses[0],655,0);next();call();assert(solves==0);
    reset();poses[0][50]=NAN;capture(actor,poses[0],655,0);next();call();assert(solves==0);
    // An unchanged final pose is rejected even if some other path showed the head.
    reset();captureBoth();poses[0][28]=500;written(actor,poses[0],655);capture(actor,poses[0],655,0);
    next();call();assert(poses[0][28]==14);
    // Native double-buffer copying is still a copy, not new authored animation.
    reset();captureBoth();poses[0][28]=500;written(actor,poses[0],655);
    std::memcpy(poses[1],poses[0],655*64);capture(actor,poses[1],655,0);
    actor[0x2da]=1;next();call();assert(poses[1][28]==24);
    // Native animation in either CPU slot owns this whole logical producer.
    reset();captureBoth();next();plain(poses[1],80);capture(actor,poses[1],655,0);
    call();assert(solves==0&&poses[0][28]==10&&poses[1][28]==80);
    // Invalid actor data cannot grant permission to borrow a different pose slot.
    reset();capture(actor,poses[0],655,0);actor[0x2da]=1;next();call();assert(solves==0);
    // Tracking published after native registered this binding is too late for
    // the current palette. Wait for the next producer instead of racing it.
    reset();captureBoth();++g_simTicks;++*(u32*)(g_base+RVA_FRAMECTR);
    call();assert(solves==0);trackingPublished(10,100);call();assert(solves==0&&poses[0][28]==10);
    ++*(u32*)(g_base+RVA_FRAMECTR);g_freezeNow=1;call();assert(solves==0); // AER second-eye stamp changes, producer does not
    g_freezeNow=0;
    next();call();assert(solves==1&&poses[0][28]==14);
    next();prologue_targeting_game::active=2;call();assert(logs==2);
    next();call();assert(logs==2);
    // The katana's place is remade at the start of the tick from the pose just rewritten - never in the palette callback.
    // The native stand-in verifies the gadget's local place is handed over unchanged.
    static unsigned attachmentCalls=0;
    auto attach=[](){
        std::memset(gadget,0,sizeof gadget);std::memset(definition,0,sizeof definition);
        *(u8**)(actor+0x2c8)=gadget;*(u8**)gadget=g_base+katana_gadget::gadgetVtableRva;
        *(u8**)(gadget+0x28)=definition;*(int*)(definition+0x330)=7;
        *(u8**)(gadget+0x38)=actor;*(int*)(gadget+0xf0)=637;gadget[0xf4]=1;gadget[0xe2]=4;
        *(uintptr_t*)(g_base+katana_gadget::gadgetVtableRva+0x160)=(uintptr_t)g_base+GV_RVA(0x592f50);
        float *local=(float*)(gadget+0x110);local[3]=1;local[4]=2;local[5]=3;local[6]=4;
        bladeSetLocal=[](u8*entity,const float*position,const float*quaternion){
            assert(!lock.held&&entity==gadget);
            assert(!memcmp(entity+0x110,quaternion,16)&&!memcmp(entity+0x120,position,16));
            ++attachmentCalls;
        };
    };
    auto tick=[](){next();hideFrame=currentFrame+1;tickStart();};
    reset();attach();captureBoth();next();call();assert(attachmentCalls==0);   // the palette path never touches the gadget
    vrin::manual=true;tickStart();assert(attachmentCalls==0);vrin::manual=false;
    tick();assert(attachmentCalls==1&&bladeLogs>=1);                            // the tick start does, and says so once
    {const unsigned told=bladeLogs;tickStart();assert(attachmentCalls==1);     // once per producer tick
     tick();assert(attachmentCalls==2&&bladeLogs==told);}                       // every tick of the lesson, one line
    swordState=sword::S_SHEATHED;tick();assert(attachmentCalls==3);             // home in the scabbard is placed too
    for(int negative=0;negative<11;++negative){
        reset();attach();captureBoth();next();const unsigned before=attachmentCalls,why=reasons;
        bool said=true;
        switch(negative){
        case 0:prologue_targeting_game::active=0;said=false;break;      // only in the lesson
        case 1:g_freezeNow=1;break;                                      // the body refresh says why
        case 2:g_zPhase=1;break;
        case 3:gadget[0xe2]=0;break;                                     // never activate it
        case 4:*(int*)(gadget+0xf0)=591;break;                           // not on the hand joint
        case 5:((float*)(gadget+0x110))[0]=NAN;break;
        case 6:copyFault=true;break;
        case 7:thread=2;said=false;break;                                // never from another thread
        case 8:*(uintptr_t*)(g_base+katana_gadget::gadgetVtableRva+0x160)=0;break;   // not the known update routine
        case 9:*(u8**)(gadget+0x38)=actor+16;break;                      // not Jin's
        case 10:worlds[638*16]=0;break;                                  // joint 637 has no usable place
        }
        tick();assert(attachmentCalls==before);
        assert(reasons==why+(said?1u:0u));                               // no refusal is silent, each said once
        tickStart();assert(reasons==why+(said?1u:0u));
        thread=1;
    }
    {   // 22 Nov, third headset run: after the lesson the game left its katana on the hip (joint 592) and did not answer the
        // draw request. While your katana is out of its scabbard the mod hangs the katana gadget on the hand joint itself.
        reset();attach();prologue_targeting_game::active=0;*(int*)(gadget+0xf0)=592;swordState=sword::S_DRAWN;nowMs=5000;
        const unsigned before=attachmentCalls;
        auto joint=[](){return *(int*)(gadget+0xf0);};
        auto step=[](u64 ms){nowMs+=ms;next();hideFrame=currentFrame+1;tickStart();};
        step(0);assert(joint()==592&&katanaShared.handWanted(g_simTicks.load()));             // at once (no wait, fourth run): joint 637 is placed one tick ahead
        step(11);assert(joint()==637&&katanaShared.onHand(g_simTicks.load())&&katanaShared.forced.load()==1);
        assert(attachmentCalls==before+1);                                                    // shown at once
        step(11);step(11);assert(joint()==637&&attachmentCalls==before+1);                    // and left alone while it is out
        swordState=sword::S_SHEATHING;step(11);assert(joint()==637);                          // still out of the scabbard
        swordState=sword::S_SHEATHED;step(11);assert(joint()==592&&katanaShared.forced.load()==0&&attachmentCalls==before+2);
        swordState=sword::S_DRAWING;step(11);assert(joint()==592&&katanaShared.handWanted(g_simTicks.load()));
        step(11);assert(joint()==637);                                                        // later draws: at once (two ticks)
        swordState=sword::S_SHEATHED;gameDrawn=1;step(11);assert(joint()==637);               // the game's own sword is out: left to it
        gameDrawn=0;step(11);assert(joint()==592);
        activity=true;swordState=sword::S_DRAWN;step(11);step(11);assert(joint()==592);       // not in a scripted activity
        activity=false;homeOk=0;step(11);step(11);assert(joint()==592);                       // not while joint 637 cannot be placed
        homeOk=1;hideGameBlade=1;step(11);step(11);assert(joint()==592);hideGameBlade=0;      // not with sword_no_game_draw
        step(11);step(11);assert(joint()==637);
        // The game hangs it back on the hip itself (its own put-away): the mod's claim ends, and it is hung again while out.
        *(int*)(gadget+0xf0)=592;step(11);assert(katanaShared.forced.load()==0);step(11);assert(joint()==637);
        // The game draws by itself (not ours): nothing is touched.
        swordState=sword::S_SHEATHED;step(11);assert(joint()==592);
        *(int*)(gadget+0xf0)=637;step(11);assert(joint()==637&&katanaShared.forced.load()==0);
        step(11);step(11);assert(joint()==637&&katanaShared.forced.load()==0);                // never hung back when the game put it there
        *(int*)(gadget+0xf0)=592;swordState=sword::S_DRAWN;step(11);step(11);assert(joint()==637&&katanaShared.forced.load()==1);
        // A changed gadget is never written: the scabbard (another slot) and a gadget of another parent stay as they are.
        swordState=sword::S_SHEATHED;step(11);assert(joint()==592);
        *(int*)(definition+0x330)=41;swordState=sword::S_DRAWN;step(11);step(11);step(11);step(11);assert(joint()==592);
    }
    {   // 22 Nov, the owner's second headset run: both hooks installed, the lesson active, nothing refreshed and nothing logged.
        // Jin's palette registered on another thread: the palette path leaves it alone (and says so once) ...
        reset();attach();captureBoth();next();prologue_targeting_game::active=3;   // a lesson of its own
        const unsigned logsBefore=logs;thread=2;call();thread=1;
        assert(solves==0&&logs==logsBefore+1);thread=2;call();thread=1;assert(logs==logsBefore+1);
        // ... and the start of the tick does the work, as the game would have left the frame ids there: the camera stamped the
        // RIGHT eye's id last (one above the left id the counter still shows), so without the coming tick's id every check fails.
        hideFrame=currentFrame+1;frameAheadSeen=0;
        const unsigned attachBefore=attachmentCalls;
        tickStart();
        assert(solves==1&&frameAheadSeen==2&&g_frameAhead.load()==0);   // solved once, with the coming tick's id, the id put back
        assert(attachmentCalls==attachBefore+1);                        // the blade follows in the SAME tick
        tickStart();assert(solves==1&&attachmentCalls==attachBefore+1); // once per producer tick
        next();hideFrame=currentFrame+1;tickStart();assert(solves==2&&attachmentCalls==attachBefore+2);   // every tick of the lesson
        thread=2;tickStart();thread=1;assert(solves==2);               // never from another thread
        prologue_targeting_game::active=0;next();hideFrame=currentFrame+1;tickStart();assert(solves==2);   // only in the lesson
        prologue_targeting_game::active=3;
        // every refusal at the start of the tick is said (once per reason per lesson): no silent gate is left
        const unsigned reasonsBefore=reasons;
        next();hideFrame=currentFrame+1;g_zPhase=1;tickStart();g_zPhase=0;assert(solves==2&&reasons==reasonsBefore+1);
        activity=true;tickStart();activity=false;assert(reasons==reasonsBefore+2);
        hideValid=false;tickStart();hideValid=true;assert(reasons==reasonsBefore+3);
        tickStart();assert(solves==3);                                  // and it works again the moment the cause is gone
    }
    assert(reasons>0&&reasons<=12*64); // each refused lesson says why at most 8 times
    reset();attach();prologue_targeting_game::active=0;tickStart();
    auto *socket=worlds+638*16;
    hlock::socket=socket;
    auto &sample=defense_view::sample;
    sample.owner=rigOwner(actor,655);sample.simulation=g_simTicks.load();sample.root=637;
    sample.epoch=g_renderEpoch.load();sample.impact=nowMs-67;sample.shownAt=nowMs;sample.raw=fing::fromPose(socket);
    bladeSetLocal=[](u8 *e,const float *offset,const float *){
        ++attachmentCalls;
        float *w=(float*)(e+0x150);std::memcpy(w,hlock::socket,64);
        for(int k=0;k<3;++k)for(int i=0;i<3;++i)w[12+k]+=w[i*4+k]*offset[i];
    };
    const unsigned prior=attachmentCalls;
    socket[12]=-5.5f;socket[0]=socket[10]=cosf(.1658f);socket[2]=sinf(.1658f);socket[8]=-socket[2];
    sample.shown=fing::fromPose(socket);sample.wristCm=5.5f;sample.turnDeg=9.5f;
    syncRecoilForView();syncRecoilForView();
    auto *mesh=(float*)(gadget+0x150);
    assert(attachmentCalls==prior+1&&mesh[8]==socket[8]&&mesh[12]<-4);
    // No late write into a new rig or a hidden blade. Restore using current
    // socket on the first valid frame, even with no fresh impact.
    socket[12]=0;socket[0]=socket[10]=1;socket[2]=socket[8]=0;
    ++rigEpoch;syncRecoilForView();--rigEpoch;
    swordState=sword::S_SHEATHED;syncRecoilForView();swordState=sword::S_DRAWN;
    assert(attachmentCalls==prior+1);
    nowMs+=15;syncRecoilForView();assert(attachmentCalls==prior+2&&mesh[12]==2&&mesh[8]==0);
    nowMs+=150;socket[12]=50;syncRecoilForView();assert(attachmentCalls==prior+2);
    hlock::socket=nullptr;
    std::puts("tutorial frozen pose: actual wrapper/cache and recoil pre-view refresh PASS");
}
