#include "combat_contact_identity.h"
#include "combat_policy.h"
#include "blow_times_seed.h"
#include "melee.h"
#include "attack.h"
#include <cstdio>
#include <initializer_list>

static int errors;
static void check(bool ok,const char *description) {
    if(!ok) { ++errors; std::printf("FAIL %s\n",description); }
}

// Same six cuts, including full exits, with and without the old stick-turn
// suppression. Contacts use QPC. Recognition is published on the game clock.
static void circlingGeneral(int hz,bool two,bool old,bool fromStart,int offset,bool stationary=false) {
    using namespace combat_contact;
    melee::Core blade{}; melee::Cfg cfg{}; cfg.oneTarget=0; cfg.contactCm=10;
    atk::Intent intent{}; atk::Cfg ac{};
    cfg.minSpeed=ac.minSpeed=1.8f; cfg.minTravelCm=ac.minTravelCm=14;
    melee::Target t{}; t.id=t.owner=5; t.a={0,0,0}; t.b={0,0,170}; t.r=26;
    BladePass pass{}; melee::Hit out[2]{};
    int strikes=0, events=0; Time last=0;
    for(int frame=0;frame<hz*5;++frame){
        const int elapsed=(frame*1000)/hz, time=elapsed-210;
        const int cycle=time<0?0:time/750, part=time<0?0:time%750;
        const float x=stationary ? -88.f : cycle>=6 ? -88.f :
            (cycle%2?-1.f:1.f)*(-88.f+176.f*fminf(1.f,part/320.f));
        const Time gt=8954000+elapsed, now=Time(int(gt)+offset), turn=fromStart||time>550?gt:0;
        const auto gate=swingGate(gt,gt-1100,turn,true,true);
        const bool allow=old?gt-turn>=350:gate.observe;
        const atk::V3 hands[2]={{x,-66,90},{x,-55,90}};
        const auto ev=intent.step(now,{x,50,90},hands,two,0,ac,allow);
        const bool recognized=(ev&atk::E_SWING)!=0;
        if(allow)t.stroke=pass.sample(now,intent.motionAt,intent.swingBeganAt,recognized,
                                      intent.armed,intent.lastSpeed<ac.rearmSpeed,intent.turns,cfg.rearmMs);
        if(recognized){
            t.swingAt=gt; ++events;
            if(turn)check(!gate.assist,"circling cannot initiate an automatic step");
        }
        t.swingClockNow=gt; t.reeval=t.reevalPass=gt-t.swingAt<400;
        const int n=blade.step(now,{x,-55,90},{x,50,90},&t,1,cfg,out,2);
        if(n && !old) {
            check(n==1 && t.stroke && t.stroke!=last,"one distinct pass per cut");
            last=t.stroke;
        }
        strikes+=n;
    }
    if(stationary)check(!events && !strikes,"stick motion alone makes no stroke");
    else if(old && fromStart)check(events==0 && !t.stroke,"turning from the draw loses recognition in prior build");
    else if(old)check(events==1 && strikes==1 && blade.sameStroke>=5,"stale pass reproduced after turning mid-fight");
    else if(events!=6 || strikes!=6) {
        std::printf("circling %d Hz two=%d turnFromStart=%d events=%d contacts=%d\n",hz,two,fromStart,events,strikes);
        check(false,"all six distinct cuts connect once each");
    }
}

// At 144-165 Hz the eight most recent samples may contain just 11 cm
// of an uninterrupted 25 cm stroke. Use measured travel only for the
// qualifying contact. A higher frequency cannot grant speed, reach or timing.
static void shortHistory() {
    enum Case {Aligned,OlderPass,LostTracking,NoTravel,NoBody,ApproachingEnemy,
               Reversal,ReachChange,Expired,Unrecognized,RecentDefense,OtherMode,
               Charged,NoIntersection,Slow,Count};
    for(int scenario=0;scenario<Count;++scenario) {
        melee::Core core{};melee::Cfg cfg{};melee::Target t{};melee::Hit out[2]{};
        cfg.oneTarget=0;cfg.bladeSkipCm=15.f;cfg.minSpeed=1.8f;
        cfg.minTravelCm=14.f;cfg.rigidArc=scenario!=OtherMode;
        cfg.contactCm=10;cfg.sweepMs=1;
        t.a={0,0,0};t.b={0,0,170};t.r=26;t.id=t.owner=42;
        t.stroke=1000;t.swingAt=1000;t.reeval=scenario!=ApproachingEnemy;
        t.reevalPass=scenario!=RecentDefense;
        cfg.measuredPass=scenario==OlderPass?999:scenario==Unrecognized?0:t.stroke;
        int count=0;
        for(int i=0;i<=16;++i){
            const uint64_t now=1000+i*6;
            const float x=-56.f+1.5f*i;
            const float bodyX=scenario==NoTravel?x+56.f:0.f;
            const melee::V3 body{bodyX,0,0};
            const float offset=scenario==Reversal&&i<9?-32.f:
                scenario==Slow?-35.f+.03f*i:scenario==NoIntersection?x-16.f:x;
            if(i==9 && scenario==LostTracking)core.reset();
            // Before a fresh eight-sample history exists, no target is
            // offered. The established post-hitch speed estimate is separate.
            const int targets=(scenario==LostTracking && i<16)?0:1;
            const float length=scenario==ReachChange&&i<9?111.f:105.f;
            t.swingClockNow=now;
            if(scenario==Expired)t.stroke=cfg.measuredPass=1080;
            count+=core.step(now,{offset,-55,90},{offset,-55+length,90},&t,targets,cfg,out,2,{},
                             scenario==NoBody?nullptr:&body,scenario==Charged?t.stroke:0);
        }
        if(scenario==Aligned) {
            check(count==1 && out[0].stroke==t.stroke && out[0].travel>=14.f &&
                  std::fabs(out[0].speed-2.5f)<.005f,"measured short history recovers exactly one contact at unchanged speed");
        } else {
            if(count)std::printf("unexpected high-rate hit, condition %d\n",scenario);
            check(count==0,"unqualified history is never a hit");
        }
    }
}

#include "strike_motion.h"
static void followUp(int hz,bool two,int jitter) {
    using strike_motion::measure;
    using Tick=strike_motion::Tick;
    atk::Cfg cfg{};
    cfg.minSpeed=1.8f;cfg.minTravelCm=14.f;
    atk::Intent m{};
    combat_contact::BladePass passes;
    melee::Core blade;
    melee::Cfg hit{};hit.minSpeed=cfg.minSpeed;hit.minTravelCm=cfg.minTravelCm;hit.sweepMs=1;
    hit.contactCm=10;hit.rigidArc=true;hit.reevalInside=true;
    melee::Target t{};t.id=t.owner=7;t.a={0,0,0};t.b={0,0,172};t.r=26;
    melee::Hit out[1]{};
    int third=0, clocks=0;
    bool measured=false;
    for(int frame=0;;++frame) {
        const int ms=(frame*1000+(frame%2?jitter:0))/hz;
        if(ms>1450)break;
        const Tick n=910000+ms;
        // Two strokes, a small adjustment toward the body and a third real cut.
        float x=ms<150?-88.f:ms<380?-88.f+(ms-150)*(176.f/230.f):
                ms<560?88.f:ms<790?88.f-(ms-560)*(176.f/230.f):
                ms<980?-88.f:ms<1020?-88.f+(ms-980)*.14f:ms<1150?-82.4f:
                fminf(88.f,-82.4f+(ms-1150)*.98f);
        const atk::V3 hands[2]={{x,-59,90},{x,-52,90}};
        const bool swing=m.step(n,{x,48,90},hands,two,0,cfg,true)&atk::E_SWING;
        t.stroke=passes.sample(n,m.motionAt,m.swingBeganAt,swing,m.armed,m.lastSpeed<cfg.rearmSpeed,m.turns,40);
        const auto e=measure(m,n,t.stroke);
        if(ms>910&&ms<1150)check(!e.assist(cfg)&&!e.contact(cfg),"short adjustment never starts guard or step");
        if(ms>=1150 && e.assist(cfg))measured=true;
        if(swing)t.swingAt=n-2533;
        t.swingClockNow=n-2533;t.reeval=t.reevalPass=t.swingClockNow-t.swingAt<400;
        t.awaitMotion=clocks>=2&&!e.contact(cfg);
        const int hits=blade.step(n,{x,-52,90},{x,48,90},&t,1,hit,out,1);
        clocks+=hits;
        if(ms>910 && hits){
            check(ms>=1150,"no block on adjustment");
            ++third;
        }
    }
    check(clocks==3 && third==1 && measured,"two cuts and exactly one follow-up after a slight movement");
    // Replay the source of stale recognition, a short reversal within
    // the original 150 ms window, with the previous direction still fast.
    const atk::V3 h[2]={{},{}};
    m={};m.step(2000,{0,0,0},h,two,0,cfg);
    m.step(2020,{38,0,0},h,two,0,cfg);
    m.step(2035,{60,0,0},h,two,0,cfg);
    m.step(2055,{56,0,0},h,two,0,cfg);
    check(!measure(m,2055,2000).contact(cfg),"reversal cannot use the previous motion");
    m.step(2075,{56,0,0},h,two,0,cfg);
    m.step(2085,{61,0,0},h,two,0,cfg);
    check(!measure(m,2085,2000).assist(cfg),"a short restart cannot borrow its previous travel");
    m.step(2100,{90,0,0},h,two,0,cfg);
    check(measure(m,2100,2075).assist(cfg),"deliberate wrist stroke retains assistance");
    check(!measure(m,2300,2075).assist(cfg) && !measure(m,2100,0).assist(cfg),"no stale or unowned assisted swing");
}
static void pendingContact() {
    melee::Core b;melee::Cfg cfg{};
    melee::Target t{};t.id=t.owner=4;t.a={0,0,0};t.b={0,0,170};t.r=26.f;
    t.stroke=910000;t.reeval=t.reevalPass=true;t.swingAt=11100;t.swingClockNow=11100;
    melee::Hit out[1]{};
    t.awaitMotion=true;
    b.step(910000,{-60,-60,80},{-60,60,80},&t,1,cfg,out,1);
    check(!b.step(910060,{-12,-60,80},{-12,60,80},&t,1,cfg,out,1)&&!b.lastHit,
          "target movement without controller evidence cannot spend contact");
    t.awaitMotion=false;
    check(b.step(910080,{8,-60,80},{8,60,80},&t,1,cfg,out,1)==1,"still inside, fresh controller movement can strike immediately");
    check(!b.step(910095,{14,-60,80},{14,60,80},&t,1,cfg,out,1),"same stroke is only one contact");
    using strike_motion::planMatches;
    check(!planMatches(299905045,299905153,7,7,&b,&b,2,2,1,1),"E007 old helper cannot settle next blade");
    check(planMatches(299908112,299908112,7,7,&b,&b,2,2,1,1),"same swing may still use the native guard");
    check(!planMatches(5,5,7,7,&b,&b,2,3,1,1) && !planMatches(5,5,7,7,&b,&b,2,2,1,2) &&
          !planMatches(5,5,7,8,&b,&b,2,2,1,1) && !planMatches(5,5,7,7,&b,&t,2,2,1,1),
          "helper is bound to actor, generation, slot and scene");
}

static void acceptedDefensePass(){
    using namespace combat_contact;
    int actor{},other{};
    constexpr Time first=381007312, key=0xf6aebc2dfcb7f457ULL, recognized=381007656, touch=381007843, stroke=381012272;
    EnemyAttack a{};a.actor=&actor;a.query(key,first);
    for(Time n:{381007671,381007687,381007703,381007718,381007750,381007765,381007781,381007796,381007812,381007843}){
        a.query(key,n);a.offer(10,n);
    }
    BladePass pass{};pass.id=stroke;pass.recognizedPass=true;
    const auto p=LateIntercept::overlap(a,&actor,key,first,touch,touch,stroke);
    auto paired=[&](Time r=recognized){return p.sameDefensivePass(a,pass,stroke,r,touch,245);};
    check(paired(),"same ordinary defense, before first blue wind-up state");
    check(!paired(recognized+40),"later swing remains free");
    check(!paired(recognized-100),"old stroke remains free");
    for(int hz:{20,24,30,36,40,45,50,60,72,80,90,100,110,120,144,165,180,240}){
        auto different=a;
        different.plain=recognized+(1000+hz-1)/hz;
        check(p.sameDefensivePass(different,pass,stroke,recognized,touch,245),"next sample ordinary defense");
    }
    pass.id++;check(!paired(),"second pass");--pass.id;
    pass.rearmed=true;check(!paired(),"released stroke");pass.rearmed=false;
    pass.recognizedPass=false;check(!paired(),"unrecognized tap");pass.recognizedPass=true;
    const auto saved=a;
    a.offer(11,touch);check(!paired(),"perfect left intact");
    a=saved;a.offer(9,touch);check(!paired(),"held block is separate");
    a=saved;a.nativePerfect=touch;check(!paired(),"confirmed perfect counter");
    a=saved;a.last=touch+1;check(!paired(),"new query arrived");
    a=saved;a.latestPlain=touch-64;a.last=a.latestPlain;check(!paired(),"stale defense");
    a=saved;a.actor=&other;check(!paired(),"other target");
    a=saved;a.attack++;check(!paired(),"different attack");
    a=saved;a.first++;check(!paired(),"same attack used again");
    a=saved;a.nextWindup=true;check(!paired(),"next wind-up");
}
int main() {
    acceptedDefensePass();
    for (int hz : {24,30,36,40,45,48,50,60,64,72,75,80,85,90,96,100,110,120,144,165,180,200,216,240})
        for(bool two : {false,true})for(int jitter : {0,210})followUp(hz,two,jitter);
    pendingContact();
    shortHistory();
    using combat_contact::swingGate;
    for(int hz:{18,19,20,21,23,24,30,36,45,60,72,80,90,100,120,144})for(bool two:{false,true})for(int offset:{-262,0,262}){
        for(bool fromStart:{false,true}){
            circlingGeneral(hz,two,true,fromStart,offset);
            circlingGeneral(hz,two,false,fromStart,offset);
        }
        circlingGeneral(hz,two,false,true,offset,true);
    }
    check(!swingGate(1000,401,1000,true,true).observe && swingGate(1000,400,1000,true,true).localOnly(),"draw protection");
    check(!swingGate(1000,0,651,false,true).observe && swingGate(1000,0,650,false,true).assist,"snap-turn protection");
    check(!swingGate(1000,0,999,true,false).observe && swingGate(1000,0,650,true,false).assist,"lesson unchanged");
    int enemy[2]{};
    {
        using namespace combat_contact;
        constexpr Time t=283565171, key=0xb3f5932736da4073ull, stroke=283567635;
        EnemyAttack row{};row.actor=enemy;row.query(key,t-390);row.query(key,t-15);
        BladePass motion{};motion.id=stroke;
        auto brush=[&](float tracked=3.2f,Time recognized=t-3859,int outcome=9,Time lastDefense=t-15) {
            return defensiveBrush(row,enemy,key,t-390,lastDefense,outcome,t,motion,stroke,recognized,tracked,4.f);
        };
        check(brush(),"Dec 6: moving to defend, 6.2 closing, 3.2 tracked, no current swing");
        check(brush(3.2f,t-3859,10),"ordinary parry movement protected");
        check(!brush(3.2f,t-3859,11),"perfect counter remains independent");
        check(!brush(4.f) && !brush(9.f),"fast early offense before recognition still eligible");
        check(!brush(-1.f),"missing motion samples are not evidence of a slow brush");
        check(!brush(3.2f,t-3859,9,t-150),"expired defensive query cannot reject a hit");
        motion.recognizedPass=true;
        check(!brush(2.5f,t-16),"recognized current light attacks stay eligible");
        check(brush(3.2f,t-400) && brush(3.2f,t+1),"stale or future recognition cannot authorize an attack");
        motion.id=stroke-1;check(brush(3.2f,t-12),"recognition from another stroke is ignored");
        motion.id=stroke;motion.rearmed=true;check(brush(3.2f,t-12),"rearmed tracking cannot reuse an earlier swing");
        motion={};motion.id=stroke;
        const auto original=row;
        row.actor=enemy+1;check(!brush(),"another attacker stays independent");
        row=original;row.attack++;check(!brush(),"different attack on same actor");
        row=original;row.first++;check(!brush(),"same attack ID used again");
        row=original;row.nextWindup=true;check(!brush(),"obsolete defense after restart");
        row=original;row.last=t-151;check(!brush(),"inactive attacker");
        row=original;row.nativeBlock=t-1;check(!brush(),"committed block follows existing logic");
        row=original;row.nativeParry=t-1;check(!brush(),"committed parry follows existing logic");
        row=original;row.nativePerfect=t-1;check(!brush(),"native perfect counter preserved");
        for(int hz:{36,45,60,72,80,90,100,120,144}) {
            row=original;row.last=t-1000/hz;
            motion.recognizedPass=false;
            check(brush(3.2f,t-3859,9,row.last),"defensive touch across frame rates");
            motion.recognizedPass=true;
            check(!brush(3.2f,t-1000/hz,9,row.last),"deliberate light attack across frame rates");
        }
    }
    {
        using namespace combat_contact;
        // Dec 15. The 1281 ms prediction plus 200 ms grace expired,
        // then an ordinary parry was committed 46 ms after a body touch.
        // The raw pass id runs on a different clock than the timings.
        constexpr Time start=371455984, touch=371457875, receipt=371457921;
        constexpr Time key=0x5aaff71d1cecac23ull, stroke=371462466;
        using Decision=LateIntercept::Decision;
        for(int hz:{24,30,36,40,45,60,72,80,90,100,120,144,165}) {
            EnemyAttack a{};a.actor=enemy;
            const Time frame=(1000+hz-1)/hz;
            for(Time t=start;t<touch;t+=frame)a.query(key,t);
            a.query(key,touch);a.plain=touch-150;
            BladePass pass{};pass.id=stroke;pass.recognizedPass=true;
            auto replay=[&](float tracked=3.4f,float closing=8.4f,int outcome=10,Time last=touch,
                            Time recognized=touch-32){
                return LateIntercept::candidate(a,enemy,key,start,last,outcome,touch,
                                                 pass,stroke,recognized,tracked,closing,4.f);
            };
            const auto hit=replay();
            check(hit.overdue(touch,1281,200) && !combat_policy::blowDue(touch,start,1281,200,4),
                  "Dec 15: overlapping ordinary intercept beyond the recorded prediction");
            check(!hit.overdue(touch,1937,200) && !hit.overdue(start+1481,1281,200) &&
                  !hit.overdue(touch,0,200),"do not change owner wind-up protection");
            check(hit.decide(&a,touch,touch+15)==Decision::Pending,"before receipt leave defense pending");
            check(!replay(4).actor && !replay(-1).actor && !replay(3.4f,6.f).actor,
                  "clear swing, missing velocity, or own motion dominant: normal path");
            check(!replay(3.4f,8.4f,11).actor && !replay(3.4f,8.4f,9).actor,
                  "do not borrow perfect or pure block handling");
            check(!replay(3.4f,8.4f,10,touch-110).actor && !replay(3.4f,8.4f,10,touch,touch-150).actor,
                  "old parry or old recognition cannot stall a fresh attack");
            pass.id=stroke-1;check(!replay().actor,"other stroke");pass.id=stroke;
            pass.rearmed=true;check(!replay().actor,"different motion");pass.rearmed=false;
            const Time observed=touch+((receipt-touch+frame-1)/frame)*frame;
            a.nativeParry=receipt;
            check(hit.decide(&a,touch,observed)==Decision::Defended,
                  "receipt within budget is protected even when observed on a later tick");
            check(!replay().actor,"no existing parry can be delayed twice");
            a.nativeParry=0;
            check(hit.decide(&a,touch,touch+LateIntercept::waitMs)==Decision::Deliver,
                  "unconfirmed intercept releases the original hit");
            a.nativeParry=touch+LateIntercept::waitMs+1;
            check(hit.decide(&a,touch,touch+100)==Decision::Deliver,"no endlessly renewed window");
            a.nativeParry=receipt;
            a.first+=1;check(hit.decide(&a,touch,observed)==Decision::Deliver,"new attack on same enemy");
            a.first=start;a.actor=enemy+1;check(hit.decide(&a,touch,observed)==Decision::Deliver,"another attacker");
            a.actor=enemy;a.attack++;check(hit.decide(&a,touch,observed)==Decision::Deliver,"different attack key");
        }
    }
    {
        using namespace combat_contact;
        constexpr Time start=368072922, impact=368074359, attack=0xf6aebc0e00d5a4eeull;
        EnemyAttack a{};a.actor=enemy;
        for(Time t=start;t<impact;t+=22)a.query(attack,t);
        a.query(attack,impact+47);
        a.nativePerfect=impact;
        auto drop=[&](Time contact,Time began,Time recognized) {
            return perfectFollowThrough(a,enemy,attack,start,contact,began,recognized,40,250,200);
        };
        // QPC blade pass 368079345 in this capture was ~4965 ms ahead of GetTickCount64.
        melee::Hit hit{};hit.target=1;hit.stroke=368079345;hit.speed=18.6f;hit.travel=312.f;
        const Time began=hit.stroke-4965, touched=368074406, recognized=touched;
        const float tracked=14.1f;
        BladePass pass{};pass.id=hit.stroke;pass.recognizedPass=true;
        check(!defensiveBrush(a,enemy,attack,start,368074375,11,touched,pass,hit.stroke,
                              recognized,tracked,4.f) && hit.travel>14.f && hit.speed>1.8f &&
              drop(touched,began,recognized),"Dec 7: 312cm pass recognized at contact; speed gates permit, defense rejects");
        check(drop(touched,began,recognized),"Dec 7: defense follow-through cannot become a x2.5 counter");
        check(drop(impact+47,began,impact+62),"recognition after contact cannot retroactively grant damage");
        check(!drop(impact-1,impact-60,impact-20),"no widening of pre-impact windup");
        check(!drop(impact+90,impact+41,impact+85),"distinct early counter before step can land");
        check(!drop(impact+200,impact-5,impact+47),"existing free-stroke boundary retained");
        check(!drop(impact+500,impact+420,impact+490),"normal followup after the step gate");
        check(!perfectFollowThrough(a,enemy+1,attack,start,impact+47,began,impact+47,40,250,200),"unrelated actor");
        check(!perfectFollowThrough(a,enemy,attack+1,start,impact+47,began,impact+47,40,250,200),"unrelated attack");
        check(!perfectFollowThrough(a,enemy,attack,start+1,impact+47,began,impact+47,40,250,200),"same key, different occurrence");
        for(int hz:{36,45,60,72,80,90,100,120,144}) {
            Time t=impact+40+1000/hz;
            check(drop(t,impact-2,t),"same continuous parry across rates");
            check(!drop(t,impact+40,t),"honor existing 40 ms onset boundary across rates");
        }
        a.nextWindup=true;check(!drop(impact+47,began,impact+47),"do not protect a later wind-up");
        a.nextWindup=false;a.nativePerfect=0;a.nativeParry=impact;
        check(!drop(impact+47,began,impact+47),"ordinary parry untouched");
        a.nativeParry=0;a.nativeBlock=impact;
        check(!drop(impact+47,began,impact+47),"block untouched");
        auto offered=[&](Time reaction=0,Time t=impact+47) {
            return perfectFollowThrough(a,enemy,attack,start,t,began,impact+47,40,250,200,
                                       368074218,368074375,reaction);
        };
        check(offered(),"proposed perfect resolved as block");
        a.nativeBlock=0;a.nativeParry=impact;
        check(offered(),"proposed perfect resolved as plain parry");
        a.nativeParry=0;
        check(offered(impact),"unambiguous native reaction without committed public result");
        check(offered(),"still pending overlapping perfect offer");
        check(!offered(0,368074418),"no renewal of the first candidate by repeated queries");
        check(!drop(impact+47,began,impact+47),"no perfect offered and no receipt");
        a.query(attack,impact+1000);
        check(!offered(impact),"same attack key restarted after the previous query stream");

    }
    combat_contact::AttackBook book;
    auto &a=book.forActor(enemy);
    a.query(77,1000); a.query(77,1200); a.startWindup(1210); a.query(77,1250);
    check(a.first==1000 && a.windup==1210,"first query survives a later native wind-up");
    auto &b=book.forActor(enemy+1); b.query(88,1240);
    check(!book.unique(1250),"two active enemies cannot train timing from a shared animation");
    a.startWindup(1300); a.query(77,1310);
    check(a.first==1310 && a.windup==1300,"enemy reusing the same attack ID gets a fresh clock");
    a.query(78,1320); check(a.first==1320,"a distinct attack takes its own clock");
    unsigned duration=0;
    for(auto &s:blow_times::kVerified)if(s.atk==0xb345122913721652ull)duration=s.ms;
    check(duration==969 && !combat_policy::blowDue(73742625,73742218,duration,200,4)
          && combat_policy::blowDue(73743100,73742218,duration,200,4),
          "logged early cut allowed; cut just before the blow remains protected");
    combat_contact::BladePass pass;
    check(pass.sample(1020,1000,0,false,true,false,0,40)==1000,"a raw contact can precede recognition");
    pass.sample(1036,0,0,false,true,false,0,40);
    check(pass.sample(1052,1036,1036,true,false,false,0,40)==1000,"a brief dip does not split a recognized slash");
    check(pass.sample(1100,1080,1036,false,true,false,0,40)==1000,"same continuous sweep through another actor");
    check(pass.sample(1120,1100,1100,true,false,false,1,40)==1100,"a deliberate reversal is a fresh swing");
    pass.sample(1150,0,1100,false,false,false,1,40);
    pass.sample(1200,0,1100,false,true,true,1,40);
    check(pass.sample(1220,1200,1100,false,true,false,1,40)==1200,"pause then swing makes a distinct pass");
    pass.sample(1236,1200,1200,true,false,false,1,40);
    pass.sample(1252,0,1200,false,true,true,1,40);
    check(pass.sample(1268,1252,1200,false,true,false,1,40)==1252,
          "a brief measured stop after recognition arms the existing detector for a new counter");
    combat_contact::ContactMotion motion;
    motion.touch(54320,54390);
    check(motion.overlaps(54320,54370,54406,40) && motion.overlaps(54398,54398,54406,40) &&
          motion.overlaps(54398,54370,54500,40) && !motion.overlaps(54440,54440,54465,40),
          "logged 16 ms post-contact step and late helper cannot run on any target; next cut can approach");
    check(combat_contact::advancingGrip(12,225) && !combat_contact::advancingGrip(1,225) &&
          !combat_contact::advancingGrip(-12,225),"only the wrist travelling toward an enemy can move Jin");
    check(!combat_contact::stickAfterParry(995,1000,1015) && combat_contact::stickAfterParry(1010,1000,1015),
          "stick turn before native parry does not cancel it; later stick turn takes control");
    check(!combat_contact::freshCounter(960,1030,1000,1310,300) &&
          !combat_contact::freshCounter(1060,1110,1000,1130,300) &&
          combat_contact::freshCounter(1330,1380,1000,1400,300),"fresh counter keeps the existing protected interval");
    combat_contact::StrokeReceipts receipts[2];
    check(receipts[0].begin(5,71) && !receipts[0].begin(5,71),"native callback cannot reenter on the same enemy");
    check(receipts[1].begin(8,71),"another enemy during the same delivery can take its own hit");
    receipts[0].finish(5,71,false);
    check(receipts[0].begin(5,71),"a refused delivery leaves the same contact retryable");
    receipts[0].finish(5,71,true); receipts[1].finish(8,71,true);
    check(!receipts[0].begin(5,71) && !receipts[1].begin(8,71),"both enemies recorded exactly once");
    check(receipts[0].begin(6,71),"a new actor in a reused slot can take the stroke");
    receipts[0].finish(5,71,true);
    check(!receipts[0].contains(6,71) && receipts[0].claimed(6,71),"old completion cannot settle the new occupant");
    receipts[0].finish(6,71,false);
    receipts[0].settle(5,73); receipts[1].settle(8,73);
    check(receipts[0].contains(5,73) && receipts[1].contains(8,73),"two enemies can settle the same stroke");
    receipts[0].settle(5,74);
    check(receipts[0].contains(5,73),"a delayed callback cannot duplicate the earlier hit");
    check(!receipts[0].contains(6,73),"new character reusing a registry slot is independent");
    combat_contact::StrokeReceipts guard[2];
    guard[0].settle(4,77811300);
    check(guard[0].overlapsGuard(4,77811516,77811300,77811500,77811516,true,40,220),
          "helper 16 ms after physical damage cannot repeat the pass");
    check(guard[0].overlapsGuard(4,77811531,77811300,77811500,77811531,false,40,220),
          "helper 31 ms after resolved guard cannot repeat that reaction");
    check(!guard[1].overlapsGuard(4,77811516,77811300,77811500,77811516,true,40,220),
          "another combatant remains eligible");
    check(!guard[0].overlapsGuard(4,77811800,77811300,77811500,77811800,false,40,220) &&
          !guard[0].overlapsGuard(5,77811516,77811300,77811500,77811516,true,40,220),
          "next stroke and a new actor generation can both be judged");
    combat_contact::GuardRequest guardRequest{enemy,10,85085078,101,85086359,2};
    check(combat_contact::GuardRequest::beforeNextHit(85086359,85086234,220,60) &&
          !combat_contact::GuardRequest::beforeNextHit(85143578,85143359,220,60),
          "125 ms after the counter is too early; a pulse spanning the existing cooldown stays eligible");
    check(guardRequest.pending(enemy,2,10,85085078,102,85086937,900) &&
          !guardRequest.pending(enemy,2,10,85085078,103,85087400,900) &&
          !guardRequest.pending(enemy,2,10,85086700,102,85086937,900) &&
          !guardRequest.pending(enemy+1,2,10,85085078,102,85086937,900) &&
          !guardRequest.pending(enemy,3,10,85085078,102,85086937,900) &&
          !guardRequest.pending(enemy,2,11,85085078,102,85086937,900),
          "recorded repeat suppressed; expired, newly earned and unrelated guards remain independent");
    combat_contact::Reaction list[]={{1,2},{1,0},{1,7},{1,9},{1,11}}, kept[5];
    int n=combat_contact::nonlethalReactions(list,5,true,kept);
    check(n==4 && kept[0].outcome==9 && kept[1].outcome==0 && kept[2].outcome==7 && kept[3].outcome==11,
          "standing guard retains native block, dodge and other legal reactions");
    n=combat_contact::nonlethalReactions(list,5,false,kept);
    check(n==4 && kept[0].outcome==0,"unguarded target retains ordinary damage");
    check(!combat_contact::nonlethalReactions(list,1,false,kept),"exclusively lethal helper plan rejected");
    melee::Core blade; melee::Cfg cfg; cfg.oneTarget=0;
    melee::Target targets[3]; melee::Hit hits[4];
    for(int i=0;i<3;++i) {
        auto &t=targets[i]; t.id=i+1; t.owner=i==1?1:t.id; t.stroke=100;
        t.a=melee::v3(i==0?70:132,0,0); t.b=melee::v3(i==0?70:132,0,170);t.r=22; t.reevalPass=true;
    }
    int count[4]{}; uint64_t time=1000;
    for(int x=0;x<=208;x+=8) {
        time+=20;
        // The guard arm does not even exist when the body is struck.
        int nHits=blade.step(time,melee::v3(x,-60,95),melee::v3(x,40,95),targets,x<90?1:3,cfg,hits,4);
        for(int k=0;k<nHits;++k)++count[hits[k].target];
    }
    check(count[1]==1 && !count[2] && count[3]==1,"late guard arm cannot duplicate the hit; same stroke still hits its neighbour");
    melee::Core counter; melee::Target close{};
    close.id=1; close.owner=1; close.stroke=777; close.a=melee::v3(0,0,0);
    close.b=melee::v3(0,0,175); close.r=115; close.reevalPass=true;
    int brushes=0, counters=0;
    for (int i=0;i<23;++i) {
        const uint64_t at=4000+i*20;
        if (i>=12) close.stroke=888;
        const float x=i<12 ? -85.f+7.f*i : -8.f-7.f*(i-12);
        const int n=counter.step(at,melee::v3(x,-40,90),melee::v3(x,40,90),&close,1,cfg,hits,4);
        if (n && i<12) { ++brushes; counter.rejectStroke(1,777,at); }
        if (n && i>=12) ++counters;
    }
    check(brushes==1 && counters==1,"defensive brush stays refused; new swing hits once without withdrawing from the body");
    std::printf("combat contact identity: %d failures\n",errors); return errors!=0;
}
