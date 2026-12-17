// Offline. Entirely synthetic rigs and mock rendering callbacks. This never
// starts or maps a game, asks for a headset or calls any runtime code.
#include "../mod/src/fragment_runtime.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using namespace death_fx;
static int tests=0;
static void check(bool value,int line) {
    ++tests;
    if (!value){std::fprintf(stderr,"Dismemberment check %d failed at line %d\n",tests,line);std::exit(1);}
}
#define CHECK(x) check(bool(x),__LINE__)

static melee::Core track(int delta,float speed=9.f,float shift=0.f) {
    melee::Core core{};
    const float half=.05f*delta*speed;
    core.hn=2;
    core.hms[0]=100;core.hms[1]=100+delta;
    core.edges[0]={{0,-half,0},{90,-half,0}};
    core.edges[1]={{shift,half,0},{90+shift,half,0}};
    core.hbOk[0]=core.hbOk[1]=true;
    core.hb[0]={};core.hb[1]={shift,0,0};
    return core;
}
static melee::Hit hit() {return {10,8,22,{50,0,0},16,50};}
static void geometry() {
    for (const int hz:{24,30,36,40,45,48,60,72,75,80,90,100,120,144,165,180,240}) {
        const int ms=int(1000.f/hz+.5f);
        for(const float speed:{5.5f,8.f,14.f,19.f})for(const float shift:{-.4f*ms,0.f,.4f*ms}) {
            for (const auto src:{Edge::Fitted,Edge::Physical,Edge::Published}) {
                auto c=track(ms,speed,shift);
                c.edges[0].source=c.edges[1].source=src;
                Sweep s{};
                CHECK(s.sample(c,hit()));
                auto a=Match{};
                a.consider(s,Part::Left,{50,0,-16},{50,0,16});
                CHECK(a.part==Part::Left);
                CHECK(fabsf(a.speed-speed)<.01f);
                CHECK(len(sub(a.direction,{0,1,0}))<.001f);
                a.consider(s,Part::Head,{50,22,-8},{50,22,8});
                CHECK(a.part==Part::Left);
                Match b{};
                b.consider(s,Part::Head,{50,0,-8},{50,0,8});
                CHECK(b.part==Part::Head);
                Match miss{};
                miss.consider(s,Part::Right,{50,-10,0},{50,10,0});
                miss.consider(s,Part::Left,{0,0,31},{0,0,49});
                miss.consider(s,Part::Head,{50,0,NAN},{50,0,0});
                CHECK(miss.part==Part::None);
            }
        }
    }
    Sweep s{};
    auto path=track(16);
    auto trial=hit();
    trial.speed=4.49f;CHECK(!s.sample(path,trial));
    trial.speed=4.5f;CHECK(s.sample(path,trial));
    trial.travel=13.99f;CHECK(!s.sample(path,trial));
    trial=hit();trial.stroke=0;CHECK(!s.sample(path,trial));
    trial=hit();trial.at.y=NAN;CHECK(!s.sample(path,trial));
    trial=hit();trial.travel=.5f;CHECK(!s.sample(path,trial));
    CHECK(!s.sample(track(100),hit()));
    CHECK(!s.sample(track(15,0.f,8.f),hit()));
    CHECK(!s.sample(track(14,11.f,240.f),hit()));
    CHECK(!s.sample(track(15,200.f),hit()));
    path.hbOk[0]=false;CHECK(!s.sample(path,hit()));
    path=track(12);path.edges[0].source=Edge::Published;
    CHECK(!s.sample(path,hit()));
    path=track(10);path.edges[0].guard.x=NAN;
    CHECK(!s.sample(path,hit()));
    path=track(10);path.edges[0].tip={};
    CHECK(!s.sample(path,hit()));
    path=track(10);path.hms[0]=path.hms[1];CHECK(!s.sample(path,hit()));
    path=track(10);path.edges[1]=path.edges[0];
    path.edges[1].guard.x+=11;path.edges[1].tip.x+=11;
    CHECK(s.sample(path,hit()));
    Match miss{};
    miss.consider(s,Part::Head,{50,-4.5f,-2},{50,-4.5f,8});
    CHECK(miss.part==Part::None);
    auto p=track(8);p.hn=3;p.hms[2]=116;p.hbOk[2]=true;
    p.edges[2]={{0,10.8f,0},{90,10.8f,0}};
    CHECK(s.sample(p,hit()));CHECK(fabsf(s.dt-.016f)<.00001f);
    p.edges[0]=p.edges[2];
    CHECK(s.sample(p,hit()));CHECK(fabsf(s.dt-.008f)<.00001f);
    p.edges[1].guard.x=NAN;CHECK(!s.sample(p,hit()));
}
static void recordedPath() {
    // A small window of the actual motion, even if the combat volume was
    // touched one pose before or after the visible model. No extrapolation.
    constexpr Victim v{0x40000,0x50000,0x60000,40,77};
    for (const int hz:{24,30,36,40,45,48,60,72,75,80,90,100,120,144,165,180,240}) {
        const int dt=int(1000.f/hz+.5f);
        for(const auto src:{Edge::Fitted,Edge::Physical,Edge::Published}){
            auto m=track(dt,5.2f);
            m.edges[0].source=m.edges[1].source=src;
            const auto start=hit();
            Receipt a{v,start.stroke,6000,{}};
            CHECK(a.capturePath(m,start) && a.recorded==1 && a.accepts(v,start.stroke,6011));
            Match model{};
            a.targets.add(Part::LeftHand,{50,-14,-6},{50,14,6});
            CHECK(a.lead(model) && model.part==Part::LeftHand);
            CHECK(!a.capturePath(m,start));
            Receipt slow{v,start.stroke,7000,{}};
            Match stale{};
            m=track(dt,0,0.3f*dt);
            m.edges[0].source=m.edges[1].source=src;
            CHECK(slow.capturePath(m,start) && !slow.recorded && !slow.lead(stale));
            CHECK(slow.follow(m,start.stroke,7001,stale));
            m.edges[1].source=src==Edge::Physical?Edge::Fitted:Edge::Physical;
            CHECK(!slow.follow(m,start.stroke,7002,stale));
            m=track(dt,7.2f);
            for(int i=0;i<5;++i){
                m.hms[i]=100+i*dt;
                m.hbOk[i]=true;
                float y=(i-1)*dt*.72f;
                m.edges[i]={{0,y,0},{90,y,0}};m.edges[i].source=src;
            }
            m.hn=3;
            Receipt lead{v,start.stroke,8000,{}};
            CHECK(lead.capturePath(m,start) && lead.recorded==unsigned(dt<=26?2:1));
            m.hn=5;
            CHECK(lead.follow(m,start.stroke,8000+dt*2,stale)==(dt*2<=65));
            m.hn=3;
            auto back=m;
            back.edges[2]=m.edges[0];
            Receipt reverse{v,16,8000,{}};
            CHECK(reverse.capturePath(back,start) && reverse.recorded==1);
            back.edges[2]=back.edges[1];
            back.edges[2].tip.y=back.edges[2].guard.y=-dt*.27f;
            Receipt pause{v,16,8000,{}};
            CHECK(pause.capturePath(back,start) && !pause.recorded);
            back.edges[2]=back.edges[1];
            Receipt settle{v,16,8000,{}};
            CHECK(settle.capturePath(back,start) && settle.recorded==unsigned(dt<=26?1:0));
            Receipt prior{v,100u+dt,8000,{}};
            CHECK(prior.capturePath(m,start) && prior.recorded==1);
        }
    }
    // Large-angle arc. The straight chord never reaches the test span.
    auto m=track(50);
    m.edges[0]={{0,0,0},{45,-77.9423f,0}};
    m.edges[1]={{0,0,0},{45,77.9423f,0}};
    auto h=hit();h.at={85,0,0};
    Receipt turn{v,h.stroke,9000,{}};
    CHECK(turn.capturePath(m,h));
    turn.targets.add(Part::LeftShin,{85,0,-11},{85,0,11});
    Match seen{};
    CHECK(turn.lead(seen) && seen.part==Part::LeftShin);
    Match outside{};
    outside.consider(turn.sweep,Part::LeftShin,{104,0,-11},{104,0,11});
    CHECK(outside.part==Part::None);
}

static void confirmedContact(){
    // Only modestly extend the eligible area around a confirmed contact.
    CHECK(Match::envelope(Part::RightArm,16.5f)>=35.f);
    CHECK(Match::envelope(Part::Left,16.5f)<32.f);
    CHECK(Match::envelope(Part::Head,16.5f)<=25.f);
    CHECK(Match::envelope(Part::Head,3.f)==regionRadius(Part::Head));
    // Recreate distances to frozen spans, not fabricated full poses.
    for(int hz:{24,30,36,40,45,48,60,72,75,80,90,100,120,144,165,180,240}) {
        const int dt=int(1000.f/hz+.5f);
        for(const auto source:{Edge::Physical,Edge::Published,Edge::Fitted}){
            // A weak direct match cannot sneak through the near path,
            // either during settling or when the evidence window closes.
            const auto checkAlignment=[&](float gap,float align,bool direct,bool nearby) {
                auto path=track(dt,16.5f);
                path.edges[0].source=path.edges[1].source=source;
                auto h=hit();h.speed=16.5f;h.at={90,0,0};
                Receipt r{};r.stroke=h.stroke;r.when=6000;
                CHECK(r.capturePath(path,h));
                const V3 start{90+gap,0,0};
                const V3 end{start.x+12.f*std::sqrt(1.f-align*align),0,12.f*align};
                r.targets.add(Part::LeftArm,start,end);
                Match m{};
                CHECK(r.lead(m)==direct);
                CHECK(m.part==(direct?Part::LeftArm:Part::None));
                CHECK((m.nearby.part==Part::LeftArm)==nearby);
                CHECK(std::fabs(m.bestAngle-align)<.001f);
                auto waiting=r;auto choice=m;
                waiting.pose=waiting.contactPose+28;
                CHECK(waiting.settled(choice)==(nearby && gap<=17.f));
                CHECK(r.finishEvidence(m)==nearby);
            };
            checkAlignment(11.9f,.30f,false,false);
            checkAlignment(11.9f,.33f,false,true);
            checkAlignment(11.9f,.51f,false,true);
            checkAlignment(17.1f,.31f,false,false);
            checkAlignment(17.1f,.51f,false,true);
            checkAlignment(11.9f,.53f,false,true);
            checkAlignment(8.9f,.51f,true,false);
            checkAlignment(8.9f,.20f,false,false);
            checkAlignment(8.9f,.24f,true,false);
            for(const auto gap:{14.2f,26.0f,27.7f}) {
                const float speed=gap>20?17.5f:14.f;
                auto path=track(dt,speed);
                path.edges[0].source=path.edges[1].source=source;
                auto h=hit();h.speed=speed;h.at={90,0,0};
                Receipt r{};r.stroke=h.stroke;r.when=6000;
                CHECK(r.capturePath(path,h));
                r.targets.add(Part::Left,{90+gap,0,-10},{90+gap,0,10});
                Match m{};
                CHECK(!r.lead(m) && m.part==Part::None);
                if(gap<15.f) {
                    auto near=r;auto choice=m;
                    near.pose=near.contactPose+27;CHECK(!near.settled(choice));
                    near.pose++;CHECK(near.settled(choice)&&choice.part==Part::Left);
                    CHECK(!near.settled(choice));
                }
                CHECK(!r.follow(path,0,6000+dt,m));
                CHECK(r.finishEvidence(m) && m.part==Part::Left);
                CHECK(!r.finishEvidence(m));
                CHECK(std::fabs(m.at.x-90-gap)<.001f);
                CHECK(std::fabs(m.speed-speed)<.001f);
                for(const float remote:{32.f,44.f}){
                    auto denied=r;
                    denied.targets={};
                    denied.targets.add(Part::Right,{90+remote,0,-6},{90+remote,0,6});
                    denied.targets.add(Part::Right,{25,0,14},{25,0,24});
                    denied.targets.add(Part::Right,{94,-8,0},{94,8,0});
                    Match none{};
                    CHECK(!denied.lead(none) && !denied.finishEvidence(none));
                }
                auto wrong=r;wrong.rejection="expired";Match unverified{};
                CHECK(!wrong.lead(unverified) && !wrong.finishEvidence(unverified));
                auto next=path;
                next.hms[2]=path.hms[1]+dt;next.hbOk[2]=true;next.hn=3;
                next.edges[2]=path.edges[1];
                next.edges[2].tip.y+=dt*.7f;next.edges[2].guard.y+=dt*.7f;
                const float local=path.edges[1].tip.y+10.f;
                r.targets.add(Part::Right,{76,local,-10},{76,local,10});
                Match direct{};
                CHECK(!r.lead(direct));
                CHECK(r.follow(next,h.stroke,6000+dt,direct));
                CHECK(!r.finishEvidence(direct) && direct.part==Part::Right);
            }
        }
    }
}
static void trackedContact(){
    constexpr Victim v{0x40000,0x50000,0x60000,40,77};
    for (int hz:{24,30,36,40,45,48,60,72,75,80,90,100,120,144,165,180,240}) {
        int dt=int(1000.f/hz+.5f);
        auto m=track(dt,18.f);
        m.hms[1]=100+dt/2;
        const auto start=hit();
        for(int i=0;i<2;i++){
            m.edges[i].source=Edge::Fitted;
            m.edges[i].poseNs=1000000000LL+i*dt*1000000LL;
            m.hg[i]=m.edges[i].guard;m.ht[i]=m.edges[i].tip;
        }
        Receipt a{v,start.stroke,6000,{}};
        CHECK(a.capturePath(m,start) && a.recorded==1 && a.trace.tracked);
        CHECK(std::abs(a.sweep.dt-dt*.001f)<1.e-6f);
        a.targets.add(Part::Right,{50,0,-15},{50,0,15});
        Match located{};
        CHECK(a.lead(located) && located.part==Part::Right);
        CHECK(std::abs(located.speed-18)<.01f);
        auto repeat=m; repeat.edges[1].poseNs=repeat.edges[0].poseNs;
        Receipt same{v,start.stroke,6000,{}};
        CHECK(same.capturePath(repeat,start) && !same.recorded && !same.impact.seconds);
        auto grow=m;grow.edges[1].tip.x+=30;
        Receipt parry{v,start.stroke,6000,{}};
        CHECK(parry.capturePath(grow,start) && parry.recorded && parry.trace.commonReach);
        CHECK(parry.sweep.b.tip.x<=90.001f && !parry.impact.seconds);
        // An outlying fitted hand on a real stroke. Test only the known
        // contact. Do not draw a sweep across the correction.
        auto corrected=m;
        const float extra=2.5f*dt+7.f;
        corrected.edges[1].guard.y+=extra;
        corrected.edges[1].tip.y+=extra;
        Receipt b{v,start.stroke,6000,{}};
        CHECK(b.capturePath(corrected,start) && !b.recorded && b.trace.motionOutlier);
        CHECK(b.impact.controller && !b.seedOnly);
        b.targets=a.targets;
        Match contact{};
        CHECK(!b.lead(contact) && b.finishEvidence(contact) && contact.part==Part::Right);
        CHECK(!b.finishEvidence(contact));
        CHECK(std::abs(contact.speed-18.f)<.01f);
        for(int n=0;n<10;++n){
            auto bad=corrected;
            if(n==0)bad.hb[1].x=200;
            if(n==1)bad.edges[0].source=Edge::Published;
            if(n==2)bad.edges[1].poseNs=bad.edges[0].poseNs+66000000LL;
            if(n==3)bad.edges[1].poseNs=bad.edges[0].poseNs-1;
            if(n==4)bad.edges[1].limited=true;
            if(n==5)bad.edges[0].limited=true;
            if(n==6)bad.hg[1]=bad.hg[0],bad.ht[1]=bad.ht[0];
            if(n==7)bad.hg[0].x=NAN;
            if(n==8)bad.hg[1].y=bad.ht[1].y=300;
            if(n==9)bad.hg[1].y=bad.ht[1].y=-150;
            Receipt rejected{v,start.stroke,6000,{}};
            CHECK(rejected.capturePath(bad,start) && !rejected.recorded && rejected.seedOnly);
            rejected.targets=a.targets;
            Match none{};
            CHECK(!rejected.lead(none) && !rejected.finishEvidence(none));
            CHECK(!rejected.follow(m,start.stroke+1,6001,none));
        }
        // Recovery can only start at the valid contact endpoint and
        // continue on the same pass. No interpolation through bad data.
        auto next=m;
        next.edges[0].source=Edge::Published;
        Receipt c{v,start.stroke,6000,{}};
        CHECK(c.capturePath(next,start) && c.seedOnly);
        next.hn=3;next.hms[2]=next.hms[1]+dt;next.hbOk[2]=true;
        next.edges[2]=next.edges[1];next.edges[2].poseNs+=dt*1000000LL;
        next.edges[2].guard.y+=dt*.8f;next.edges[2].tip.y+=dt*.8f;
        const float y=next.edges[1].guard.y;
        c.targets.add(Part::Left,{50,y,-12},{50,y,12});
        Match fresh{};
        CHECK(!c.lead(fresh));
        CHECK(c.follow(next,start.stroke,6000+dt,fresh) && fresh.part==Part::Left);
    }
    // A 120 degree turn has its tip chord 45 cm inside its arc. A hit on
    // that chord must be local, moving and tied to precisely this contact.
    auto p=track(40);
    auto h=hit();h.at={45,0,0};h.railDistance=90;h.speed=10.1f;
    for(int i=0;i<2;++i){
        p.edges[i]={{0,0,0},{45.f,i?77.94229f:-77.94229f,0},0,Edge::Fitted};
        p.hg[i]={};p.ht[i]=p.edges[i].tip;
        p.edges[i].poseNs=1000000000LL+i*40000000LL;
    }
    Receipt chord{v,h.stroke,6000,{}};
    CHECK(chord.capturePath(p,h) && chord.impact.seconds>0);
    // This path also crosses the inner part of the sword. Exercise the
    // independently measured exact contact, not an invented offset.
    chord.targets.add(Part::Left,{45,0,-12},{45,0,12});
    Match hitPoint{};
    CHECK(chord.finishEvidence(hitPoint) && hitPoint.part==Part::Left);
    h.at.x=74;
    Receipt other{v,h.stroke,6000,{}};
    CHECK(other.capturePath(p,h) && other.impact.seconds==0);
}
static void jointCoverage(){
    // Measured session distances with synthetic skeletons. The original
    // session does not store per-joint coordinates.
    const int id=melee::bodyOwnerId(2,9);
    auto h=hit();h.speed=10;h.target=id;h.at={90,0,0};h.railDistance=90;
    melee::Target body{id,{125,0,-100},{125,0,45},26.f};
    body.stroke=h.stroke;
    BodySurface pad{};
    pad.capture(h,body,id,10.f);
    CHECK(pad.depth==23.f);
    for(int k=0;k<11;++k){
        auto t=body;auto contact=h;float margin=10;
        if(k==0)++t.stroke;
        if(k==1)++t.id;
        if(k==2)++contact.target;
        if(k==3)t.r=45;
        if(k==4)t.owner=id;
        if(k==5)t.b.x+=9;
        if(k==6)t.a.x=NAN;
        if(k==7)contact.at.x-=3;
        if(k==8)contact.speed=7.99f;
        if(k==9)margin=8;
        if(k==10)t.a.x=t.b.x=93;
        auto bad=pad;bad.capture(contact,t,id,margin);CHECK(!bad.depth);
    }
    for(int hz:{24,30,36,40,45,48,60,72,75,80,90,100,120,144,165,180,240}){
        const auto dt=int(1000.f/hz+.5f);
        auto path=track(dt,10.f);
        for(int i=0;i<2;++i){
            auto& e=path.edges[i];
            e.source=Edge::Fitted;e.poseNs=1000000000LL+i*dt*1000000LL;
            path.hg[i]=e.guard;path.ht[i]=e.tip;
        }
        Receipt original{};original.stroke=h.stroke;
        CHECK(original.capturePath(path,h) && original.impact.seconds>0);
        for(unsigned n=1;n<=regions;++n) {
            const auto p=Part(n);
            CHECK(strcmp(regionName(p),"none"));
            // Every supported span can be selected using the same rules.
            auto direct=original;direct.body=pad;
            direct.targets.add(p,{80,0,-8},{80,0,8});
            Match yes{};CHECK(direct.lead(yes) && yes.part==p && yes.nearest==p);
            const auto span=regionRadius(p);
            const float gap=span==8?31.f:p==Part::Head?30.f:span<11?33.6f:39.1f;
            auto r=original;
            r.targets.add(p,{90+gap,0,-9},{90+gap,0,9});
            Match no{};CHECK(!r.lead(no) && !r.finishEvidence(no));
            CHECK(no.nearest==p && std::fabs(sqrtf(no.closest)-gap)<.2f);
            r.body=pad;
            Match fit{};CHECK(!r.lead(fit) && fit.nearby.part==p);
            CHECK(r.finishEvidence(fit) && fit.part==p && fit.insetMatch);
            CHECK(!strcmp(r.route,"body-contact"));
            for(int i=0;i<4;++i) {
                auto miss=original;miss.body=pad;
                if(i==0)miss.targets.add(p,{134,0,-9},{134,0,9});
                if(i==1)miss.targets.add(p,{120,0,24},{120,0,40});
                if(i==2)miss.targets.add(p,{120,-9,0},{120,9,0});
                if(i==3)miss.targets.add(p,{120,29,-9},{120,29,9});
                Match m{};CHECK(!miss.lead(m) && !miss.finishEvidence(m));
            }
            auto slowHit=h;slowHit.speed=4.6f;
            auto slow=track(dt,5.f);
            Receipt near{};near.stroke=h.stroke;
            CHECK(near.capturePath(slow,slowHit));
            near.targets.add(p,{91+span,0,-8},{91+span,0,8});
            Match none{};CHECK(!near.lead(none) && !near.finishEvidence(none));
            near.targets.add(p,{85,0,-8},{85,0,8});
            CHECK(near.lead(none) && none.part==p);
            auto rest=track(dt,4.f);
            Receipt guarded{};guarded.stroke=h.stroke;
            CHECK(guarded.capturePath(rest,slowHit));guarded.targets=near.targets;
            Match held{};CHECK(!guarded.lead(held) && !guarded.finishEvidence(held));
        }
        // The exact contact on the inner chord must beat a less precise
        // match on the arc. Never let the order of the regions decide it.
        for(int order:{0,1}){
            Receipt r=original;
            for(int i=0;i<2;++i)
                if(i==order)r.targets.add(Part::Head,{90,0,-9},{90,0,9});
                else r.targets.add(Part::RightArm,{103,0,-9},{103,0,9});
            Match found{};
            found.nearby={Part::RightArm,169.f,10,{103,0,0},{0,1,0}};
            CHECK(r.finishEvidence(found) && found.part==Part::Head);
            CHECK(!strcmp(r.route,"swept-contact"));
        }
        auto wall=original;wall.impact={};wall.body=pad;
        wall.evidence[0].b.limited=true;
        wall.targets.add(Part::RightArm,{129.1f,0,-5},{129.1f,0,5});
        Match stopped{};CHECK(!wall.lead(stopped) && !wall.finishEvidence(stopped));
        auto oblique=original;oblique.impact={};oblique.closing=15.7f;
        oblique.targets.add(Part::LeftArm,{122.2f,0,0},{132.917f,0,5.4f});
        Match angle{};CHECK(!oblique.lead(angle) && oblique.finishEvidence(angle));
        CHECK(angle.part==Part::LeftArm && angle.bestAngle>.44f && angle.bestAngle<.46f);
    }
    // At 22.22 ms a 128.1 cm tip delta can be a real turn. Reject the
    // same fitted jump when the input rail disagrees.
    auto p=track(32);const float x=sqrtf(76*76-64.05f*64.05f);
    for(int i=0;i<2;i++){
        p.edges[i]={{0,0,0},{x,i?64.05f:-64.05f,0},0,Edge::Fitted};
        p.edges[i].poseNs=1000000000LL+22222222LL*i;
        p.hg[i]={};p.ht[i]=p.edges[i].tip;
    }
    for(int j=0;j<6;j++){
        auto m=p;
        if(j==1)m.ht[1]=m.ht[0];
        if(j==2)m.edges[1].limited=true;
        if(j==3)m.edges[1].source=m.edges[0].source=Edge::Published;
        if(j==4)m.ht[1].x=NAN;
        if(j==5)m.edges[1].poseNs-=4000000;
        Sweep sw{};Sweep::Trace tr{};
        CHECK((sw.interval(m,0,1,{},&tr)==Sweep::Step::Moving)==(j==0));
        CHECK(tr.corroborated==(j==0));
    }
}
static void authoredStandoffs(){
    CHECK(standoffStrike(true,0x03c00001u));
    CHECK(!standoffStrike(false,0x03c00001u));
    CHECK(!standoffStrike(true,0x01401141u));
    CHECK(!standoffStrike(true,0x11c01041u));
    CHECK(!standoffStrike(true,0x63c00001u));
    Targets t{};Match m{};
    CHECK(!authoredContact(t,{0,0,0},m));
    t.add(Part::LeftThigh,{20,0,20},{20,0,40});
    t.add(Part::Right,{0,0,0},{0,0,0});
    t.add(Part::Left,{1000,0,5},{1000,0,22});
    CHECK(!authoredContact(t,{},m));
    t.add(Part::Head,{130,0,140},{130,0,157});
    t.add(Part::Right,{96,0,100},{96,0,120});
    CHECK(!authoredContact(t,{0,NAN,0},m));
    CHECK(authoredContact(t,{},m) && m.part==Part::Right);
    CHECK(len(sub(m.at,{96,0,110}))<.01f && m.direction.x>.99f && m.speed>0);
    CHECK(!authoredContact(t,{},m));
}
static void forgivingContacts(){
    // Reconstruct the two measured proximity and offset pairs on synthetic
    // tracks. Logs contain distances but not the rejected spans' angles.
    for(const int hz:{24,30,36,40,45,48,60,72,75,80,90,100,120,144,165,180,240}) {
        for(const auto which:{Part::Head,Part::RightArm}) {
            const int ms=int(1000.f/hz+.5f);
            const float gap=which==Part::Head?21.7f:17.6f;
            const float offset=which==Part::Head?47.f:71.f;
            auto h=hit();h.speed=which==Part::Head?8.f:5.3f;
            h.at={90+gap-offset,0,0};
            auto path=track(ms,12.f);
            path.edges[0].source=path.edges[1].source=Edge::Fitted;
            path.edges[0].poseNs=10000000;
            path.edges[1].poseNs=10000000+1000000*ms;
            // Separation orthogonal to the direction of travel. Keep
            // the original impact on the measured blade.
            const V3 a{90+gap,0,-8},b{90+gap,0,8};
            for(int step=0;step<7;++step){
                Receipt r{};r.stroke=h.stroke;
                auto p=path;
                if(step==1)p.edges[1].limited=true;
                if(step==2)p.edges[0].poseNs=p.edges[1].poseNs=0;
                if(step==3)p.edges[1].source=Edge::Published;
                if(step==4)p.edges[1].poseNs=p.edges[0].poseNs;
                if(step==6)p.edges[1].tip.x+=30;
                CHECK(r.capturePath(p,h));
                if(step==6)CHECK(r.recorded && r.evidence[0].reachTrimmed);
                if(step==5)r.targets.add(which,{90+gap,-8,0},{90+gap,8,0});
                else r.targets.add(which,a,b);
                Match m{};
                CHECK(!r.lead(m));
                CHECK(r.finishEvidence(m)==(step==0));
                if(!step) {
                    CHECK(m.part==which && m.nearest==which);
                    CHECK(std::fabs(m.nearestOffset-offset)<.01f);
                    CHECK(std::fabs(std::sqrt(m.closest)-gap)<.1f);
                }
            }
        }
    }
}
static void perfectCounters(){
    const Victim v{0x40000,0x50000,0x60000,40,77};
    auto other=v;++other.generation;
    CHECK(decide(v,v,2000,2010,0,2,true)==Decision::FinishCounter);
    CHECK(decide(v,v,2000,2010,0,3,true)==Decision::Ready);
    CHECK(decide(v,v,2000,2010,0,1,true)==Decision::Wait);
    CHECK(decide(v,v,2000,2010,0,2,false)==Decision::Reject);
    for(float hp:{1.f,-1.f,NAN,INFINITY})
        CHECK(decide(v,v,2000,2010,hp,2,true)==Decision::Reject);
    CHECK(decide(v,other,2000,2010,0,2,true)==Decision::Reject);
    CHECK(decide(v,v,2000,2181,0,2,true)==Decision::Reject);
    CHECK(decide(v,v,2000,1999,0,2,true)==Decision::Reject);
    for(unsigned n=1;n<=regions;++n) {
        const auto part=Part(n);
        Receipt r{v,22,2000,{}};
        r.targets.add(part,{100,0,-8},{100,0,8});
        Match m{};
        CHECK(!r.accepts(v,22,2001) && !r.counterMatch(m,{100,0,0},true));
        r.perfectCounter=true;
        CHECK(r.accepts(v,22,2001) && !r.accepts(v,23,2001));
        CHECK(!r.accepts(other,22,2001) && !r.accepts(v,22,2181));
        CHECK(!r.counterMatch(m,{NAN,0,0},true));
        CHECK(!r.counterMatch(m,{1000,0,0},true));
        CHECK(r.counterMatch(m,{100,0,0},true));
        CHECK(m.part==part && m.speed>0 && std::fabs(len(m.direction)-1.f)<.001f);
        CHECK(!strcmp(r.route,"perfect-contact"));
        Match assisted{};
        CHECK(r.counterMatch(assisted,{},false)==nativePart(part));
        r.standoff=true;
        CHECK(!r.counterMatch(m,{100,0,0},true));
        r.standoff=false;r.rejection="skeleton";
        CHECK(!r.counterMatch(m,{},false));
        CHECK(r.current(v,22,2010) && !r.accepts(v,22,2010));
        CHECK(!r.current(other,22,2010) && !r.current(v,22,2190));
    }
    auto h=hit();
    Receipt r{v,h.stroke,2000,{}};
    r.perfectCounter=true;
    CHECK(r.capturePath(track(27,14),h));
    r.targets.add(Part::Right,{50,0,-10},{50,0,10});
    r.targets.add(Part::Head,{80,0,-10},{80,0,10});
    Match m{};CHECK(r.lead(m) && m.part==Part::Right);
    CHECK(r.counterMatch(m,{80,0,0},true) && m.part==Part::Right);
}
static void receipts(){
    Victim v{0x40000,0x50000,0x60000,40,77};
    Receipt r{v,22,2000,{}};
    CHECK(!r.accepts(v,22,2010));
    r.sweep.dt=.016f;
    CHECK(r.accepts(v,22,2010));CHECK(!r.accepts(v,23,2010));
    CHECK(!r.accepts(v,22,1999));CHECK(!r.accepts(v,22,2181));
    CHECK(lethal(12,0));CHECK(lethal(1,-1));CHECK(!lethal(1,1));
    CHECK(!lethal(0,0));CHECK(!lethal(0,-1));CHECK(!lethal(1,NAN));
    CHECK(!lethal(INFINITY,0));CHECK(!lethal(1,-INFINITY));
    CHECK(decide(v,v,2000,2010,0,2)==Decision::Reject);
    CHECK(decide(v,v,2000,2010,5,3)==Decision::Reject);
    CHECK(decide(v,v,2000,2010,0,1)==Decision::Wait);
    CHECK(decide(v,v,2000,2010,0,3)==Decision::Ready);
    CHECK(decide(v,v,2000,2181,0,3)==Decision::Reject);
    CHECK(decide(v,v,2000,2010,0,9)==Decision::Reject);
    for(int k=0;k<5;++k) {
        auto q=v;
        switch(k){case 0:++q.actor; break;case 1:++q.definition; break;case 2:++q.hero;break;
                  case 3:++q.epoch;break;case 4:++q.generation;break;}
        CHECK(!r.accepts(q,22,2010));
        CHECK(decide(v,q,2000,2020,0,3)==Decision::Reject);
    }
    Budget budget{};
    for(int i=0;i<8;++i){CHECK(budget.available(100+i));budget.used(100+i);}
    CHECK(!budget.available(20099));CHECK(budget.available(20100));
    budget.used(20100);CHECK(!budget.available(20100));CHECK(budget.available(20101));
}

namespace fake {
// Contiguous, aligned storage representing a small artificial model. No game
// data or game binary is required. Parts are deliberately in a different order.
using Byte=unsigned char;
alignas(16) static Byte heap[0x30000];
static const Address base=(Address)heap;
constexpr unsigned actorOffset=0x2000;
static const Address actor=base+actorOffset, def=base+0x8000, binding=base+0x9000, table=base+0xa000,
    row=base+0xb000, other=base+0xb200, skull=base+0xb400, fragment=base+0xc000,
    headDef=base+0xc500, parentRecords=base+0xd000, childRecords=base+0xe000, renderer=base+0xf000,
    piece=base+0x10000, parentBits=base+0x12000, childBits=base+0x12100, root=base+0x13000,
    bones=base+0x14000, rig=base+0x15000, names=base+0x16000, pose=base+0x17000,
    vis=base+0x1a000, instance=base+0x1b000, fx=base+0x1e000;
static Layout layout{};
static bool copy(void* d,const void* p,size_t n) {
    if ((Address)p<base || (Address)p-base>sizeof heap || n>sizeof heap-((Address)p-base))return false;
    memcpy(d,p,n);return true;
}
static const Memory mem{copy,nullptr};
template<class T>static void put(Address addr,T value) {
    CHECK(addr>=base && addr+sizeof(value)<=base+sizeof heap);
    memcpy((void*)addr,&value,sizeof(value));
}
static bool failSpawn=false,badRoot=false,changeGeneration=false,noCap=false,failChild=false;
static int makes=0,visits=0,detachCount=0,bodies=0,linear=0,angular=0,destroyed=0,blood=0,paint=0;
static int jointIndex=22;
static bool isHead=false;
static Address create(Address record,Hash id,int empty,int flags,Address zero,Hash nameKey,
                      Address origin,Address parent,Address model,int index,const float* identity,Address arg) {
    CHECK(record==(isHead?skull:row));CHECK(id==~Hash(0));CHECK(!empty && !flags && !arg && !zero);
    CHECK(nameKey==name("c_root"));CHECK(origin==actor && model==actor && parent==root);
    CHECK(index==jointIndex);CHECK(identity[0]==1 && identity[5]==1 && identity[10]==1 && identity[15]==1);
    CHECK(!visits);++makes;
    if (changeGeneration)put(actor+0x28,Address(0));
    return failSpawn?0:instance;
}
static Address getRoot(Address p){CHECK(p==instance);return badRoot?0:piece;}
static Address getTable(Address p){CHECK(p==piece || p==actor);return mem.pointer(p+0x28)+0x90;}
static void group(Address p,Address record,bool hide) {
    CHECK(p==piece || p==actor);
    const bool parent=p==actor;
    const auto index=(record-(parent?parentRecords:childRecords))/64;
    CHECK(index<6);
    if(parent) {
        CHECK(makes==1);++visits;
        if(index==2 && noCap && !hide)return;
    } else if(failChild)return;
    const Address at=parent?parentBits:childBits;
    auto word=mem.get<uint64_t>(at);
    put(at,hide?word|(1ull<<index):word&~(1ull<<index));
}
static void show(Address p,Address r){group(p,r,false);}
static void hide(Address p,Address r){group(p,r,true);}
static int joint(Address p,Hash h){CHECK(p==actor);return h==name("c_neck")?14:jointIndex;}
static void detach(Address p,Address parent,int how){
    CHECK(!visits && p==piece && !parent && how==0x13);++detachCount;put(piece+0x38,Address{});
}
static void physics(Address p,int how){CHECK(p==piece+0x300 && how==2 && detachCount==1);++bodies;}
static void move(Address p,const float* vec){CHECK(p==piece && vec[1]>0 && vec[1]<180 && bodies==1);++linear;}
static void spin(Address p,const float* vec){CHECK(p==piece && vec[0]<0 && bodies==1);++angular;}
static void dispose(Address p){CHECK(p==piece);++destroyed;}
static Address psys(Address p,int k,Address a){CHECK(p==fx && k==0x102 && !a);return fx+0x100;}
static void attach(Address p,Address a,int j,int mode){CHECK(p==fx+0x100 && a==actor && mode==0x13 && j==(isHead?14:22));}
static void start(Address p,int mode){CHECK(p==fx+0x100 && mode==-1);++blood;}
static int childStamps=0;
static void indexed(Address p,float scale,int index,const float* pos,float radius,
                    const float* dir,float,float,float,bool,float){
    CHECK(p==piece && index==-1 && scale==1.f && radius==16.f && dir[3]==0.f);
    CHECK(fabsf(pos[0]-50.f)<.01f && pos[3]==1.f && pos[2]<0.f);
    ++childStamps;
    put(vis+128+0xa8,base+0x22000);put(base+0x22700,1);put(base+0x22058,1.f);
}
static void decal(Address p,float scale,Hash h,const float* pos,float,const float*,float,float,float,bool,float){
    CHECK(p==actor && scale==1.f && h==name(isHead?"c_neck":"l_forearm") && fabsf(pos[0]-50.f)<.01f);++paint;
}
static int transfers=0,overrides=0;
static void transfer(Address destination,Address source) {
    CHECK(destination==vis+128 && source==renderer);
    ++transfers;
}
static void material(Address dst,Address record,Address key,Address variant,int enabled){
    CHECK(dst==vis+128 && record==base+0x20800 && key==0x111144445555ull &&
          variant==base+0x23000 && enabled==1);
    ++overrides;
}
static const Calls calls{create,getRoot,getTable,hide,show,joint,detach,physics,move,spin,dispose,
                          material,transfer,psys,attach,start,decal};
static void fill(Address address,Address rec,const std::vector<Hash>& ids) {
    const int n=int(ids.size());
    put(address+0x90,rec);put(address+0x98,n);put(address+0xa8,n);
    for (int i=0;i<n;++i) {
        put(rec+64*i,uint16_t(i));put(rec+64*i+2,uint16_t(i+1));
        put(rec+64*i+12,uint16_t(i));put(rec+64*i+14,uint16_t(i+1));
        auto sorted=rec+n*64+(n-i-1)*16;
        put(sorted,ids[i]);put(sorted+8,rec+64*i);
    }
}
static void setJoint(int j,const char* n,V3 v){
    put(names+8*j,name(n));put(pose+64*(j+1)+48,v);
}
static void setup(bool head=false){
    isHead=head;jointIndex=head?16:22;
    std::memset(heap,0,sizeof heap);layout={};
    failSpawn=badRoot=changeGeneration=noCap=failChild=false;
    makes=visits=detachCount=bodies=linear=angular=destroyed=blood=paint=0;
    layout.preference=200;layout.clock=264;layout.fragmentVt=320;layout.expiryVt=736;layout.bloodManager=1080;
    put(base+200,uint8_t(1));put(base+264,1234);
    put(actor+0x28,def);put(actor+0x30,root);put(actor+0x4f0,parentBits);put(actor+0x2e8,renderer);
    put(renderer+0x48,vis);put(actor+0x3dfc,3);put(actor+0x1974,0.f);
    put(def+0x18,name("c_root"));put(def+0x30,binding);put(binding+8,def);
    put(def+0x398,table);put(def+0x3a0,3);
    put(table,leftKey);put(table+8,row);put(table+16,rightKey);put(table+24,other);
    put(table+32,headKey);put(table+40,skull);
    put(actor+0x4028,row);put(actor+0x4030,other);put(actor+0x4038,skull);
    put(def+0x190,bones);put(bones+0x18,rig);put(rig+24,70);put(rig+32,names);
    put(actor+0x278,pose);put(actor+0x280,71);
    const float x=head?140:50;
    setJoint(21,"l_arm",{x,0,-30});setJoint(22,"l_forearm",{x,0,-6});setJoint(23,"l_hand",{x,0,25});
    setJoint(14,"c_neck",{head?50.f:145.f,0,-10});setJoint(16,"c_head",{head?50.f:145.f,0,10});
    const Address p=head?skull:row,f=head?headDef:fragment;
    put(p+0x10,p+96);put(p+96,binding);put(p+24,1);put(p+0x20,p+104);put(p+104,binding+16);
    put(p+40,1);put(binding+16,f);put(f+0x10,0x2ea);put(f+0x18,head?headKey:leftKey);
    put(f+0x30,binding);put(f+0x50,jointIndex);
    // The game packs these u16 vectors. Intentionally use 2,4,6-byte alignments.
    put(f+0x330,p+130);put(f+0x338,2);put(f+0x340,p+134);put(f+0x348,1);
    put(f+0x350,p+140);put(f+0x358,2);
    put(p+130,uint16_t(0));put(p+132,uint16_t(1));put(p+134,uint16_t(2));
    put(p+140,uint16_t(0));put(p+142,uint16_t(1));
    const Hash a=head?leaderHead:name("first"),b=head?helmet:name("second");
    fill(def,parentRecords,{a,b,head?neckGroup:name("final"),name("leave_alone")});
    fill(f,childRecords,{a,b});
    put(parentBits,4ull);put(childBits,3ull);
    put(instance+0x50,root);put(piece,base+layout.fragmentVt);put(piece+0x590,base+layout.expiryVt);
    put(piece+0x28,f);put(piece+0x2e8,vis+128);put(piece+0x4f0,childBits);put(piece+0x38,actor);
    put(base+layout.bloodManager+0x88,fx);
    // Simulate the image-relative resource table via the copy shim below.
    put(fx,base+0x1110000);
}
static bool effectsCopy(void* d,const void* p,size_t n) {
    if(Address(p)==base+0x11101c0 && n==8){
        const Address addr=base+0x98765;memcpy(d,&addr,8);return true;
    }
    return copy(d,p,n);
}
static void woundChecks(){
    const Memory stub{effectsCopy,nullptr};
    auto api=calls;
    api.joint=[](Address p,Hash h){
        CHECK(p==actor && h==name("c_spine2"));return jointIndex;
    };
    api.attach=[](Address p,Address a,int j,int mode){
        CHECK(p==fx+0x100 && a==actor && mode==0x13 && j==6);
    };
    api.decals=[](Address p,float scale,Hash h,const float* pos,float radius,
                  const float* dir,float,float,float,bool,float){
        CHECK(p==actor && scale==1.f && radius==16.f && h==name("c_spine2"));
        CHECK(fabsf(pos[0]-131.f)<.01f && fabsf(pos[1])<.01f && fabsf(pos[2]-19.f)<.01f && pos[3]==1);
        CHECK(fabsf(dir[0])+fabsf(dir[1])<.01f && fabsf(dir[2]+1.f)<.01f && dir[3]==0);
        ++paint;
    };
    enum Case { Both, OnlySpray, OnlyPaint, Neither, NoManager, BloodOff, Unreadable,
                WrongJoint, Recovering, Alive, Removed, Changed, BadPose, NoPose,
                RootIndex, RootNeighbour, WrongModel, Cases };
    for(int mode=0;mode<Cases;++mode) {
        setup();
        // No part definitions or visibility table are needed on this path.
        put(def+0x398,Address{});put(actor+0x4f0,Address{});
        setJoint(6,"c_spine2",{95,-10,0});setJoint(33,"c_spine3",{95,10,0});
        setJoint(8,"loose_cloth",{95,-4,30});
        Rig r{};
        CHECK(r.load(stub,def,actor));
        const auto find=[&](V3 at){return WoundMark::locate(stub,r,at,{0,0,-25},51.f);};
        CHECK(!find({95,-4,200}).site && !find({NAN,0,0}).site);
        CHECK(find({50,0,-5}).site==name("l_forearm"));
        CHECK(find({145,0,8}).site==name("c_head"));
        CHECK(find({95,-4,0}).direction.z==-1.f);
        auto mark=find({95,-4,30});
        CHECK(mark.site==name("c_spine2") && mark.index==6 && mark.other==33);
        CHECK(fabsf(mark.fraction-.3f)<.001f && mark.bias==8.f);
        mark.victim={actor,def,root,4,7};mark.model=actor;mark.scene=2;
        auto v=mark.victim;
        CHECK(mark.current(v,actor,2) && !mark.current(v,actor,3) && !mark.current(v,root,2));
        ++v.generation;CHECK(!mark.current(v,actor,2));
        // The callback translates and turns the torso. Follow the measured
        // span instead of painting empty air or the now-closer arm.
        setJoint(6,"c_spine2",{125,0,11});setJoint(33,"c_spine3",{145,0,11});
        jointIndex=6;
        switch(mode){
            case NoManager:put(base+layout.bloodManager+0x88,Address{});break;
            case BloodOff:put(base+layout.preference,uint8_t(0));break;
            case Unreadable:layout.preference=sizeof heap;break;
            case WrongJoint:jointIndex=12;break;
            case Recovering:put(actor+0x3dfc,2);break;
            case Alive:put(actor+0x1974,1.f);break;
            case Removed:put(actor+0xe2,uint8_t(8));break;
            case Changed:put(actor+0x28,root);break;
            case BadPose:setJoint(33,"c_spine3",{NAN,0,11});break;
            case NoPose:put(actor+0x278,Address{});break;
            case RootIndex:mark.index=jointIndex=-1;break;
            case RootNeighbour:mark.other=-1;break;
            case WrongModel:mark.model=root;break;
        }
        Presentation test{stub,api,layout,base,actor,def,actor,
                          mode!=OnlyPaint && mode!=Neither,mode!=OnlySpray && mode!=Neither};
        test.woundBlood(mark);test.woundBlood(mark);
        CHECK(blood==(mode==Both || mode==OnlySpray));
        CHECK(paint==(mode==Both || mode==OnlyPaint || mode==NoManager));
        CHECK(test.emitted==bool(blood) && test.painted==bool(paint));
        CHECK(!test.spawned && !makes && !visits && !destroyed && !detachCount && !bodies);
    }
}
static Match choice(const Sweep& s){
    Rig target{};
    return target.load(mem,def,actor)?target.snapshot(mem).closest(s):Match{};
}
static void frozenContact(){
    setup();
    Rig target{};
    CHECK(target.load(mem,def,actor));
    auto path=track(16);
    Sweep s{};
    CHECK(s.sample(path,hit()));
    auto spans=target.snapshot(mem);
    CHECK(spans.count==3 && spans.closest(s).part==Part::Left);
    setJoint(21,"l_arm",{240,0,-30});setJoint(22,"l_forearm",{240,0,-6});
    setJoint(23,"l_hand",{240,0,25});
    CHECK(target.snapshot(mem).closest(s).part==Part::None);
    CHECK(spans.closest(s).part==Part::Left);
    for (int hz:{24,30,36,40,45,48,60,72,75,80,90,100,120,144,165,180,240}){
        const int ms=int(1000.f/hz+.5f);
        auto orig=track(ms);
        orig.edges[0].guard.y=orig.edges[0].tip.y=-9.5f-.9f*ms;
        orig.edges[1].guard.y=orig.edges[1].tip.y=-9.5f;
        Receipt r{};
        r.when=5000;r.stroke=15;r.pose=orig.hms[1];r.targets=spans;
        CHECK(r.sweep.sample(orig,hit()));
        Match m=spans.closest(r.sweep);
        CHECK(m.part==Part::None);
        CHECK(r.follow(orig,15,5001,m) && m.part==Part::None);
        auto next=orig;
        next.hn=3;next.hms[2]=r.pose+ms;next.hbOk[2]=true;
        next.hb[2]={};next.edges[2]=next.edges[1];
        next.edges[2].guard.y=next.edges[2].tip.y=-9.5f+.9f*ms;
        CHECK(!r.follow(next,16,5000+ms,m));
        CHECK(!r.follow(next,15,5085,m));
        auto wrong=next;wrong.edges[2].source=Edge::Published;
        CHECK(!r.follow(wrong,15,5000+ms,m));
        wrong=next;wrong.edges[2]=orig.edges[0];
        CHECK(!r.follow(wrong,15,5000+ms,m));
        wrong=next;wrong.hbOk[2]=false;
        CHECK(!r.follow(wrong,15,5000+ms,m));
        wrong=next;wrong.hms[2]=orig.hms[1]+69;
        CHECK(!r.follow(wrong,15,5000+ms,m));
        CHECK(r.follow(next,15,5000+ms,m) && m.part==Part::Left);
    }
}
static void verifyLifecycle() {
    const Memory stub{effectsCopy,nullptr};
    Sweep s{};
    CHECK(s.sample(track(14),hit()));
    for (int mode=0;mode<2;++mode){
        setup(mode);
        Presentation test{stub,calls,layout,base,actor,def,actor,true,true};
        CHECK(test.apply(choice(s))==Presentation::Shown);
        CHECK(test.committed && test.hit.part==(mode?Part::Head:Part::Left));
        CHECK(makes==1 && visits==3 && bodies==1 && linear==1 && angular==1 && blood==1 && paint==1);
        CHECK(mem.get<uint64_t>(parentBits)==3 && mem.get<uint64_t>(childBits)==0);
        CHECK(mem.number(piece+0x5c8)==15634);
        auto game=calls;game.indexedPaint=indexed;
        Presentation claimed{stub,game,layout,base,actor,def,actor,true,true};
        claimed.piece=piece;claimed.hit=test.hit;claimed.plan=test.plan;
        const auto renderer=vis+128;
        const auto asset=mode?headDef:fragment;
        const auto table=asset+0xa0;
        put(renderer+0x48,table);put(renderer+0x68,piece);
        put(table+0xe1,uint8_t(6));put(table+0xd0,base+0x23000);
        put(piece+0x278,base+0x21000);put(piece+0x280,1);
        put(base+0x21000+48,V3{50,0,mode?10.f:-6.f});
        childStamps=0;
        claimed.paintPiece();CHECK(!childStamps);
        claimed.committed=true;
        put(base+200,uint8_t(0));claimed.paintPiece();CHECK(!childStamps);
        put(base+200,uint8_t(1));put(table+0xe1,uint8_t(2));
        claimed.paintPiece();CHECK(!childStamps);
        put(table+0xe1,uint8_t(6));put(renderer+0x68,actor);
        claimed.paintPiece();CHECK(!childStamps);
        put(renderer+0x68,piece);put(piece+0x590,base);
        claimed.paintPiece();CHECK(!childStamps);
        put(piece+0x590,base+layout.expiryVt);claimed.paintPiece();claimed.paintPiece();
        CHECK(childStamps==1 && claimed.piecePainted && claimed.stampQueued);
        test.rollback();CHECK(!destroyed);
        Presentation duplicate{stub,calls,layout,base,actor,def,actor,true,true};
        CHECK(duplicate.apply(choice(s))==Presentation::NoPiece && makes==1);
    }
    setup();
    put(vis+128+0x48,base+0x19000);
    put(base+0x19000+8,2);
    put(base+0x19000+0xc0,base+0x190f0);
    put(renderer+0x38,uint8_t(0x60));
    put(renderer+0x70,base+0x20000);
    put(vis+128+0x70,base+0x20800);
    put(base+0x20000,base+0x21000);
    put(base+0x20008,base+0x23000);
    put(base+0x21010,base+0x22000);
    put(base+0x20808,base+0x22000);
    put(base+0x22018,Address(0x111144445555ull));
    Presentation styled{stub,calls,layout,base,actor,def,actor,true,true};
    CHECK(styled.apply(choice(s))==Presentation::Shown && transfers==1 && overrides==1);
    for(int mode=0;mode<2;++mode) {
        setup(mode);
        put(parentBits,6ull);  // No helmet / second sleeve variant originally.
        put(childBits,0ull);   // Spawn defaults to all variants drawn.
        Presentation test{stub,calls,layout,base,actor,def,actor,true,true};
        CHECK(test.apply(choice(s))==Presentation::Shown);
        CHECK(mem.get<uint64_t>(childBits)==2 && mem.get<uint64_t>(parentBits)==3);
    }
    setup();
    noCap=true;
    Presentation cancel{stub,calls,layout,base,actor,def,actor,true,true};
    CHECK(cancel.apply(choice(s))==Presentation::Rejected);
    put(base+200,uint8_t(0));
    cancel.rollback();
    CHECK(mem.get<uint64_t>(parentBits)==4 && destroyed==1 && !paint && !blood);
    cancel.rollback();
    CHECK(destroyed==1);
    for (int k=0;k<22;++k) {
        setup();
        switch(k){
            case 0:put(base+200,uint8_t(0));break;
            case 1:put(actor+0x1974,1.f);break;
            case 2:put(actor+0x3dfc,2);break;
            case 3:put(actor+0x28,Address(0));break;
            case 4:put(row+0x28,2);break;
            case 5:put(fragment+0x10,0x2ef);break;
            case 6:put(fragment+0x358,3);break;
            case 7:put(row+130,uint16_t(299));break;
            case 8:put(row+132,uint16_t(0));break;
            case 9:put(actor+0x4028,base+0x120);break;
            case 10:put(actor+0x280,72);break;
            case 11:put(rig+24,0x100000);break;
            case 12:put(fragment+0x50,19);break;
            case 13:failSpawn=true;break;
            case 14:badRoot=true;break;
            case 15:noCap=true;break;
            case 16:failChild=true;break;
            case 17:changeGeneration=true;break;
            case 18:put(piece,Address(0));break;
            case 19:put(actor+0x4f0,Address(0));break;
            case 20:put(piece+0x590,base+184);break;
            case 21:put(root+0x38,Address(1));break;
        }
        Presentation test{stub,calls,layout,base,actor,def,actor,true,true};
        CHECK(test.apply(choice(s))!=Presentation::Shown);
        test.rollback();
        CHECK(mem.get<uint64_t>(parentBits)==4 && !paint && !blood);
        CHECK(!test.committed);
        if(k==15||k==16||k==17||k==20)CHECK(destroyed==1);
        if(k!=15)CHECK(!visits);
    }
}
} // namespace fake
int main(){
    fake::woundChecks();
    geometry();recordedPath();confirmedContact();trackedContact();jointCoverage();authoredStandoffs();forgivingContacts();perfectCounters();receipts();fake::frozenContact();fake::verifyLifecycle();
    std::printf("Dismemberment: %d checks passed (sweep, lifetime, filters, rollback, stock slots, 17 rates)\n",tests);
}
