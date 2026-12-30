// Exercise the actual contact snapshot, guard receipt and NPC response
// listener against controlled actor/message storage, with no game loaded.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <atomic>
#include <array>
#include <limits>
#include "combat_style.h"
#include "windup_cut.h"
using u8=unsigned char;using u32=std::uint32_t;using u64=std::uint64_t;
static int count=0;
static void require(bool x,int line){
    ++count;
    if(!x){std::fprintf(stderr,"windup test failed at %d\n",line);std::abort();}
}
#define check(x) require((x),__LINE__)
constexpr int NR=2;
static u64 now=0;
alignas(16) static u8 enemy[0x4800],other[0x4800],hero[0x4800],ctrl[0x400],manager[0x100];
static u8 *reg[NR]={enemy,other};
static u32 regGen[NR]={2,5};
static u64 regBornAt[NR]={1900,1900};
static u64 GetTickCount64(){return now;}
static void AcquireSRWLockShared(int*){}
static void ReleaseSRWLockShared(int*){}
static const char* enemyLabel(u8*){return "target";}
static void logf(const char*,...){}
static float rdF(u8*ptr){float x;std::memcpy(&x,ptr,4);return x;}
static bool readable(const void *p,size_t){return p!=nullptr;}
static u32 windupMsFor(u64 k){return k==77?620:900;}
namespace fp {static std::atomic<u64> rigEpoch{4};}
namespace gtr {
struct Ph{u8 *own;int st;u64 at,start,def,occurrence;bool parryEnd;u64 landAt,blowStart;};
struct AK{u8 *own;u64 atk;u32 sup;int kind;u64 at;};
static int akLock,phLock; static Ph ph[2];static AK ak[2];
static bool isMeleeDef(u64 d){return d==99;}
static int duration=620;
static int reachMs(u64){return duration;}
}
#include "guard_focus.h"
static guard_focus::Read focus=guard_focus::Read::Hero;
static guard_focus::Read guardFocus(u8*,bool crossStyle){check(crossStyle);return focus;}
#include "windup_reaction_game.inc"
#include "windup_cut_game.inc"

static void windows(){
    using namespace windup_cut;
    gtr::duration=620;
    now=2391; // 391 ms after wind-up, delivered after defense wait
    gtr::ph[0]={enemy,1,2000,2000,99,103,false,0,2000};
    auto &p=gtr::ph[0];
    auto first=cutWindow(0,now);
    check(first.matches(enemy,4,2,2391));
    check(!first.matches(other,4,2,2391));
    check(!first.matches(enemy,3,2,2391));
    check(!first.matches(enemy,4,3,2391));
    check(!first.matches(enemy,4,2,2392));
    check(first.chance()==0 && !first.allowReaction());
    now+=78;check(keepAttacking(first,enemy));
    auto& paid=windupReceipts[0];paid={};
    check(!recordOpening(0,first,enemy,27.f,27.f,true,false,51));
    check(!paid.spent(first));
    check(recordOpening(0,first,enemy,26.8f,4.6f,true,true,52));
    check(!recordOpening(0,first,enemy,26.8f,4.6f,true,true,52));
    check(paid.spent(first));
    p.st=2;p.at=now;
    auto late=cutWindow(0,now);
    check(late.striking && paid.spent(late));
    check(!windupReceipts[1].spent(late));
    late.actor=other;check(!paid.spent(late));
    late=first;late.scene++;check(!paid.spent(late));
    late=first;late.generation++;check(!paid.spent(late));
    p.landAt=now;check(!cutWindow(0,now).actor);p.landAt=0;
    p.parryEnd=true;check(!keepAttacking(first,enemy));p.parryEnd=false;
    p.st=3;check(!cutWindow(0,now).actor);
    p.st=1;p.occurrence++;p.start=p.at=p.blowStart=++now;
    check(!keepAttacking(first,enemy));
    auto next=cutWindow(0,now);
    check(next.allowReaction() && next.chance()==1 && !paid.spent(next));
    check(paid.landed(next,4.6f,0));
    check(!paid.landed(first,27,3) && paid.spent(next));
    focus=guard_focus::Read::Other;check(!cutWindow(0,now).actor);focus=guard_focus::Read::Hero;
    p.def=11;check(!cutWindow(0,now).actor);
    gtr::duration=0;
    gtr::ak[0]={enemy,77,0xE00,0,now-1};check(!cutWindow(0,now).actor);
    gtr::ak[0].at=now;check(cutWindow(0,now).reach==620);
    gtr::ak[0].sup=0;check(!cutWindow(0,now).actor);
    p.def=99;gtr::ak[0]={};check(cutWindow(0,now).reach==900);
    check(!cutWindow(0,now+3000).actor);
    const auto born=regBornAt[0];regBornAt[0]=now+10;check(!cutWindow(0,now+11).actor);regBornAt[0]=born;
    p.start--;check(!cutWindow(0,now).actor);++p.start;
    check(!cutWindow(0,p.start-1).actor);
    check(!cutWindow(1,now).actor);
    check(!Delivery::current.actor);
    {Delivery d(first);check(Delivery::current.occurrence==103);
     {Delivery nested({});check(!Delivery::current.actor);}
     check(Delivery::current.occurrence==103);}
    check(!Delivery::current.actor);
    for(auto duration:{203,310,499,620,900,1233,2397}){
        for(auto hz:{30,36,45,60,72,80,90,100,120,144,165}){
            first.reach=duration;
            float prev=1;
            for(int frame=0; frame<=hz*3; ++frame){
                first.touch=first.start+(frame*1000)/hz;
                const auto t=first.touch-first.start;
                check(first.chance()<=prev && first.chance()>=0);prev=first.chance();
                if(t*2>=first.reach)check(!first.allowReaction());
                check(first.allowReaction()==first.allowReaction());
            }
        }
    }
    first.reach=800;
    for(auto dt:{0,100,200,300,399,400,410,800}){
        first.touch=first.start+dt;
        int reacted=0;
        for(int i=1;i<=20000;++i){
            first.occurrence=i;
            if(first.allowReaction())++reacted;
        }
        check(std::abs(reacted/20000.f-std::max(0.f,1.f-dt/400.f))<.012f);
        if(dt>=400)check(!reacted);
    }
    gtr::ak[0]={};
}
template<class T>static void put(u8*p,T value){std::memcpy(p,&value,sizeof value);}
static int forwarded=0;
static int native(u8*,u8*){++forwarded;return 7;}
static void response(){
    using namespace windup_response;
    original=native;
    alignas(16) std::array<u8,0x200> data{};
    u8 *msg=data.data();
    put(ctrl+0x28,manager);put(ctrl+0x38,enemy);put(enemy+0x9C0,manager);
    put(msg+0x30,enemy);put(msg+0x48,hero);put(msg+0x94,-22.19f);
    put(enemy+0x1974,4.6f);put(enemy+0x3DFC,0u);
    for(u32 flags:{0x11c00041u,0x19c00041u,0x01400041u,0x01c00001u})
        for(u32 k=0;k<64;++k){
            put(msg+0x90,flags|(k<<11));
            auto before=data;
            check(handler(ctrl,msg)==7);
            Scope scope(true,enemy,hero,26.8f);
            check(handler(ctrl,msg)==7);
            Message exact(enemy,msg);
            {Message nested(enemy,msg);check(handler(ctrl,msg)==7);
             {Message deeper(enemy,msg);check(handler(ctrl,msg)==7);}
             check(handler(ctrl,msg)==7);}
            {Scope disabled(false,enemy,hero,26.8f);check(handler(ctrl,msg)==7);}
            const bool skip=(flags&0x41)==0x41 && (k==1 || k==2);
            check(handler(ctrl,msg)==(skip?0:7));
            check(scope.consumed==skip);check(handler(ctrl,msg)==7);
            check(data==before);
        }
    put(msg+0x90,0x11c01041u);
    Scope scope(true,enemy,hero,26.8f);
    Message direct(enemy,msg);
    auto reject=[&]{check(handler(ctrl,msg)==7 && !scope.consumed);};
    put(ctrl+0x38,other);reject();put(ctrl+0x38,enemy);
    put(ctrl+0x28,other);reject();put(ctrl+0x28,manager);
    put(msg+0x30,other);reject();put(msg+0x30,enemy);
    put(msg+0x48,other);reject();put(msg+0x48,hero);
    for(float h:{-1.f,0.f,26.8f,30.f,std::numeric_limits<float>::quiet_NaN()}){
        put(enemy+0x1974,h);reject();
    }
    put(enemy+0x1974,4.6f);
    put(enemy+0x3DFC,2u);reject();put(enemy+0x3DFC,0u);
    for(float f:{0.f,1.f,-26.8f,-100.f,std::numeric_limits<float>::quiet_NaN()}){
        put(msg+0x94,f);reject();
    }
    put(msg+0x94,-22.19f);put(msg+0x90,0x13c01041u);put(msg+0x1A0,9u);reject();
    put(msg+0x90,0x11c01041u);
    check(!scope.consumed && handler(ctrl,msg)==0 && scope.consumed);
}
int main(){
    for(bool classic:{false,true}){combat_style::useClassic=classic;windows();response();}
    std::printf("PASS windup contact, phase, receipt and native response in both styles: %d checks, %d native forwards\n",count,forwarded);
}
