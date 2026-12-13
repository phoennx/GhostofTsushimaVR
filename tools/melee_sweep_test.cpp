#include "../mod/src/melee.h"
#include "../mod/src/prologue_target_reach.h"
#include <cstdio>
#include <cstdlib>
// 22 Nov, fourth headset run: the frozen lesson's long blade swung past an enemy 2.3 m away about fifteen times without one
// blade contact. The blade is sampled 36 times a second; at the enemy's distance it moves most of a metre between two samples.
static void check(bool ok,const char *what){if(!ok){std::printf("FAIL %s\n",what);std::exit(1);}}
using melee::V3;using melee::v3;
struct Swing{float start,rate;};   // degrees, degrees per second, level slash around the vertical through the guard
static void blade(const Swing &w,float seconds,float lengthCm,V3 &guard,V3 &tip){
    const float a=(w.start+w.rate*seconds)*3.14159265f/180.f;
    guard=v3(std::cos(a)*40,std::sin(a)*40,120);tip=v3(std::cos(a)*(40+lengthCm),std::sin(a)*(40+lengthCm),120);
}
// one slash: `lead` samples before the stroke is recognised (the lesson keeps or drops them), then `rest` samples with the target offered
static int slash(const melee::Cfg &rules,bool keepPath,const Swing &w,float lengthCm,const melee::Target &target,int lead,int rest,float stepMs=27.7f){   // stepMs: 36 samples a second, or fewer
    melee::Core core;int hits=0;uint64_t now=100000;V3 g,t;
    for(int i=0;i<lead+rest;++i){
        blade(w,i*stepMs*.001f,lengthCm,g,t);
        if(i<lead){if(keepPath)core.seed(now,g,t,rules);else core.reset();}
        else{melee::Hit h[4];melee::Target one=target;one.reevalPass=true;one.swingAt=1;hits+=core.step(now,g,t,&one,1,rules,h,4);}
        now+=(uint64_t)stepMs;
    }
    return hits;
}
static void rigidTurns(){
    melee::Cfg rules;
    rules.sweepMs=1;rules.contactCm=10;rules.bladeSkipCm=15;rules.oneTarget=0;
    const V3 guard=v3(0,0,120);
    auto tip=[](float degrees,float reach=105.f){
        float angle=degrees*3.14159265f/180.f;
        return v3(reach*std::cos(angle),reach*std::sin(angle),120);
    };
    melee::Target body;body.id=7;body.r=26;body.stroke=17;body.reevalPass=true;
    body.a=v3(136.2f,0,25);body.b=v3(136.2f,0,170);
    melee::Hit hits[4];
    auto pair=[&](const melee::Cfg &cfg,const melee::Target &target,V3 start,V3 end,unsigned gap=22){
        melee::Core core;core.seed(1000,guard,start,cfg);
        return core.step(1000+gap,guard,end,&target,1,cfg,hits,4);
    };
    // The tip chord at x=105*cos(25 degrees) falls 5.04 cm short of the
    // capsule's near side at 100.2 cm. A rigid turn overlaps it by 4.8 cm.
    check(!rules.rigidArc && !pair(rules,body,tip(-25),tip(25)),"linear control misses the 50 degree crossing");
    rules.rigidArc=true;
    check(pair(rules,body,tip(-25),tip(25))==1 && hits[0].stroke==17 &&
          melee::len(melee::sub(hits[0].at,v3(105,0,120)))<.01f,
          "rotating blade meets the capsule at the measured radius");
    check(pair(rules,body,tip(25),tip(-25))==1,"reverse sweep");
    // A tilted blade carried sideways must turn around the moving guard,
    // not about the world origin or either endpoint of the guard path.
    {
        const V3 left=v3(0,-12,120),right=v3(0,12,120),a=tip(25);
        const V3 previous=v3(a.x,-12,120-a.y),current=v3(a.x,12,120+a.y);
        melee::Core moving;moving.seed(1000,left,previous,rules);
        check(moving.step(1022,right,current,&body,1,rules,hits,4)==1 &&
              melee::len(melee::sub(hits[0].at,v3(105,0,120)))<.01f,
              "vertical turn around a moving guard");
    }
    // The closest point occurs between samples (10/60 of the turn).
    // Neither the chord nor the old 15 cm arc grid reaches this capsule.
    auto edge=body;edge.a.x=edge.b.x=140.8f;
    for(int hz:{36,45,60,72,80,90,100,120,144}){
        const unsigned delta=unsigned(std::lround(1000.f/hz));
        check(pair(rules,edge,tip(-10),tip(50),delta)==1,"off-grid tip touches within measured reach");
        check(pair(rules,edge,tip(50),tip(-10),delta)==1,"off-grid turn in reverse");
        auto clear=edge;clear.a.x=clear.b.x=141.15f;
        check(!pair(rules,clear,tip(-10),tip(50),delta),"refinement does not widen the hitbox");
    }
    auto outside=body;outside.a.x=outside.b.x=142;
    check(!pair(rules,outside,tip(-25),tip(25)),"one cm beyond reach remains a miss");
    check(!pair(rules,body,tip(25),tip(75)),"no extrapolation behind the first sample");
    check(!pair(rules,body,tip(-25),tip(25),101),"tracking gap resets sweep");
    check(!pair(rules,body,tip(-25,100),tip(25)),"reach change cannot create a rigid crossing");
    check(!pair(rules,body,tip(-90),tip(90)) && !pair(rules,body,tip(-89.9f),tip(89.9f)),
          "no invented direction at a half-turn");
    check(!pair(rules,body,guard,tip(25)),"zero-length previous sample");
    auto gated=rules;gated.minSpeed=100;
    check(!pair(gated,body,tip(-25),tip(25)),"arc respects speed gate");
    gated=rules;gated.minTravelCm=120;
    check(!pair(gated,body,tip(-25),tip(25),90),"arc respects travel gate");
    gated=rules;gated.sweepMs=0;
    check(!pair(gated,body,tip(-25),tip(25)),"sweeps disabled");
    gated.sweepMs=150;
    check(!pair(gated,body,tip(-25),tip(25)),"long lesson history stays on the existing sweep");
    auto tiny=body;tiny.r=.5f;tiny.a.x=tiny.b.x=8;
    gated=rules;gated.contactCm=0;
    check(!pair(gated,tiny,tip(-25),tip(25)),"skipped segment remains excluded");
    melee::Target shapes[]={body,body};shapes[1].id=8;shapes[1].owner=body.id;
    melee::Core core;core.seed(1000,guard,tip(-25),rules);
    check(core.step(1022,guard,tip(25),shapes,2,rules,hits,4)==1,"one hit for overlapping shapes");
    check(!core.step(1044,guard,tip(-25),shapes,2,rules,hits,4),"no second hit on return");
    for(unsigned at=1066;at<=1308;at+=22)
        check(!core.step(at,guard,tip(-25),shapes,2,rules,hits,4),"outside and still");
    check(!core.step(1330,guard,tip(25),shapes,2,rules,hits,4),"same stroke stays spent after cooldown");
    std::puts("PASS adult arc: 5.04 cm chord miss recovered, unchanged reach, gates and single delivery");
}
static void clearanceClock(){
    // The departing sweep still touches the target. Its last pose already
    // clears the 4 cm margin. The next full interval is measured from there.
    const auto run=[](int hz,int intervals,float outside,bool samePass){
        melee::Cfg c;c.sweepMs=1;c.rigidArc=true;c.oneTarget=0;c.contactCm=10;c.bladeSkipCm=15;
        melee::Core core;melee::Hit hits[4];melee::Target b;
        b.id=1;b.r=26;b.stroke=404;b.reeval=b.reevalPass=true;b.swingAt=1000;
        b.a=v3(100,0,25);b.b=v3(100,0,171);
        int total=0,i=0;
        const auto sample=[&](float x){
            auto t=1000+uint64_t(std::lround(1000.*i++/hz));
            total+=core.step(t,v3(x,-65,120),v3(x,40,120),&b,1,c,hits,4);
        };
        sample(20);sample(68);
        for(int j=0;j<hz/4+1;++j)sample(100);
        for(int j=0;j<=intervals;++j)sample(140+outside);
        if(!samePass){b.stroke=405;b.swingAt=1300;}
        sample(60);
        return total;
    };
    for(int hz:{30,36,45,60,72,80,90,100,120,144,165}){
        const int n=int(std::ceil(.04*hz));
        check(run(hz,n,8,false)==2,"return cut after measured full clearance");
        check(run(hz,n-1,8,false)==1,"short excursion cannot rearm");
        check(run(hz,n,0,false)==1,"edge of clearance margin cannot rearm");
        check(run(hz,n,8,true)==1,"same physical stroke cannot deliver twice");
    }
}
// Enter on foot with the blade already inside, then start a real pass.
// Body movement must not itself count, nor consume the subsequent swing.
static void runningOverlap(){
    for(int hz:{30,36,45,60,72,80,90,100,120,144,165})
    for(int x:{25,55,97})for(int sign:{-1,1})for(int offset:{0,12,22}){
        melee::Cfg c;c.sweepMs=1;c.rigidArc=true;c.contactCm=10;c.bladeSkipCm=15;
        c.minTravelCm=14;c.minSpeed=1.8f;c.oneTarget=0;
        melee::Core core;melee::Hit hit[4];melee::Target target;
        target.id=1;target.r=26;target.a=v3(x,0,25);target.b=v3(x,0,170);
        const int start=hz/3;
        int total=0;
        for(int i=0;i<=2*start;++i){
            const uint64_t now=10000+uint64_t(std::lround(1000.*i/hz));
            const float secs=float(i-start)/hz;
            const V3 body=v3(310.f*std::fmin(0.f,secs),0,0);
            const float y=(offset-620.f*std::fmax(0.f,secs))*sign;
            if(i>start){
                if(!target.stroke){target.stroke=now;target.swingAt=now;}
                target.reevalPass=target.reeval=true;
                target.swingClockNow=now;c.measuredPass=target.stroke;
            }
            total+=core.step(now,melee::add(body,v3(0,y,120)),melee::add(body,v3(105,y,120)),&target,1,c,hit,4,V3{},&body);
            check(i>start||!total,"approach alone cannot hit");
        }
        check(total==1,"recognised swing starting inside should hit once");
    }
}
int main(){
    runningOverlap();
    clearanceClock();
    rigidTurns();
    melee::Cfg ordinary;const melee::Cfg lesson=prologue_target_reach::contactRules(1,ordinary);
    check(ordinary.sweepMs==0&&prologue_target_reach::contactRules(0,ordinary).sweepMs==0,"ordinary combat: no whole-blade sweep");
    check(lesson.sweepMs==150&&lesson.sweepStepCm==15.f,"lesson: whole-blade sweep over 150 ms");
    // An enemy 230 cm ahead (on +x), the size the game code gives a standing man.
    melee::Target enemy;enemy.id=7;enemy.a=v3(230,0,25);enemy.b=v3(230,0,170);enemy.r=26;
    // A level slash at 700 deg/s: 19.4 deg a sample. The samples fall 9.7 deg either side of the enemy (39 cm at his distance;
    // his body with the margin is 32 cm): the blade is never ON him at a sample, and its tip is 8 m away.
    const Swing straddle{-9.7f-19.39f*3,700};
    check(slash(ordinary,false,straddle,800,enemy,0,8)==0,"as before: the long blade jumps over the enemy between two samples");
    check(slash(lesson,false,straddle,800,enemy,0,8)==1,"lesson: the whole blade's path is tested - one blow");
    // The stroke is recognised only after the blade has passed him (4 samples in, he was crossed between samples 3 and 4).
    check(slash(lesson,false,straddle,800,enemy,5,4)==0,"path thrown away before the recognition: nothing");
    check(slash(lesson,true,straddle,800,enemy,5,4)==1,"lesson: the path kept before the recognition still finds the crossing");
    check(slash(lesson,true,straddle,800,enemy,5,1)==1,"on the very sample it is recognised");
    // Not everything hits: a slash that stops short of him, a blade pointing elsewhere, a crossing older than the window.
    const Swing shortOf{-120,300};
    check(slash(lesson,true,shortOf,800,enemy,4,6)==0,"a stroke that never reaches his direction does not hit");
    melee::Target behind=enemy;behind.a=v3(-230,0,25);behind.b=v3(-230,0,170);
    check(slash(lesson,true,straddle,800,behind,5,4)==0,"an enemy the blade did not pass is not hit");
    const Swing slowPast{-9.7f-19.39f*3,700};
    {   // crossed, then the blade held still for 300 ms before the stroke is "recognised": too old, and not moving
        melee::Core core;uint64_t now=100000;V3 g,t;int hits=0;
        for(int i=0;i<6;++i){blade(slowPast,i*.0277f,800,g,t);core.seed(now,g,t,lesson);now+=27;}
        for(int i=0;i<12;++i){core.seed(now,g,t,lesson);now+=27;}
        melee::Hit h[4];melee::Target one=enemy;one.reevalPass=true;one.swingAt=1;
        for(int i=0;i<4;++i){hits+=core.step(now,g,t,&one,1,lesson,h,4);now+=27;}
        check(hits==0,"a crossing older than the window, with the blade at rest, is no blow");
    }
    // The ordinary 72 cm blade and ordinary rules are untouched by any of this: same result with and without the lesson rules.
    const Swing level{-40,500};melee::Target nearEnemy=enemy;nearEnemy.a=v3(90,0,25);nearEnemy.b=v3(90,0,170);
    check(slash(ordinary,false,level,72,nearEnemy,0,10)==1&&slash(lesson,false,level,72,nearEnemy,0,10)==1,"an ordinary blow is one blow either way");
    // Ordinary combat (sword_hit_sweep 1 -> sweepMs 1: the latest pair only). The fight after the lesson ran at about 25 samples
    // a second and his recognised swing was 21 m/s: the hand moves 84 cm between two samples. The blade (72 cm, pointing ahead)
    // is carried across an enemy standing 25 cm in front of the guard - where his logged blows landed (15 - 57 cm from the guard).
    // At the two samples the blade is 42 cm to either side of him; its tip's path passes 47 cm in front (his body: 32 cm).
    melee::Cfg swept=ordinary;swept.sweepMs=1;
    auto carried=[](const melee::Cfg &rules,float enemyAhead,float firstY,int samples,int offerFrom){
        melee::Core core;uint64_t now=100000;int hits=0;melee::Hit h[4];
        melee::Target one;one.id=9;one.a=v3(enemyAhead,0,25);one.b=v3(enemyAhead,0,170);one.r=26;one.reevalPass=true;one.swingAt=1;
        for(int i=0;i<samples;++i){const float y=firstY+84.f*i;const V3 g=v3(0,y,120),t=v3(72,y,120);
            if(i<offerFrom)core.seed(now,g,t,rules);else hits+=core.step(now,g,t,&one,1,rules,h,4);now+=40;}
        return hits;
    };
    check(carried(ordinary,25,-42-84*2,6,0)==0,"as before: a fast swing at a low sample rate passes through a close enemy");
    check(carried(swept,25,-42-84*2,6,0)==1,"with the sweep: one blow");
    auto rigid=swept;rigid.rigidArc=true;
    check(carried(rigid,25,-42-84*2,6,0)==1,"rigid sweep preserves translation");
    check(carried(rigid,25,-42-84*2,7,4)==0,"rigid sweep still ignores older pairs");
    check(carried(swept,25,-42-84*8,6,0)==0&&carried(swept,160,-42-84*2,6,0)==0,"the sweep hits nothing the blade did not pass");
    check(slash(swept,false,level,72,nearEnemy,0,10)==1,"an ordinary blow stays one blow with the sweep");
    check(carried(swept,25,-42-84*2,7,4)==0,"ordinary combat does not look further back than the latest pair (no late blows)");
    check(carried(lesson,25,-42-84*2,7,4)==1,"the lesson's 150 ms window does");
    // prologue_target_reach::lessonBlade: the cutting edge only, stretched to the lesson length along the real blade.
    float guard[]={0,0,100},tip[]={0,100,100},og[3],ot[3];
    check(prologue_target_reach::lessonBlade(1,70,guard,tip,og,ot)&&std::fabs(og[1]-30)<.0001f&&std::fabs(ot[1]-830)<.0001f&&ot[0]==0&&ot[2]==100,"lesson blade from the tracked blade");
    float same[]={0,0,100};check(!prologue_target_reach::lessonBlade(1,70,guard,same,og,ot),"no blade, no lesson blade");
    std::puts("Melee sweep: long lesson blade found between samples and before recognition; ordinary combat sweeps the latest pair only PASS");
}
