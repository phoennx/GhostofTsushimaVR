// Test the tracked hand signal separately from granting any defensive result.
#include "defensive_raise.h"
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
using namespace defensive_raise;
using Read=guard_focus::Read;
static int total=0;
static void expect(bool yes,const char *what,int hz=0){
    ++total;
    if(!yes){std::fprintf(stderr,"FAILED %s at %d Hz\n",what,hz);std::exit(1);}
}
enum Path{Up,Wrist,Quiet,Side,Forward,Down,Low,Carry,FlatTip,Recoil};
static void sample(int hz,bool two,Path path){
    atk::Intent hand{};
    combat_contact::BladePass pass{};
    atk::Cfg cfg{};
    const int frames=(hz*105+500)/1000;
    const Tick at=50000;
    for(int k=0;k<=frames;++k){
        const int dt=(1000*k+hz/2)/hz;
        const float h=float(dt)*.12f,t=float(dt)*.255f;
        atk::V3 wrist{0,25,-47+h},tip{0,67,-36+t};
        switch(path){
        case Up:break;
        case Wrist:wrist.z=-47;break;
        case Quiet:wrist.z=-47+h*.05f;tip.z=-36+t*.05f;break;
        case Side:wrist.x=h*1.8f;tip.x=t*2.f;break;
        case Forward:wrist.y+=t;tip.y+=t*2.f;break;
        case Down:wrist.z=-25-h;tip.z=0-t;break;
        case Low:wrist.z-=47;tip.z-=80;break;
        case Carry:wrist.x=t;tip.z=-34;tip.x=t;break;
        case FlatTip:tip.z=-32;break;
        case Recoil:wrist.z=-38-h;tip.z=-32+t;break;
        }
        atk::V3 hands[]={{-4,20,wrist.z-4},wrist};
        const auto ev=hand.step(at+dt,tip,hands,two,0,cfg,true,false,true);
        pass.sample(at+dt,hand.motionAt,hand.swingBeganAt,(ev&atk::E_SWING)!=0,
                    hand.armed,hand.lastSpeed<cfg.rearmSpeed,hand.turns,40);
    }
    const auto time=hand.lastNow;
    const auto lift=measure(hand,time,pass.id);
    const bool guard=path==Up||path==Wrist;
    expect(lift.raised==guard,guard?(path==Up?"lift":"rotation"):"non-defensive motion",hz);
    if(!guard)return;
    expect(lift.from==at,"onset must survive sample rollover",hz);
    expect(!measure(hand,time+51,pass.id).raised,"old pose",hz);
    expect(!measure(hand,time-1,pass.id).raised,"future pose",hz);
    expect(!measure(hand,time,0).raised,"no tracked pass",hz);
    expect(!measure(hand,time,time).raised,"no data in new pass",hz);
    hand.charge=2;expect(!measure(hand,time,pass.id).raised,"heavy",hz);
    hand.charge=0;hand.heavyUntil=time+1;expect(!measure(hand,time,pass.id).raised,"thrust",hz);
    hand.heavyUntil=0;
    hand.tms[hand.n-2]=time-70;
    expect(!measure(hand,time,pass.id).raised,"controller tracking dropout",hz);
}
int main(){
    for(int hz:{20,24,30,36,40,45,48,50,60,72,75,80,90,100,120,144,165,180,200,240})
        for(bool two:{false,true})
            for(auto path:{Up,Wrist,Quiet,Side,Forward,Down,Low,Carry,FlatTip,Recoil})sample(hz,two,path);
    using namespace combat_contact;
    int a=0,b=0,steel=0;
    const AttackOwner owner{&steel,1,2,3,4,5};
    EnemyAttack active{};active.actor=&a;active.attack=70;active.first=2000;active.last=2400;
    active.owner=owner;
    auto check=[&](EnemyAttack t,Read focus=Read::Hero,Tick onset=2310,Tick start=2000){
        return threat(t,&a,70,owner,focus,1550,2410,start,onset);
    };
    expect(check(active),"current melee attack");
    expect(check(active,Read::Unknown),"identified by outcome query");
    expect(!check(active,Read::Other),"another combatant is under attack");
    expect(!check(active,Read::Hero,1999),"strike began before enemy attack");
    expect(!check(active,Read::Hero,2420),"later pass");
    expect(!check(active,Read::Hero,2310,1500),"slot reuse");
    for(int i=0;i<18;++i){
        auto t=active;
        switch(i){
        case 0:t.first=1500;break;
        case 1:t.last=2411;break;
        case 2:t.last=2259;break;
        case 3:t.attack++;break;
        case 4:t.actor=&b;break;
        case 5:t.nextWindup=true;break;
        case 6:t.nativeBlock=2400;break;
        case 7:t.nativeParry=2400;break;
        case 8:t.nativePerfect=2400;break;
        case 9:t.learned=2400;break;
        case 10:t.owner.component=&b;break;
        case 11:t.owner.component=nullptr;break;
        case 12:t.owner.scene++;break;
        case 13:t.owner.world++;break;
        case 14:t.owner.generation++;break;
        case 15:t.owner.instance++;break;
        case 16:t.owner.occurrence++;break;
        case 17:t.first=0;break;
        }
        expect(!check(t),"stale, resolved or wrong actor",i);
    }
    active.first=2350;
    expect(!check(active,Read::Unknown),"a later query alone cannot claim a prior stroke");
    expect(check(active),"hero target plus active swing");
    active.windup=2000;expect(check(active,Read::Unknown),"identified windup");
    std::printf("%d checks passed, defensive lifts, wrist rotations and control cuts at 20-240 Hz\n",total);
}
