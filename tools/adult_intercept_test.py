"""Replay independent blade motion and the production adult HitProc fallback offline."""
import argparse
import os
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--compiler", type=Path, required=True, help="llvm-mingw bin folder or clang++.exe")
parser.add_argument("--source", type=Path, default=root / "mod/src/gotvr.cpp")
parser.add_argument("--out", type=Path, default=root / "build/adult-intercept")
args = parser.parse_args()
source = args.source.resolve()
text = source.read_text(encoding="utf-8")
out = args.out.resolve()
out.mkdir(parents=True, exist_ok=True)


def production(start, stop="\n"):
    begin = text.index(start)
    end = text.index(stop, begin + len(start))
    line = text.count("\n", 0, begin) + 1
    return f'\n#line {line} "gotvr.cpp"\n{text[begin:end]}\n'


# These are synthetic labelled motions. Log timings are useful boundary
# cases, but the logs do not contain both complete 3D trajectories.
cpp = r'''
#include "combat_style.h"
#include "adult_intercept.h"
#include "impact_guard.h"
#include "adult_parry.h"
#include "parry.h"
#include "combat_policy.h"
#include "combat_contact_identity.h"
#include <atomic>
#include <cstdio>
#include <cstdlib>
using u8=unsigned char;using u32=uint32_t;using u64=uint64_t;
using melee::V3;
static int passed=0;
#define CHECK(test) do { if(!(test)){std::fprintf(stderr,"failed at %d: %s\n",__LINE__,#test);std::exit(1);} ++passed; }while(0)

static void motions(){
    using namespace adult_intercept;
    const Rules rules{100,10,20,60};
    const Steel sword{{115,0,151},{25,0,111}},spear{{205,0,123},{43,0,123}};
    const Steel guard{{45,0,84},{45,0,160}};
    auto sample=[&](int ms,int tick){
        Observation o{};
        o.swing={1,2,3,4,5};o.hero={};o.attacker={200,0,0};o.known=true;
        o.hand.stamp={{1,1,655},u64(tick),u64(tick),int64_t(ms)*1000000,2,3,4};
        o.at=o.hand.trackedAt=o.hand.readAt=ms;
        o.hand.blade=guard;o.enemy=sword;return o;
    };
    for(int hz:{20,24,30,36,40,45,60,72,80,90,100,120,144,165,240}){
        // Swinging secondary sword. Its owner is unchanged and its
        // companion is 87 cm away. No assist for passive weapon overlap.
        for(int change=0;change<13;++change){
            const int dt=int(std::round(1000./hz));
            auto a=sample(100,1),b=sample(100+dt,2);
            a.enemy=b.enemy={{205,0,123},{132,0,123}};
            a.gripRole=b.gripRole=3;
            a.second=b.second=7;
            a.alternate={{45+.45f*dt,34,121},{45+.45f*dt,-38,121}};
            b.alternate={{45,34,121},{45,-38,121}};
            switch(change){
            case 1:b.second=8;break;
            case 2:a.alternate=b.alternate;break;
            case 3:a.hand.chain++;break;
            case 4:b.swing.attack++;break;
            case 5:b.swing.delayed=true;break;
            case 6:b.hero.x=-.45f*dt;break;
            case 7:b.attacker.x-=.45f*dt;break;
            case 8:a.alternate.guard.x-=.9f*dt;a.alternate.tip.x-=.9f*dt;break;
            case 9:b.at+=66;break;
            case 10:a.alternate.guard.x+=100;break;
            case 11:b.hand.stamp.sample=a.hand.stamp.sample;break;
            case 12:b.alternate.guard.x=70;b.alternate.tip.x=70;break;
            }
            Track pair{};pair.observe(a,rules);
            auto second=pair.paired(b,rules);
            CHECK(second.held==(!change));
            CHECK(!pair.observe(b,rules).held);
        }
        // A legitimate fast intercept of the second sword. Keep a
        // separate guard history even when the main weapon is far away.
        for(int fault=0;fault<15;++fault){
            const int dt=fault==1?14:fault==2?46:28;
            auto a=sample(100,1),b=sample(100+dt,2);
            a.gripRole=b.gripRole=3;a.second=b.second=7;
            a.enemy=b.enemy={{205,0,123},{132,0,123}};
            a.alternate={{58,34,121},{58,-38,121}};
            b.alternate={{45,34,121},{45,-38,121}};
            a.hand.chain=7;b.hand.chain=8;b.hand.linked=7;
            a.hand.blade.guard.y=a.hand.blade.tip.y=fault==3?76.f:50.f;
            switch(fault){
            case 4:b.hand.linked=0;break;
            case 5:b.second++;break;
            case 6:b.swing.attack++;break;
            case 7:b.hand.draw++;break;
            case 8:b.hand.stamp.tick++;break;
            case 9:b.hand.hilt=10;break;
            case 10:a.alternate=b.alternate;break;
            case 11:a.alternate.guard.x=a.alternate.tip.x=86;break;
            case 12:b.hand.stamp.recenter++;break;
            case 13:a.hand.blade.guard.y=a.hand.blade.tip.y=0;
                    a.hand.blade.guard.x=a.hand.blade.tip.x=58;break;
            case 14:b.hero.x=26;break;
            }
            Track pair{};pair.observe(a,rules);
            auto hit=pair.paired(b,rules);
            CHECK(hit.held==(fault==0));
            if(!fault)CHECK(hit.continuous && hit.measured && hit.weaponRole==4);
            CHECK(!pair.observe(b,rules).held);
        }
        Track cut,thrust,still,offset;
        bool touched=false,expired=false;
        for(int i=0;i<=hz/2;++i){
            const int ms=int(std::round(1000.*i/hz));
            auto o=sample(10000+ms,i+1);
            // A stationary 66-degree sword guard and a thrust caught at the point.
            CHECK(still.observe(o,rules).held);
            o.enemy=spear;CHECK(thrust.observe(o,rules).held);
            // The blow crosses at 225ms, halfway between ticks at 20Hz.
            // Neither endpoint then touches the blade.
            o.enemy=sword;o.enemy.guard.y=o.enemy.tip.y=.9f*(ms-225);
            const auto w=cut.observe(o,rules);
            if(ms>=225 && ms<=270){CHECK(w.held && w.crossed);touched=true;}
            if(ms>=310){CHECK(!w.held && !w.crossed);expired=true;}
            o.hand.blade.guard.y=o.hand.blade.tip.y=39;
            o.enemy=spear;CHECK(!offset.observe(o,rules).held);
        }
        CHECK(touched && expired);
    }

    const auto start=sample(10000,1);
    auto o=sample(10030,2);
    Track track;
    CHECK(track.observe(start,rules).crossed);
    CHECK(track.current(10060,rules).held && !track.current(10061,rules).held);
    CHECK(!track.current(10101,rules).valid);
    o.enemy.guard.y=o.enemy.tip.y=34;
    auto recent=track.observe(o,rules);
    CHECK(recent.held && recent.ageMs>0 && recent.continuous);
    auto again=o;again.at+=15;
    CHECK(track.observe(again,rules).ageMs==recent.ageMs+15);
    for(int age:{109,296,328,400,969,1141,2000}){
        auto miss=sample(10000+age,3);miss.enemy=o.enemy;
        Track t;t.observe(start,rules);CHECK(!t.observe(miss,rules).held);
    }
    auto discontinuity=[&](Observation other){
        Track t;t.observe(start,rules);auto w=t.observe(other,rules);CHECK(!w.crossed && !w.held);
    };
    auto d=o;d.swing.attack++;discontinuity(d);
    d=o;d.swing.first++;discontinuity(d);
    d=o;d.swing.occurrence++;discontinuity(d);
    d=o;d.swing.generation++;discontinuity(d);
    d=o;d.hand.stamp.origin++;discontinuity(d);
    d=o;d.hand.stamp.recenter++;discontinuity(d);
    d=o;d.hand.stamp.actor.epoch++;discontinuity(d);
    d=o;d.hand.stamp.epoch++;discontinuity(d);
    d=o;d.hand.chain++;discontinuity(d);
    d=o;d.hand.stamp.sample-=50000000;discontinuity(d);
    d=o;std::swap(d.enemy.guard,d.enemy.tip);discontinuity(d);

    // The enemy reaches the old player position after the player has left.
    // Comparing a previous sword to a current spear would fabricate a hit.
    Track asynchronous;
    auto previous=start;previous.enemy.guard.y=previous.enemy.tip.y=-30;
    CHECK(!asynchronous.observe(previous,rules).held);
    auto moved=sample(10030,2);
    moved.hand.blade.guard.y=moved.hand.blade.tip.y=30;
    CHECK(!asynchronous.observe(moved,rules).held);
    Track withdraw;withdraw.observe(start,rules);
    CHECK(!withdraw.observe(moved,rules).held);
    auto test=[&](Observation x){Track t;return t.observe(x,rules);};
    d=start;d.enemy={{45,0,145},{45,0,55}};
    CHECK(test(d).glanced && !test(d).held);
    d=start;d.enemy={{90,0,70},{10,0,70}};CHECK(!test(d).held);
    d=start;d.enemy={{90,0,171},{10,0,171}};CHECK(!test(d).held);
    d=start;d.hand.blade.guard.x=d.hand.blade.tip.x=-12;
    d.enemy={{80,0,120},{-20,0,120}};CHECK(!test(d).held);
    d=start;d.known=false;
    CHECK(test(d).held && !test(d).weaponKnown && !test(d).crossed);
    d.hand.blade.guard.y=d.hand.blade.tip.y=8;CHECK(!test(d).held);
    d=start;d.enemy.guard.y=d.enemy.tip.y=18;CHECK(!test(d).held);
    d=start;d.hand.stamp.actor.joints=634;CHECK(!test(d).valid);
    d=start;d.hand.blade.tip.x=NAN;CHECK(!test(d).valid);

    // Production geometry: the weapon comes toward Jin through an actual
    // front crossing, then its pose peels to one side of the held steel.
    // Follow-through requires ongoing coverage, not a latched answer.
    const Rules live{100,20,20,60,360,28};
    for(int hz:{20,24,30,36,40,45,60,72,80,90,100,120,144,165,240}){
        Track path,retreat,bypass,withdrawn,swapped;
        int held=0;
        for(int i=0;i<=hz*.58;++i){
            const int ms=int(std::round(1000.*i/hz));
            auto shot=sample(10000+ms,i+1);
            shot.enemy.guard.y=shot.enemy.tip.y=fminf(44.f,ms*.5f);
            shot.enemy.guard.x-=fminf(60.f,ms*.18f);
            shot.enemy.tip.x-=fminf(60.f,ms*.18f);
            const auto w=path.observe(shot,live);
            if(ms>=180 && ms<=340){CHECK(w.held && w.following && !w.crossed);++held;}
            if(ms>=480)CHECK(!w.held);
            auto pull=shot;
            if(ms>=120)pull.hand.blade.guard.y=pull.hand.blade.tip.y=-30;
            if(ms>=180)CHECK(!withdrawn.observe(pull,live).held);
            else withdrawn.observe(pull,live);
            auto change=shot;
            if(ms>=120)++change.swing.instance;
            auto changed=swapped.observe(change,live);
            if(ms>=180)CHECK(!changed.held);
            shot.enemy.guard.x=115;shot.enemy.tip.x=25;
            if(ms>=180)CHECK(!bypass.observe(shot,live).held);
            else bypass.observe(shot,live);
            shot.enemy.guard.x+=fminf(60.f,ms*.18f);
            shot.enemy.tip.x+=fminf(60.f,ms*.18f);
            if(ms>=180)CHECK(!retreat.observe(shot,live).held);
            else retreat.observe(shot,live);
        }
        CHECK(held);
        // Observed gap near the damaging tick was 27 cm. Require an
        // approaching enemy pose, never player-only or stationary drift.
        Track arriving,stillSide,backing,leaving;
        const int dt=int(std::round(1000./hz));
        auto prior=sample(12000-dt,1),current=sample(12000,2);
        prior.enemy.guard.y=prior.enemy.tip.y=27.f+.5f*dt;
        current.enemy.guard.y=current.enemy.tip.y=27.f;
        CHECK(!arriving.observe(prior,live).held);
        auto imminent=arriving.observe(current,live);
        CHECK(imminent.held && imminent.closing && !imminent.crossed && !imminent.following);
        CHECK(!arriving.current(12029,live).held);
        auto still=prior;still.enemy=current.enemy;
        stillSide.observe(still,live);CHECK(!stillSide.observe(current,live).held);
        auto back=prior;back.enemy.guard.y=back.enemy.tip.y=23.f;
        backing.observe(back,live);CHECK(!backing.observe(current,live).held);
        prior.hand.blade.guard.y=prior.hand.blade.tip.y=-15;
        leaving.observe(prior,live);CHECK(!leaving.observe(current,live).held);
    }
}




// A held hand can remain unchanged for more than one native query.
// Capture the complete sequence including the intervening unpolled tick.
static void guardBoundaries(){
    using namespace adult_intercept;
    const Rules r{100,20,20,60,360,28};
    int count=0,failed=0;
    const auto check=[&](bool result,const char *what,int hz){
        ++count;if(!result && ++failed<=8)std::fprintf(stderr,"Guard %s at %d Hz\n",what,hz);
    };
    for(int hz:{20,24,30,36,40,45,48,60,67,72,80,90,100,120,144,165,240})
    for(int sign:{-1,1}){
        const auto pose=[&](int k,int ms,float x,float y,float z,float edge,float h){
            Observation o{};
            o.swing={1,2,3,4,5};o.attacker={200,0,0};o.known=true;
            o.hand.stamp={{1,1,655},u64(k),u64(k),int64_t(ms+10000)*1000000,2,3,4};
            o.at=o.hand.trackedAt=o.hand.readAt=ms+10000;
            o.hand.blade={{x,sign*y,z},{x,sign*y,z+76}};o.hand.hilt=24.9f;
            o.enemy={{112,sign*edge,h},{20,sign*edge,h}};
            return o;
        };
        const int dt=int(llround(1000./hz));
        for(float gap:{2.7f,2.92f,3.2f})for(int phase=0;phase<20;++phase){
            Track tr;bool touched=false;
            const float contact=114+phase*50.f/hz;
            for(int k=0,ms=0;ms<=contact+10;++k){
                ms=int(llround(k*1000./hz));
                auto o=pose(k+1,ms,46,0,140,(contact-ms)*1.1f,115.1f-gap);
                if(k)tr.trackGuard(o.hand,o.hero,100,20,360);
                const auto w=tr.observe(o,r);
                touched|=w.crossed && w.measured && w.held && w.hilt;
            }
            check(touched==(gap<3.f),"pommel cap",hz);
        }
        for(float release:{2.8f,3.5f,8.f,13.f})for(bool back:{true,false}){
            Track tr;
            tr.observe(pose(1,0,46,50,140,50+dt*.8f,115.1f),r);
            const auto b=pose(2,dt,46,50,140,50,115.1f);
            check(tr.observe(b,r).held,"initial grip",hz);
            const auto c=pose(3,2*dt,46,50,140+release,30,115.1f);
            const auto d=pose(4,3*dt,46,50,140+(back?0:release),50-fminf(54,3.f*dt),115.1f);
            tr.trackGuard(c.hand,c.hero,100,20,360);
            tr.trackGuard(d.hand,d.hero,100,20,360);
            check(tr.observe(d,r).held==(release<3.f),"pommel pulled away between queries",hz);
        }
        // The incoming weapon travels 66 cm after a true intercept.
        // During a pause in native queries both fighters may also travel
        // 20 cm together. Jin keeps the same local point on every tick.
        enum Pause { Stationary, Both, Jin, Foe, Jump, Release, Swap, Flip, Lost };
        for(float x:{25.f,70.f})for(bool hilt:{false,true})for(int mode=Stationary;mode<=Lost;++mode){
            Track tr;
            const float z=hilt?141.f:86.f;
            tr.observe(pose(1,0,x,66,z,66+dt*.6f,123),r);
            const auto first=tr.observe(pose(2,dt,x,66,z,66,123),r);
            check(first.held && first.measured && first.hilt==hilt,"before pause",hz);
            const int steps=int(ceilf(.2f*hz));
            for(int i=1;i<=steps;++i){
                const int ms=int(llround(1000.*i/hz));
                const float shift=mode==Stationary?0.f:-20.f*i/steps;
                const float jin=mode==Foe?0.f:shift;
                const float reach=mode==Release && i==2?x+32:x;
                auto o=pose(2+i,dt+ms,reach,66+jin,z,shift-(mode==Jump?24:0),123);
                o.hero.y=sign*jin;
                if(mode!=Jin)o.attacker.y=sign*shift;
                if(mode==Swap)++o.gripRole;
                if(mode==Flip)std::swap(o.enemy.guard,o.enemy.tip);
                if(mode!=Lost || i!=2)tr.trackGuard(o.hand,o.hero,100,20,360);
                if(i==steps){
                    o.swing.delayed=true;
                    const auto w=tr.observe(o,r);
                    const bool expect=mode==Stationary || mode==Both;
                    check(w.held==expect && bool(w.acrossAt)==expect && (!expect || w.hilt==hilt),
                          "block across a polling gap",hz);
                    check(!w.measured && !w.crossed && !w.continuous && !w.preciseFollowAt,
                          "no new crossing during a gap",hz);
                }
            }
        }
        // At low game rates the native query may see Jin's new root and
        // the previous tick's grip. Aim 1 mm inside the tilted pommel.
        // A new sample in that same tick must still meet the same steel.
        enum Early { Paired, NoClock, Solo, Pulled, OffCap, MissedTick, NewSpace, StaleHand };
        if(hz==20 || hz==24)for(float angle:{11.f,28.f})for(float x:{25.f,70.f})
        for(int mode=Paired;mode<=StaleHand;++mode){
            Track tr;
            const float a=angle*.0174532925f,step=.1f*dt;
            const V3 axis{0,-sign*sinf(a),cosf(a)};
            const auto early=[&](int tick,int ms,float root,float offset){
                auto o=pose(tick,ms,x,66,132,66,123);
                const auto palm=V3{x,sign*(66+root+step),132};
                o.hand.blade={add(palm,mul(axis,9)),add(palm,mul(axis,85))};
                o.hand.trackedAt=o.hand.readAt=o.at-dt;
                o.queryTick=mode==NoClock?0:tick+1;
                o.hero.y=sign*root;
                if(mode!=Solo)o.attacker.y=o.hero.y;
                auto edge=sub(V3{x,sign*(66+root+offset),132},mul(axis,15.8f));
                o.enemy={{124,edge.y,edge.z},{15,edge.y,edge.z}};
                return o;
            };
            tr.observe(early(1,0,step,mode==OffCap?22.f:15.f),r);
            auto q=early(2,dt,0,mode==OffCap?5.f:0);
            const auto first=tr.observe(q,r);
            check(first.held && first.measured && first.hilt,"pre-publication intercept",hz);
            auto next=early(3,2*dt,-step,0).hand;
            if(mode==Pulled){next.blade.guard.z+=6;next.blade.tip.z+=6;}
            if(mode==MissedTick)++next.stamp.tick;
            if(mode==NewSpace)++next.stamp.epoch;
            if(mode==StaleHand)next.trackedAt-=75;
            const auto at=tr.across.at;
            tr.trackGuard(next,q.hero,100,20,360);
            check(bool(tr.across.at)==(mode==Paired) && (!tr.across.at || tr.across.at==at),
                  "pommel contact retained only on a verified shared tick",hz);
        }
        // Move both bodies, move just one, turn the attacker, or rotate
        // a horizontal player guard across a descending weapon.
        enum Motion { Shared, Turn, Wrist, PlayerOnly, AttackerOnly, Retreat, Away, High, Low };
        for(float x:{24.f,46.f,72.f})for(int mode=Shared;mode<=Low;++mode){
            Track tr;bool touched=false;
            for(int k=0,ms=0;ms<250;++k){
                ms=int(llround(k*1000./hz));if(ms>250)ms=250;
                const float t=ms-110.f;
                const float shift=mode==Turn || mode>=Away?0:t*.12f;
                const float dx=mode==AttackerOnly?0:shift;
                const float yaw=mode==Turn?sign*t*.0007f:0;
                const auto pos=[&](float a,float b,float z){
                    return V3{shift+a*cosf(yaw)-b*sinf(yaw),a*sinf(yaw)+b*cosf(yaw),z};
                };
                auto o=pose(k+1,ms,x+dx,78,140,78,123);
                o.hero.x=dx;o.attacker=pos(200,0,0);
                if(mode==PlayerOnly)o.attacker.x=200;
                const float depth=mode==Away?t*(.3f*78.f/x+.20f):mode==Retreat?.08f*t:0;
                const float move=mode==Away?.30f*t:mode>=High?fminf(23,t*.52f):t*.52f;
                const float z=123.f+(mode==High?1.3f:mode==Low?-1.3f:0)*fmaxf(0,t-40);
                o.enemy={pos(112+depth,sign*(78-move),z),pos(20+depth,sign*(78-move),z)};
                if(mode==Wrist){
                    const float a=sign*(.20f+t*.00025f);
                    const auto hand=pos(x,0,177);
                    const V3 axis{sinf(a),sign*cosf(a),0};
                    o.hand.blade={sub(hand,mul(axis,17)),add(hand,mul(axis,59))};
                    o.enemy={pos(118,0,177-t*.5f),pos(4,0,177-t*.5f)};
                }
                if(k)tr.trackGuard(o.hand,o.hero,100,20,360);
                const auto w=tr.observe(o,r);
                touched|=w.crossed && w.measured;
                if(ms==250){
                    check(w.held==(mode<=Wrist),"moving guard",hz);
                    if(mode==Away || mode>=High)check(touched==(mode!=Away),"glancing or diverted flank",hz);
                }
            }
        }
    }
    std::printf("Guard movement and end caps: %d checks, %d failures at 17 rates\n",count,failed);
    if(failed)std::exit(1);
}

// A horizontal cut pivots around the attacker's hand. Phase the true
// crossing between controller samples, then check the verdict when the
// weapon reaches Jin's centerline. Long guards see mostly depth motion.
static void curvedGuard(){
    using namespace adult_intercept;
    const Rules rules{100,20,20,60,360,28};
    int n=0,crossed=0,held=0,bad=0,controls=0;
    enum Scenario { Into, Reverse, Translate, Pull, Beside, Slow };
    for(int hz:{20,24,30,36,40,45,48,60,67,72,80,90,100,120,144,165,240})
    for(int phase:{0,1,2,3})for(int sign:{-1,1})for(bool grip:{false,true})
    for(float speed:{5.f,6.f,7.f})for(float x:{28.f,46.f,74.f})for(float y:{45.f,61.f,78.f,93.f})
    for(int mode=Into;mode<=(x==74.f && y==78.f?Slow:Into);++mode){
        Track track;
        const float contact=117+phase*250.f/hz;
        const float start=atan2f(y,112-x),z=grip?141.f:86.f;
        const int stop=int(llround(contact+1000.f*start/speed));
        bool touched=false;
        for(int k=0,ms=0;ms<stop;++k){
            ms=int(llround(k*1000./hz));if(ms>stop)ms=stop;
            Observation o{};
            o.swing={1,2,3,4,5};o.attacker={200,0,0};o.known=true;
            o.hand.stamp={{1,1,655},u64(k+1),u64(k+1),int64_t(ms+10000)*1000000,2,3,4};
            o.at=o.hand.trackedAt=o.hand.readAt=ms+10000;
            const float pull=mode==Pull && ms>=contact+55 && ms<=contact+125?28.f:0.f;
            o.hand.blade={{x,sign*(y+pull),z},{x,sign*(y+pull),z+76}};
            o.hand.hilt=24.9f;
            const float v=mode==Reverse?-speed:mode==Slow?1.f:speed;
            const float a=start+(contact-ms)*.001f*v;
            const float h=mode==Beside?z+82.f:123.f;
            o.enemy={{112,0,h},{112-128*cosf(a),sign*128*sinf(a),h}};
            if(mode==Translate){
                const float dx=(contact-ms)*.42f,dy=sign*(y+.035f*(contact-ms));
                o.enemy={{141+dx,dy,h},{17+dx,dy,h}};
            }
            if(k)track.trackGuard(o.hand,o.hero,100,20,360);
            const auto w=track.observe(o,rules);
            touched|=w.crossed && w.measured;
            if(ms==stop){
                if(mode==Into){++n;crossed+=touched;held+=w.held && (w.crossed?w.ageMs<=rules.graceMs:w.acrossAt!=0);}
                else{
                    ++controls;
                    if(w.held || (mode!=Pull && touched) || (mode==Pull && !touched))++bad;
                }
            }
        }
    }
    std::printf("Horizontal arcs: %d of %d crossed, %d held on arrival, %d of %d control failures at 17 rates\n",
                crossed,n,held,bad,controls);
    if(crossed!=n || held!=n || bad)std::exit(1);
}

// Synthetic guards at the actual physical hilt, pure side swings and
// crossed steel during rotation. Use both signs and rotate the scene so
// the expected answer is independent of world axes or the pair cadence.
static void guardCoverage(){
    using namespace adult_intercept;
    int failed=0,expected=0;
    const auto check=[&](bool ok,const char* what,int hz){
        ++expected;
        if(!ok && ++failed<=8)std::fprintf(stderr,"Guard coverage %d Hz: %s\n",hz,what);
    };
    for(int hz:{20,24,30,36,40,45,48,60,67,72,80,90,100,120,144,165,240})
    for(int sign:{-1,1})for(float yaw:{0.f,1.75f,3.14f})for(float unit:{70.f,100.f,130.f}){
        const float cm=unit*.01f;
        const Rules rules{unit,20,20,60,360,28};
        auto xyz=[&](float x,float y,float z){
            return V3{cm*(x*cosf(yaw)-y*sinf(yaw)+4531),cm*(x*sinf(yaw)+y*cosf(yaw)-6397),cm*(z+31)};
        };
        auto sample=[&](int tick,int ms,float x,float y,float z,float wy,float wz){
            Observation o{};
            o.swing={1,2,3,4,5};o.hero=xyz(0,0,0);o.attacker=xyz(200,0,0);o.known=true;
            o.hand.stamp={{1,1,655},u64(tick),u64(tick),int64_t(ms)*1000000,2,3,4};
            o.at=o.hand.trackedAt=o.hand.readAt=ms;
            o.hand.blade={xyz(x,y,z),xyz(x,y,z+76)};
            o.hand.hilt=24.9f*cm;
            o.enemy={xyz(112,wy,wz),xyz(20,wy,wz)};
            return o;
        };
        auto single=[&](Observation o){Track t;return t.observe(o,rules);};
        auto base=sample(1,10000,48,0,140,0,123);
        auto at=single(base);
        check(at.held && at.crossed && at.measured && at.hilt && at.distanceCm<.02f,"held hilt",hz);
        check(at.player.guard.z==base.hand.blade.guard.z,"no virtual chest-line extension",hz);
        auto d=base;d.hand.hilt=0;check(!single(d).held,"disabled hilt",hz);
        d=base;d.known=false;check(!single(d).held,"missing enemy weapon",hz);
        d=base;d.gripRole=-1;check(!single(d).held,"pending grip",hz);
        d=base;d.swing.delayed=true;check(!single(d).held,"no new delayed guard",hz);
        d=base;d.enemy={xyz(48,0,95),xyz(48,0,135)};
        check(!single(d).held,"parallel hilt",hz);
        d=sample(1,10000,48,0,140,0,110);check(!single(d).held,"past pommel",hz);
        d=sample(1,10000,48,0,140,0,115.1f);check(single(d).held,"pommel surface",hz);
        d=sample(1,10000,48,0,140,0,221);check(!single(d).held,"unchanged tip",hz);
        d=sample(1,10000,-12,0,140,0,123);d.enemy.tip=xyz(-20,0,123);
        check(!single(d).held,"behind player",hz);
        d=sample(1,10000,48,sign*114.f,140,sign*114.f,123);
        check(!single(d).held,"unrelated flank",hz);
        // A body crossing at 225 ms. At 20 Hz the enemy weapon jumps from
        // +22.5 to -22.5 cm in one step. A second query must not refresh it.
        Track t;
        bool done=false;
        for(int k=0;k<=hz/2;++k){
            const int ms=int(llround(k*1000./hz));
            auto a=sample(k+1,10000+ms,48,0,140,sign*.9f*(225-ms),123);
            if(k)t.trackGuard(a.hand,a.hero,unit,20,360);
            const auto w=t.observe(a,rules);
            if(ms>=225 && !done){
                done=true;
                check(w.held && w.crossed && w.measured && w.hilt,"continuous hilt sweep",hz);
                if(hz==20)check(w.ageMs>=13 && w.ageMs<=28,"substep time",hz);
                a.at+=2;
                check(t.observe(a,rules).ageMs==w.ageMs+2,"repeat keeps physical clock",hz);
            }
        }
        check(done,"trajectory complete",hz);
        // A shared lateral translation of player and enemy at 5 m/s
        // leaves a constant measured gap. It cannot become an imminent hit.
        const int dt=int(llround(1000./hz));
        const float drift=-sign*.5f*dt;
        auto commonA=sample(1,10000,48,0,84,sign*27.f,123);
        auto commonB=sample(2,10000+dt,48,drift,84,sign*27.f+drift,123);
        commonB.hero=xyz(0,drift,0);commonB.attacker=xyz(200,drift,0);
        Track common;
        common.observe(commonA,rules);
        check(!common.observe(commonB,rules).held,"no predicted hit from common motion",hz);
        // A real enemy tip sweeps through a point near Jin. Its chord
        // between endpoints at 20 Hz remains over 20 cm away.
        Track arc;
        bool crossed=false;
        const int count=int(ceilf(hz*.05f));
        for(int i=0;i<=count;++i){
            const int ms=int(llround(i*1000./hz));
            const float angle=(i*2.f/count-1.f)*.69813170f;
            auto a=sample(i+1,10000+ms,21,0,84,0,123);
            a.enemy.tip=xyz(112-92*cosf(angle),sign*92*sinf(angle),123);
            const auto w=arc.observe(a,rules);
            crossed|=w.crossed && w.measured;
        }
        check(crossed,"rigid tip arc",hz);
        // A moving weapon first crosses properly, then reaches a parallel
        // pose still inside the narrow radius. A fresh parallel-only
        // sample cannot repeat it. Both segments share one instant.
        auto before=sample(1,10000,48,0,84,0,123),after=sample(2,10040,48,0,84,0,123);
        before.enemy={xyz(48,sign*31,154),xyz(48,-sign*31,92)};
        after.enemy={xyz(48,0,167),xyz(48,0,79)};
        Track glance;
        check(glance.observe(before,rules).crossed,"transverse before glance",hz);
        const auto w=glance.observe(after,rules);
        check(w.held && w.crossed && !w.glanced && w.measured && w.ageMs>0 && w.ageMs<40,
              "earlier valid contact before final glance",hz);
        auto parallel=sample(3,10080,48,0,84,0,123);
        parallel.enemy=after.enemy;
        check(!glance.observe(parallel,rules).held,"no repeated parallel contact",hz);
        // Changing hilt calibration, hand role or grip owner cannot
        // interpolate a contact between opposite misses.
        auto a=sample(1,10000,48,0,140,-18,123),b=sample(2,10035,48,0,140,18,123);
        for(int i=0;i<4;++i){
            Track t;auto c=b;
            if(i==0)c.hand.hilt-=2*cm;
            if(i==1)++c.swing.instance;
            if(i==2)++c.hand.stamp.epoch;
            if(i==3)c.gripRole=2;
            t.observe(a,rules);
            check(!t.observe(c,rules).crossed,"hilt continuity boundary",hz);
        }
        // Overhead and rising attacks use the same transverse evidence.
        // Purely vertical player motion against a fixed weapon does not.
        for(bool high:{true,false}){
            Track vertical;
            const float z=high?185.f:48.f;
            for(int k=0,ms=0;ms<320;++k){
                ms=int(llround(k*1000./hz));if(ms>320)ms=320;
                const float dz=(high?1.f:-1.f)*(45.f-fminf(112.f,ms*.5f));
                auto a=sample(k+1,10000+ms,48,0,84,0,z+dz);
                a.hand.blade={xyz(48,-38,z),xyz(48,38,z)};
                if(k)vertical.trackGuard(a.hand,a.hero,unit,20,360);
                const auto w=vertical.observe(a,rules);
                if(ms==320)check(w.held && w.acrossAt && !w.crossed,"overhead / rising follow",hz);
            }
        }
        // The hilt or steel is held across an incoming cut from either side.
        // The cut continues past the guard without any forward motion. The
        // offset controls neither the parry grade nor its time.
        enum { Normal, Outstretched, Hilt, Level, Withdraw, Static, Away, Behind, Outside,
               Missing, Flip, Regrip, Other, Recenter, Changed, SweepPast, Retract, RetreatDepth, NoMovement };
        for(int mode=Normal;mode<=NoMovement;++mode){
            const float y=sign*(mode==Outstretched || mode==Static || mode==Away ||
                       mode==NoMovement ? 78.f : mode==Outside?125.f:48.f);
            Track side;
            bool touched=false;
            for(int k=0,ms=0;ms<320;++k){
                ms=int(llround(k*1000./hz));if(ms>320)ms=320;
                const float move=mode==Static || mode==NoMovement?0:
                                 mode==Away?fminf(68,ms*.5f):45.f-fminf(112.f,ms*.5f);
                const float back=mode==Retract && ms>240?.5f*(ms-240):0;
                const float pull=mode==Withdraw && ms>=145 && ms<=200 ? 28.f:0;
                const float dy=mode==SweepPast?19.f:0;
                const float x=mode==Behind?-15.f:mode==Level?5.f:48.f;
                auto a=sample(k+1,10000+ms,x,y+pull,mode==Hilt?140:84,y+sign*(move+back),123);
                if(mode==SweepPast)a.enemy.tip=xyz(x+dy+5, y+sign*move,123);
                if(mode==RetreatDepth && ms>220){
                    const auto depth=sub(xyz((ms-220)*.22f,0,0),xyz(0,0,0));
                    a.enemy.tip=add(a.enemy.tip,depth);a.enemy.guard=add(a.enemy.guard,depth);
                }
                if(mode==Behind || mode==Level)a.enemy.tip=xyz(x-10,y+sign*move,123);
                if(mode==NoMovement){
                    a.hero=xyz(0,sign*(fminf(112.f,ms*.5f)-45.f),0);
                    a.attacker=add(a.hero,sub(xyz(200,0,0),xyz(0,0,0)));
                    a.hand.blade.guard=add(a.hand.blade.guard,sub(a.hero,xyz(0,0,0)));
                    a.hand.blade.tip=add(a.hand.blade.tip,sub(a.hero,xyz(0,0,0)));
                }
                if(ms>=165){
                    if(mode==Missing)a.known=false;
                    if(mode==Flip)std::swap(a.enemy.guard,a.enemy.tip);
                    if(mode==Regrip)a.gripRole=2;
                    if(mode==Other)++a.swing.instance;
                    if(mode==Recenter)++a.hand.stamp.origin;
                    if(mode==Changed)++a.hand.stamp.actor.epoch;
                }
                if(k)side.trackGuard(a.hand,a.hero,unit,20,360);
                const auto w=side.observe(a,rules);
                touched|=w.crossed && w.measured;
                if(ms==320){
                    const bool hit=mode==Normal || mode==Outstretched || mode==Hilt || mode==Level;
                    check(w.held==hit,"guard after lateral follow",hz);
                    if(hit)check(touched && w.acrossAt && !w.crossed && !w.central,
                              "a moving slash needs a prior crossing and cannot regrade it",hz);
                }
            }
        }
    }
    std::printf("Physical guard geometry: %d checks, %d failures at 17 rates\n",expected,failed);
    if(failed)std::exit(1);
}

// The companion adult_defense_test exercises Outcomes. Here a real damage
// record goes through parryTry, using the same player sample and query book.
alignas(8) static u8 hero[32]{},enemy[0x9d0]{},ai[0x578]{},rec[0x120]{},component[0x658]{};
static u64 timeMs=90000;
static u64 GetTickCount64(){return timeMs;}
static u64 qpcMs(){return timeMs-25000;}
static void logf(const char*,...){}
static bool readable(const void *p,size_t){return !!p;}
static float rdF(u8 *p){return *(const float*)p;}
static bool g_playFlat=false,scripted=false;
static bool activityBody(){return scripted;}
static std::atomic<int> g_mythStandoff{0},g_vrKatanaDrawn{1},g_flatRender{0},g_freezeNow{0},g_zPhase{0},g_noGameDraw{0};
static std::atomic<u32> g_renderEpoch{8},g_consumedLocalOrigin{2};
static std::atomic<u64> g_simTicks{0},g_drawChordAt{0};
static float g_nativeUnitsPerM=100.f;
static struct {float unitsPerM=100.f;} g_cfg;
static struct {int theaterRecenter=42;} context,*S=&context;
namespace fp {
static std::atomic<int> rigKind{655},gameDrawn{1};
static std::atomic<u64> rigEpoch{1},maskUntil{0};
static u8 *node=hero;static int nJ=655,defended=0;
static avatar_rig::Owner rigOwner(const u8 *p,int j){return {(uintptr_t)p,rigEpoch.load(),j};}
static u8 *heroPtr(){return hero;}
static int classId(u8*){return 14;}
static void heightDefended(int code){defended=code;}
}
namespace vrin {
static std::atomic<u64> turnSeq{0};
static std::atomic<u64> turnAt{0};
static struct {int turnSmooth=0;} cfg;
static std::atomic<bool> headYawOk{true};static std::atomic<float> headYawNow{0};
static bool manualThird(){return false;}
enum {XB_RIGHT=1,OX_RSR=2,XB_LB=4};
static void requestChord(int){}
static int forcePressFresh(int,u32,int){return 0;}
static void forcePress(int,u32){}
}
namespace sfx {static void event(int,float){}}
namespace hapx {enum{PARRY,BLOCK};static void play(int,float){}}
namespace grd {static bool broken=false;static bool breakingAtt(u8*,u64=0){return broken;} static bool countedAtQuery(u8*,u64,u64){return false;} static bool spendNow(u8*,u64){return broken;} static void onBlock(u8*,int,const char*){}}
static bool known=true;
static impact_guard::Feet readGuardFeet(u8*,melee::V3,float){return {};}
static V3 weaponA{112,0,123},weaponB{20,0,123};
static int enemyGripRole(u8*,bool){return 0;}
static bool enemyBlade(u8*,V3& a,V3& b,bool=false,int* =nullptr,const void* =nullptr,u64=0,V3* =nullptr,uintptr_t* =nullptr,bool=false){a=weaponA;b=weaponB;return known;}
static float heroX=0;
static bool rdF3(u8* e,float* p){p[0]=e==hero?heroX:200;p[1]=p[2]=0;return true;}
static int clsOf(u8* p){return p?fp::classId(p):-1;}
static constexpr int NR=1;
static u8 *reg[NR]={enemy};
static bool alive(u8*){return true;}
static bool hostile(int){return true;}
static std::atomic<u64> g_lastSwingAt{0};
static u32 regGen[1]={1};static int regIdx(const u8*){return 0;}
static void regNote(u8*,bool,u64){}
static void nativeDefenseEvidence(u8*,int,u64,const char*){}
static void chip(u8*,const char*){}
static bool xtMotion(u64,float,float&,float&,float&){return false;}
static float parryNetCm=20;
static u64 lastBlowAt=0,defAt=0,hitAt=0;
static u8 *defAtt=nullptr,*hitAtt=nullptr;
struct AttackBookGuard {};
static combat_contact::AttackBook observedAttacks;
namespace gtr {
static u64 occurrence=7,key=42;
static int kind=0;
static u64 attackOccurrence(u8*){return occurrence;}
static void blowLanded(u8*,u64){}
static void comboEndByParry(u8*){}
static int kindOf(u8*,u64 *attack){if(attack)*attack=key;return kind;}
'''
cpp += production("static float parryViewDeg =", "static int vrWant(")
cpp += "\n}\n"
cpp += production("static parry::Cfg pcfg;", "// 0.18.64 (session 19")
cpp += production("static int hybKind =", "// 0.18.70 parry_engine")
cpp += production("static int gaOn =")
cpp += production("static float clashAng = ", "static training_defense::Intercept")
cpp += production("static int guardPoseGraceMs =")
cpp += production("static u8 *clashAtt =")
cpp += production("static float enemyBladeCm =")
cpp += production("static void queryAttack(", "static void readCommittedDefense")
cpp += production("static u64 firstAttackQuery(", "struct NativeTurn")
cpp += '\n#include "adult_intercept_game.inc"\n'
# This fixture skips Contact entirely. No accepted delivery can exist.
cpp += "namespace gtr { static bool takeSeparatedGuard(u8*,u64,const adult_intercept::Swing&,const adult_intercept::Witness&){return false;} }\n"
cpp += production("static bool parryTry(u8 *rec) {", "static bool strike(int i,")
cpp += r'''
#line 1 "adult_intercept_hitproc"
static void pose(float right,int delay=16,int64_t repeat=0,bool query=true){
    timeMs+=delay;
    const u64 tick=++g_simTicks;
    const float datum[3]={45+heroX,right,97},back[3]={0,0,-1};
    const blade_contact::Stamp stamp{fp::rigOwner(fp::node,fp::nJ),tick,tick,
        repeat?repeat:int64_t(timeMs)*1000000,g_renderEpoch.load(),g_consumedLocalOrigin.load(),S->theaterRecenter};
    publishAdultBlade(stamp,datum,back,13);
    bladeHistAt=qpcMs();
    bladeHist.push({45,right,54},{45,right,172},bladeHistAt);
    if(query)queryAttack(enemy,gtr::key,timeMs,adultAttackOwner(enemy,component));
}
static bool hit(u64 damage=12,bool zero=false,int outcome=0){
    memset(rec,0,sizeof rec);hybKind=0;fp::defended=0;
    *(u8**)(rec+0x48)=hero;*(u8**)(rec+0x58)=enemy;
    *(u64*)(rec+0x80)=damage;*(float*)(rec+0x98)=120;
    *(int*)(rec+0x40)=outcome;if(outcome)*(u32*)(rec+0x30)=0x4000;
    if(!zero)*(float*)(rec+0xE0)=42;
    return parryTry(rec);
}
static void fallback(){
    parryEngine=5;pcMode=3;sigFull=1;pcfg.mode=2;pcfg.tolCm=40;
    pose(36);
    // Positive control for the former 36 cm refusal failure.
    CHECK(parry::judge(bladeHist,qpcMs(),{200,0,130},{0,0,120},pcfg).kind==parry::BLOCK);
    CHECK(!hit() && rdF(rec+0xE0)==42 && *(int*)(rec+0x40)==0);
    pose(0);
    const auto witness=adultIntercept(enemy,gtr::key,timeMs);
    CHECK(witness.held && witness.player.guard.z==84 && witness.player.tip.z==160);
    combat_style::oscillationAt=qpcMs();
    CHECK(!hit() && rdF(rec+0xE0)==42 && fp::defended==0);
    combat_style::useClassic=true;
    CHECK(!hit() && rdF(rec+0xE0)==42 && fp::defended==0);
    combat_style::useClassic=false;
    combat_style::oscillationAt=0;
    CHECK(hit() && fp::defended==9 && hybKind==4 && rdF(rec+0xE0)==0);
    pose(39);
    const u64 before=nSwallowed;
    CHECK(hit() && nSwallowed==before+1);
    CHECK(!hit(13));
    gtr::occurrence++;CHECK(!hit());
    gtr::key++;pose(39);CHECK(!hit());
    pose(0);CHECK(hit());
    regGen[0]++;pose(39);CHECK(!hit());
    pose(0);CHECK(hit());
    fp::rigEpoch++;pose(39);CHECK(!hit());
    gtr::key++;pose(0);CHECK(hit());
    pose(39,175,0,false);CHECK(!hit());
    gtr::key++;pose(0);CHECK(hit());
    ++*(u32*)(component+0x650);pose(39);CHECK(!hit());
    gtr::key++;pose(0);CHECK(hit(12,true,9) && hybKind==3);
    pose(39);CHECK(hit(12));
    gtr::key++;pose(0);CHECK(hit(12,true));
    pose(39);CHECK(!hit(12));

    for(int kind:{-1,1,2}){
        ++gtr::key;gtr::kind=kind;pose(0);CHECK(!hit());
    }
    ++gtr::key;gtr::kind=0;pose(0);
    grd::broken=true;CHECK(!hit());grd::broken=false;
    vrin::headYawNow=180;CHECK(!hit());vrin::headYawNow=0;
    g_mythStandoff=1;CHECK(!hit());g_mythStandoff=0;
    scripted=true;CHECK(!hit());scripted=false;
    g_vrKatanaDrawn=0;CHECK(!hit());g_vrKatanaDrawn=1;
    g_flatRender=1;CHECK(!hit());g_flatRender=0;
    g_zPhase=1;CHECK(!hit());g_zPhase=0;
    ++g_consumedLocalOrigin;CHECK(!hit());pose(0);
    ++g_renderEpoch;CHECK(!hit());pose(0);
    ++S->theaterRecenter;CHECK(!hit());pose(0);
    ++vrin::turnSeq;CHECK(!hit());pose(0);
    const int64_t tracked=int64_t(timeMs)*1000000;
    for(int i=0;i<7;++i)pose(0,16,tracked);
    CHECK(!hit());
    pose(0);CHECK(hit());
    ++gtr::key;known=false;pose(0);CHECK(hit());
    ++gtr::key;pose(39);CHECK(!hit());
    ++gtr::key;known=true;pose(0);timeMs+=155;CHECK(!hit());
    ++gtr::key;pose(0);++gtr::key;CHECK(!hit());
    ++gtr::key;pose(39);
    clashAtt=enemy;clashAt=timeMs-328;clashSpd=10;
    CHECK(!hit());
    fp::rigKind=634;CHECK(!adultBladeDefense(enemy));fp::rigKind=655;
    g_playFlat=true;CHECK(!adultBladeDefense(enemy));g_playFlat=false;
    pcMode=2;CHECK(!adultBladeDefense(enemy));
}
static void activeTrail(){
    pcMode=3;fp::rigKind=655;g_playFlat=false;parryEngine=5;
    for(int hz:{20,24,30,36,40,45,48,60,72,80,90,100,120,144,240}){
        const int delay=(1000+hz/2)/hz;
        ++gtr::key;++vrin::turnSeq;
        pose(34,delay);
        for(int i=1;i*delay<50;++i)
            pose(34.f*(1.f-i*delay/50.f),delay);
        pose(0,delay);
        const auto into=[](auto a,auto b,int64_t gap){
            CHECK(gap>0 && gap<=46000000);
            return adult_parry::approaching(a,b,gap,{200,0,130},{0,0,120},
                                             100,23,26,.4f,true);
        };
        auto w=adultIntercept(enemy,gtr::key,timeMs);
        CHECK(w.valid);
        CHECK(recentAdultApproach(w,46,into));
        CHECK(recentAdultApproach(w,16,[](auto,auto,int64_t gap){return gap>0 && gap<=16000000;}));
        const auto sample=w.sample;
        pose(0,delay,sample);
        w=adultIntercept(enemy,gtr::key,timeMs);
        CHECK(w.valid && w.sample==sample);
        for(int i=0;i*delay<=75;++i)pose(0,delay);
        w=adultIntercept(enemy,gtr::key,timeMs);
        CHECK(w.valid && !recentAdultApproach(w,46,into));
        ++vrin::turnSeq;
        CHECK(!recentAdultApproach(w,46,into));
        pose(22,delay);
        ++g_consumedLocalOrigin;
        pose(0,delay);
        w=adultIntercept(enemy,gtr::key,timeMs);
        CHECK(w.valid && !recentAdultApproach(w,46,into));
        ++gtr::key;
        pose(22,delay);
        pose(0,85);
        w=adultIntercept(enemy,gtr::key,timeMs);
        CHECK(w.valid && !recentAdultApproach(w,46,into));
    }
}
// E002.2 second blow: six accepted guard queries over 79 ms, 28 cm gap
// observed later, damage after a further 250 ms. Reconstruct a held guard
// and counterexamples. The log cannot establish which 3D motion occurred.
static void queryGap(){
    known=true;pcMode=3;fp::rigKind=655;g_playFlat=false;parryEngine=5;
    gtr::kind=0;pcPhysMs=400;guardPoseGraceMs=120;
    *(u8**)(enemy+0x9c8)=ai;
    for(int hz:{20,24,30,36,40,45,48,60,72,80,90,100,120,144,240}){
        for(int mode=0;mode<29;++mode){
            ++gtr::key;++gtr::occurrence;++vrin::turnSeq;
            guardPoseGraceMs=mode==25?96:mode==26?150:120;
            pcPhysMs=mode==25?320:mode==26?500:mode==27?200:400;
            *(u8**)(ai+0x570)=component;
            ++*(u32*)(component+0x650);
            heroX=0;timeMs+=750;known=true;
            const float offset=mode==20?43.f:0.f;
            weaponA={112,offset,123};weaponB={20,offset,123};
            for(int delta:{16,16,16,15,16,16}){
                pose(offset,delta);
                CHECK(adultIntercept(enemy,gtr::key,timeMs).held);
                if(mode!=9)observedAttacks.forActor(enemy).offer(9,timeMs);
            }
            const int64_t tracked=int64_t(timeMs)*1000000;
            const int duration=mode==11?410:250;
            for(int i=1,t=0;t<duration;++i){
                const int end=int(std::round(i*1000./hz)),d=(end<duration?end:duration)-t;
                t+=d;
                if(mode==4 && t>=80 && t<=140){++g_simTicks;timeMs+=d;continue;}
                if(mode==15 || mode==16)heroX=.1f*t;
                const bool withdraw=mode==2 && t>=60 && t<=150;
                if(mode==6 && t>=90 && t<=140)++g_consumedLocalOrigin;
                if(mode==19 && t>=90 && t<=140)publishAdultBlade({},nullptr,nullptr,0);
                pose(withdraw?22:offset,d,mode==5 && t<175?tracked:0,false);
            }
            const float advance=mode==3?0:mode==10?-20:mode==16?0:20;
            weaponA.x-=advance;weaponB.x-=advance;
            weaponA.y=weaponB.y=offset+28;
            if(mode==7)++gtr::occurrence;
            if(mode==8)++*(u32*)(component+0x650);
            if(mode==12)*(u8**)(ai+0x570)=nullptr;
            if(mode==13)known=false;
            if(mode==14)observedAttacks.forActor(enemy).nextWindup=true;
            if(mode==17)++regGen[0];
            if(mode==18)++fp::rigEpoch;
            if(mode==21)observedAttacks.forActor(enemy).nativeBlock=timeMs-180;
            if(mode==22)std::swap(weaponA,weaponB);
            if(mode==23)gtr::kind=1;
            if(mode==24)gtr::kind=2;
            if(mode==28)++gtr::key;
            // Only mode 1 receives a last-moment query. The remaining
            // cases go straight from the first offers into damage.
            if(mode==1)queryAttack(enemy,gtr::key,timeMs,adultAttackOwner(enemy,component));
            const bool expected=mode==0 || mode==1 || mode==15 || mode==25 || mode==26;
            const bool actual=hit(1000+gtr::key);
            gtr::kind=0;
            if(expected!=actual)std::fprintf(stderr,"gap mode=%d hz=%d defended=%d\n",mode,hz,actual);
            CHECK(actual==expected);
            if(expected)CHECK(hybKind==4 && fp::defended==9);
        }
    }
}
static void traceCheck(){
    static u8 enemy[2]{};
    adult_intercept::Witness w{};
    w.valid=w.weaponKnown=w.activeGrip=true;w.gapCm=4;w.hiltGapCm=6;
    for(u64 i=1;i<1024;i++)noteAdultGuard(enemy,11,i,i+2,w,11,11);
    w.activeGrip=false;w.gapCm=19;w.hiltGapCm=16;
    noteAdultGuard(enemy,11,1023,1100,w,0,10);
    guardPollLog.result(enemy,11,1023,1100,10,10,true);
    guardPollLog.result(enemy,11,1023,1025,9,9,false);
    auto e=guardPollLog.readBlow(enemy,11,1023);
    CHECK(e.best==4 && e.active && e.last==16 && e.polls==2);
    CHECK(e.accepted==10 && e.delivered && e.measured==0 && e.choice==10);
    CHECK(!guardPollLog.readBlow(enemy,11,1).polls);
    CHECK(!guardPollLog.readBlow(enemy+1,11,1023).polls);
    CHECK(!guardPollLog.readBlow(enemy,12,1023).polls);
    CHECK(!guardPollLog.readBlow(enemy,11,1024).polls);
    noteGuardHistory(enemy,11,1023,1120,10);
}
int main(){
    traceCheck();
    motions();fallback();activeTrail();queryGap();guardCoverage();curvedGuard();guardBoundaries();
    std::printf("Adult interception: %d checks at 15 rates (20-240 Hz), including HitProc\n",passed);
}
'''
compiler = args.compiler.resolve()
if compiler.is_dir():
    compiler /= "clang++.exe"
harness = out / "adult_intercept_test.cpp"
exe = out / "adult_intercept_test.exe"
harness.write_text(cpp, encoding="utf-8")
env = dict(os.environ, TEMP=str(out), TMP=str(out))
subprocess.run([compiler, "-std=c++17", "-O2", "-static", "-I", source.parent,
                harness, "-o", exe], cwd=out, env=env, check=True)
subprocess.run([exe], cwd=out, env=env, check=True)
