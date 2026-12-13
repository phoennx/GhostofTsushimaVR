#include "../mod/src/melee.h"
#include <cstdio>
#include <cstdlib>
// 22 Nov (owner: "if my sword is in the enemy when the no damage after parry rule, and then I try and swing, does it count as inside
// the enemy and thus can't register a new swing? ... the enemies were invulnerable FAR after a parry but before they started to
// attack"). A contact the blade test reports uses the pass up and demands that the blade leave the enemy. When the blow is then
// swallowed by a defence rule the game never got it - and in a close fight the blade never leaves the enemy's box.
static void check(bool ok,const char *what){if(!ok){std::printf("FAIL %s\n",what);std::exit(1);}}
using melee::V3;using melee::v3;
// the blade level, along y, at x; the enemy's axis is at x = 100 (radius 30 + 6 contact): inside from x = 64 to 136
static int at(melee::Core &core,uint64_t &now,float x,bool swing,uint64_t swingAt,const melee::Cfg &c){
    melee::Target T;T.id=7;T.a=v3(100,0,0);T.b=v3(100,0,170);T.r=30;T.reeval=swing;T.reevalPass=swing;T.swingAt=swingAt;melee::Hit h[4];
    now+=27;return core.step(now,v3(x,-60,120),v3(x,40,120),&T,1,c,h,4);
}
// a slash from x0 forward in `step` cm a sample (7.2 = about 2.7 m/s at 27 ms a sample; 18 = 6.7 m/s)
static int slashFrom(melee::Core &core,uint64_t &now,float x0,int steps,uint64_t swingAt,const melee::Cfg &c,float step=7.2f){int hits=0;for(int i=0;i<steps;++i)hits+=at(core,now,x0+step*i,true,swingAt,c);return hits;}
// Same actor, same shapes, same elapsed times. A change in the origin of
// the swing clock must affect neither the cooldown nor recognition of a
// genuinely new swing after the blade has cleared the actor.
static void contactClocks(){
    melee::Cfg cfg;
    cfg.oneTarget=0;
    for(int skew : {-800,0,800}) for(int shape : {0,1}) {
        auto replay=[&](int gap, int recognition, int stroke, bool marked=false) {
            melee::Core core;
            melee::Target target[2]{};
            for(int j=0;j<2;++j) {
                auto &t=target[j];
                t.id=7+j;
                t.owner=7;
                t.a=v3(100,200.f*j,0);
                t.b=v3(100,200.f*j,170);
                t.reevalPass=true;
            }
            auto sample=[&](int dt,float x,float y,int swing,int pass) {
                const uint64_t qpc=10000+dt;
                for(auto &t:target){
                    t.swingClockNow=qpc+skew;
                    t.swingAt=10000+skew+swing;
                    t.stroke=pass;
                }
                melee::Hit h[2];
                return core.step(qpc,v3(x,y-60,120),v3(x,y+40,120),target,2,cfg,h,2);
            };
            check(!sample(-20,20,0,-40,11),"initially clear");
            if(marked) core.markStruck(7,10000,10000+skew);
            else check(sample(0,100,0,-40,11)==1,"first contact once");
            for(int t=20;t<gap-8;t+=20)
                check(!sample(t,20,200.f*shape,-40,11),"clear between contacts");
            return sample(gap,100,200.f*shape,recognition,stroke);
        };
        check(!replay(219,150,12),"even a fresh swing waits the full cooldown");
        check(replay(220,150,12)==1,"a fresh swing at cooldown expiry");
        check(replay(300,180,12)==1,"a fresh swing at 300 ms");
        check(!replay(300,0,12),"recognition on prior contact tick is not fresh");
        check(!replay(300,-40,12),"old recognition cannot pass on a changed stroke ID");
        check(!replay(300,180,11),"one continuous stroke cannot repeat");
        check(!replay(460,300,11),"same physical stroke stays spent after the window");
        check(!replay(449,-40,0),"no recognized swing before same-target expiry");
        check(replay(450,-40,0)==1,"legacy same-target expiry unchanged");
        if(!shape){
            check(!replay(300,-40,12,true),"marked contact rejects prior recognition");
            check(replay(300,180,12,true)==1,"marked contact uses the swing clock");
        }
    }
}
int main(){
    contactClocks();
    const melee::Cfg c;
    {   // as before: the first slash is reported once; a second swing that begins inside the enemy does nothing
        melee::Core core;uint64_t now=1000;check(slashFrom(core,now,20,9,1,c)==1,"the first slash is reported once");
        for(int i=0;i<12;++i)at(core,now,80,false,1,c);                                    // the blade stays in the enemy (the blow was swallowed)
        check(slashFrom(core,now,80,4,2,c,18)==0,"before: a new 6.7 m/s swing from inside the enemy is not judged (the pass was used up)");
    }
    {   // unhit: the swallowed contact gives the pass back; the new swing from inside is reported
        melee::Core core;uint64_t now=1000;check(slashFrom(core,now,20,9,1,c)==1,"the first slash is reported once (2)");
        core.unhit(7,now,150);check(core.unhits==1,"the swallowed contact is given back");
        check(slashFrom(core,now,80,2,1,c)==0,"not again within the retry time (no report every sample)");
        for(int i=0;i<12;++i)check(at(core,now,80,false,1,c)==0,"a blade at rest in the enemy reports nothing");   // 324 ms, no swing
        check(slashFrom(core,now,80,4,2,c,18)==1,"after it: a new 6.7 m/s swing from inside the enemy is reported once");
        for(int i=0;i<12;++i)at(core,now,80,false,2,c);
        check(slashFrom(core,now,80,4,3,c,18)==0,"and that one uses the pass up as before (it was delivered)");
    }
    {   // unhit for an enemy the core does not know, or that was never hit: nothing breaks
        melee::Core core;uint64_t now=1000;core.unhit(9,now,150);check(core.unhits==0,"unknown enemy: nothing");
        check(slashFrom(core,now,20,9,1,c)==1,"a slash is still reported once");
    }
    {   // a delivered blow is unchanged: held inside, no second report, whatever the swing
        melee::Core core;uint64_t now=1000;check(slashFrom(core,now,20,9,1,c)==1,"delivered: reported once");
        for(int i=0;i<12;++i)at(core,now,80,false,1,c);
        check(slashFrom(core,now,80,4,2,c,18)==0,"delivered: the blade must leave the enemy before another blow");
    }
    std::printf("Melee unhit: a swallowed contact gives the pass back, judged again after the retry time by a real swing; a delivered blow and a resting blade as before PASS\n");
    return 0;
}
