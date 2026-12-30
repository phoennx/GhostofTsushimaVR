// Synthetic differential checks for a missed post-tick blade contact.
// Ground truth uses measured XR poses at full rate in melee::Core::step.
// No input or process hooks. Uses the real local pose writer and fitted shapes.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include "blade_hitch_intent.h"
#include "combat_contact_identity.h"
#include <cstdio>
#include <cstring>
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace replay_check {
using namespace blade_hitch;
using namespace melee;
constexpr int64_t P0=612734556677889ll, MS=1000000;
constexpr uint64_t Q0=508113019, U0=508105984;
constexpr uint64_t STROKE=Q0-88;
constexpr int TOT=64;
static uint32_t cases=0,errors=0,groups=0;
struct Case {
    int hz=72, gap=175, dir=1; bool dual=false;
    const char* trajectory="straight";
    void test(bool pass,const char* name, int j=-1, float m=0) const {
        ++cases;if(pass)return;
        ++errors; if(errors<=25)std::printf("FAIL %s hz=%d dt=%d side=%d hands=%d %s j=%d val=%f\n",
                            name,hz,gap,dir,dual?2:1,trajectory,j,m);
    }
};
static bool closeV(V3 a,V3 b,float err=.01f){return len(sub(a,b))<=err;}
static MotionReview waiting(const Target&, MotionRetry&,uint64_t,float){return MotionReview::Wait;}
struct Fixture:Case {
    Frame frm[64]{};
    V3 wrist[64]{},lean[64]{};
    GvBladePath ring{};
    Cfg cfg{};
    Target tgt{};
    unsigned n=0;
    int64_t clock(int i)const{return P0+(int64_t(i)*gap*MS+(n-1)/2)/(n-1);}
    uint64_t elapsed(int i)const{return uint64_t((clock(i)-P0+MS/2)/MS);}
    const Frame &first()const{return frm[0];}
    const Frame &last()const{return frm[n-1];}
    GvBladeSample &at(unsigned i){return ring.poses[(ring.sequence-ring.count+i)%GV_BLADE_HISTORY];}
    Fixture(int rate,int dt,int sign,bool two,const char* testPath="straight"):
             Case{rate,dt,sign,two,testPath} {
        cfg.rigidArc=true;cfg.sweepMs=1;cfg.sweepStepCm=15;cfg.bladeSkipCm=15;
        cfg.minSpeed=1.8f;cfg.minTravelCm=14;cfg.measuredPass=STROKE;cfg.oneTarget=0;
        tgt.a={143,0,25};tgt.b={143,0,170};tgt.id=bodyOwnerId(8,2);tgt.r=26;
        tgt.reeval=tgt.reevalPass=true;tgt.stroke=STROKE;tgt.swingAt=U0;tgt.review=waiting;
        const bool contact10=!std::strcmp(trajectory,"logGap10")||!std::strcmp(trajectory,"arcAway10");
        if(contact10)cfg.contactCm=10.f;
        const bool likeLog=contact10||!std::strcmp(trajectory,"logGap")||!std::strcmp(trajectory,"arcAway");
        const bool outside=!std::strcmp(trajectory,"arcAway10")||!std::strcmp(trajectory,"outside")||!std::strcmp(trajectory,"arcAway");
        const bool held=!std::strcmp(trajectory,"held");
        const bool body=!std::strcmp(trajectory,"body");
        const bool reversed=!std::strcmp(trajectory,"reverse");
        const bool slow=!std::strcmp(trajectory,"slow");
        const bool overhead=!std::strcmp(trajectory,"over");
        const bool vertical=!std::strcmp(trajectory,"vertical");
        const bool verticalTilt=!std::strcmp(trajectory,"tilted");
        const bool spin=!std::strcmp(trajectory,"rotate");
        const bool paused=!std::strcmp(trajectory,"paused");
        const bool nearBody=!std::strcmp(trajectory,"near");
        const bool missed=!std::strcmp(trajectory,"miss");
        const bool shoulder=!std::strcmp(trajectory,"shoulder");
        n=unsigned(std::max(2,int(std::lround(double(rate*dt)/1000.))))+1u;
        n=std::min(n,unsigned(TOT));
        if(uint64_t(dt)>60ull*(n-1))++n;
        // Include a real ring wrap. A subset of tests also wraps the 32-bit write counter.
        GvShared s{};
        s.bladeHistory.sequence=dir>0?uint32_t(-2):63;
        s.poseValid=s.inActive=1;
        s.hostRecenterSeq=19;s.renderEpoch=51;s.theaterRecenter=3;
        s.head.q[3]=1;s.head.p[1]=1.71f;
        if(vertical){tgt.a.z=101;tgt.b.z=132;}
        if(shoulder){tgt.a.x=tgt.b.x=110;tgt.a.z=120;tgt.b.z=150;}
        for(unsigned i=0;i<n;++i){
            const float f=float(i)/float(n-1);
            float a=f;
            if(reversed)a=f<=.25f?-.15f*f/.25f:(f-.25f)/.75f*1.15f-.15f;
            if(paused)a=f<=.32f?0:(f-.32f)/.68f;
            float amp=slow?14.f:(reversed||paused)?std::min(47.f,dt*.27f):50.f;
            float y=dir*(held?-50.f:body?-40.f+.375f*dt*a:slow?-36.f+a*amp:vertical?0:spin?0:(a*2-1)*amp);
            // The distances below are the two observed nearest gaps. Everything
            // between them is hypothetical. Equal endpoints can be both a
            // measured hit and a measured miss, so an endpoint chord is unsafe.
            if(likeLog){
                const float r=tgt.r+cfg.contactCm,start=r+27.23f,end=r+13.f;
                y=dir*(a*std::sqrt(end*end-100.f)-(1-a)*std::sqrt(start*start-100.f));
            }
            if(!std::strcmp(trajectory,"brake"))y=dir*(-50.f+88.f*std::max(0.f,(f-.43f)/.57f));
            if(!std::strcmp(trajectory,"reverse11")) {
                const float turn=float((n-1)/4)/float(n-1);
                y=dir*(f<turn?-100.f-11.f*f/turn:-111.f+120.f*(f-turn)/(1.f-turn));
            }
            if(!std::strcmp(trajectory,"dip")) y=dir*(-50.f+4.f*std::min(f,.27f)+95.f*std::max(f-.27f,0.f));
            if(!std::strcmp(trajectory,"gentle"))y=dir*(-50.f+18.f*std::min(f,.30f)+95.f*std::max(f-.30f,0.f));
            float x=54.f-(outside?std::min(29.f,std::min(73.5f*f,73.5f*(1-f))):0.f);
            if(missed)x=31.f;
            if(!std::strcmp(trajectory,"shell"))x=35.f;
            if(nearBody)x=41.f;
            float z=vertical?(117.f+dir*(a*2-1)*49.f):overhead?205.f:123.f;
            if(verticalTilt)z+=15.f*std::cos(3.14159265f*f);
            const float theta=spin?(a*2-1)*dir*.86f:0;
            const float dx=std::cos(theta),dy=std::sin(theta);
            wrist[i]={x,y,z};lean[i]={0,body?y:0.f,0};
            s.head.p[0]=-.01f*lean[i].y;
            s.displayTime=s.inTime=clock(i);
            for(int k=0;k<2;k++){
                auto &h=s.hand[k];
                h.poseValid=21u;h.squeeze=(k||two)?.88f:.05f;h.trigger=.02f;
                h.grip.q[1]=std::sin(theta*.5f);h.grip.q[3]=std::cos(theta*.5f);
                h.grip.p[0]=-.01f*(y-(1-k)*dy*16.f);
                h.grip.p[1]=z*.01f;
                h.grip.p[2]=-.01f*(x-(1-k)*dx*16.f);
            }
            gvPublishBladeSample(s,true,51,3);
            auto& g=frm[i];g.two=two;g.origin=19;g.epoch=51;g.center=3;
            g.basis[0]=g.basis[5]=g.basis[10]=g.basis[15]=1;
            g.sample=clock(i);g.edge.poseNs=clock(i);g.edge.source=Edge::Fitted;
            g.edge.guard=add(wrist[i],V3{dx*9,dy*9,0});g.edge.tip=add(wrist[i],V3{dx*79,dy*79,0});
        }
        ring=s.bladeHistory;
    }
    struct Trace { int count=0,index=-1; Hit hit{}; };
    Trace evaluate(int mode, const Path* p=nullptr, Core* prior=nullptr) const {
        Core m{};auto& core=prior?*prior:m;
        Trace sum{}; Hit out[2]{};auto t=tgt;
        for(unsigned i=0;i<n;i++){
            if(mode==1 && i && i+1<n)continue;
            const auto& e=p?p->poses[i].edge:frm[i].edge;
            t.swingClockNow=U0+elapsed(i);
            int hits=core.step(Q0+elapsed(i),e.guard,e.tip,&t,1,cfg,out,2,{},&lean[i],0,&e,nullptr);
            if(hits){sum.count+=hits;sum.index=i;sum.hit=out[0];}
        }
        return sum;
    }
};

static void exercise(Fixture& f){
    ++groups;
    bool straight=!std::strcmp(f.trajectory,"straight")||!std::strcmp(f.trajectory,"logGap")||!std::strcmp(f.trajectory,"logGap10");
    bool neg=!std::strcmp(f.trajectory,"arcAway")||!std::strcmp(f.trajectory,"outside")|| !std::strcmp(f.trajectory,"miss")||
             !std::strcmp(f.trajectory,"held")|| !std::strcmp(f.trajectory,"slow")||
             !std::strcmp(f.trajectory,"over")||!std::strcmp(f.trajectory,"body");
    auto actual=f.evaluate(0);
    auto missing=f.evaluate(1);
    if(straight||neg){
        f.test(actual.count==int(!neg),"full-rate known baseline",actual.index,float(actual.count));
        if(f.gap>100)f.test(missing.count==0,"endpoints alone reset",missing.index,float(missing.count));
    }
    Path path{};
    bool valid=reconstruct(f.ring,f.first(),f.last(),path);
    f.test(valid,"reconstruct continuity");
    if(!valid)return;
    f.test(path.count==f.n,"same number of poses",-1,path.count); if(path.count!=f.n)return;
    for(unsigned i=0;i<f.n;i++){
        auto& p=path.poses[i];const auto& measured=f.frm[i];
        f.test(p.time==measured.sample,"time",i);
        f.test(closeV(p.edge.guard,measured.edge.guard),"guard",i,len(sub(p.edge.guard,measured.edge.guard)));
        f.test(closeV(p.edge.tip,measured.edge.tip),"fitted tip",i,len(sub(p.edge.tip,measured.edge.tip)));
        f.test(p.edge.source==Edge::Fitted&&!p.edge.limited&&p.edge.poseNs==p.time,"fitted edge",i);
        f.test(std::fabs(p.edge.rail-measured.edge.rail)<.001f,"rail",i,p.edge.rail);
        V3 hand={-(f.wrist[i].y-f.lean[i].y),f.wrist[i].x,f.wrist[i].z-171};
        f.test(closeV(p.hand,hand),"head-relative wrist",i,len(sub(p.hand,hand)));
        V3 aim=sub(measured.edge.tip,measured.edge.guard); V3 dir={-aim.y/70,aim.x/70,aim.z/70};
        f.test(closeV(p.tip,add(hand,mul(dir,72))),"measured intent tip",i);
        f.test(closeV(p.station,add(hand,mul(dir,58))),"measured station",i);
        if(i){
            float speed=len(sub(p.hand,path.poses[i-1].hand))*1.e7f/float(p.time-path.poses[i-1].time);
            f.test(fabsf(speed-p.handSpeed)<.002f,"independent speed",i,p.handSpeed);
        }
    }
    auto replay=f.evaluate(0,&path);
    f.test(replay.count==actual.count&&replay.index==actual.index,"replay matches contact count and interval",replay.index,actual.index);
    if(replay.count){
        auto& a=actual.hit;auto& b=replay.hit;
        f.test(a.target==b.target&&a.stroke==b.stroke,"replay same actor/pass");
        f.test(closeV(a.at,b.at,.1f),"same world hit",replay.index,len(sub(a.at,b.at)));
        f.test(fabsf(a.stationSpeed-b.stationSpeed)<.02f,"same station speed",replay.index,a.stationSpeed-b.stationSpeed);
        f.test(fabsf(a.railDistance-b.railDistance)<.1f,"same point on steel",replay.index,a.railDistance-b.railDistance);
    }
}

struct Boundary {
    Target before, after;
    uint64_t from=Q0,to;
    V3 body0{},body1{};
    Cfg cfg{};
    Core core{};
    Path path{};
    Hit hit{};
    bool valid=false;
    Boundary(const Fixture& f):before(f.tgt),after(f.tgt),to(Q0+f.gap),
        body0(f.lean[0]),body1(f.lean[f.n-1]),cfg(f.cfg) {
        before.swingClockNow=U0;after.swingClockNow=U0+f.gap;
        auto& edge=f.first().edge;
        Hit ignore{};
        int first=core.step(from,edge.guard,edge.tip,&before,1,cfg,&ignore,1,{},&body0,0,&edge);
        valid=reconstruct(f.ring,f.first(),f.last(),path);
        f.test(first==0,"first already hits");
    }
    bool assess(){
        return recover(core,path,from,to,before,after,cfg,body0,body1,hit);
    }
};

static void recoverExercise(Fixture& f) {
    ++groups;
    Boundary b(f);
    if(!b.valid)return;
    auto full=f.evaluate(0);
    auto direct=f.evaluate(1);
    auto resumed=b.assess();
    f.test(direct.count==0,"gap-only generated a hit");
    bool simple=!std::strcmp(f.trajectory,"straight")||!std::strcmp(f.trajectory,"logGap")||!std::strcmp(f.trajectory,"logGap10");
    bool neg=!std::strcmp(f.trajectory,"arcAway")||!std::strcmp(f.trajectory,"outside")|| !std::strcmp(f.trajectory,"miss")||
             !std::strcmp(f.trajectory,"held")|| !std::strcmp(f.trajectory,"slow")||
             !std::strcmp(f.trajectory,"over")||!std::strcmp(f.trajectory,"body");
    if(simple)f.test(resumed,"resume measured sweep");
    if(!std::strcmp(f.trajectory,"shell")||!std::strcmp(f.trajectory,"arcAway10"))neg=true;
    if(neg)f.test(!resumed,"resume invalid sweep");
    if(resumed) {
        const auto& a=full.hit;const auto& h=b.hit;
        f.test(full.count==1,"accepted absent full-rate contact",full.index,float(full.count));
        f.test(h.stroke==a.stroke && h.target==a.target,"selected identity");
        f.test(h.reviewedAt>b.from && h.reviewedAt<=b.to,"time of contact valid");
        f.test(h.recoveredTipSpeed>0 && std::isfinite(h.recoveredTipSpeed),"recovered tip speed",0,h.recoveredTipSpeed);
        f.test(h.speed>=f.cfg.minSpeed&&h.travel>=f.cfg.minTravelCm,"normal speed/travel gates");
        f.test(h.stationSpeed>0&&std::isfinite(h.stationSpeed),"station speed real");
        f.test(!h.shieldSlot&&!h.clearedShield&&!h.repeatedPose,"ordinary steel only");
        if(simple&&full.count==1){
            f.test(h.reviewedAt==b.from+f.elapsed(full.index),"time from original interval",full.index,float(int64_t(h.reviewedAt)-int64_t(b.from+f.elapsed(full.index))));
            f.test(closeV(h.at,a.at,.1f),"recovered point exactly at real contact",full.index,len(sub(h.at,a.at)));
            f.test(fabsf(h.stationSpeed-a.stationSpeed)<.01f,"same station",0,h.stationSpeed-a.stationSpeed);
            f.test(fabsf(h.railDistance-a.railDistance)<.1f,"same rail",0,h.railDistance-a.railDistance);
        }
        f.test(!b.assess(),"same recovery generates two candidates");
    }
    if(!simple || f.gap!=175 || !resumed)return;
    auto reject=[&](const char* label,auto mutate){
        Boundary bad(f);mutate(bad);
        f.test(!bad.assess(),label);
    };
    reject("identity mismatch",[](Boundary& b){++b.after.id;});
    reject("prior no pass",[](Boundary& b){b.before.stroke=0;});
    reject("current no pass",[](Boundary& b){b.after.stroke=0;});
    reject("different pass",[](Boundary& b){++b.after.stroke;});
    reject("prior shield",[](Boundary& b){b.before.shield.item=8;});
    reject("current shield",[](Boundary& b){b.after.shield.item=8;});
    reject("prior unresolved shield",[](Boundary& b){b.before.shieldPending=true;});
    reject("current unresolved shield",[](Boundary& b){b.after.shieldPending=true;});
    reject("prior owner slot",[](Boundary& b){b.before.owner=1;});
    reject("current owner slot",[](Boundary& b){b.after.owner=1;});
    reject("prior window closed",[](Boundary& b){b.before.reeval=false;});
    reject("current window closed",[](Boundary& b){b.after.reeval=false;});
    reject("prior pass not verified",[](Boundary& b){b.before.reevalPass=false;});
    reject("current pass not verified",[](Boundary& b){b.after.reevalPass=false;});
    reject("prior attack phase",[](Boundary& b){b.before.review=nullptr;});
    reject("current attack phase",[](Boundary& b){b.after.review=nullptr;});
    reject("prior await motion",[](Boundary& b){b.before.awaitMotion=true;});
    reject("current await motion",[](Boundary& b){b.after.awaitMotion=true;});
    reject("prior wall",[](Boundary& b){b.path.poses[0].edge.limited=true;});
    reject("last wall",[](Boundary& b){b.path.poses[b.path.count-1].edge.limited=true;});
    reject("intermediate wall",[](Boundary& b){b.path.poses[b.path.count/2].edge.limited=true;});
    reject("pre-hitch cooldown",[](Boundary& b){b.core.markStruck(b.before.id,b.from-2,U0-2);});
    reject("same owner same physical stroke",[](Boundary& b){
        b.core.hitOwner[0]=b.before.id;b.core.ownerStroke[0]=b.before.stroke;b.core.ownerAt[0]=b.from-300;
    });
    reject("prior rejection",[](Boundary& b){
        b.core.refusedOwner[0]=b.before.id;b.core.refusedPass[0]=b.before.stroke;
    });
    reject("pass hit",[](Boundary& b){b.core.passHit[0]=true;b.core.inside[0]=true;});
    reject("duplicate pass after release",[](Boundary& b){b.core.swingAfter[0]=b.before.swingAt;});
    reject("body moved 3 metres",[](Boundary& b){b.body1.x+=300;});
    reject("target moved 2 metres",[](Boundary& b){b.after.a.x+=200;b.after.b.x+=200;});
    reject("no intermediate pose",[](Boundary& b){b.path.poses[1]=b.path.poses[b.path.count-1];b.path.count=2;});
    reject("input gap",[](Boundary& b){b.path.poses[1].time=b.path.poses[0].time;});
    reject("prior fitted source mismatch",[](Boundary& b){b.path.poses[0].edge.source=Edge::Published;});
    reject("current fitted source mismatch",[](Boundary& b){b.path.poses[b.path.count-1].edge.source=Edge::Published;});
    reject("stale sim",[](Boundary& b){b.to=b.from+400;});
    reject("disabled",[](Boundary& b){b.cfg.rigidArc=false;});
    reject("no sweep",[](Boundary& b){b.cfg.sweepMs=0;});
    reject("minimum travel",[](Boundary& b){b.cfg.minTravelCm=240;});
    reject("minimum speed",[](Boundary& b){b.cfg.minSpeed=25;});

    reject("start actor absent",[](Boundary& b){b.core.nt=0;});
    reject("start actor stale",[](Boundary& b){b.core.tms[0]--;});
    reject("start actor recycled",[](Boundary& b){++b.core.tid[0];});
    reject("start body drift",[](Boundary& b){b.core.tpos[0].x-=20.f;});
    reject("start body unavailable",[](Boundary& b){b.core.hbOk[0]=false;});
    reject("start body mismatch",[](Boundary& b){b.core.hb[0].x+=120.f;});
    reject("waiting on shield sample",[](Boundary& b){b.before.sampleShield=7;});
    reject("awaiting retry",[](Boundary& b){b.core.retryAt[0]=Q0+1000;});
    reject("pending review",[](Boundary& b){b.core.pendingMotion[0].at=Q0-3;});
    reject("expired current recognition",[](Boundary& b){b.before.swingAt=b.after.swingAt=b.after.swingClockNow-400;});
    reject("clear defense stroke",[](Boundary& b){b.core.stoppedAt[0]=Q0-10;});
    reject("other swing same target",[](Boundary& b){b.after.swingAt++ ;});
    reject("body out-of-date",[](Boundary& b){b.core.breakPath();});
}

// No fresh samples and no movement are different cases. A motionless grip
// with advancing XR time is legal. Neither case may produce contact.
void frozen(int hz,int dir,bool dual){
    auto f=Fixture(hz,175,dir,dual,"straight");
    auto blank=f;
    blank.ring.sequence-=blank.ring.count-1;
    blank.ring.count=1;
    auto reject=[&](const Fixture& path,const char* why,bool continuous){
        Boundary b(path);++groups;
        path.test(b.valid==continuous,why);
        path.test(!b.assess(),"frozen motion generated contact");
    };
    reject(blank,"old prediction replayed",false);
    blank=f;
    for(unsigned i=1;i<blank.n;++i)blank.at(i).time=blank.clock(0);
    reject(blank,"same XR sample repeated",false);
    blank=f;
    for(unsigned i=1;i+1<blank.n;++i){
        auto& x=blank.at(i);auto t=x.time;x=blank.at(0);x.time=t;
    }
    reject(blank,"jump on last sample",false);
    blank=f;
    for(unsigned i=1;i+1<blank.n;++i)blank.at(i).flags&=~GV_BLADE_RIGHT;
    reject(blank,"tracking loss",false);
    if(dual){
        blank=f;
        blank.at(blank.n/2).squeeze[0]=.05f;
        reject(blank,"released supporting controller",false);
    }
    blank=f;
    blank.at(blank.n/2).squeeze[1]=.05f;
    reject(blank,"released primary controller",false);
    blank=f;
    blank.at(blank.n/2).origin++;
    reject(blank,"recentered during cut",false);
    blank=f;
    blank.at(blank.n/2).epoch++;
    reject(blank,"render epoch changed during cut",false);
    blank=f;
    blank.at(blank.n/2).center++;
    reject(blank,"view center changed during cut",false);

    auto still=Fixture(hz,175,dir,dual,"held");
    reject(still,"advancing stationary samples",true);
    still.tgt.a.y=still.tgt.b.y=-float(dir)*17.f;
    Boundary enemy(still);
    enemy.after.a.y=enemy.after.b.y=-float(dir)*55.f;
    still.test(!enemy.assess(),"enemy entered stationary blade");
    // Generate a physical crossing entirely due to headset leaning at
    // a stationary wrist. In world coordinates this touches the enemy.
    auto tilt=Fixture(hz,175,dir,dual,"held");
    tilt.tgt.a.y=tilt.tgt.b.y=-float(dir)*10.f;
    for(unsigned i=0;i<tilt.n;++i){
        const float delta=dir*64.f*float(i)/float(tilt.n-1);
        tilt.at(i).head.p[0]=.01f*delta;
        tilt.frm[i].edge.guard.y+=delta;
        tilt.frm[i].edge.tip.y+=delta;
    }
    tilt.test(tilt.evaluate(0).count==1,"full sweep exists despite motionless grip");
    reject(tilt,"head-only motion reconstructs but cannot strike",true);
}

static uint32_t advance(Fixture& f,atk::Cfg& c,atk::Intent& attack,combat_contact::BladePass& pass,
                    int idx,int ms,float extra){
    auto& sample=f.at(idx);
    atk::V3 hands[2];
    for(int i=0;i<2;i++){
        hands[i]=atk::relativeGrip(sample.grip[i].p,sample.head.p);
        hands[i].x+=extra;
    }
    atk::V3 tip=atk::relativeTip(sample.grip[1].p,sample.grip[1].q,sample.head.p,f.first().tipCm);
    tip.x+=extra;
    uint64_t now=Q0+ms;
    auto e=attack.step(now,tip,hands,f.dual,sample.trigger,c,true,false,true);
    pass.sample(now,attack.motionAt,attack.swingBeganAt,e&atk::E_SWING,attack.armed,attack.lastSpeed<c.rearmSpeed,attack.turns,f.cfg.rearmMs);
    return e;
}
void realHitch(int hz,int dir,bool dual) {
    Fixture f(hz,175,dir,dual,"logGap10");
    atk::Cfg c{}; c.minSpeed=f.cfg.minSpeed;c.minTravelCm=f.cfg.minTravelCm;
    atk::Intent attack{};
    combat_contact::BladePass pass{};
    auto input=[&](int i,int ms,float add){return advance(f,c,attack,pass,i,ms,add);};
    auto a=input(0,-88,dir*18.45f);
    auto b=input(0,0,0);
    f.test(!a&&b==atk::E_SWING,"real pre-gap gesture");
    f.test(pass.recognizedPass&&!pass.rearmed&&pass.id==STROKE,"recognized pass at stall entry");
    auto before=pass;
    auto entry=attack;
    auto d=input(f.n-1,175,0);
    f.test(!d&&pass.id==STROKE&&pass.recognizedPass&&pass.rearmed&&!attack.motionAt,"post-gap stale intent rearmed");
    Boundary recovered(f);
    recovered.before.stroke=before.id;recovered.after.stroke=pass.id;
    recovered.cfg.measuredPass=0; // current normal contact state is cold after >100ms
    f.test(recovered.assess(),"recovered independent of post-stall re-arm");
    f.test(samePass(entry,before,recovered.path,recovered.cfg,c,recovered.hit,recovered.from,recovered.to),
           "pre-gap controller path matches recovered cut");
    auto e=input(f.n-1,217,dir*-17.f);
    f.test(e==atk::E_SWING&&pass.recognizedPass&&!pass.rearmed&&pass.id==Q0+175,"next genuine pass independent");
    Boundary second(f);second.after.stroke=pass.id;
    f.test(!second.assess(),"new swing cannot consume old path");
    ++groups;
}

static void ownership(int hz,int dir,bool dual,const char* label,int dt=175){
    Fixture f(hz,dt,dir,dual,label);
    Boundary b(f);
    f.test(b.valid,"valid reconstructed path");
    if(!b.valid)return;
    const bool recovered=b.assess();
    bool reverse=!std::strcmp(label,"reverse11"), interrupted=!std::strcmp(label,"brake");
    bool gentle=!std::strcmp(label,"gentle");
    if(!recovered){
        f.test((!gentle||dt!=175)&&std::strcmp(label,"straight"),"continuous measured pass must hit");
        return;
    }
    atk::Cfg c{};c.minSpeed=1.8f;c.minTravelCm=14;
    atk::Intent attack{};combat_contact::BladePass pass{};
    int events=0;
    auto input=[&](int i,int ms,float add){
        if(advance(f,c,attack,pass,i,ms,add)&atk::E_SWING)++events;
    };
    input(0,-88,dir*18.45f);input(0,0,0);
    const auto entry=attack;
    const auto before=pass;
    auto keep=[&](const atk::Intent& initial,const combat_contact::BladePass& saved, const Hit& hit){
        return samePass(initial,saved,b.path,b.cfg,c,hit,b.from,b.to);
    };
    bool kept=keep(attack,pass,b.hit);
    f.test(attack.n==entry.n&&attack.lastNow==entry.lastNow&&pass.id==before.id&&pass.turns==before.turns,"no ownership mutation");
    f.test(events==1&&pass.recognizedPass&&!pass.rearmed&&pass.id==STROKE,"earlier stroke");
    for(unsigned k=1;k<f.n && Q0+f.elapsed(k)<=b.hit.reviewedAt;k++)input(k,int(f.elapsed(k)),0);
    bool stable=pass.id==before.id&&pass.recognizedPass&&!pass.rearmed&&pass.turns==before.turns&&events==1;
    f.test(stable==kept,"ownership disagrees with full-rate recognizer",int(events),int(pass.turns));
    if((gentle&&dt==175)||!std::strcmp(label,"straight"))f.test(kept,"slowdown discarded a genuine cut");
    if((reverse||interrupted)&&hz>=60&&dt==175)f.test(!kept,"direction change or rearm inherited stale pass",int(events),int(pass.turns));
    if(kept&&!std::strcmp(label,"straight")&&dt==175){
        auto stale=entry;stale.motionAt=0;
        f.test(!keep(stale,before,b.hit),"prior gesture was stationary");
        auto other=before;other.rearmed=true;
        f.test(!keep(entry,other,b.hit),"already rearmed");
        other=before;other.recognizedPass=false;
        f.test(!keep(entry,other,b.hit),"unrecognized");
        other=before;other.id++;
        f.test(!keep(entry,other,b.hit),"new blade pass");
        stale=entry;stale.charge=2;
        f.test(!keep(stale,before,b.hit),"heavy charge");
        stale=entry;stale.tp[stale.n-1].x+=1;
        f.test(!keep(stale,before,b.hit),"pose does not match");
        auto wrong=b.hit;wrong.reviewedAt=b.to;
        f.test(!keep(entry,before,wrong),"not an intermediate sample");
        wrong=b.hit;wrong.reviewedAt=b.from+1;
        f.test(!keep(entry,before,wrong),"not a measured sample");
        stale=entry;stale.lastNow--;for(int i=0;i<stale.n;i++)--stale.tms[i];
        f.test(keep(stale,before,b.hit),"same physical pass, one ms QPC skew");
    }
    ++groups;
}
}
int main(){
    using namespace replay_check;
    for(int hz:{20,24,30,36,40,45,48,50,60,64,67,72,75,80,85,90,100,120,144,165,180,200,240})
    for(int gap:{122,150,175,189,200,214,224})
    for(int dir:{-1,1})for(bool two:{false,true})
    for(auto s:{"straight","outside","held","body","slow","over","vertical","tilted","rotate","reverse","paused","near","miss","shoulder","shell","logGap","arcAway","logGap10","arcAway10"}){
        if(!std::strcmp(s,"straight")){
            if(gap==175){frozen(hz,dir,two);realHitch(hz,dir,two);}
            for(auto p:{"straight","gentle","dip"})ownership(hz,dir,two,p,gap);
            if(gap>=175)for(auto p:{"brake","reverse11"})ownership(hz,dir,two,p,gap);
        }
        if(gap<150 && std::strstr(s,"10"))continue;
        auto f=Fixture(hz,gap,dir,two,s);exercise(f);
        recoverExercise(f);
    }
    std::printf("Groups=%u checks=%u failed=%u\n",groups,cases,errors);
    return errors?1:0;
}
