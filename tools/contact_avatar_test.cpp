#include <cassert>
#include <cstdio>
#include "../mod/src/contact_avatar.h"
using namespace contact_avatar;
struct Fixture {
    static constexpr int n=19;
    float pose[n*16]{},node[16]{};int16_t parents[n]{-1,0,1,2,3,0,5,6,7,0,9,10,0,12,13,4,8,0,0};
    fbik::Arm arms[2];fbik::Leg legs[2];
    Fixture(){
        const V positions[n]={{0,0,100},{0,20,150},{0,30,150},{35,30,130},{65,30,120},
            {0,-20,150},{0,-30,150},{35,-30,130},{65,-30,120},
            {0,15,95},{10,15,50},{0,15,5},{0,-15,95},{10,-15,50},{0,-15,5},
            {200,30,120},{200,-30,120},{0,0,180},{800,0,200}};
        for(int j=0;j<n;++j){for(int k=0;k<4;++k)pose[j*16+k*5]=1;memcpy(pose+j*16+12,&positions[j].x,12);}
        for(int k=0;k<4;++k)node[k*5]=1;
        arms[0].clav=1;arms[0].sh=2;arms[0].el=3;arms[0].hand=4;
        arms[1].clav=5;arms[1].sh=6;arms[1].el=7;arms[1].hand=8;
        legs[0].hip=9;legs[0].knee=10;legs[0].foot=11;legs[1].hip=12;legs[1].knee=13;legs[1].foot=14;
    }
    Rig rig(Kind kind=Kind::Player){return {0x10000,1,1000000000,pose,node,parents,n,arms,legs,100,{},kind};}
};
static Scene scene(uint64_t time=1000000000){Scene s;s.epoch=1;s.time=time;s.complete=true;s.minimum={-10,-10,-10};s.maximum={10,10,10};return s;}
static Hit queryHit(Scene &s,contact_constraints::Part part,V from,V to){
    QueryContext q{&s,s.epoch,s.time,true,true};Sweep sweep{from,to,.03f,part};Hit hit;
    assert(query(&q,&sweep,1,&hit));return hit;
}
static void testCurledKnuckle(){
    constexpr int count=8;
    int16_t parents[count]{-1,0,1,2,0,0,0,0};
    float pose[16*count]{},node[16]{};
    const V bind[count]={{0,0,0},{4.5f,0,0},{7.8f,0,0},{10.5f,0,0}};
    fing::Hand fingers{};fingers.ok=true;fingers.hand=0;fingers.nq=4;fingers.nf=1;
    auto &index=fingers.f[0];index.n=3;
    for(unsigned k=0;k<4;++k)node[k*5]=1;
    for(int j=0;j<count;++j){
        for(unsigned k=0;k<4;++k)pose[j*16+k*5]=1;
        memcpy(pose+j*16+12,&bind[j],12);
        if(j<4){
            fingers.q[j]=j;fingers.isF[j]=(j!=0);memcpy(fingers.rel[j].t,&bind[j],12);
            if(j)index.j[j-1]=j;
        }
    }
    HandVolume volume;assert(volume.capture(pose,count,parents,fingers,node,100));
    const V middle{7.f,2.5f,0},distal{5.2f,4.6f,0};
    memcpy(pose+2*16+12,&middle,12);memcpy(pose+3*16+12,&distal,12);
    contact_runtime::Hand hand{};assert(volume.apply(pose,count,node,100,hand));
    auto s=scene();QueryContext ctx{&s,s.epoch,s.time,true,false};
    ctx.setWorldHand(&hand.shape,&hand.shape);ctx.handShape=ctx.priorShape=&hand.shape;
    auto post=std::make_shared<Surface>();post->kind=Kind::World;post->form=Form::Capsule;post->id=312;
    post->a={.086f,.025f,-.03f};post->b={.086f,.025f,.03f};post->radius=.0065f;
    const contact_constraints::Point p{hand.palm,hand.radius,contact_constraints::Part::Hand};
    const Sweep rest{p.position,p.position,p.radius,p.part,s.time,s.time,&p,&p};
    Hit hit;
    s.surfaces.push_back(post);
    assert(query(&ctx,&rest,1,&hit)&&hit.surface==post->id);
    s.surfaces.clear();HandObstacle handle{};
    handle.a=post->a;handle.b=post->b;handle.radius=post->radius;
    handle.id=contact_runtime::hiltSurface;handle.sheathHardware=true;
    ctx.heldBlade=&handle;ctx.bladeCount=1;
    assert(query(&ctx,&rest,1,&hit)&&hit.surface==handle.id);
    handle.a.x=handle.b.x=.106f;
    assert(query(&ctx,&rest,1,&hit)&&!hit.touching);
}
static void checkSeatedFingers(){
    contact_runtime::Frame grip;
    grip.epoch=1;grip.support=grip.playerBlade=true;
    auto &holder=grip.hand[1],&other=grip.hand[0];
    holder.valid=holder.elbowTracked=true;holder.item=137;holder.elbow={0,0,0};holder.wrist={1,0,0};
    other.valid=other.palmTracked=true;other.palm={1,.026f,0};
    other.shape.addPad({},.012f);
    other.shape.addPad({.004f,0,0},.01f,0);
    const contact_avatar::Part forearm{holder.elbow,holder.wrist,.03f,3};
    auto legal=[&](const contact_runtime::Frame &source,const contact_runtime::Frame &display,V p){
        return seatedFingerContact(source,display,0,0,false,p,p,forearm,.012f);
    };
    assert(legal(grip,grip,{1,.026f,0}));
    assert(legal(grip,grip,{1,.03f,0}));
    assert(!legal(grip,grip,{1,.024f,0}));
    assert(!legal(grip,grip,{.5f,.026f,0}));
    auto unrelated=grip;unrelated.hand[0].palm.y=.2f;
    assert(!legal(unrelated,grip,{1,.026f,0}));
    unrelated=grip;unrelated.support=false;assert(!legal(unrelated,grip,{1,.026f,0}));
    unrelated=grip;unrelated.hand[1].item++;assert(!legal(grip,unrelated,{1,.026f,0}));
    unrelated=grip;++unrelated.epoch;assert(!legal(grip,unrelated,{1,.026f,0}));
    assert(!seatedFingerContact(grip,grip,1,0,false,{1,.026f,0},{1,.026f,0},forearm,.012f));
    assert(seatedFingerContact(grip,grip,0,1,true,{1,.026f,0},{1.004f,.026f,0},forearm,.01f));
    auto released=grip;released.support=false;
    const auto releasing=[&](V p){
        return seatedFingerContact(grip,released,0,0,false,p,p,forearm,.012f,true);
    };
    assert(!legal(grip,released,{1,.03f,0}));
    assert(releasing({1,.03f,0}));
    assert(!releasing({1,.013f,0}));
    assert(!releasing({1,-.03f,0}));
    ++released.epoch;assert(!releasing({1,.03f,0}));
    auto seat=grip;seat.hand[0].wrist={1,.08f,0};seat.hand[0].palm={.94f,.0423f,0};
    seat.hand[1].elbow={.70f,0,0};
    const contact_avatar::Part bent{{.70f,.03f,0},{1,0,0},.03f,3};
    const auto fit=[&](const contact_runtime::Frame &display,V p){
        return seatedFingerContact(seat,display,0,0,false,p,p,bent,.012f,true);
    };
    assert(fit(seat,seat.hand[0].palm));
    assert(!fit(seat,{.94f,.032f,0}));
    auto detached=seat;detached.support=false;assert(!fit(detached,seat.hand[0].palm));
    detached=seat;detached.hand[1].item++;assert(!fit(detached,seat.hand[0].palm));
    detached=seat;detached.hand[0].wrist.y+=.008f;assert(!fit(detached,seat.hand[0].palm));
    seat.hand[0].palm.x=.82f;assert(!fit(seat,seat.hand[0].palm));
    // Two wrapped hands can be separated in two axes. A bend in the
    // supporting elbow must not turn an unchanged fingertip into a block.
    seat.hand[0].wrist={.84f,.07f,0};
    assert(!fit(seat,seat.hand[0].palm));
    seat.gripTaken[0]=seat.gripTaken[1]=true;
    assert(fit(seat,seat.hand[0].palm));
    detached=seat;detached.gripTaken[0]=false;
    assert(!fit(detached,seat.hand[0].palm));
    assert(!fit(seat,{.82f,.030f,0}));
    seat.hand[0].palm.x=.769f;
    assert(!fit(seat,seat.hand[0].palm));
    puts("PASS: a joined sword preserves only existing fingertip contact at the gripping wrist");
}
static void testPosedArmHistory(){
    Fixture avatar;
    auto rig=avatar.rig();rig.independentLimbs=true;rig.time=1011000000;
    auto raw=scene(rig.time);Builder builder;assert(builder.append(rig,raw));
    auto pillar=std::make_shared<Surface>();pillar->id=101;pillar->kind=Kind::World;pillar->form=Form::Capsule;
    pillar->a={2,0,1.1f};pillar->b={2,0,1.8f};pillar->radius=.10f;
    raw.surfaces.push_back(pillar);raw.motion.push_back(contact_motion::Sample::stationary());
    contact_runtime::Frame from,to;from.epoch=to.epoch=rig.epoch;from.time=1000000000;to.time=rig.time;
    for(unsigned side=0;side<2;++side){
        const auto &arm=avatar.arms[side];
        const auto point=[&](int i){const auto *v=fbik::P(avatar.pose,i);return V{v[0]*.01f,v[1]*.01f,v[2]*.01f};};
        auto &a=from.hand[side];a.valid=a.elbowTracked=true;a.wrist=point(arm.hand);a.elbow=point(arm.el);
        a.reach.center=sub(point(arm.sh),a.wrist);a.reach.radius=.8f;
        auto &b=to.hand[side];b=a;
        if(!side){a.wrist.y+=.78f;a.elbow.y+=.78f;b.wrist.y+=.8f;b.elbow.y+=.8f;}
    }
    Scene posed;assert(withPosedArms(rig,from,to,raw,posed));
    const auto &arm=posed.surfaces[2];assert(arm!=raw.surfaces[2]&&arm->bodyTime==to.time&&arm->bodyPreviousTime==from.time);
    assert(std::fabs(arm->a.y-raw.surfaces[2]->a.y-.8f)<1e-5f&&std::fabs(arm->bodyPreviousA.y-arm->a.y+.02f)<1e-5f);
    assert(raw.surfaces.back()==posed.surfaces.back()&&raw.surfaces[0]==posed.surfaces[0]);
    const V middle=mul(add(arm->a,arm->b),.5f),before=sub(middle,{0,.80f,0});
    assert(queryHit(raw,contact_constraints::Part::Weapon,add(before,{0,.14f,0}),add(before,{0,.015f,0})).touching);
    assert(!queryHit(posed,contact_constraints::Part::Weapon,add(before,{0,.14f,0}),add(before,{0,.015f,0})).touching);
    assert(queryHit(posed,contact_constraints::Part::Weapon,add(middle,{0,.14f,0}),add(middle,{0,.015f,0})).touching);
    assert(queryHit(posed,contact_constraints::Part::Weapon,{1.7f,0,1.4f},{2.2f,0,1.4f}).surface==101);
    auto invalid=from;invalid.hand[0].valid=false;assert(!withPosedArms(rig,invalid,to,raw,posed));
    invalid=from;invalid.hand[1].elbowTracked=false;assert(!withPosedArms(rig,invalid,to,raw,posed));
    invalid=from;invalid.time=to.time;assert(!withPosedArms(rig,invalid,to,raw,posed));
    invalid=from;--invalid.epoch;assert(!withPosedArms(rig,invalid,to,raw,posed));
    invalid=from;invalid.time=to.time-100000001;assert(!withPosedArms(rig,invalid,to,raw,posed));
    auto incomplete=raw;incomplete.complete=false;assert(!withPosedArms(rig,from,to,incomplete,posed));
    auto duplicate=raw;duplicate.surfaces.push_back(raw.surfaces[2]);assert(!withPosedArms(rig,from,to,duplicate,posed));
    auto missing=raw;missing.surfaces.erase(missing.surfaces.begin()+2);assert(!withPosedArms(rig,from,to,missing,posed));
    auto wrong=rig;wrong.owner++;assert(!withPosedArms(wrong,from,to,raw,posed));
    puts("PASS: a pre-grab sweep uses the displayed arm motions and the measured wall; stale or incomplete histories stay rejected");
}

static void checkSweptGripSkin(){
    Fixture fixture;
    auto rig=fixture.rig();
    auto posed=scene();
    contact_runtime::Frame from{},to{};
    from.time=posed.time-11000000;from.epoch=posed.epoch;
    auto &hand=from.hand[1];hand.valid=true;hand.item=44;hand.weapons=2;
    hand.weapon[0]={{0,0,0},{.72f,0,0},.005f,0,false,{0,.011f,0}};
    hand.weapon[1]={{-.12f,0,0},{0,0,0},.012f,0,true};
    to=from;to.time=posed.time;
    auto &moved=to.hand[1];
    moved.weapon[0].b={0,.72f,0};moved.weapon[0].halfWidth={-.011f,0,0};
    moved.weapon[1].a={0,-.12f,0};
    auto upper=std::make_shared<Surface>(),lower=std::make_shared<Surface>();
    for(auto &ptr:{upper,lower}){
        auto &s=*ptr;s.kind=Kind::Player;s.form=Form::Capsule;s.bodyHistory=true;
        s.attachedHandMask=1;s.id=(1ull<<63)|(uint64_t(rig.owner)<<5)|(ptr==upper?1:2);
        s.bodyPreviousTime=from.time;s.bodyTime=to.time;
        s.bodyPreviousRadius=s.radius=.03f;
        s.bodyPreviousA=s.a={-.3f,-.3f,-.1f};s.bodyPreviousB=s.b={-.3f,-.3f,.1f};
        posed.surfaces.push_back(ptr);
    }
    assert(clearGraspArm(rig,from,to,posed,0));
    assert(!clearGraspArm(rig,from,to,posed,1));
    auto at=[&](float x,float y){
        lower->bodyPreviousA=lower->a={x,y,-.1f};
        lower->bodyPreviousB=lower->b={x,y,.1f};
        return clearGraspArm(rig,from,to,posed,0);
    };
    assert(!at(.50f,.50f));   // edge crosses only between endpoints
    assert(!at(-.08f,-.08f)); // back fitting crosses only between endpoints
    assert(at(-.16f,-.16f));
    ++upper->bodyPreviousTime;
    assert(!clearGraspArm(rig,from,to,posed,0));
    puts("PASS: constrained wrist checks complete, synchronized arm geometry including mid-turn edge and fitting contact");
}
static void testDisplayedTorsoHistory(){
    Fixture setup;auto rig=setup.rig();auto prior=scene(),current=scene(rig.time+14000000ull);
    Builder body;
    assert(body.append(rig,prior));
    const uint64_t old=rig.time;
    rig.time=current.time;
    assert(body.append(rig,current));
    const auto original=current.surfaces;
    const auto priorPart=prior.surfaces[0];
    auto shifted=std::make_shared<Surface>(*priorPart);shifted->a.x-=.17f;shifted->b.x-=.17f;
    prior.surfaces[0]=shifted;prior.origin.x=.21f;
    const auto fail=[&](const Scene &other,uintptr_t owner,uint64_t from,uint64_t to){
        assert(!useDisplayedTorso(current,other,owner,from,to));assert(current.surfaces==original);
    };
    fail(prior,rig.owner+1,old,rig.time);fail(prior,rig.owner,old+1,rig.time);
    fail(prior,rig.owner,old,rig.time+1);fail(prior,rig.owner,old,old);
    auto missing=prior;missing.surfaces.erase(missing.surfaces.begin());fail(missing,rig.owner,old,rig.time);
    auto duplicate=prior;duplicate.surfaces.push_back(shifted);fail(duplicate,rig.owner,old,rig.time);
    auto wrong=prior;wrong.epoch++;fail(wrong,rig.owner,old,rig.time);
    auto unrelated=std::make_shared<Surface>(*shifted);unrelated->kind=Kind::World;
    wrong=prior;wrong.surfaces[0]=unrelated;fail(wrong,rig.owner,old,rig.time);
    assert(useDisplayedTorso(current,prior,rig.owner,old,rig.time));
    assert(current.surfaces[0]!=original[0]&&prior.surfaces[0]==shifted);
    const auto &torso=*current.surfaces[0];
    assert(torso.bodyPreviousTime==old&&torso.bodyTime==rig.time);
    assert(length(sub(torso.bodyPreviousA,add(shifted->a,prior.origin)))<1e-6f);
    assert(length(sub(torso.a,original[0]->a))==0&&torso.radius==original[0]->radius);
    for(size_t i=1;i<current.surfaces.size();++i)assert(current.surfaces[i]==original[i]);
    puts("PASS: the torso follows exactly the same measured palette and clock as the displayed blade");
}
static void testFreePalmContactSide(){
    using contact_runtime::Frame;
    Frame before{};before.epoch=3;before.time=1000000000;before.playerBlade=true;before.holder=1;
    auto &finger=before.hand[0];finger.valid=finger.palmTracked=true;finger.palm={.04f,.22f,0};
    finger.shape.addPad({},.01f);
    auto &holder=before.hand[1];holder.item=12;holder.valid=holder.elbowTracked=true;
    holder.elbow={0,0,0};holder.wrist={0,.30f,0};
    auto after=before;after.time+=8333333;
    after.hand[0].palm.x=-.01f;
    V movement{};
    assert(freePalmForearmCorrection(before,after,0,movement)&&movement.x>.05f&&std::fabs(movement.y)<1e-5f);
    // The tracked hand on the other side must choose the opposite correction.
    auto mirror=before;mirror.hand[0].palm.x=-.04f;after.hand[0].palm.x=.01f;
    assert(freePalmForearmCorrection(mirror,after,0,movement)&&movement.x<-.05f);
    after.hand[0].palm.x=.12f;
    assert(!freePalmForearmCorrection(before,after,0,movement)&&length(movement)==0);
    after.hand[0].palm.x=-.01f;
    auto wrong=after;wrong.support=true;assert(!freePalmForearmCorrection(before,wrong,0,movement));
    wrong=after;wrong.time=before.time;assert(!freePalmForearmCorrection(before,wrong,0,movement));
    wrong=after;wrong.time=before.time+100000001ull;assert(!freePalmForearmCorrection(before,wrong,0,movement));
    wrong=after;++wrong.epoch;assert(!freePalmForearmCorrection(before,wrong,0,movement));
    wrong=after;++wrong.hand[1].item;assert(!freePalmForearmCorrection(before,wrong,0,movement));
    assert(!freePalmForearmCorrection(before,after,1,movement));
    std::swap(before.hand[0],before.hand[1]);std::swap(after.hand[0],after.hand[1]);
    before.holder=after.holder=0;assert(freePalmForearmCorrection(before,after,1,movement)&&movement.x>.05f);
    puts("PASS: a free hand clears the actual opposite forearm on its displayed side without touching the held hand");
}
static void testSteelBetweenChestAndWall(){
    contact_avatar::Part chest{{0,0,-.10f},{0,0,.10f},.135f};
    contact_runtime::Hand sword{};sword.valid=true;sword.weapons=1;sword.wrist={0,.123f,.36f};
    auto &steel=sword.weapon[0];steel.a={0,.123f,-.25f};steel.b={0,.123f,.15f};
    steel.radius=.004f;steel.halfWidth={.025f,0,0};
    V travel{};float angle=0;
    assert(bladeChestRelief(sword,chest,{1,0,0},travel,angle));
    assert(travel.y>.01f&&std::abs(travel.x)<1e-5f&&angle>0&&angle<=.25f);
    // A physical side of the chest reverses both the tangent and the turn.
    steel.a.y=steel.b.y=sword.wrist.y=-.123f;
    assert(bladeChestRelief(sword,chest,{1,0,0},travel,angle)&&travel.y<-.01f&&angle<0);
    steel.a.y=steel.b.y=-.25f;
    assert(!bladeChestRelief(sword,chest,{1,0,0},travel,angle)&&length(travel)==0&&angle==0);
    steel.a.y=steel.b.y=-.123f;steel.gripHardware=true;assert(!bladeChestRelief(sword,chest,{1,0,0},travel,angle));
    steel.gripHardware=false;steel.halfWidth={};assert(!bladeChestRelief(sword,chest,{1,0,0},travel,angle));
    steel.halfWidth={.025f,0,0};assert(!bladeChestRelief(sword,chest,{},travel,angle));
    const contact_avatar::Part crossing{{0,-.2f,0},{0,.2f,0},.135f};assert(!bladeChestRelief(sword,crossing,{1,0,0},travel,angle));
    // Capsule, rather than flat strip, fittings remain visible and collide.
    steel.gripHardware=true;steel.halfWidth={};steel.radius=.014f;
    steel.a={-.07f,.106f,.01f};steel.b={-.07f,.106f,.07f};
    sword.wrist={-.07f,.106f,.10f};
    assert(bladeChestRelief(sword,chest,{1,0,0},travel,angle,true));
    assert(std::abs(travel.x)<.0001f&&travel.y>.02f&&angle==0);
    steel.a=add(steel.a,travel);steel.b=add(steel.b,travel);
    assert(!bladeChestRelief(sword,chest,{1,0,0},travel,angle,true));
    // The welded fitting and the user's fingers are independent material.
    // A genuine palm overlap is asked for by the full-grip caller only.
    sword.palm={-.060f,.115f,.04f};sword.radius=.038f;
    assert(!bladeChestRelief(sword,chest,{1,0,0},travel,angle,true));
    assert(bladeChestRelief(sword,chest,{1,0,0},travel,angle,true,true)&&travel.y>0);
    sword.palmTracked=false;
    assert(!bladeChestRelief(sword,chest,{1,0,0},travel,angle,true,true));
    sword.palmTracked=true;
    // A flat fitting receives the same physically admissible correction.
    steel.a={-.07f,.106f,.01f};steel.b={-.07f,.106f,.07f};steel.halfWidth={.0053f,0,0};
    assert(bladeChestRelief(sword,chest,{1,0,0},travel,angle,true)&&travel.y>.02f);
    assert(!bladeChestRelief(sword,chest,{1,0,0},travel,angle,false));
    // At a face-on pinch the wrist supplies the physical side on the real hand.
    steel.a={-.135f,0,.02f};steel.b={-.135f,0,.08f};steel.halfWidth={};
    sword.wrist={-.135f,-.035f,.05f};
    assert(bladeChestRelief(sword,chest,{1,0,0},travel,angle,true)&&travel.y<-.02f);
    sword.wrist=steel.a;
    assert(!bladeChestRelief(sword,chest,{1,0,0},travel,angle,true));
    puts("PASS: cutting steel clears the actual chest and measured wall together while grip hardware and round items stay untouched");
}
static void testSupportFingersAgainstHolderForearm(){
    Fixture fixture;
    const auto rig=fixture.rig();Geometry body;assert(geometry(rig,body));
    const auto &forearm=body.part[6];
    contact_runtime::Frame grip{};grip.holder=1;grip.support=grip.playerBlade=true;
    auto &holder=grip.hand[1],&support=grip.hand[0];holder.wrist=forearm.b;
    support.palm=add(mul(add(forearm.a,forearm.b),.5f),V{0,forearm.radius+.009f,0});
    support.radius=.02f;support.shape.addPad({},.012f);
    fbik::Rot turn;
    assert(supportedHandTurn(rig,grip,6,turn));
    const auto corrected=add(holder.wrist,contact_runtime::BladeTurn::rotate(turn,sub(support.palm,holder.wrist)));
    const auto gap=[&](V p){return length(sub(p,closestSegment(p,forearm.a,forearm.b)));};
    assert(gap(corrected)>gap(support.palm)+.001f);
    assert(!supportedHandTurn(rig,grip,2,turn));
    support.palm.y+=.1f;assert(!supportedHandTurn(rig,grip,6,turn));
    grip.support=false;assert(!supportedHandTurn(rig,grip,6,turn));
}
static void testHeldPalmKeepsItsChestSide(){
    // Two individually clear poses can place the same gripping palm on
    // opposite sides of the chest. Only the preceding measured contact
    // supplies a separating plane for the sweep between them.
    contact_avatar::Part chest{{0,0,-.1f},{0,0,.1f},.1f};
    contact_runtime::Frame held{};held.hands=true;held.support=true;held.holder=1;
    for(auto &p:held.hand){p.valid=true;p.radius=.02f;}
    held.hand[0].palm={-.16f,0,0};held.hand[1].palm={0,.5f,0};
    auto before=held;before.hand[0].palm={.122f,0,0};
    const fbik::Rot identity{{1,0,0,0,1,0,0,0,1}};
    Hit wall{};wall.normal={0,1,0};V wrists[2]{},shoulders[2]{};
    float reaches[2]{1,1},worst=0;V translation{},rotation{};
    const auto solve=[&](const contact_runtime::Frame *history){
        assert(seatedBladeStep(held.hand[1],wrists,shoulders,reaches,chest,wall,{},before.hand[1],
                               &chest,translation,rotation,worst,&held,&identity,history));
    };
    solve(nullptr);assert(length(translation)==0&&length(rotation)==0);
    solve(&before);assert(translation.x>.05f&&worst>.25f);
    before.hand[0].palm={.45f,0,0};
    solve(&before);assert(length(translation)==0&&length(rotation)==0);
    before.hand[0].palm={.122f,0,0};before.hand[0].palmTracked=false;
    solve(&before);assert(length(translation)==0&&length(rotation)==0);
    held.hand[0].palm={.09f,0,0};solve(nullptr);assert(translation.x>.02f);
    held.hand[0].palmTracked=false;solve(nullptr);assert(length(translation)==0);
}

int main(){
    testHeldPalmKeepsItsChestSide();
    testSupportFingersAgainstHolderForearm();
    testSteelBetweenChestAndWall();
    testFreePalmContactSide();
    testDisplayedTorsoHistory();
    testPosedArmHistory();
    checkSweptGripSkin();
    checkSeatedFingers();
    testCurledKnuckle();
    {
        Fixture partial;auto rig=partial.rig();rig.independentLimbs=true;
        const int foot=partial.legs[0].foot;
        std::memset(partial.pose+foot*16,0,16*sizeof(float));partial.pose[foot*16+15]=1;
        Builder builder;auto measured=scene();assert(builder.append(rig,measured));
        assert(queryHit(measured,contact_constraints::Part::Hand,{-.45f,0,1.28f},{.05f,0,1.28f}).touching);
        contact_scene::QueryContext q{&measured,measured.epoch,measured.time,true,true};
        contact_constraints::Sweep crossArm{{.50f,.48f,1.25f},{.50f,.18f,1.25f},.025f,contact_constraints::Part::Hand};
        contact_constraints::Hit result{};q.handMask=2;
        assert(contact_scene::query(&q,&crossArm,1,&result)&&result.touching);
        q.handMask=1;assert(contact_scene::query(&q,&crossArm,1,&result)&&!result.touching);
    }

    Fixture f;const auto before=f;auto r=f.rig();Geometry g;
    assert(geometry(r,g)&&g.count==9); // far attached props are not body extents
    {
        Fixture native;native.pose[14]=150;native.pose[17*16+14]=175;
        Head head;assert(head.capture(native.pose,Fixture::n,native.parents,0,17,native.node,100));
        Head unrelated;assert(unrelated.capture(native.pose,Fixture::n,native.parents,18,17,native.node,100));
        assert(unrelated.neck==0); // unrelated collapse target never anchors the collision head
        const auto pristine=native;auto headed=native.rig();headed.head=&head;
        Geometry full;assert(geometry(headed,full)&&full.count==10);
        const auto headPart=full.part[9];
        // Production hides the head before the contact pass. Its collision
        // volume survives without touching that deliberately collapsed matrix.
        memset(native.pose+17*16,0,16*sizeof(float));native.pose[17*16+15]=1;
        assert(geometry(headed,full)&&!memcmp(&headPart,&full.part[9],sizeof headPart));
        Builder headBuilder;auto withHead=scene();assert(headBuilder.append(headed,withHead));
        assert(queryHit(withHead,contact_constraints::Part::Weapon,{-.4f,0,1.7f},{.4f,0,1.7f}).touching);
        assert(native.pose[17*16]==0); // no global head restoration
        native.pose[12]+=10;Geometry moved;assert(geometry(headed,moved));
        assert(fabsf(moved.part[9].a.x-full.part[9].a.x-.1f)<.00001f);
        Head bad;assert(!bad.capture(native.pose,Fixture::n,native.parents,0,17,native.node,100)); // cannot learn a hidden head
        assert(!bad.capture(pristine.pose,Fixture::n,pristine.parents,17,0,pristine.node,100)); // no ancestor for root
        auto wrong=headed;wrong.count--;assert(!geometry(wrong,moved)); // no cross-rig reuse
    }
    for(const auto &p:g.part)assert(p.a.x<1&&p.b.x<1&&p.radius<.3f);
    {
        Fixture hiddenNeck;hiddenNeck.pose[14]=150;
        hiddenNeck.parents[18]=17;hiddenNeck.pose[17*16+14]=175;
        hiddenNeck.pose[18*16+12]=0;hiddenNeck.pose[18*16+14]=190;
        Head h;assert(h.capture(hiddenNeck.pose,Fixture::n,hiddenNeck.parents,17,18,hiddenNeck.node,100,0));
        auto rr=hiddenNeck.rig();rr.head=&h;Geometry a,b;assert(geometry(rr,a));
        for(int j:{17,18}){memset(hiddenNeck.pose+j*16,0,16*sizeof(float));hiddenNeck.pose[j*16+15]=1;}
        assert(geometry(rr,b)&&!memcmp(&a.part[9],&b.part[9],sizeof a.part[9]));
        assert(fabsf(b.part[9].radius-.06f)<.00001f); // native 15cm head; not the 40cm anchor distance
        hiddenNeck.pose[12]+=10;assert(geometry(rr,b)&&fabsf(b.part[9].a.x-a.part[9].a.x-.1f)<.00001f);
        assert(hiddenNeck.pose[17*16]==0&&hiddenNeck.pose[18*16]==0);
    }
    Builder build;auto s=scene();assert(build.append(r,s)&&s.surfaces.size()==9&&s.motion.size()==9);
    assert(!memcmp(f.pose,before.pose,sizeof f.pose));
    const auto hands=contact_constraints::Part::Hand,weapons=contact_constraints::Part::Weapon;
    assert(queryHit(s,hands,{-.5f,0,1.25f},{.5f,0,1.25f}).touching);
    assert(queryHit(s,weapons,{-.5f,0,1.25f},{.5f,0,1.25f}).touching);
    assert(!queryHit(s,hands,{.5f,.1f,1.25f},{.5f,.5f,1.25f}).touching); // never block hand on its own IK arm
    const auto ownArm=queryHit(s,weapons,{.5f,.1f,1.25f},{.5f,.5f,1.25f});assert(ownArm.touching&&!ownArm.motionKnown);
    const auto old=s; // immutable previous reader remains unaffected by next sample
    for(int j=0;j<Fixture::n;++j)f.pose[j*16+12]+=2;
    r.time+=20000000;s=scene(r.time);assert(build.append(r,s));
    const auto moving=queryHit(s,weapons,{.52f,.1f,1.25f},{.52f,.5f,1.25f});
    assert(moving.touching&&moving.motionKnown&&fabsf(moving.surfaceVelocity.x-1.f)<.0001f);
    assert(old.surfaces[0]->a.x==0&&s.surfaces[0]->a.x==.02f);
    r.time+=20000000;s=scene(r.time);assert(build.append(r,s));
    const auto stopped=queryHit(s,weapons,{.52f,.1f,1.25f},{.52f,.5f,1.25f});
    assert(stopped.touching&&stopped.motionKnown&&length(stopped.surfaceVelocity)<.0001f);
    r.kind=Kind::Living;r.owner=0x20000;r.time+=20000000;s=scene(r.time);assert(build.append(r,s));
    assert(!queryHit(s,weapons,{-.5f,0,1.25f},{.5f,0,1.25f}).touching);
    assert(queryHit(s,hands,{.52f,.1f,1.25f},{.52f,.5f,1.25f}).touching);
    assert(!queryHit(s,hands,{2,.1f,1.2f},{2,.5f,1.2f}).touching); // attached sword/far helper omitted
    r.kind=Kind::Other;r.time+=20000000;s=scene(r.time);assert(build.append(r,s));
    assert(queryHit(s,weapons,{-.5f,0,1.25f},{.5f,0,1.25f}).touching); // corpse body, no weapon
    for(unsigned error=0;error<5;++error){
        Fixture broken;auto bad=broken.rig();auto target=scene();
        if(error==0)broken.arms[0].el=18; // prop cannot replace elbow without a body chain
        if(error==1)broken.legs[0].foot=15;
        if(error==2)broken.arms[1]=broken.arms[0];
        if(error==3)broken.parents[3]=3;
        if(error==4)bad.originNative={1,0,0}; // mixed coordinate origins
        assert(!build.append(bad,target)&&target.surfaces.empty()&&target.motion.empty());
    }
    for(float scale:{.6f,1.f,1.5f}){
        Fixture scaled;auto rr=scaled.rig();scaled.node[0]=scaled.node[5]=scaled.node[10]=scale;
        Geometry gg;assert(geometry(rr,gg));
        assert(fabsf(gg.part[0].radius-g.part[0].radius*scale)<.0001f);
    }
    // Shared walking must not sweep the old weapon through the new torso.
    Fixture walking;Builder walkingBuilder;auto walked=walking.rig();auto now=scene(walked.time);
    assert(walkingBuilder.append(walked,now));const auto previousTime=walked.time;
    walked.time+=20000000;walking.node[12]=30;now=scene(walked.time);assert(walkingBuilder.append(walked,now));
    QueryContext q{&now,1,walked.time,true,true};Hit result;
    Sweep together{{.4f,0,1.25f},{.7f,0,1.25f},.03f,weapons,previousTime,walked.time};
    assert(query(&q,&together,1,&result)&&!result.touching);
    auto staticWrong=together;staticWrong.fromTime=staticWrong.toTime=0;
    assert(query(&q,&staticWrong,1,&result)&&result.touching); // reproduces the old false hit
    together.to.x=.3f;assert(query(&q,&together,1,&result)&&result.touching); // actual relative motion still blocks
    together.fromTime-=1;assert(!query(&q,&together,1,&result)); // never guess an old body transform
    // Exact end-pose validation must not mistake the deliberately expanded
    // continuous-sweep samples for the actual hilt volume near a wrist.
    Fixture grip;auto gripRig=grip.rig();Geometry gripBody;assert(geometry(gripRig,gripBody));
    const auto &forearm=gripBody.part[2];const V line=sub(forearm.b,forearm.a);
    contact_runtime::Frame held;held.weapons=true;held.hand[0].valid=held.hand[1].valid=true;
    auto &item=held.hand[1];item.item=1;item.weapons=1;
    const V gap{0,forearm.radius+.018f+.001f,0};
    item.weapon[0]={add(add(forearm.a,mul(line,.55f)),gap),add(forearm.b,gap),.018f,length(line)*.45f+.001f};
    contact_runtime::Output solved;solved.valid[1]=true;
    assert(clearFinal(gripRig,held,solved));
    contact_runtime::Group expanded;assert(expanded.capsule(item.weapon[0]));bool falseOverlap=false;
    for(unsigned i=0;i<expanded.count;++i){const auto &p=expanded.points[i];Touch hit;
        falseOverlap|=capsule(p.position,p.position,p.radius,forearm.a,forearm.b,forearm.radius,hit)==Status::Hit;}
    assert(falseOverlap); // the previous sampled validator rejects this clear native-sized grip
    item.weapon[0].a.y-=.003f;item.weapon[0].b.y-=.003f;
    assert(!clearFinal(gripRig,held,solved)); // actual forearm penetration is still refused
    {
        // Flexing a held pommel back onto its own lower arm can pass the sweep
        // then fail the final pose check even in open space.
        auto carried=held;
        carried.playerBlade=true;
        auto &hand=carried.hand[1];
        auto &handle=hand.weapon[0];
        const auto &right=gripBody.part[6];
        const V axis=sub(right.b,right.a);
        hand.wrist=hand.palm=right.b;
        handle={add(right.a,mul(axis,.36f)),right.b,.014f,.22f,true};
        assert(!clearFinal(gripRig,carried,solved)); // resting, beyond the normal wrist seat
        carried.swinging=true;
        assert(clearFinal(gripRig,carried,solved));
        carried.swinging=false;
        assert(!clearFinal(gripRig,carried,solved)); // stopped
        carried.swinging=true;
        handle.gripHardware=false;
        assert(!clearFinal(gripRig,carried,solved)); // blade on same arm
        handle={add(forearm.a,mul(line,.36f)),forearm.b,.014f,.22f,true};
        assert(!clearFinal(gripRig,carried,solved)); // independent left forearm
        carried.support=true;
        auto both=solved;both.valid[0]=true;
        assert(!clearFinal(gripRig,carried,both)); // still deflect the independent elbow
        handle={add(right.a,mul(axis,.36f)),right.b,.014f,.22f,true};
        assert(clearFinal(gripRig,carried,both)); // primary wrist remains coupled
        hand.weapon[1]=handle;hand.weapons=2;
        assert(!clearFinal(gripRig,carried,both)); // guard still blocked
    }
    // Both wrists can be legitimately wrapped around a handle. The pad of
    // one hand is still a solid obstacle for the other forearm up the shaft.
    {
        auto posed=grip.rig();posed.independentLimbs=true;
        contact_runtime::Frame wrapped;wrapped.hands=true;wrapped.support=true;
        wrapped.holder=1;
        contact_runtime::Output accepted;
        for(unsigned side=0;side<2;++side){
            wrapped.hand[side].valid=true;accepted.valid[side]=true;
        }
        const auto &opposite=gripBody.part[6];
        auto &palm=wrapped.hand[0];palm.palmTracked=true;palm.radius=.012f;
        const V center=add(opposite.a,mul(sub(opposite.b,opposite.a),.68f));
        palm.palm=center;
        int obstruction=-1;
        assert(!clearFinal(posed,wrapped,accepted,&obstruction)&&obstruction==1);
        palm.palm.y-=opposite.radius+palm.radius+.003f;
        assert(clearFinal(posed,wrapped,accepted));
    }
    puts("avatar contacts: body-only chains, no attached weapons, own-hand/arm exclusion, weapon/Jin contact, living pass-through, relative motion and scaled rig PASS");
}
