#include <cassert>
#include <initializer_list>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include "guard_focus.h"

namespace {
using U=uintptr_t;
constexpr U enemy=0x010000,hero=0x020000,npc=0x030000,combat=0x040000,other=0x050000;
constexpr U weapon=0x060000,token=0x070000,incoming=0x080000;
uint8_t image[0x90000];
int peer=14;
U mutate=0;unsigned hits=0,n=0;
template<class T>void put(U a,T t){ assert(a+sizeof(t)<=sizeof image);std::memcpy(image+a,&t,sizeof t); }
bool copy(void*d,const void*s,size_t bytes){
    const U a=(U)s;
    if(a<0x10000||a>=sizeof image||bytes>sizeof(image)-a)return false;
    if(a==mutate&&++hits==2)return false;
    std::memcpy(d,image+a,bytes);return true;
}
void init(){
    mutate=hits=0;peer=14;std::memset(image,0,sizeof image);
    put(enemy+0x9c8,combat);put(combat+0x28,enemy);put(combat+0x500,2);put(combat+0x570,weapon);
    put(combat+0x10b0,-1);put(weapon+0x5a8,combat);put(combat+0x510,token);
    put(token+0x30,0);put(token+0x38,npc);put(npc+0x9c8,other);put(other+0x28,npc);
    put(npc+0x1974,125.f);put(npc+0x180,120.f);put(enemy+0x150,1.f);put(hero+0x180,85.f);
}
using R=guard_focus::Read;
using Purpose=guard_focus::Purpose;
R observe(Purpose purpose=Purpose::Incoming){
    return guard_focus::query(enemy,hero,100.f,copy,[](U x){return x==npc?peer:-1;},purpose);
}
void check(R expected,int line){
    const R result=observe();if(result!=expected){std::printf("unexpected target at line %d (%d vs %d)\n",line,int(result),int(expected));std::fflush(stdout);}
    assert(result==expected);
    assert(guard_focus::offTarget(result)==(expected==R::Other));
    assert(guard_focus::noRun(result)==(expected!=R::Unknown&&expected!=R::Hero));++n;
}
#define CHECK(EX) check(R::EX,__LINE__)
}
int main(){
    for(int state=-1;state<8;state++)for(int type=-1;type<11;type++){
        init();put(combat+0x500,state);put(token+0x30,type);
        const bool live=(state==1||state==2)&&(type==0||type==1||type==7);
        check(live?R::Other:R::Unknown,__LINE__);
        put(hero+0x180,-85.f);check(live?R::Other:R::Rear,__LINE__);
        put(token+0x38,hero);check(live?R::Hero:R::Rear,__LINE__);
    }
    for(U m:{enemy+0x9c8,combat+0x500,combat+0x510,token+0x38}){
        init();mutate=m;CHECK(Unknown);
    }
    for(U a:{combat+0x28,npc+0x9c8,other+0x28,weapon+0x5a8,token+0x38}){
        init();put(a,(U)0);CHECK(Unknown);put(a,(U)0xFFF0000);CHECK(Unknown);put(a,(U)hero+1);CHECK(Unknown);
    }
    for(int k:{-1,0,13,15,16,17}){init();peer=k;CHECK(Unknown);}
    init();put(npc+0x1974,0.f);CHECK(Unknown);
    init();put(npc+0x1974,(float)NAN);CHECK(Unknown);
    init();put(npc+0x180,810.f);CHECK(Unknown);
    init();put(combat+0x500,0);put(combat+0x530,npc);CHECK(Unknown);
    init();put(combat+0x500,0);put(hero+0x180,0.f);CHECK(Unknown);
    put(hero+0x184,80.f);CHECK(Unknown);put(hero+0x180,-35.f);CHECK(Rear);
    put(enemy+0x150,(float)NAN);CHECK(Unknown);
    init();put(combat+0x500,-1);put(combat+0x10b0,1);put(combat+0x10b8,npc);put(combat+0x1644,0x123);
    put(other+0x570,incoming);put(incoming+0x5a8,other);put(other+0x500,2);CHECK(Unknown);
    put(incoming+0x650,0x123);CHECK(DefendingOther);
    put(combat+0x500,1);put(token+0x38,hero);CHECK(Hero);
    put(combat+0x10b8,hero);put(token+0x38,npc);CHECK(Hero);
    assert(observe(Purpose::EnemyGuard)==R::Other);++n;
    assert(observe(Purpose::Warning)==R::Other);++n;
    // An incoming attack may be aimed at Jin while the actor hasn't
    // turned yet. Keep its attack identity separate from a body guard.
    for(int angle=-180;angle<=180;++angle){
        init();const float radians=angle*.01745329252f;
        put(hero+0x180,100.f*std::cos(radians));put(hero+0x184,100.f*std::sin(radians));
        const bool rear=std::abs(angle)>=105;
        const auto outgoing=[&](){return observe(Purpose::EnemyGuard);};
        assert(guard_focus::noRun(outgoing()));++n;
        assert(observe(Purpose::Warning)==R::Other);++n;
        put(token+0x38,hero);assert(observe(Purpose::Warning)==R::Hero);++n;
        put(token+0x38,hero);CHECK(Hero);
        assert(outgoing()==(rear?R::Rear:R::Hero));++n;
        put(combat+0x500,0);put(combat+0x10b0,1);put(combat+0x10b8,hero);CHECK(Hero);
        assert(outgoing()==(rear?R::Rear:R::Hero));++n;
        put(combat+0x10b0,-1);
        assert(outgoing()==(rear?R::Rear:R::Unknown));++n;
    }
    std::printf("guard focus: %u proofs passed\n",n);
}
