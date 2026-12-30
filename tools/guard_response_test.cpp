#include "../mod/src/guard_response.h"
#include <atomic>
#include <cassert>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include "../mod/src/guard_brace.h"

// Use the real game-thread adapter and clock policy. Only the native actor
// database, simulation state and final animation dispatch are test doubles.
using u8=unsigned char;
using u64=std::uint64_t;
using blade_clash::GuardKey;
static constexpr int NR=3;
static constexpr u64 startMs=107313656;
static u64 nowMs;
static u64 GetTickCount64(){return nowMs;}
static u8 actors[NR],clips[NR],databases[NR];
alignas(16) static u8 hero;
static u8 *reg[NR];
static unsigned regGen[NR];
static struct {int xr=4;} g_cfg;
static bool g_playFlat,third,cinematic,fnOk,pSeq,responsePending;
static guard_response::Response responses[NR];
static unsigned nGbAnim,nGbAnimRefused;
static char pbWhy[100];
namespace fp {
static std::atomic<u64> rigEpoch{7};
static std::atomic<int> rigKind{655};
static u8 *heroPtr(){return &hero;}
}
namespace vrin {static bool manualThird(){return third;}}
static bool activityBody(){return cinematic;}

struct Actor {
    bool gone=false,attacking=false,broken=false,noClip=false,noTiming=false;
    bool busy=false,priorBlockBusy=false,otherRefusal=false,rebound=false;
    guard_response::NativeBlock live{};
    struct Timing {bool ok=true,synth=false;u8 *seq=nullptr;} timing;
    unsigned attempts=0,starts=0;
    bool previous=false;
    u64 started=0,stroke=0;
};
static Actor state[NR];
static int indexOf(const u8 *e){
    for(int i=0;i<NR;++i)if(e==&actors[i])return i;
    assert(false&&"unknown actor");
    return 0;
}
namespace cbt {namespace eg {static bool brokenFor(int i,u64){return state[i].broken;}}}
static bool alive(u8 *e){return e==&hero||!state[indexOf(e)].gone;}
static int phase(u8 *e){return state[indexOf(e)].attacking?1:0;}
static u8 *ownReaction(u8 *e,int result){
    assert(result==9);
    const auto i=indexOf(e);
    return state[i].noClip?nullptr:&clips[i];
}
static u8 *dbOf(u8 *e){return &databases[indexOf(e)];}
static u64 hashOf(u8 *db,u8 *clip){
    for(int i=0;i<NR;++i)if(db==&databases[i]&&clip==&clips[i])return 100+i;
    assert(false&&"foreign animation set");
    return 0;
}
static const Actor::Timing *seqFor(u64 hash,bool create){
    assert(!create&&hash>=100&&hash<100+NR);
    auto &s=state[hash-100];
    return s.noTiming?nullptr:&s.timing;
}
static bool seqBelievable(const u8 *sequence,const u8 *clip){return sequence==clip;}
static const char *enemyLabel(u8 *){return "fixture";}
static void logf(const char*,...){}
static bool playBlock(u8 *actor,u64 hash,const GuardKey *key,bool previous){
    const int i=indexOf(actor);
    assert(key&&key->actor==actor&&key->scene==fp::rigEpoch&&key->generation==regGen[i]);
    assert(key->stroke&&hash==u64(100+i)&&!state[i].attacking&&!state[i].broken);
    auto &s=state[i];++s.attempts;s.previous=previous;
    // A previous native receipt can account for an overlapping block but
    // never for an unrelated busy action. The engine API itself is mocked.
    const bool recovery=s.rebound && responses[i].recovering(*key,nowMs,-1,2,s.live);
    if(s.busy||(s.priorBlockBusy&&!previous)||
       (s.rebound&&!guard_response::canPresent(-1,2,recovery,previous,false))){
        std::strcpy(pbWhy,"the enemy is busy - unrelated action");return false;
    }
    if(s.otherRefusal){std::strcpy(pbWhy,"no usable animation");return false;}
    s.started=nowMs;s.stroke=key->stroke;++s.starts;
    return true;
}
namespace brace {
static int attack(u8 *en){return phase(en);}
static int scheduleCount;
static guard_brace::Intent lastIntent;
static void schedule(int,const GuardKey&,guard_brace::Intent intent,u64){
    ++scheduleCount;lastIntent=intent;
}
}
#include "../mod/src/guard_response_game.inc"

static void reset(){
    nowMs=startMs;fnOk=pSeq=true;g_cfg.xr=4;fp::rigEpoch=7;fp::rigKind=655;
    third=cinematic=g_playFlat=responsePending=false;nGbAnim=nGbAnimRefused=0;
    for(int i=0;i<NR;++i){
        reg[i]=&actors[i];regGen[i]=2;
        state[i]={};state[i].timing.seq=&clips[i];responses[i]={};
    }
}
static GuardKey contact(int i,u64 stroke,u64 at){return {reg[i],fp::rigEpoch,stroke,at,regGen[i]};}
static void observe(int i,u64 t){responses[i].note(contact(i,0,0),t);}
static void tick(u64 ms){nowMs=ms;blockResponseTick(ms);}
static void request(int i,u64 stroke,u64 touch,u64 now){
    nowMs=now;
    assert(requestBlockResponse(i,contact(i,stroke,touch),true));
}

static void firstOpponent(){
    using guard_response::canPresent;
    using guard_response::BlockPlan;
    for(int state=-1;state<=5;++state)for(int defense=-1;defense<=4;++defense){
        for(bool matches:{false,true})for(bool prior:{false,true})for(bool live:{false,true}){
            const bool expect=state==-1 && (defense==-1 || (defense<=2 && matches && (prior || live)));
            assert(canPresent(state,defense,matches,prior,live)==expect);
        }
    }
    for(int hz:{30,45,60,72,80,90,120,144,165}){
        reset();state[0].priorBlockBusy=true;
        // Plan time used as a simulated early DefSet, not as proof of playback.
        state[0].rebound=true;
        state[0].live={&state[0],&hero,&clips[0],100,3471};
        responses[0].note(contact(0,0,0),109770765,state[0].live);
        BlockPlan plan;
        assert(plan.accepts(contact(0,109771641,109770984),109770734));
        assert(!plan.accepts(contact(0,109772314,109771562),109770734));
        assert(!plan.accepts(contact(1,109772314,109771562),109770734));
        assert(plan.accepts(contact(0,109772314,109771562),109771450));
        auto recycled=contact(0,109772314,109771562);++recycled.generation;
        assert(!plan.accepts(recycled,109771450));
        for(u64 at:{109770984ull,109771562ull}){
            request(0,at+600,at,at+16);
            for(unsigned j=0;j<15 && responsePending;++j)tick(at+16+1000*j/hz);
            assert(state[0].started>=at+32 && state[0].started<=at+120 && state[0].previous);
        }
        assert(state[0].starts==2&&!nGbAnimRefused&&!responses[0].consumed);
        assert(!responses[0].previousNative(109771966));
    }
}
static void reboundReceipts(){
    // Two release traces in dec12-retreat. The live failure was attack -1,
    // defence 2, ownBlock false and prior true. Live slot rebinding and
    // exact instance identities here are simulated, not logged in that build.
    struct Sample {u64 native,first,seen,second,firstStroke,secondStroke;};
    const Sample cases[]={
        {111780328,111780437,111780484,111780921,111781108,111781728},
        {111884140,111884171,111884203,111884625,111884774,111885252}
    };
    for(const auto &s:cases)for(int hz:{30,45,60,72,80,90,120,144,165}){
        reset();auto &a=state[0];auto &r=responses[0];
        const guard_response::NativeBlock proof{&a,&hero,&clips[0],100,4321};
        r.newDefence();r.note(contact(0,0,0),s.native,proof);
        request(0,s.firstStroke,s.first,s.first+16);
        tick(s.seen);
        assert(!a.attempts&&r.consumed==s.native&&!r.pending);
        request(0,s.secondStroke,s.second,s.second+16);
        const auto now=s.second+32;
        assert(!guard_response::canPresent(-1,2,false,true,false));
        assert(r.recovering(r.key,now,-1,2,proof));
        for(int attack:{0,1,2,3,4})assert(!r.recovering(r.key,now,attack,2,proof));
        for(int defence:{-1,0,1,3,4})assert(!r.recovering(r.key,now,-1,defence,proof));
        for(int i=0;i<10;++i){
            auto live=proof;auto k=r.key;
            if(i==0)live.component=&state[1];
            if(i==1)live.attacker=&actors[1];
            if(i==2)live.resource=&clips[1];
            if(i==3)++live.instance;
            if(i==4)++live.hash;
            if(i==5)++k.generation;
            if(i==6)++k.scene;
            if(i==7)k.actor=&actors[1];
            if(i==8)k.stroke=s.firstStroke;
            if(i==9)live.instance=0xffffffffu;
            assert(!r.recovering(k,now,-1,2,live));
        }
        auto old=r;old.newDefence();
        assert(!old.recovering(old.key,now,-1,2,proof)&&!old.previousNative(now));
        old=r;old.consumed=0;old.observed=old.key.at-140;
        assert(!old.recovering(old.key,now,-1,2,proof));
        --old.observed;assert(old.recovering(old.key,now,-1,2,proof));
        old=r;old.native.instance=0xffffffffu;
        assert(!old.native.sameCycle(old.native));
        assert(!r.recovering(r.key,s.native+1201,-1,2,proof));
        a.rebound=true;a.live=proof;
        for(int j=0;j<32&&r.pending;++j)tick(s.second+16+1000*j/hz);
        assert(a.starts==1&&a.stroke==s.secondStroke&&a.previous&&!nGbAnimRefused);
        assert(a.started>=now&&a.started<=s.second+120);
        assert(!r.recovering(r.key,now,-1,2,proof));
        request(0,s.secondStroke,s.second,s.second+60);
        tick(s.second+120);assert(a.starts==1);
    }
    std::puts("PASS both native guard recovery timelines, simulated rebound, attack, ownership, instance, generation and rollover isolation at 30-165 Hz");
}
static void nativeReceipts(){
    for(int dt:{-140,-32,0,16,32}){
        reset();
        const u64 clip=dt<0?startMs-u64(-dt):startMs+dt;
        if(dt<0)observe(0,clip);
        request(0,90,startMs,startMs);
        if(dt>=0)observe(0,clip);
        tick(startMs+32);
        assert(!responsePending&&!state[0].attempts&&responses[0].consumed==clip);
        request(0,90,startMs+40,startMs+40);tick(startMs+80);
        assert(!state[0].attempts);
        // Follow-up inside the old 900/1200 ms blanket suppression window.
        // A fresh guard decision here is synthetic, not inferred from damage.
        const u64 next=startMs+469;
        state[0].priorBlockBusy=true;
        request(0,91,next,next);tick(next+32);
        assert(state[0].previous&&state[0].starts==1&&state[0].stroke==91);
        request(0,92,next+1400,next+1400);tick(next+1432);
        assert(!state[0].previous&&state[0].starts==1&&responsePending);
        tick(next+1521);assert(!responsePending&&nGbAnimRefused==1);
    }
    reset();observe(0,startMs-141);request(0,1,startMs,startMs);tick(startMs+32);
    assert(state[0].starts==1&&state[0].previous&&!responses[0].consumed); // too old to count, still identifies a prior block
    reset();observe(0,startMs);request(0,1,startMs,startMs);tick(startMs);
    request(0,2,startMs+76,startMs+76);tick(startMs+108);
    assert(state[0].starts==1&&state[0].previous); // receipt used only once
    reset();observe(1,startMs);request(0,1,startMs,startMs);request(1,1,startMs,startMs);tick(startMs+32);
    assert(state[0].starts==1&&!state[0].previous&&!state[1].starts);
    reset();state[0].busy=true;request(0,1,startMs,startMs);tick(startMs+32);
    observe(0,startMs+36);tick(startMs+37);
    assert(!responsePending&&state[0].attempts==1&&!state[0].starts);
}

static void deadlines(){
    for(unsigned hz:{30,36,45,60,72,75,80,90,100,120,144,165}){
        reset();
        for(unsigned n=0;n<6;++n){
            const u64 touch=startMs+98*n;
            request(0,60+n,touch,touch);
            request(0,60+n,touch,touch+1);
            for(unsigned frame=0;frame*1000u/hz<97;++frame)tick(touch+frame*1000u/hz);
            assert(!responsePending&&state[0].starts==n+1&&state[0].attempts==n+1);
            assert(state[0].started>=touch+32&&state[0].started<=touch+32+(1000+hz-1)/hz);
            assert(state[0].stroke==60+n);
        }
    }
    reset();request(0,1,startMs,startMs+86);assert(!responsePending);
    request(0,1,startMs,startMs+85);assert(responsePending);
    tick(startMs+120);assert(state[0].starts==1);
    reset();request(0,1,startMs,startMs);tick(startMs+121);
    assert(!state[0].attempts&&!responsePending&&nGbAnimRefused==1);
    reset();request(0,1,startMs,startMs);request(0,2,startMs+15,startMs+15);
    request(0,3,startMs+10,startMs+16);tick(startMs+32);
    assert(responsePending&&!state[0].attempts);
    tick(startMs+47);assert(state[0].starts==1&&state[0].stroke==2);
    reset();state[0].busy=true;request(0,1,startMs,startMs);
    tick(startMs+31);assert(!state[0].attempts);
    tick(startMs+32);tick(startMs+43);assert(state[0].attempts==1);
    state[0].busy=false;tick(startMs+44);
    assert(!responsePending&&state[0].attempts==2&&state[0].starts==1);
    reset();state[0].otherRefusal=true;request(0,1,startMs,startMs);
    tick(startMs+32);tick(startMs+50);
    assert(!responsePending&&state[0].attempts==1&&!state[0].starts&&nGbAnimRefused==1);
    reset();state[0].busy=true;observe(0,startMs);request(0,1,startMs,startMs);tick(startMs);
    request(0,2,startMs+100,startMs+100);
    for(unsigned i=100;i<=225;++i)tick(startMs+i);
    assert(state[0].previous&&state[0].attempts==8&&!state[0].starts&&!responsePending);
    assert(nGbAnimRefused==1); // no override of an unrelated busy actor
}

static void safety(){
    // A real clip was already observed before the opponent's next attack.
    // Accept the receipt, never interrupt that attack to replay it.
    {
        reset();auto &a=state[0];auto &r=responses[0];
        const guard_response::NativeBlock proof{&a,&hero,&clips[0],100,4321};
        request(0,8,startMs,startMs);
        r.newDefence();r.note(contact(0,0,0),startMs+16,proof);
        a.attacking=true;tick(startMs+47);
        assert(r.consumed==startMs+16 && !r.pending && !a.attempts);
    }
    for(int mode=0;mode<16;++mode){
        reset();request(0,8,startMs,startMs);
        switch(mode){
            case 0:reg[0]=nullptr;break;
            case 1:reg[0]=reg[1];break;
            case 2:++regGen[0];break;
            case 3:++fp::rigEpoch;break;
            case 4:state[0].attacking=true;break;
            case 5:state[0].broken=true;break;
            case 6:state[0].gone=true;break;
            case 7:cinematic=true;break;
            case 8:third=true;break;
            case 9:g_playFlat=true;break;
            case 10:fp::rigKind=634;break;
            case 11:state[0].noClip=true;break;
            case 12:state[0].noTiming=true;break;
            case 13:state[0].timing.ok=false;break;
            case 14:state[0].timing.synth=true;break;
            case 15:state[0].timing.seq=&clips[1];break;
        }
        tick(startMs+33);tick(startMs+100);
        assert(!responsePending&&!state[0].attempts&&!nGbAnim);
    }
    reset();reg[0]=&hero;request(0,1,startMs,startMs);tick(startMs+40);assert(!responsePending&&!nGbAnim);
    for(int mode=0;mode<3;++mode){
        reset();observe(0,startMs);
        if(mode==0)++regGen[0];else if(mode==1)++fp::rigEpoch;else reg[0]=reg[1];
        request(0,1,startMs,startMs);tick(startMs+32);
        assert(nGbAnim==1&&responses[0].consumed==0);
    }
    reset();auto k=contact(0,1,startMs);
    assert(requestBlockResponse(0,k,false)&&!responsePending);
    for(int mode=0;mode<4;++mode){
        reset();brace::scheduleCount=0;
        fnOk=mode!=0;pSeq=mode==0;state[0].attacking=mode==2;
        assert(requestBlockResponse(0,k,true)&&responsePending);
        tick(startMs+16);assert(!brace::scheduleCount);
        tick(startMs+(mode==3?86:32));
        assert(!responsePending&&!state[0].attempts&&!nGbAnim);
        assert(brace::scheduleCount==(mode<2?1:0));
        if(mode<2)assert(brace::lastIntent==guard_brace::Intent::Passive);
        requestBlockResponse(0,k,true);assert(!responsePending);
    }
    reset();assert(requestBlockResponse(1,k,true)&&!responsePending);
    ++k.generation;assert(requestBlockResponse(0,k,true)&&!responsePending);
    assert(!requestBlockResponse(-1,k,true)&&!requestBlockResponse(NR,k,true));
    assert(!requestBlockResponse(0,contact(0,0,startMs),true));
    g_cfg.xr=0;assert(!requestBlockResponse(0,contact(0,1,startMs),true));
    reset();request(0,1,startMs,startMs);state[0].busy=true;tick(startMs+32);
    state[0].broken=true;tick(startMs+45);assert(!responsePending&&!nGbAnim);
}
// Exercise the actual playback/retirement code separately from the scheduler.
// A weak handle points at a stable slot until the engine clears it or the
// caller unregisters it. Stopping an action may synchronously clear either
// that action or the next one, including inside launch.
namespace playback {
struct Action {
    u8 data[0x38]{};
    u8 *actor=nullptr;
    u8 **weak=nullptr;
    unsigned launches=0,stops=0,detached=0;
};
static_assert(offsetof(Action,actor)==0x38);
static Action actions[16];
static int regIdx(const u8 *actor){
    for(int i=0;i<NR;++i)if(actor&&reg[i]==actor)return i;
    return -1;
}
static Action& lookup(u8 *address,unsigned offset=0){
    for(auto &a:actions)if(reinterpret_cast<u8*>(&a)+offset==address)return a;
    assert(false&&"unknown action");return actions[0];
}
static bool readable(u8 *address,unsigned bytes){
    assert(bytes==8);
    return lookup(address,0x38).weak!=nullptr;
}
static void pHReg(u8 *where,u8 **slot){
    auto &a=lookup(where,0x10);
    assert(!a.weak&&*slot==a.data);a.weak=slot;
}
static void pHUnreg(u8 *where,u8 **slot){
    auto &a=lookup(where,0x10);
    assert(a.weak==slot&&*slot==a.data);a.weak=nullptr;++a.detached;
}
static void replayStopped(u8 *a);
static bool retireOnStop=false,retireOnLaunch=false;
static Action *retireOther=nullptr;
static void (*onStop)()=nullptr;
static void (*onLaunch)()=nullptr;
static void retire(Action &a){
    assert(a.weak&&*a.weak==a.data);
    *a.weak=nullptr;a.weak=nullptr;replayStopped(a.data);
}
static void pStop(u8 *action){
    auto &a=lookup(action);
    assert(a.weak&&*a.weak==action&&a.launches==1&&!a.stops);
    ++a.stops;
    if(retireOnStop)retire(a);else replayStopped(action);
    if(retireOther){retire(*retireOther);retireOther=nullptr;}
    if(onStop){const auto callback=onStop;onStop=nullptr;callback();}
}
static void (*oStopH)(u8 *)=nullptr;
static void pLaunch(u8 *action){
    auto &a=lookup(action);
    assert(a.weak&&*a.weak==action&&!a.launches);++a.launches;
    if(retireOnLaunch)retire(a);
    if(onLaunch){const auto callback=onLaunch;onLaunch=nullptr;callback();}
}
#include "../mod/src/guard_playback.inc"
static void fresh(){
    for(auto &slot:ownedBlocks){slot.release(false);slot.running=nullptr;}
    for(auto &a:actions){assert(!a.weak);a={};}
    reset();oStopH=nullptr;retireOnStop=retireOnLaunch=false;retireOther=nullptr;onStop=onLaunch=nullptr;
}
static bool begin(unsigned n,int actor,u64 stroke,u64 clip=44){
    auto *next=reserveBlock();assert(next);
    auto &a=actions[n];a.actor=reg[actor];
    return startPhysicalBlock(*next,a.data,contact(actor,stroke,nowMs),clip);
}
static void run(){
    fresh();auto &a=actions[0],&b=actions[1],&c=actions[2],&d=actions[3];
    assert(begin(0,0,1));nowMs+=50;assert(begin(1,1,1));
    assert(a.weak&&b.weak&&!a.stops&&!b.stops);
    nowMs+=419;retireOnStop=true;assert(begin(2,0,2));
    assert(!a.weak&&a.stops==1&&!a.detached&&b.weak&&!b.stops&&c.launches==1);
    nowMs+=45;oStopH=pStop;retireOnStop=false;assert(begin(3,1,2));
    assert(!b.weak&&b.stops==1&&b.detached==1&&c.weak&&!c.stops&&d.launches==1);
    replayStopped(a.data);replayStopped(nullptr);releaseFinishedBlocks(nowMs);
    assert(c.weak&&d.weak); // old callbacks cannot clear a different action
    replayStopped(c.data);releaseFinishedBlocks(nowMs);
    assert(c.detached==1&&!c.stops&&!c.weak&&d.weak);
    releaseFinishedBlocks(nowMs+1500);assert(d.weak);
    releaseFinishedBlocks(nowMs+1501);releaseFinishedBlocks(nowMs+2000);
    assert(d.detached==1&&d.stops==1&&!d.weak);

    fresh();assert(begin(0,0,1));retireOnStop=true;retireOther=&b;nowMs+=75;
    assert(!begin(1,0,2));assert(a.stops==1&&!a.weak&&!b.weak&&!b.launches);
    assert(begin(2,0,3));assert(c.weak&&c.launches==1);
    fresh();assert(begin(0,0,1));retireOnStop=true;
    onStop=[](){
        assert(ownedBlocks[0].releasing&&!ownedBlocks[0].handle);
        releaseFinishedBlocks(nowMs);
        assert(reserveBlock()!=&ownedBlocks[0]);
        assert(begin(2,1,1)); // new actor during the retiring stop callback
    };
    nowMs+=469;assert(begin(1,0,2));assert(!onStop);
    assert(!ownedBlocks[0].releasing&&!ownedBlocks[0].handle&&reserveBlock()==&ownedBlocks[0]);
    assert(a.stops==1&&!a.detached&&b.weak&&c.weak&&!b.stops&&!c.stops);
    fresh();assert(begin(0,0,1));
    onStop=[](){
        assert(ownedBlocks[0].releasing&&ownedBlocks[0].handle);
        releaseFinishedBlocks(nowMs); // must not detach twice
        assert(actions[0].weak&&!actions[0].detached);
    };
    nowMs+=470;assert(begin(1,0,2));assert(!onStop&&!a.weak&&a.detached==1);
    // Nested starts cannot replace an unlaunched action for the same actor.
    fresh();assert(begin(0,0,1));retireOnStop=true;
    onStop=[](){
        assert(!begin(2,0,3)); // no stop on an action still awaiting launch
    };
    nowMs+=469;assert(begin(1,0,2));
    assert(!a.weak&&b.weak&&b.launches==1&&!b.stops&&!c.weak&&!c.launches);
    // If old and pending handles are both retired, a different actor started
    // reentrantly must not be detached by the outer failed launch.
    fresh();assert(begin(0,0,1));retireOnStop=true;retireOther=&b;
    onStop=[](){
        assert(begin(2,1,1));
    };
    nowMs+=469;assert(!begin(1,0,2));
    assert(!a.weak&&!b.weak&&c.weak&&c.launches==1&&!c.detached&&!c.stops);
    // A synchronous stop callback can also invalidate the target.
    fresh();assert(begin(0,0,1));retireOnStop=true;
    onStop=[](){++regGen[0];};
    nowMs+=469;assert(!begin(1,0,2));
    assert(!a.weak&&!b.weak&&!b.launches);
    fresh();assert(begin(0,0,1));retireOnStop=true;
    onStop=[](){++fp::rigEpoch;};
    nowMs+=469;assert(!begin(1,0,2));
    assert(!a.weak&&!b.weak&&!b.launches);
    fresh();assert(begin(0,0,1));retireOnStop=true;
    onStop=[](){reg[0]=nullptr;};
    nowMs+=469;assert(!begin(1,0,2));
    assert(!a.weak&&!b.weak&&!b.launches);
    fresh();assert(begin(0,0,1));retireOnStop=true;
    onStop=[](){actions[1].actor=reg[1];};
    nowMs+=469;assert(!begin(1,0,2));
    assert(!a.weak&&!b.weak&&!b.launches);
    // A callback between reservation and action creation can take the slot.
    fresh();auto *reserved=reserveBlock();assert(reserved);assert(begin(0,0,1));
    b.actor=reg[1];assert(!startPhysicalBlock(*reserved,b.data,contact(1,1,nowMs),44));
    assert(a.weak&&*a.weak==a.data&&a.launches==1&&!b.weak&&!b.launches);
    fresh();retireOnLaunch=true;assert(!begin(0,0,1));
    releaseFinishedBlocks(nowMs+2000);assert(!a.weak&&!a.stops&&!a.detached);
    fresh();retireOnLaunch=true;
    onLaunch=[](){
        retireOnLaunch=false;
        assert(!begin(1,0,2)); // nested callback while first launch unwinds
        assert(begin(2,1,1));
    };
    assert(!begin(0,0,1));
    assert(!onLaunch&&!a.weak&&!b.weak&&c.weak&&c.launches==1&&reserveBlock()==&ownedBlocks[0]);
    fresh();assert(begin(0,0,1));retire(a);assert(begin(1,0,2));
    assert(!a.stops&&!a.detached&&b.launches==1&&b.weak);
    fresh();assert(begin(0,0,1));nowMs+=42;assert(begin(1,0,2,45));
    assert(a.weak&&b.weak&&!a.stops&&!b.stops); // different clip

    for(int mode=0;mode<4;++mode){
        fresh();assert(begin(0,0,1));
        if(mode==0)++regGen[0];             // recycled actor address
        if(mode==1)reg[0]=nullptr;         // actor lost from registry
        if(mode==2)++fp::rigEpoch;         // crossed scenes
        if(mode==3)a.actor=&actors[1];     // handle no longer owns target
        nowMs+=50;
        if(mode!=1)assert(begin(1,0,2));
        assert(!a.stops);
        releaseFinishedBlocks(nowMs+1600);
        assert(!a.stops&&!a.weak&&a.detached==1);
    }
    fresh();
    for(int i=0;i<12;++i)assert(begin(i,i%NR,i+1,100+i));
    assert(!reserveBlock());replayStopped(actions[6].data);releaseFinishedBlocks(nowMs);
    assert(reserveBlock()&&begin(12,0,13,199));
    for(int i=0;i<13;++i)assert(!actions[i].stops);
    fresh();
    std::puts("PASS production playback: interleaved actors, stop callback retires old/new handles, natural retirement, timeout, recycled identity, clip and slot isolation");
}
}
#include "guard_brace_test.inc"
int main(){
    braceTest::run();
    firstOpponent();reboundReceipts();nativeReceipts();deadlines();safety();
    playback::run();
    std::puts("PASS production guard response adapter with mock native animation: fresh/consumed receipts, rapid guards, bounded busy retry, expiry, identity, guard break, attacks, timing and mode gates at 30-165 Hz");
}
