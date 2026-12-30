// Exercise the deployed shield feedback and audio adapters against controlled
// game/host sinks, including a swept plate through stereo spark projection.
#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstdio>
#include <mutex>
#include <thread>
#include "../mod/src/melee.h"
#include "../mod/src/strike_motion.h"
#include "../mod/src/combat_contact_identity.h"
#include "../mod/src/guard.h"
#include "../mod/src/shield_impact.h"
#include "../mod/src/world_sparks_view.h"
#include "../mod/src/world_sparks_math.h"
using u64=std::uint64_t;
using u32=std::uint32_t;
static int hero,enemy,other;
static constexpr int NR=2;
static int *reg[NR]={&enemy,&other};
static unsigned regGen[NR]={9,9};
static std::atomic<u32> g_renderEpoch{8},g_consumedLocalOrigin{13};
static bool active=false,g_playFlat=false,g_bfxOn=true,g_parryImpact=true;
static u64 tick=1000;
static u64 GetTickCount64(){return tick;}
static bool activityBody(){return active;}
static bool bfxLogOn(){return false;}
static void logf(const char*,...){}
static struct {int xr=4;float unitsPerM=100;} g_cfg;
namespace vrin{static bool manualThird(){return false;}}
namespace fp {
static std::atomic<u64> rigEpoch{186};
static std::atomic<int> rigKind{655};
static int *heroPtr(){return &hero;}
namespace contacts{
static std::mutex worldSparkMutex;
static bool worldSparkPosted=true;
}}
static world_spark_event::Event published;
struct Output { world_spark_event::Event worldSpark{};u64 hostFrames=0; } output;
static auto *S=&output;
static int writes=0;
static void gvPublishWorldSpark(Output *dest,const world_spark_event::Event& what,u32 origin){
    assert(origin==13 && what.localOrigin==origin);++writes;dest->worldSpark=published=what;
}
static blade_clash::GuardContacts guardEffects;
static blade_clash::GuardKey spawningGuard;
static std::mutex guardEffectsLock;
static void AcquireSRWLockExclusive(std::mutex *p){p->lock();}
static void ReleaseSRWLockExclusive(std::mutex *p){p->unlock();}
static void AcquireSRWLockShared(std::mutex *p){p->lock();}
static void ReleaseSRWLockShared(std::mutex *p){p->unlock();}
namespace cbt {namespace eg {static float vol=.6f;} namespace sfx {static float vol=1.f;}}
namespace ksnd {
static constexpr u64 OBJ_SHIELD=149;
static int posts=0,sounds=0,places=0,registrations=0;
static bool retired=false;
static u64 emitter=0;
static float observedGain=0;
static u32 selected=0;
static bool on=true,ok=true,oPost=true,acceptShield=true,acceptPosition=true;
static bool sweepProjection=false;
static std::atomic<u64> g_muteJinUntil{0};
static bool ourSndAudible(u64,u64){return false;}
static u64 jinWeaponObj(){return 75;}
static auto pVol=+[](u64,u64,float volume){observedGain=volume;return 1;};
static auto pReg=+[](u64 obj,const char*){++registrations;retired=false;return shield_impact::emitter(obj,OBJ_SHIELD)?1:0;};
static bool place(u64 obj,const float *world){
    ++places;
    assert(shield_impact::emitter(obj,OBJ_SHIELD));
    if(sweepProjection)assert(fabsf(world[0]-43.f)<.16f && fabsf(world[2]-100.f)<.16f);
    else assert(world[0]==-340000 && world[1]==42000 && world[2]==931);
    return !retired && acceptPosition;
}
static u32 postRaw(u32 event,u64 obj){
    ++posts;
    assert(event==0xe0c92435u);
    if(!acceptShield)return 0;
    selected=event;emitter=obj;return ++sounds;
}
#include "../mod/src/shield_audio_game.inc"
}
#include "../mod/src/shield_feedback_game.inc"
#include "shield_protected_test.inc"
int main(){
    const shield_impact::Witness hit{{-340000,42000,931},{1,0,0},5.f,100,8,13,186,17};
    blade_clash::GuardKey key{&enemy,186,9301,tick,9};
    auto present=[&](){ShieldFeedback send{key,&hit,17};};
    auto arm=[&](){
        guardEffects.delivered(key,3);
        bool first=false;
        assert(!guardEffects.confirm(key,tick,true,&first)&&first);
    };
    present();assert(!writes && !ksnd::posts);
    arm();present();present();
    auto *r=guardEffects.find(key);
    assert(r && r->plateHandled && r->plateSpark && r->visualPending && r->plateSound==1);
    assert(ksnd::places==1 && ksnd::posts==1 && ksnd::selected==0xe0c92435u && ksnd::emitter==149);
    assert(writes==1 && !fp::contacts::worldSparkPosted && published.point[0]==-3400.f &&
           published.point[1]==420.f && published.issuedMs==tick);
    world_spark_event::Eye eyes[2]={{true,true,8,13,false},{true,true,8,13,false}};
    assert(world_spark_event::pair(published,tick,8,13,true,eyes));
    // The same pass can touch a second actor. The first emitter stays put.
    key.actor=&other;arm();present();
    assert(writes==1 && ksnd::sounds==2 && ksnd::emitter==150);
    tick+=32;finishShieldFeedback(tick);finishShieldFeedback(tick);
    assert(writes==2 && ksnd::sounds==2 && ksnd::emitter==150);
    key.at=tick;
    // A native clip already emitted both effects for this exact receipt.
    ++key.stroke;arm();spawningGuard=key;
    noteShieldSound(0xe0c92435,711);
    guardEffects.posted(key,&hero);spawningGuard={};
    present();assert(writes==2 && ksnd::sounds==2 && guardEffects.find(key)->plateSound==711);
    // An unrelated guard or an unscoped native sound cannot own this shield.
    ++key.stroke;arm();spawningGuard={&enemy,186,key.stroke,tick,9};
    noteShieldSound(0xe0c92435,766);spawningGuard={};noteShieldSound(0x48f73ca1,767);
    ksnd::acceptShield=false;cbt::eg::vol=.3f;present();
    assert(writes==3 && ksnd::sounds==2 && ksnd::posts==3 && !guardEffects.find(key)->plateSound);
    ksnd::acceptShield=true;tick+=33;finishShieldFeedback(tick,false);
    assert(ksnd::sounds==3 && ksnd::posts==4 && ksnd::selected==0xe0c92435u);
    assert(ksnd::observedGain==.5f);
    // The positional flash and audio are independent. A disabled visual
    // or refused sink does not mute the other, and no old effect repeats.
    ++key.stroke;arm();g_bfxOn=false;ksnd::acceptShield=true;present();present();
    assert(writes==3 && ksnd::sounds==4);
    ++key.stroke;arm();g_bfxOn=true;ksnd::on=false;present();present();
    assert(writes==4 && ksnd::sounds==4);
    ksnd::on=true;ksnd::acceptPosition=false;cbt::eg::vol=.6f;
    ++key.stroke;arm();present();assert(writes==5 && ksnd::sounds==5 && ksnd::emitter==75 && ksnd::selected==0xe0c92435u);
    ++key.stroke;arm();ksnd::g_muteJinUntil=tick+60;present();
    assert(writes==6 && ksnd::sounds==5);
    // No fresh effects for a different actor generation, scene, rendering
    // epoch, tracking origin, child rig, flat mode or after a hitch.
    ++key.stroke;arm();
    ++key.generation;present();--key.generation;
    ++fp::rigEpoch;present();--fp::rigEpoch;
    ++g_renderEpoch;present();--g_renderEpoch;
    ++g_consumedLocalOrigin;present();--g_consumedLocalOrigin;
    fp::rigKind=634;present();fp::rigKind=655;
    g_playFlat=true;present();g_playFlat=false;
    active=true;present();active=false;
    tick+=86;present();
    assert(writes==6 && ksnd::sounds==5);
    // A stale emitter needs re-registration and a successful position,
    // never a post at the old location or two accepted sound requests.
    tick+=100;ksnd::acceptPosition=true;ksnd::g_muteJinUntil=0;
    for(unsigned i=0;i<shield_impact::emitterCount;++i){
        key.at=tick;++key.stroke;arm();present();
    }
    const int calls=ksnd::posts,regs=ksnd::registrations,places=ksnd::places;
    ksnd::retired=true;++key.stroke;arm();present();present();
    assert(ksnd::registrations==regs+1 && ksnd::places==places+2 &&
           ksnd::posts==calls+1 && ksnd::selected==0xe0c92435);
    spare::run();
    spare::sweptProjection();
    std::puts("PASS physical shield world spark, scoped sound, fallback, duplicates, volume, stale contacts and rig isolation");
}
