#include <cassert>
#include <cmath>
#include <cstdio>
#include "blade_hitch_contact.h"

namespace {
using namespace blade_hitch;
using melee::add;
using melee::sub;
using melee::len;
using melee::mul;
constexpr auto anchorTime=int64_t(508113287300000);
constexpr float pi=3.14159265358979323846f;
unsigned assertions=0;
void must(bool value,int line){
    ++assertions;
    if(!value){std::fprintf(stderr,"hitch assertion %d\n",line);std::abort();}
}
#define check(x) must((x),__LINE__)
void equal(V3 got,V3 expected,float tolerance=.007f){
    if(!(len(sub(got,expected))<tolerance)){
        std::fprintf(stderr,"expected (%.3f, %.3f, %.3f) got (%.3f, %.3f, %.3f)\n",
            expected.x,expected.y,expected.z,got.x,got.y,got.z);
        std::abort();
    }
    ++assertions;
}
void quaternion(GvPose& pose,float angle){
    pose.q[0]=0;pose.q[1]=std::sin(angle*.5f);pose.q[2]=0;pose.q[3]=std::cos(angle*.5f);
}
struct Trace {
    GvBladePath ring{};
    Frame from{},to{};
    Path out{};
    unsigned steps;
    int64_t span;
    GvBladeSample& at(unsigned i){return ring.poses[(ring.sequence-ring.count+i)%64];}
    Trace(unsigned n=13,int64_t dt=175600000,bool two=true):steps(n),span(dt){
        ring.sequence=3;ring.count=n+1;
        for(unsigned i=0;i<=n;++i){
            auto& x=at(i);
            x.time=anchorTime+(dt*i)/n;x.origin=7;x.epoch=28;x.center=31;
            x.flags=GV_BLADE_LEFT|GV_BLADE_RIGHT|GV_BLADE_VALID;
            x.squeeze[0]=x.squeeze[1]=.95f;
            x.trigger=.17f;
            x.head.q[3]=1;x.head.p[1]=1.71f;
            for(int j=0;j<2;++j){
                auto& g=x.grip[j];g.q[3]=1;g.p[0]=.1f;g.p[1]=1.23f;g.p[2]=j?-.54f:-.36f;
            }
        }
        from.origin=7;from.epoch=28;from.center=31;from.sample=at(0).time;
        from.basis[0]=from.basis[5]=from.basis[10]=from.basis[15]=1;
        from.two=two;from.steer=two?.5f:0.f;
        from.edge={{63,-10,123},{133,-10,123},6,melee::Edge::Fitted,from.sample,false};
        to=from;to.sample=at(n).time;to.edge.poseNs=to.sample;
    }
    bool run(){return reconstruct(ring,from,to,out);}
};
void arc(unsigned hz,bool two,float scale,float yaw){
    // Real elapsed 175.6 ms. The first and last controller positions
    // are distinct and an independent orthogonal swing passes through +X.
    const unsigned n=unsigned(std::round(.1756f*hz));
    Trace tr(n,175600000,two);
    const float cs=std::cos(yaw),sn=std::sin(yaw);
    const auto world=[&](V3 v){
        return add({10300,-5100,750},mul({cs*v.x-sn*v.y,sn*v.x+cs*v.y,v.z},scale));
    };
    auto expected=[&](unsigned i,float reach){
        float theta=2.5f*float(i)/n-1.25f;
        return world({54+reach*std::cos(theta),-10+reach*std::sin(theta),123});
    };
    for(unsigned i=0;i<=n;++i){
        auto& x=tr.at(i);
        const float theta=2.5f*float(i)/n-1.25f;
        quaternion(x.grip[1],theta);quaternion(x.head,-.6f*theta);
        if(i%2!=0)for(auto& a:x.grip[1].q)a=-a;
        x.grip[0].p[0]=.1f+.18f*std::sin(theta);
        x.grip[0].p[2]=-.54f+.18f*std::cos(theta);
    }
    for(auto* f:{&tr.from,&tr.to}){
        f->basis[0]=cs;f->basis[1]=sn;f->basis[4]=-sn;f->basis[5]=cs;
        f->units=100*scale;
        const auto i=f==&tr.from?0:n;
        f->edge.guard=expected(i,9);f->edge.tip=expected(i,79);
    }
    check(tr.run());check(tr.out.count==n+1);
    for(unsigned i=0;i<=n;++i){
        float angle=2.5f*float(i)/n-1.25f;
        const auto& p=tr.out.poses[i];
        check(tr.at(i).time==p.time && p.edge.poseNs==p.time);
        equal(p.edge.guard,expected(i,9));
        equal(p.edge.tip,expected(i,79));
        equal(p.hand,{10,54,-48});
        equal(p.tip,{10-72*std::sin(angle),54+72*std::cos(angle),-48});
        equal(p.station,{10-58*std::sin(angle),54+58*std::cos(angle),-48});
        check(p.handSpeed<.001f && p.handTravel<.001f);
        if(i)check(p.stationSpeed>7.f && p.stationSpeed<9.f && p.stationTravel>0);
    }
    check(tr.out.poses[n].stationTravel>68);
    check(localMotion(tr.out.poses[0],tr.out.poses[n-1],tr.out.poses[n],melee::Cfg{}));
}
void lateral(unsigned hz,bool two){
    const unsigned n=unsigned(std::round(.1756f*hz));
    Trace tr(n,175600000,two);
    for(unsigned i=0;i<=n;++i){
        auto& a=tr.at(i);
        for(auto& g:a.grip)g.p[0]-=.75f*float(i)/n;
    }
    tr.to.edge.guard.y+=75;tr.to.edge.tip.y+=75;
    check(tr.run());
    for(unsigned i=1;i<=n;++i){
        const auto& p=tr.out.poses[i];
        equal(p.edge.guard,{63,-10+75*float(i)/n,123});
        check(std::fabs(p.stationSpeed-4.27107f)<.001f);
        check(std::fabs(p.stationSpeed-p.handSpeed)<.001f);
        check(std::fabs(p.stationTravel-p.handTravel)<.001f);
    }
}
void identities(){
    Trace tr;
    const auto singleSource=tr.ring;
    check(tr.run());check(!std::memcmp(&singleSource,&tr.ring,sizeof singleSource));
    // Real room translation, shifting game anchor and independent head
    // rotation supply zero admissible motion without a hand cut.
    for(unsigned i=0;i<=tr.steps;i++){
        auto& x=tr.at(i);
        const float u=float(i)/tr.steps;
        const auto head=.6f*u;
        x.head.p[2]+=head;for(auto& g:x.grip)g.p[2]+=head;
        quaternion(x.head,u);
    }
    tr.to.edge.guard.x+=74;tr.to.edge.tip.x+=74;
    check(tr.run());
    for(unsigned i=0;i<=tr.steps;i++){
        const auto& p=tr.out.poses[i];
        equal(p.edge.guard,{63+74.f*i/tr.steps,-10,123});
        check(p.handTravel<.001f && p.stationTravel<.001f);
        check(p.handSpeed<.001f && p.stationSpeed<.001f);
    }
    // Misaligned edges cannot create motion, even when the motion
    // used by the fitted mesh differs a little between the two jobs.
    tr.to.edge.tip={137+70.f*std::cos(.14f),-10+70.f*std::sin(.14f),123};
    check(tr.run());check(tr.out.poses[tr.steps].stationTravel<.001f);
    Trace noLeft(8,100000000,false);
    for(unsigned i=0;i<=noLeft.steps;i++){auto& x=noLeft.at(i);x.flags&=~GV_BLADE_LEFT;x.grip[0]={};x.squeeze[0]=0;}
    check(noLeft.run());
    Trace longGood(5,225000000,false);check(longGood.run());
    Trace slow(2,100000000);check(slow.run());
    Trace toggle;
    toggle.from.gripOff=toggle.to.gripOff=0;
    for(unsigned i=0;i<=toggle.steps;++i)toggle.at(i).squeeze[1]=0;
    check(toggle.run());
    Trace attached;
    // Move only the support hand. The two-handed sword follows the
    // same half-angle as the game. Raw intent tip remains unchanged.
    for(unsigned i=0;i<=attached.steps;++i){
        float angle=.6f*i/attached.steps;
        auto& g=attached.at(i).grip[0];g.p[0]=.10f+.18f*std::sin(angle);g.p[2]=-.54f+.18f*std::cos(angle);
    }
    const V3 axis{std::cos(.3f),std::sin(.3f),0};
    attached.to.edge.guard=add({54,-10,123},mul(axis,9));
    attached.to.edge.tip=add({54,-10,123},mul(axis,79));
    check(attached.run());
    for(unsigned i=0;i<=attached.steps;++i){
        const float a=.3f*i/attached.steps;
        const auto& p=attached.out.poses[i];
        equal(p.edge.tip,{54+79*std::cos(a),-10+79*std::sin(a),123});
        equal(p.tip,{10,126,-48});
        check(p.handTravel<.001f && p.handSpeed<.001f);
    }
    Trace trimmed(10,175600000,false);
    for(auto* f:{&trimmed.from,&trimmed.to}){
        f->calibration.relative=true;
        f->calibration.current.yaw=-20;
        f->calibration.current.up=4;
        f->primary={0,0,-1};
    }
    check(trimmed.run());
    check(std::fabs(trimmed.out.poses[6].station.x-10.f)>5.f);
    equal(trimmed.out.poses[6].hand,{10,54,-48});
    equal(trimmed.out.poses[6].tip,{10,126,-48});
}

void headMotion(){
    melee::Cfg rules;rules.minSpeed=1.8f;rules.minTravelCm=14.f;
    const auto evidence=[&](const Trace& t,unsigned n){
        return localMotion(t.out.poses[0],t.out.poses[n-1],t.out.poses[n],rules);
    };
    for(bool two:{false,true}){
        Trace t(13,175600000,two);
        // Strong apparent 3.4 m/s slash from ducking alone. A small hand
        // drift should not corroborate it either.
        for(int drift:{0,2,-4}) {
            for(unsigned i=0;i<=t.steps;++i) {
                const float w=float(i)/t.steps;
                t.at(i).head.p[0]=.60f*w;
                for(auto& g:t.at(i).grip)g.p[0]=.10f+drift*.01f*w;
            }
            t.to.edge.guard.y=t.to.edge.tip.y=50.f-drift;
            check(t.run());
            check(t.out.poses[10].stationSpeed>3.f && t.out.poses[10].stationTravel>40);
            check(!evidence(t,10));
        }
        for(unsigned i=0;i<=t.steps;++i){
            const float w=float(i)/t.steps;
            t.at(i).head.p[0]=.20f*w;
            for(auto& g:t.at(i).grip)g.p[0]=.10f-.35f*w;
        }
        t.to.edge.guard.y=t.to.edge.tip.y=45.f;
        check(t.run());check(evidence(t,10));
        // A small change of body velocity late does not undo authentic cuts.
        auto p=t.out.poses[10];p.headShift.z=NAN;
        check(!localMotion(t.out.poses[0],t.out.poses[9],p,rules));
    }
}

void trimmedReach(){
    // The normal blade work item recomputes its fitted trim from the
    // distance between two floating-point world coordinates each tick.
    // At map scale those lengths are very rarely bit-identical.
    unsigned unequal=0,accepted=0;
    for(unsigned i=1;i<=96;i++){
        Trace t(13,175600000,false);
        float a=i*.019f;
        const auto root=V3{10000,-8600,316};
        for(auto* f:{&t.from,&t.to}){
            const float angle=f==&t.from ? a : a+.23f;
            V3 base{std::cos(angle),std::sin(angle),0};
            const auto wrist=add(root,{54,-10,123});
            const auto datum=add(wrist,mul(base,26.5f));
            auto limit=add(datum,mul(base,63.5f));
            const auto d=len(sub(limit,datum));
            const auto trim=std::fmax(0.f,d+17.5f-70.f);
            f->gripCm=9.f+trim;
            f->edge.guard=add(wrist,mul(base,f->gripCm));
            f->edge.tip=add(f->edge.guard,mul(base,70.f));
            f->edge.rail=17.5f-trim;
        }
        for(unsigned j=0;j<=t.steps;++j)
            quaternion(t.at(j).grip[1],a+.23f*float(j)/t.steps);
        if(t.from.gripCm!=t.to.gripCm)++unequal;
        if(t.run())++accepted;
    }
    check(unequal>64 && accepted==96);
    Trace changed;
    changed.to.gripCm+=.2f;
    check(!changed.run());
}
void failures(){
    const auto reject=[](auto makeBad){
        Trace t;check(t.run());makeBad(t);check(!t.run() && !t.out.count);
    };
    reject([](Trace& t){t.ring.count=0;});
    reject([](Trace& t){t.ring.count=65;});
    reject([](Trace& t){t.to.epoch++;});
    reject([](Trace& t){t.to.origin++;});
    reject([](Trace& t){t.to.center++;});
    reject([](Trace& t){t.at(8).center++;});
    reject([](Trace& t){t.at(8).origin++;});
    reject([](Trace& t){t.at(8).epoch++;});
    reject([](Trace& t){t.at(8).flags=GV_BLADE_LEFT|GV_BLADE_RIGHT;});
    reject([](Trace& t){t.at(8).flags&=~GV_BLADE_LEFT;});
    reject([](Trace& t){t.at(8).flags&=~GV_BLADE_RIGHT;});
    reject([](Trace& t){t.at(8).squeeze[0]=.34f;});
    reject([](Trace& t){t.at(8).squeeze[1]=.29f;});
    reject([](Trace& t){t.at(8).trigger=NAN;});
    reject([](Trace& t){t.at(8).grip[1].q[3]=.4f;});
    reject([](Trace& t){t.at(8).grip[0].q[1]=NAN;});
    reject([](Trace& t){t.at(8).head.p[0]=INFINITY;});
    reject([](Trace& t){t.at(8).time=t.at(7).time;});
    reject([](Trace& t){t.at(8).time=t.at(7).time-100;});
    reject([](Trace& t){t.at(0).time++;});
    reject([](Trace& t){t.at(13).time--;});
    reject([](Trace& t){t.at(8).grip[1].p[1]+=.46f;});
    reject([](Trace& t){t.at(8).grip[0].p[1]+=.46f;});
    reject([](Trace& t){t.at(8).head.p[1]+=.31f;});
    reject([](Trace& t){quaternion(t.at(8).grip[1],pi*.9f);});
    reject([](Trace& t){quaternion(t.at(8).head,pi*.5f);});
    reject([](Trace& t){t.to.two=false;});
    reject([](Trace& t){t.to.basis[5]=-1;});
    reject([](Trace& t){t.to.basis[10]=NAN;});
    reject([](Trace& t){t.to.basis[0]=t.to.basis[5]=-1;});
    reject([](Trace& t){t.to.edge.tip.x+=1;});
    reject([](Trace& t){t.to.edge.poseNs++;});
    reject([](Trace& t){t.from.edge.limited=true;});
    reject([](Trace& t){t.to.edge.limited=true;});
    reject([](Trace& t){t.to.edge.guard.x+=155;t.to.edge.tip.x+=155;});
    reject([](Trace& t){t.to.edge.tip.x-=140.f;});
    reject([](Trace& t){t.to.primary.y=.5f;});
    reject([](Trace& t){t.to.calibration.current.pitch=10.f;});
    reject([](Trace& t){t.from.edge.guard.x=NAN;});
    Trace sparse(1);check(!sparse.run());
    Trace hole(3,184000000);check(!hole.run());
    Trace shortGap(7,99999999);check(!shortGap.run());
    Trace longGap(18,225000001);check(!longGap.run());
}
}
namespace {
// Real host writer, seqlock reader, fitted arc and the normal Core ledger.
// Each trace starts outside the contact shell. A 175.6 ms hitch can hide a
// full crossing with a clear final pose, but cannot bypass another owner.
enum Control {
    Good, HeadOnly, Carried, GripJump, EpochReset,
    FocusLoss, NewSwing, NewPass, Shield, PendingShield,
    NewEnemy, ChangedShape, OwnedPlate, AwaitMotion, CheckingShield,
    NoRepeat, NoReview, StaleClock, AlreadyHit, NeedExit,
    Inside, Claimed, Refused, Wall, BadTime,
    WrongPose, ControlCount
};
bool chain(unsigned hz,bool two,int kind){
    const unsigned n=unsigned(std::round(.1756f*hz));
    Trace tr(n,175600000,two);
    const auto anchor=V3{95,27.5f,130};
    GvShared host{};host.renderEpoch=tr.from.epoch;host.theaterRecenter=tr.from.center;host.hostRecenterSeq=tr.from.origin;
    for(unsigned i=0;i<=n;++i){
        const float u=float(i)/n;
        auto& x=tr.at(i);
        if(kind==HeadOnly)x.head.p[0]=.75f*u;
        else for(auto& g:x.grip)g.p[0]-=.75f*u;
        if(kind==Carried)x.head.p[0]=x.grip[1].p[0]-.1f;
        if(kind==GripJump && i==n/2)x.grip[1].p[0]+=1.f;
        if(kind==EpochReset && i==n/2)x.epoch++;
        host.hand[0].poseValid=host.hand[1].poseValid=21;
        host.inActive=host.poseValid=1;
        host.inTime=host.displayTime=x.time;
        host.head=x.head;
        for(int h=0;h<2;h++){
            host.hand[h].grip=x.grip[h];host.hand[h].squeeze=x.squeeze[h];
        }
        host.hand[1].trigger=x.trigger;
        gvWriteBegin(&host.poseSeq);
        gvPublishBladeSample(host,!(kind==FocusLoss && i==n/2),x.epoch,x.center);
        gvWriteEnd(&host.poseSeq);
    }
    check(gvRead(&host.poseSeq,[&]{tr.ring=host.bladeHistory;}));
    tr.to.edge.guard.y+=75;tr.to.edge.tip.y+=75;
    if(!tr.run())return false;
    melee::Cfg cfg{};cfg.minSpeed=1.8f;cfg.minTravelCm=14;cfg.sweepMs=1;cfg.rigidArc=true;
    cfg.measuredPass=19996;
    melee::Target t{}; t.id=13;t.reeval=t.reevalPass=true;t.r=11;
    t.a=anchor;t.a.z-=35;t.b=anchor;t.b.z+=35;
    t.stroke=19996;t.swingAt=11999;t.swingClockNow=12000;
    t.review=[](const melee::Target&,melee::MotionRetry&,uint64_t,float){return melee::MotionReview::Ready;};
    melee::Core core{};melee::Hit hit{};melee::V3 body{};
    check(core.step(20000,tr.from.edge.guard,tr.from.edge.tip,&t,1,cfg,&hit,1,{},&body,0,&tr.from.edge)==0);
    auto current=t;current.swingClockNow+=176;
    if(kind==NewSwing)current.swingAt++;
    if(kind==NewPass)current.stroke++;
    if(kind==Shield)current.shield.item=56;
    if(kind==PendingShield)current.shieldPending=true;
    if(kind==NewEnemy)current.id++;
    if(kind==ChangedShape)current.r++;
    if(kind==OwnedPlate)current.owner=7;
    if(kind==AwaitMotion)current.awaitMotion=true;
    if(kind==CheckingShield)current.sampleShield=true;
    if(kind==NoRepeat)current.reevalPass=false;
    if(kind==NoReview)current.review=nullptr;
    if(kind==StaleClock)current.swingClockNow-=176;
    if(kind==AlreadyHit)core.markStruck(t.id,20000,12000);
    if(kind==NeedExit)core.needExit[0]=true;
    if(kind==Inside)core.inside[0]=true;
    if(kind==Claimed){core.hitOwner[0]=t.id;core.ownerStroke[0]=t.stroke;}
    if(kind==Refused){core.refusedOwner[0]=t.id;core.refusedPass[0]=t.stroke;}
    if(kind==Wall)tr.out.poses[1].edge.limited=true;
    if(kind==BadTime)tr.out.poses[1].time=tr.out.poses[0].time;
    if(kind==WrongPose)tr.out.poses[1].edge.poseNs++;
    auto good=blade_hitch::recover(core,tr.out,20000,20176,t,current,cfg,body,body,hit);
    if(good){
        check(hit.target==13 && hit.stroke==t.stroke && hit.reviewedAt>20000 && hit.reviewedAt<20176);
        check(hit.recoveredTipSpeed>4.f);
        check(!blade_hitch::recover(core,tr.out,20000,20176,t,current,cfg,body,body,hit));
    }
    return good;
}
}
int main(){
    constexpr unsigned rates[]={20,24,30,36,40,45,48,50,60,72,75,80,90,100,110,120,144,165,180,240};
    for(auto hz:rates)for(bool two:{false,true}){
        arc(hz,two,1,0);arc(hz,two,.8f,-.85f);arc(hz,two,1.5f,2.94f);
        lateral(hz,two);
        for(int test=Good;test<ControlCount;++test){
            const bool accepted=chain(hz,two,test);
            if(accepted!=(test==Good))
                std::fprintf(stderr,"hitch hz=%u two=%d control=%d accepted=%d\n",hz,int(two),test,int(accepted));
            check(accepted==(test==Good));
        }
    }
    identities();headMotion();trimmedReach();failures();
    std::printf("blade hitch PASS %u checks including 1040 host-to-contact cases, one and two hands, 20 rates, real LOCAL axis, discontinuities, grip calibration, no synthetic motion\n",assertions);
}
