#include "../mod/src/contact_runtime.h"
#include <cstdio>
#include <cstdlib>
using namespace contact_runtime;
static void check(bool b,const char *s){if(!b){std::fprintf(stderr,"FAIL: %s\n",s);std::exit(1);}}
static std::shared_ptr<Scene> scene(uint64_t time,Kind kind=Kind::World){
    auto s=std::make_shared<Scene>();s->epoch=1;s->time=time;s->complete=true;s->minimum={-4,-4,-4};s->maximum={4,4,4};
    auto wall=std::make_shared<contact_scene::Surface>();wall->id=9;wall->kind=kind;
    const contact_scene::Triangle triangles[]={{{0,-3,-3},{0,3,-3},{0,3,3}},{{0,-3,-3},{0,3,3},{0,-3,3}}};
    check(wall->mesh.build(triangles,2),"wall fixture");s->surfaces.push_back(wall);return s;
}
static Frame frame(uint64_t tick){
    Frame f;f.epoch=1;f.tick=tick;f.time=1000000000ull+tick*20000000;f.hands=true;f.weapons=true;
    for(auto &h:f.hand){h.valid=true;h.palm=h.wrist={-.2f,0,0};}
    return f;
}
static void checkRoundHiltScenery(){
    for(unsigned hz:{36u,45u,60u,72u,80u,90u,120u,144u,165u})for(bool support:{false,true}){
        GripStroke motion;auto f=frame(1);f.playerBlade=true;f.hand[1].item=41;f.support=support;
        const auto elapsed=1000000000ull/hz;
        V wrist{},tip{.7f,0,0};
        check(!motion.update(f,wrist,tip),"initial draw is not a stroke");
        f.time+=elapsed;tip.z+=.6f/hz;
        check(!motion.update(f,wrist,tip),"slow posture keeps contact");
        f.time+=elapsed;tip.z+=5.f/hz;
        check(motion.update(f,wrist,tip),"swing with a rotating blade");
        check(motion.update(f,wrist,tip),"paired copy retains same state");
        f.time+=elapsed;
        check(!motion.update(f,wrist,tip),"no exemption after stopping");
        f.time+=elapsed;wrist.x+=2.4f/hz;tip.x+=2.4f/hz;
        check(motion.update(f,wrist,tip),"moving grip");
        f.time+=elapsed;f.hand[1].item++;tip.z+=5.f/hz;
        check(!motion.update(f,wrist,tip),"item replacement resets");
        f.time+=elapsed;tip.z+=1.8f;
        check(!motion.update(f,wrist,tip),"tracking jump rejected");
    }
    const auto katana=[](float x,float y){
        auto f=frame(1);f.holder=1;f.playerBlade=true;
        auto &h=f.hand[1];h.wrist=h.palm={x,y,0};h.item=44;h.weapons=2;
        h.weapon[0]={{x-.10f,y,0},{x-.65f,y,0},.003f};
        h.weapon[0].halfWidth={0,0,.012f};
        h.weapon[1]={{x,y-.099f,0},{x,y+.099f,0},.0125f,.199f,true};
        h.weapon[1].swingForearm=2;
        return f;
    };
    auto world=scene(1000000000);
    const auto stops=[&](Frame a,Frame b){
        b.time=world->time;a.time=b.time-1000000;
        contact_constraints::Hit hit;
        return firstWorldStop(a,b,*world,nullptr,hit)&&hit.touching;
    };
    for(unsigned i=0;i<49;++i){
        const float x=-.0130f-i*.00006f;
        const auto a=katana(x,-.2f),b=katana(x,.2f);
        check(!stops(a,b),"a round hilt can slide beside a wall at its measured radius");
        check(stops(a,katana(-.009f,.2f)),"the exact hilt catches a real surface crossing");
    }
    const auto a=katana(-.0145f,-.22f),b=katana(-.0145f,.22f);
    auto obstacle=std::make_shared<contact_scene::Surface>();obstacle->id=55;
    const contact_scene::Triangle ridge[]={{{-.025f,0,-.04f},{0,0,-.04f},{0,0,.04f}},
                                          {{0,0,.04f},{-.025f,0,.04f},{-.025f,0,-.04f}}};
    check(obstacle->mesh.build(ridge,2),"thin ridge in the handle path");
    world->surfaces.push_back(obstacle);
    check(stops(a,b),"a thin edge between otherwise clear grip endpoints still stops the katana");
    world->surfaces.pop_back();
    auto gripOnlyA=a,gripOnlyB=b;
    for(Frame *f:{&gripOnlyA,&gripOnlyB}){
        auto &h=f->hand[1];h.weapon[0]=h.weapon[1];h.weapons=1;
    }
    check(stops(gripOnlyA,gripOnlyB),"without a measured cutting section the rigid turn cannot be certified");
    world->motion.resize(1);world->motion[0].known=false;
    check(stops(a,b),"unknown wall motion cannot clear a near-contact between stations");
}
static void checkReachAtMovingHilt(){
    const uint64_t time=1000000000;
    auto world=scene(time);
    contact_scene::QueryContext context{world.get(),1,time,true,false};
    contact_scene::HandObstacle shapes[2]{};
    shapes[0].a=shapes[0].b={-1.07f,0,0};shapes[0].id=hiltSurface;shapes[0].radius=.04f;
    shapes[1].a=shapes[1].b={-1.06f,-.01f,0};shapes[1].id=palmSurface(1);shapes[1].radius=.065f;
    context.heldBlade=shapes;context.bladeCount=2;
    const Point palm{{-1,0,0},.09f,Part::Hand};
    const contact_constraints::Sweep entry{palm.position,palm.position,palm.radius,Part::Hand,time,time,&palm,&palm};
    const contact_constraints::ArmReach arm{{0,.20f,0},.205f};
    Result hit;hit.count=1;hit.contacts[0].surface=hiltSurface;hit.contacts[0].normal={1,0,0};
    hit.translation={.145f,0,0};
    const Result request=hit;
    check(reachableHiltPalm(&context,entry,arm,true,hit),"initial palm can clear an overlapping hilt and gripping hand within its actual reach");
    check(length(sub(hit.translation,arm.center))<=arm.radius,"accepted hilt stop is reachable");
    auto end=entry;end.from=end.to=add(palm.position,hit.translation);
    contact_constraints::Hit obstacle{};
    check(contact_scene::query(&context,&end,1,&obstacle)&&!obstacle.touching,"reachable palm clears both hand and hilt");
    check(hit.translation.x>0,"first overlap escapes through the original side");
    hit=request;hit.contacts[0].surface=palmSurface(1);
    check(!reachableHiltPalm(&context,entry,arm,true,hit),"palm contact alone cannot invoke hilt recovery");
    hit=request;
    check(!reachableHiltPalm(&context,entry,arm,false,hit),"a continuing stroke cannot tunnel out of an already overlapping pose");
    shapes[1].a=shapes[1].b=add(palm.position,arm.center);shapes[1].radius=.22f;
    hit=request;
    check(!reachableHiltPalm(&context,entry,arm,true,hit),"an enclosing hand vetoes every candidate around the hilt");
}
static void checkScrapingAcrossBladeSections(){
    Frame f=frame(1);f.weapons=false;f.playerBlade=true;
    f.hand[1].item=44;f.hand[1].weapons=2;
    for(int i=0;i<2;++i){
        auto &blade=f.hand[1].weapon[i];
        blade.a={-.2f,0,(i-1)*.1f};blade.b={-.2f,0,i*.1f};
        blade.halfWidth={0,.014f,0};blade.radius=.003f;
    }
    auto &hand=f.hand[0];hand.radius=.01f;
    hand.wrist=hand.palm={-.16f,0,-.05f};
    auto world=scene(f.time,Kind::ActorAttachment);
    Resolver resolver;contact_feedback::BatchGate motor;
    const auto step=[&](){
        ++f.tick;f.time+=20000000;world->time=f.time;
        const auto out=resolver.step(f,world);
        check(out.valid[0],"free hand has a valid pose along the blade");
        const auto &hit=out.contact[0];
        const auto pulse=motor.step(f.time/1000000,f.epoch,true,true,hit.contacts,hit.count);
        return std::pair<Result,contact_feedback::Pulse>{hit,pulse};
    };
    step();step();
    hand.palm.x=hand.wrist.x=-.19f;
    const auto [entry,impact]=step();
    check(entry.count==1&&impact.amplitude>0,"free hand reaches blade once");
    const auto surface=entry.contacts[0].surface;
    unsigned breaks=0,lost=0,pulses=0;
    for(unsigned sample=0;sample<20;++sample){
        hand.palm.z=hand.wrist.z=-.05f+(sample+1)*.005f;
        const auto [hit,tap]=step();
        check(hit.count>0,"blade stays in contact at the joint between its two sections");
        for(unsigned p=0;p<hit.count;++p)if(hit.contacts[p].surface!=surface){++breaks;break;}
        if(!motor.scrape)++lost;
        if(tap.amplitude)++pulses;
    }
    std::printf("Free palm across blade seam: changed owner on %u samples, %u scrape gaps, %u extra impacts\n",breaks,lost,pulses);
    check(breaks==0&&lost==0&&pulses==0,"one blade has continuous feedback across adjacent sections");
}
static void checkPosedHandAgainstBlade(){
    auto f=frame(1);f.weapons=false;f.playerBlade=true;
    auto &sword=f.hand[1];sword.item=44;sword.weapons=1;
    sword.weapon[0]={{-.2f,0,-.25f},{-.2f,0,.25f},.003f};
    sword.weapon[0].halfWidth={0,.012f,0};
    auto &free=f.hand[0];free.radius=.11f;
    free.shape.addPad({},.034f);free.shape.addPad({-.09f,0,0},.012f);
    auto world=scene(f.time,Kind::ActorAttachment);Resolver resolver;
    const auto sample=[&](float x){
        free.wrist=free.palm={x,0,0};++f.tick;f.time+=16000000;world->time=f.time;
        return resolver.step(f,world);
    };
    sample(-.36f);
    auto gap=sample(-.27f);
    check(gap.valid[0]&&!gap.contact[0].count,"empty part of the enclosing hand sphere can pass beside the blade");
    free.shape.pads[1].offset={.09f,0,0};
    resolver.reset();sample(-.36f);
    auto tip=sample(-.298f);
    check(tip.valid[0]&&tip.contact[0].count&&tip.translation[0].x<-.002f,
          "a posed fingertip touches the blade before the palm does");
    free.shape.pads[1].offset={-.09f,0,0};
    auto curled=sample(-.298f);
    check(curled.valid[0]&&length(curled.translation[0])<.001f,
          "curling the finger releases the blade without moving the controller");
}
static void checkHoldingPalm(){
    Frame f=frame(1);f.touchHands=true;f.playerBlade=true;
    f.gripTaken[1]=true;f.hand[1].item=44;f.hand[1].weapons=1;
    // Keep the blade away from the contact so that only the gripping palm can stop the free hand.
    f.hand[1].weapon[0]={{-.2f,.25f,0},{-.2f,.25f,.6f},.025f};
    auto &free=f.hand[0];auto &held=f.hand[1];
    held.palm=held.wrist={-.2f,0,.06f};free.palm=free.wrist={-.2f,0,.24f};
    Resolver resolver;
    const auto advance=[&](float z){
        ++f.tick;f.time+=14000000;free.palm.z=free.wrist.z=z;
        return resolver.step(f,scene(f.time,Kind::ActorAttachment));
    };
    advance(.24f);
    for(unsigned i=0;i<20;++i){
        const auto out=advance(.067f);
        check(out.valid[1]&&length(out.translation[1])<1e-6f,"touch does not displace the sword hand");
        check(out.valid[0]&&out.translation[0].z>.08f&&out.contact[0].count,
              "a free palm stops against the fist holding the drawn sword");
    }
    f.gripTaken[0]=true;
    check(length(advance(.067f).translation[0])<.001f,"raw second grip wins on the first frame");
    f.support=true;
    const auto joined=advance(.067f);
    check(joined.valid[0]&&joined.valid[1]&&length(sub(joined.translation[0],joined.translation[1]))<1e-6f,
          "joining the drawn hilt keeps the hands together");
    f.support=false;f.gripTaken[0]=false;held.palm.z=held.wrist.z=.40f;
    resolver.reset();advance(.24f);
    const auto from=f;
    held.palm.z=held.wrist.z=.26f;
    const auto pushed=advance(.24f);
    check(pushed.valid[0]&&pushed.translation[0].z<-.06f&&length(pushed.translation[1])<1e-6f,
          "a moving gripping fist pushes the stationary free palm");
    check(!clearGripPath(from,f,*scene(f.time,Kind::ActorAttachment)),
          "a retained world contact cannot restore a free hand inside the gripping fist");
    f.gripTaken[0]=true;
    check(clearGripPath(from,f,*scene(f.time,Kind::ActorAttachment)),
          "retained grip validation allows deliberate second-hand acquisition");
}
static void checkWorldArrivingAbovePalm(){
    const auto ground=[](uint64_t time,float z){
        auto s=std::make_shared<Scene>();s->epoch=1;s->time=time;s->complete=true;
        s->minimum={-4,-4,-4};s->maximum={4,4,4};
        auto floor=std::make_shared<contact_scene::Surface>();floor->id=8;floor->kind=Kind::World;
        const contact_scene::Triangle faces[]={{{-.35f,-1,z},{.35f,-1,z},{.35f,1,z}},
                                               {{-.35f,-1,z},{.35f,1,z},{-.35f,1,z}}};
        check(floor->mesh.build(faces,2),"ground fixture");s->surfaces.push_back(floor);return s;
    };
    for(int path=0;path<3;++path){
        // Only the first arm crosses the ground. The second reaches under its
        // edge; the third sees a platform that has since moved below the hand.
        const float elbowX=path==1?.65f:.12f,z=path==2?-.5f:0.f;
        Frame f=frame(1);f.weapons=false;f.hand[1].valid=false;
        auto &h=f.hand[0];h.elbowTracked=true;h.radius=.04f;
        h.palm=h.wrist={.12f,0,-.14f};h.elbow={elbowX,0,-.07f};
        const V shoulder{elbowX,0,.22f};h.reach={sub(shoulder,h.wrist),.68f};
        auto missing=ground(f.time,z);missing->complete=false;missing->playerOnly=true;missing->surfaces.clear();
        Resolver resolver;check(resolver.step(f,missing).valid[0],"free palm during missing coverage");
        contact_feedback::BatchGate haptics;
        for(unsigned i=0;i<12;++i){
            ++f.tick;f.time+=14000000;
            auto world=ground(f.time,z);
            const auto out=resolver.step(f,world);
            check(out.valid[0],"recovered hand is a valid pose");
            const auto &hit=out.contact[0];
            if(path==0){
                const auto shown=add(h.palm,out.translation[0]);
                check(shown.z>=h.radius&&shown.z<h.radius+.004f&&std::fabs(shown.x-h.palm.x)<.001f,
                      "hand recovers to near face of floor without jumping sideways");
            }else check(length(out.translation[0])<.001f&&!hit.count,"clear bent arm or departed platform leaves palm free");
            check(!haptics.step(f.time/1000000,f.epoch,true,true,hit.contacts,hit.count).amplitude,
                  "recovering a stationary hand on new geometry cannot manufacture an impact");
        }
        if(path==1){
            ++f.tick;f.time+=20000000;h.palm.x=h.wrist.x=elbowX;h.reach.center=sub(shoulder,h.wrist);
            const auto around=resolver.step(f,ground(f.time,z));
            check(around.valid[0]&&length(around.translation[0])<.001f,"the hand withdraws under the finite edge");
        }
        ++f.tick;f.time+=14000000;h.palm.z=h.wrist.z=.18f;h.elbow.z=.20f;h.reach.center=sub(shoulder,h.wrist);
        const auto withdrawn=resolver.step(f,ground(f.time,z));
        check(withdrawn.valid[0]&&length(withdrawn.translation[0])<.001f,"withdrawal releases the recovered palm");
    }
}
static void checkWorldArrivingAtWallEdge(){
    for(float side:{-1.f,1.f}){
        Frame f=frame(1);f.weapons=false;f.hand[1].valid=false;
        auto &h=f.hand[0];h.elbowTracked=true;h.radius=.07f;
        h.palm=h.wrist={.025f,side*.025f,0};h.elbow={-.04f,side*.27f,0};
        h.reach={sub(V{-.30f,side*.08f,.10f},h.wrist),.78f};
        auto world=scene(f.time);
        world->surfaces.clear();
        auto panel=std::make_shared<contact_scene::Surface>();panel->id=9;panel->kind=Kind::World;
        const contact_scene::Triangle faces[]={{{0,-.2f,-1},{0,.2f,-1},{0,.2f,1}},
                                               {{0,-.2f,-1},{0,.2f,1},{0,-.2f,1}}};
        check(panel->mesh.build(faces,2),"finite upright panel");
        Resolver resolver;world->complete=false;world->playerOnly=true;
        check(resolver.step(f,world).valid[0],"free palm before the wall arrives");
        world->complete=true;world->playerOnly=false;world->surfaces.push_back(panel);
        const auto advance=[&](){
            ++f.tick;f.time+=14000000;world->time=f.time;return resolver.step(f,world);
        };
        const auto first=advance();
        const auto eye=resolver.step(f,world);
        const auto held=advance();
        check(first.valid[0]&&held.valid[0]&&first.contact[0].worldHand&&held.contact[0].worldHand,
              "stationary palm finds and keeps the finite wall");
        check(length(sub(first.translation[0],held.translation[0]))<.0005f,
              "a stationary palm stays in place from the first wall-edge contact");
        const V shown=add(h.palm,first.translation[0]);
        check(shown.x<=-h.radius&&std::fabs(shown.y-h.palm.y)<.0005f,
              "first placement already reaches the clear near face of the wall");
        check(eye.repeated&&length(sub(first.translation[0],eye.translation[0]))==0,
              "the second eye reuses the completed wall placement");
        contact_feedback::BatchGate motor;
        const auto &hit=first.contact[0];
        check(!motor.step(f.time/1000000,f.epoch,true,true,hit.contacts,hit.count).amplitude,
              "placing a stationary palm at the wall does not add an impact");
    }
    std::puts("Stationary palm at both edges of a finite wall: PASS");
}
static void checkPosedPalms(){
    Resolver resolver;
    auto f=frame(1);f.weapons=false;f.touchHands=true;
    auto world=scene(f.time);world->surfaces.clear();
    V previous[2]{};
    contact_feedback::BatchGate motors[2];
    unsigned impacts=0;
    for(unsigned t=0;t<200;++t){
        const float press=std::min(1.f,std::min(t/38.f,(199-t)/32.f));
        for(unsigned h=0;h<2;++h){
            auto &hand=f.hand[h];hand.radius=.113f;
            hand.shape={};hand.shape.addPad({0,-.074f,0},.024f);
            hand.shape.addPad({0,-.04f,0},.019f,0);
            for(int digit=-2;digit<=2;++digit){
                const int first=int(hand.shape.count);
                hand.shape.addPad({0,0,digit*.019f},.0125f,1);
                hand.shape.addPad({0,.047f,digit*.019f},.0095f,first);
                hand.shape.addPad({0,.070f,digit*.019f},.0085f,first+1);
            }
            const float sign=h?1.f:-1.f;
            hand.wrist=hand.palm={sign*(.17f-.215f*press),.00032f*std::sin(.48f*t+h),.00038f*std::sin(.56f*t+1.3f*h)};
            hand.elbow={sign*.24f,-.21f,.03f};hand.elbowTracked=true;
            hand.reach={sub(V{sign*.20f,-.23f,.03f},hand.wrist),.54f};
        }
        ++f.tick;f.time+=13888889;world->time=f.time;
        const auto out=resolver.step(f,world);
        V shown[2];
        for(unsigned h=0;h<2;++h){
            check(out.valid[h],"posed hands have a valid solution");
            shown[h]=add(f.hand[h].palm,out.translation[h]);
            const auto &r=out.contact[h];
            if(motors[h].stepAt(f.time,f.epoch,true,true,r.contacts,r.count).milliseconds)++impacts;
            if(t>42&&t<160){
                check(length(sub(shown[h],previous[h]))<.001f,"pressed skin does not jump");
                check(!motors[h].scrape,"quiet contact while pressed");
            }
            if(.34f-.43f*press>.05f)check(!r.constrained,"empty area between fingers is free");
            previous[h]=shown[h];
        }
        check(shown[1].x-shown[0].x>=.0479f,"opposed wrists stay on their entry sides");
        if(t>42&&t<160)check(shown[1].x-shown[0].x<.05f,"the bind sphere never sets wrist separation");
    }
    check(impacts==1,"one hand contact produces one tap");
    // Crossing bone interiors can touch while every joint remains clear.
    contact_scene::HandShape a,b;
    a.addPad({0,-.05f,0},.009f);a.addPad({0,.05f,0},.009f,0);
    b.addPad({0,0,-.05f},.009f);b.addPad({0,0,.05f},.009f,0);
    contact_scene::HandObstacle moving{};
    moving.a={-.04f,0,0};moving.previousA={.04f,0,0};moving.continuous=true;
    moving.previousTime=10000000;moving.id=palmSurface(1);moving.palm=moving.priorPalm=&b;
    contact_constraints::Sweep path{{-.04f,0,0},{.04f,0,0},.113f,Part::Hand,10000000,20000000};
    contact_constraints::Hit hit{};
    contact_scene::sweepHands(moving,path,&a,&a,20000000,hit);
    check(hit.touching&&std::fabs(hit.fraction-.3875f)<.0005f&&hit.normal.x<-.99f,
          "two moving finger links meet between visible joints");
    std::puts("Posed hand pair: moving finger links, pressure, release, jitter and single impact PASS");
}

static void checkCrossingPalms(){
    for(float handedness:{-1.f,1.f})for(float penetration:{.101f,.147f}){
        Resolver resolver;
        auto f=frame(1);f.weapons=false;f.touchHands=true;
        auto world=scene(f.time);world->surfaces.clear();
        V previous[2]{};
        contact_feedback::BatchGate motors[2];
        unsigned impacts=0;
        for(unsigned t=0;t<=130;++t){
            const float press=t<20?t/19.f:t>114?(130-t)/16.f:1.f;
            for(unsigned h=0;h<2;++h){
                auto &hand=f.hand[h];hand.radius=.041f;
                const float direction=(h?1.f:-1.f)*handedness;
                const float noise=t>20&&t<114?.0004f*std::sin(.89f*t+1.4f*h):0;
                hand.wrist=hand.palm={direction*(.12f-penetration*press),0,.15f+noise};
                hand.elbowTracked=true;hand.elbow={direction*.25f,-.07f,.04f};
                hand.reach={sub(V{direction*.24f,-.21f,.03f},hand.wrist),.53f};
            }
            ++f.tick;f.time+=13888889ull;world->time=f.time;
            const auto out=resolver.step(f,world);
            V shown[2];
            for(unsigned h=0;h<2;++h){
                check(out.valid[h],"both crossing palms keep a reachable pose");
                shown[h]=add(f.hand[h].palm,out.translation[h]);
                const auto &hit=out.contact[h];
                const auto pulse=motors[h].step(f.time/1000000ull,f.epoch,true,true,hit.contacts,hit.count);
                if(pulse.amplitude)++impacts;
                if(t>24 && t<110){
                    check(length(sub(shown[h],previous[h]))<.001f,"tracking noise cannot swap the displayed palms");
                    check(!pulse.amplitude,"holding the palms together cannot retrigger impact");
                }
                if(t==130)check(length(out.translation[h])<.0001f,"withdrawn palms are free");
                previous[h]=shown[h];
            }
            const auto separation=sub(shown[1],shown[0]);
            check(length(separation)>=.082f-.00005f && handedness*separation.x>0,"palms stay outside on their entry side");
        }
        check(impacts==1,"one impact while two free palms press and withdraw");
    }
    Resolver resolver;auto f=frame(1);f.weapons=false;f.touchHands=true;
    auto world=scene(f.time);world->surfaces.clear();
    for(auto &hand:f.hand){hand.radius=.041f;hand.palm=hand.wrist={};}
    const auto move=[&](float x,float y){
        auto &hand=f.hand[0];hand.palm=hand.wrist={x,y,0};
        ++f.tick;f.time+=13888889ull;world->time=f.time;
        const auto out=resolver.step(f,world);
        check(out.valid[0]&&out.valid[1],"moving around the other hand keeps both hands usable");
        return add(hand.palm,out.translation[0]);
    };
    move(-.16f,0);check(move(.02f,0).x<-.08f,"initial palm contact from the left");
    for(unsigned t=1;t<=100;++t)move(.02f,.0015f*t);
    check(length(sub(move(.02f,.15f),V{.02f,.15f,0}))<.001f,"hand can slide around the other palm");
    move(.16f,.15f);move(.16f,0);check(move(-.02f,0).x>.08f,"deliberate approach from the other side");
    std::puts("Free palms: continuous contact, genuine withdrawal, opposite-side approach and single impact PASS");
}

static void checkStationaryTrunk(){
    for(bool mesh:{false,true})for(bool sword:{false,true}){
        Resolver resolver;auto f=frame(1);
        f.hands=!sword;f.weapons=sword;f.playerBlade=sword;f.hand[0].valid=false;
        auto world=scene(f.time);world->surfaces.clear();
        auto trunk=std::make_shared<contact_scene::Surface>();trunk->id=43;
        if(mesh){
            std::vector<contact_scene::Triangle> triangles;
            const auto vertex=[](unsigned i,float z){
                const float a=i*6.2831853f/36+.20f;
                return V{.105f*std::cos(a),.105f*std::sin(a),z};
            };
            for(unsigned i=0;i<36;++i){
                const auto a=vertex(i,-1),b=vertex(i+1,-1),c=vertex(i+1,1),d=vertex(i,1);
                triangles.push_back({a,b,c});triangles.push_back({a,c,d});
            }
            check(trunk->mesh.build(triangles.data(),triangles.size()),"closed ring of tree faces");
        }else{
            trunk->form=contact_scene::Form::Capsule;trunk->a={0,0,-1};trunk->b={0,0,1};trunk->radius=.105f;
        }
        world->surfaces.push_back(trunk);
        auto &hand=f.hand[1];hand.radius=.04f;hand.elbowTracked=true;hand.elbow={-.48f,.023f,.5f};
        if(sword){hand.item=12;hand.weapons=1;}
        const auto move=[&](float x,float y){
            ++f.tick;f.time+=13888889ull;world->time=f.time;
            const V tip{x,y,.5f};hand.palm=hand.wrist={sword?x-.3f:x,y,.5f};
            if(sword){
                auto &blade=hand.weapon[0];blade.a=hand.wrist;blade.b=tip;
                blade.radius=.004f;blade.halfWidth={0,.012f,0};
            }
            const auto out=resolver.step(f,world);
            check(out.valid[1],"palm and blade have valid poses around a curved trunk");
            return add(tip,out.translation[1]);
        };
        for(unsigned i=0;i<20;++i)move(-.22f+.26f*i/19.f,.007f);
        const V start=move(.04f,.007f);
        for(unsigned t=1;t<=360;++t){
            const V held=move(.04f,.007f+.0003f*std::sin(.7f*t));
            check(held.x<-.075f && length(sub(held,start))<.002f,"a stationary raw hand cannot walk the displayed hand or blade around a trunk");
        }
        for(unsigned t=1;t<=160;++t)move(.04f,.007f+.0012f*t);
        const V free=move(.04f,.21f);
        check(length(sub(free,V{.04f,.21f,.5f}))<.001f,"deliberate slow sliding completely clears the trunk");
        world->surfaces.clear();
        check(length(sub(move(.04f,0),V{.04f,0,.5f}))<.001f,"removing the obstacle releases the pose");
    }
    std::puts("Rounded trunk: stationary palm and blade hold, slow sliding and removal PASS");
}
static void checkKnownWallInsideAnUnresolvedNeighbour(){
    auto pose=frame(1);pose.weapons=false;auto world=scene(pose.time);
    world->unavailable.push_back({{-.6f,-1,-1},{.6f,1,1}});
    Resolver strict,visual;
    contact_feedback::BatchGate feedback;
    bool stopped=false,strictContact=false,felt=false;
    for(unsigned n=0;n<=54;++n){
        ++pose.tick;pose.time+=16000000;world->time=pose.time;
        const auto x=n<=15?-.22f+.024f*n:n<=36?.14f:.14f-.025f*(n-36);
        auto &hand=pose.hand[0];hand.wrist=hand.palm={x,.15f,0};
        const auto previous=strict.step(pose,world);
        const auto current=visual.step(pose,world,nullptr,true);
        const auto &touch=current.contact[0];
        check(current.crossedUnresolved,"crossing the incomplete neighbour is recorded");
        const auto pulse=feedback.step(pose.time/1000000,pose.epoch,true,current.valid[0],touch.contacts,touch.count);
        felt|=pulse.amplitude>0;
        strictContact|=previous.contact[0].worldHand;
        if(x>0){
            check(current.valid[0]&&x+current.translation[0].x < -.043f,"known wall still stops a pressing hand");
            check(touch.count==1&&touch.contacts[0].surface==9,"only the measured wall creates contact");
            stopped=true;
        }
        if(n==54)check(length(current.translation[0])<.0001f&&!touch.count,"hand follows withdrawal");
    }
    check(stopped&&!strictContact&&felt,"strict geometry rejects the unresolved path; visible hand meets the known wall");
}
static void checkFastWallAndArc(){
    for(float distance:{.20f,.36f,.55f,.70f})for(uint64_t dt:{8000000ull,11000000ull,16000000ull}){
        const auto blade=[&](uint64_t tick,float x,float angle){
            Frame result;result.epoch=1;result.tick=tick;result.time=1000000000ull+(tick-1)*dt;
            result.weapons=result.playerBlade=true;auto &hand=result.hand[1];hand.valid=true;hand.item=51;
            hand.wrist=hand.palm={x,0,0};hand.weapons=1;
            const V end{float(x+.78f*std::cos(angle)),float(.78f*std::sin(angle)),0};
            hand.weapon[0]={hand.wrist,end,.003f,.78001f,false,{0,0,.013f}};return result;
        };
        auto first=blade(1,-.080f,1.5707963f),second=blade(2,-.080f+distance,1.5707963f);
        auto wall=scene(first.time);Resolver resolver;resolver.step(first,wall);wall->time=second.time;
        const auto adjusted=resolver.step(second,wall);
        check(adjusted.valid[1]&&second.hand[1].weapon[0].b.x+adjusted.translation[1].x<=-.0029f,
              "fast flat blade cannot cross a thin wall between two clear endpoint poses");
        first=blade(1,0,-.56f);second=blade(2,0,.56f);
        auto post=std::make_shared<contact_scene::Surface>();post->id=32;post->form=contact_scene::Form::Capsule;
        post->a={.757f,0,-.06f};post->b={.757f,0,.06f};post->radius=.005f;
        wall->surfaces={post};
        check(!clearGripPath(first,second,*wall,nullptr,true,true),"rotation about wrist sees a post outside the endpoint chord");
        post->a.x=post->b.x=.83f;
        check(clearGripPath(first,second,*wall,nullptr,true,true),"rotation beyond the physical tip remains clear");
    }
}
static void checkQuietHiltPressure(){
    for(int approach=0;approach<8;++approach){
        const float angle=.35f*approach;const V inward{std::cos(angle),std::sin(angle),0},along{-inward.y,inward.x,0};
        Resolver solver;contact_feedback::BatchGate feedback;V settled{};
        auto world=scene(1);world->surfaces.clear();
        for(int tick=0;tick<240;++tick){
            Frame f;f.time=1000000000ull+tick*10000000ull;f.tick=tick+1;f.epoch=1;f.hands=f.sheathedHilt=true;
            const V center{.0015f*std::sin(tick*.14f),.001f*std::cos(tick*.19f),0};
            f.hilt={add(center,{0,0,-.09f}),add(center,{0,0,.09f}),.014f};
            auto &h=f.hand[0];h.valid=true;
            const float depth=tick<90?.065f-tick*.00078f:-.0052f;
            h.palm=h.wrist=add(center,add(mul(inward,depth),mul(along,.00023f*std::sin(tick*.65f))));
            h.shape.addPad(mul(along,-.007f),.010f);h.shape.addPad(mul(along,.007f),.010f);h.shape.addPad(mul(inward,.012f),.009f);
            world->time=f.time;const auto output=solver.step(f,world);
            check(output.valid[0],"tracked palm always placed around moving hilt");
            const V shown=sub(add(h.palm,output.translation[0]),center);const auto &touch=output.contact[0];
            const auto pulse=feedback.stepAt(f.time,1,true,true,touch.contacts,touch.count);
            if(tick==90)settled=shown;
            if(tick>90)check(length(sub(shown,settled))<.0005f&&contact_constraints::dot(shown,inward)>0&&
                !pulse.milliseconds&&feedback.scrape<.001f,"resting pads stay on the same side of the moving grip without buzzing");
        }
    }
}
static void checkPosedWorldHand(){
    for(const auto kind:{Kind::World,Kind::Player}){
        Frame f=frame(1);f.weapons=false;f.hand[1].valid=false;
        auto &hand=f.hand[0];hand.radius=.112f;
        hand.wrist=hand.palm={-.18f,0,0};
        const auto pose=[&](float tipX,float tipY){
            hand.shape={};hand.shape.addPad({},.025f);
            hand.shape.addPad({tipX,tipY,0},.012f,0);
        };
        pose(0,.092f);
        auto wall=scene(f.time,kind);Resolver solver;contact_feedback::BatchGate motor;
        const auto tick=[&](){
            ++f.tick;f.time+=20000000;wall->time=f.time;
            const auto out=solver.step(f,wall);
            check(out.valid[0],"posed hand keeps a valid constrained pose");
            const auto &result=out.contact[0];
            const auto pulse=motor.step(f.time/1000000,f.epoch,true,true,result.contacts,result.count);
            return std::pair<Result,contact_feedback::Pulse>{result,pulse};
        };
        tick();tick();hand.wrist.x=hand.palm.x=-.074f;
        const auto parallel=tick();
        check(!parallel.first.count&&length(parallel.first.translation)<.0001f&&!parallel.second.amplitude,
              "edge-on hand clears a plane that intersects only its bind envelope");
        pose(.089f,0);
        const auto entry=tick();
        check(entry.first.count==1&&std::fabs(entry.first.translation.x+.028f)<.0001f&&
              contact_feedback::approachSpeed(entry.first.contacts[0])>4.4f&&entry.second.amplitude>0,
              "rotating fingertip hits the face at the skin with a stationary wrist");
        for(int i=0;i<35;++i){
            const auto rest=tick();
            check(rest.first.count==1&&std::fabs(rest.first.translation.x+.028f)<.0001f&&!rest.second.amplitude,
                  "resting finger stays on its original side without rumbling");
        }
        bool drag=false;
        for(int i=1;i<=30;++i){
            pose(.089f,.025f*std::sin(i*.4f));
            const auto slide=tick();
            check(slide.first.count==1&&std::fabs(slide.first.translation.x+.028f)<.0001f,
                  "finger slides along the face at constant normal clearance");
            const auto &c=slide.first.contacts[0];
            check(contact_feedback::approachSpeed(c)<.0001f,"sliding finger never generates a new impact");
            check(!slide.second.amplitude,"drag stays on the continuous haptic channel");
            drag|=motor.scrape>0&&contact_feedback::slidingSpeed(c)>.1f;
        }
        check(drag,"actual fingertip sliding produces hand drag while wrist stays still");
        pose(0,.092f);const auto release=tick();
        check(!release.first.count&&length(release.first.translation)<.0001f&&!release.second.amplitude,
              "retracting the fingers releases the wall or body");
    }
    std::puts("Posed hand against scenery and body: edge-on clearance, fingertip impact, quiet rest, drag and release PASS");
}
static void checkFingerLinks(){
    const uint64_t time=1000000000;
    auto world=scene(time);world->surfaces.clear();
    auto rail=std::make_shared<contact_scene::Surface>();
    rail->form=contact_scene::Form::Capsule;rail->kind=Kind::World;rail->id=37;
    rail->a={0,0,-.2f};rail->b={0,0,.2f};rail->radius=.002f;world->surfaces.push_back(rail);
    contact_scene::QueryContext context{world.get(),1,time,true,false};
    contact_scene::HandShape shape;
    shape.addPad({-.045f,0,0},.009f);shape.addPad({.045f,0,0},.009f,0);
    context.setWorldHand(&shape,&shape);
    const auto cross=[&](float from,float to){
        const Point a{{0,from,0},.106f,Part::Hand},b{{0,to,0},.106f,Part::Hand};
        const contact_constraints::Sweep path{a.position,b.position,b.radius,Part::Hand,time-11000000,time,&a,&b};
        contact_constraints::Hit hit;
        check(contact_scene::query(&context,&path,1,&hit),"thin rail query is complete");
        return hit;
    };
    for(float span:{.018f,.29f}){
        const auto hit=cross(-span,span);
        check(hit.touching&&hit.surface==37&&hit.normal.y<-.90f&&hit.fraction<.5f,
              "thin rail catches the bone between the finger joints at either speed");
        shape.pads[1].parent=-1;
        check(!cross(-span,span).touching,"real opening between separate fingers clears the same rail");
        shape.pads[1].parent=0;
    }
    // The same posed fingers also approach the crossguard of a sheathed katana.
    contact_scene::HandObstacle guard{};
    guard.a=rail->a;guard.b=rail->b;guard.radius=rail->radius;guard.id=hiltSurface;guard.sheathHardware=true;
    world->surfaces.clear();context.heldBlade=&guard;context.bladeCount=1;
    context.handShape=context.priorShape=&shape;context.shapeOnlyOnSheath=true;
    check(cross(-.09f,.09f).surface==hiltSurface,"finger bone between joint pads catches equipped hilt");
    shape.pads[1].parent=-1;
    check(!cross(-.09f,.09f).touching,"open space between fingertips clears sheathed hardware");
    std::puts("Finger links at narrow edges: slow and fast crossing caught, open gap passes PASS");
}
static void checkTwoHandSkin(){
    for(unsigned holder : {0u,1u})for(unsigned leading : {0u,1u})for(bool curled : {false,true}){
        Resolver resolver;
        auto f=frame(1);f.support=true;f.playerBlade=true;f.holder=holder;
        auto &grip=f.hand[holder];grip.item=17;grip.weapons=1;
        const float target=curled?-.031f:-.040f;
        for(unsigned k=0;k<26;++k){
            const float push=std::clamp(std::min(k/4.f,(24.f-k)/4.f),0.f,1.f);
            for(unsigned i=0;i<2;++i){
                auto &h=f.hand[i];
                h.palm=h.wrist={-.16f+push*(.16f+target)-(i==leading?0.f:.05f),.16f*i,0};
                h.radius=.042f;h.shape={};
                h.shape.addPad({-.008f,0,0},.017f);
                h.shape.addPad({i==leading&&!curled?.054f:.006f,0,0},.010f,0);
                h.reach={sub(V{-.29f,.16f*i,0},h.wrist),.285f};
            }
            grip.weapon[0]={add(grip.wrist,{-.028f,0,0}),add(grip.wrist,{-.028f,0,.45f}),.009f};
            auto out=resolver.step(f,scene(f.time));
            check(out.valid[0]&&out.valid[1],"posed joined grip stays valid");
            check(length(sub(out.translation[0],out.translation[1]))<1e-6f,"both hands keep their item relationship");
            for(unsigned i=0;i<2;++i){
                const auto &h=f.hand[i];
                check(length(sub(out.translation[i],h.reach.center))<=h.reach.radius+.0001f,"joined arm remains reachable");
                for(unsigned j=0;j<h.shape.count;++j){
                    const auto &p=h.shape.pads[j];
                    check(h.palm.x+out.translation[i].x+p.offset.x+p.radius<=.00001f,"posed support and lead fingertips stay outside the wall");
                }
            }
            if(curled||k>=24)check(length(out.translation[0])<1e-6f,"clear grip and pullback avoid a phantom ball");
            if(k>=4&&k<=20&&!curled)check(std::abs(out.translation[0].x+.025f)<.0015f,"shared contact lies on the measured skin");
            ++f.tick;f.time+=13888889;
        }
        f.support=false;auto out=resolver.step(f,scene(f.time));
        check(out.valid[0]&&out.valid[1]&&!out.contact[holder].count,"letting go drops joined contact");
    }
}
static void checkQuietPalmWhenUnrelatedFingerCurls(){
    auto empty=scene(1000000000);empty->surfaces.clear();
    for(unsigned heading=0;heading<12;++heading){
        const float angle=heading*.5235988f;const V normal{std::cos(angle),std::sin(angle),0};
        Resolver stationary,articulated;
        for(int tick=0;tick<180;++tick){
            const float press=std::clamp(float(tick-8)/35,0.f,1.f);
            Frame f;f.epoch=1;f.tick=tick+1;f.time=1000000000ull+11111111ull*tick;f.hands=f.touchHands=true;
            auto &held=f.hand[1];held.valid=held.fixedGrip=true;held.radius=.12f;
            held.shape.addPad({},.024f);held.shape.addPad({0,0,.029f},.018f,0);
            held.shape.addPad({.023f,0,.058f},.011f,1);held.shape.addPad({.039f,0,.089f},.008f,2);
            auto &free=f.hand[0];free.valid=true;free.palm=free.wrist=mul(normal,.100f-.088f*press);
            free.radius=.055f;free.shape.addPad({},.012f);
            empty->time=f.time;
            const auto before=stationary.step(f,empty);
            const float curl=tick>55?.8f*std::sin((tick-55)*.35f):0.f;
            held.shape.pads[3].offset={.039f*std::cos(curl),.039f*std::sin(curl),.089f};
            const auto after=articulated.step(f,empty);
            check(before.valid[0]&&after.valid[0],"resting palm remains valid");
            if(tick>55)check(before.contact[0].count&&after.contact[0].count,"the same heel stays in contact");
            check(length(sub(before.translation[0],after.translation[0]))<.0005f,
                  "curling a distant finger cannot drag a second hand touching the unmoving heel");
        }
    }
}
static void checkAsymmetricGrasp(){
    // Wrist, heel, knuckle and distal joint of each captured adult hand.
    const contact_scene::HandShape::Pad pads[2][4]={{
        {{0.029419f,-0.020264f,0.086334f},0.02400f,-1},
        {{0.004964f,-0.018585f,0.041872f},0.01900f,0},
        {{-0.030029f,0.007568f,0.012172f},0.01250f,1},
        {{-0.003540f,0.028320f,-0.022660f},0.00950f,2},
    },
    {
        {{0.001953f,-0.004639f,0.093316f},0.02400f,-1},
        {{0.009741f,0.006943f,0.044549f},0.01900f,0},
        {{-0.010132f,0.033936f,0.002200f},0.01250f,1},
        {{-0.013184f,-0.001953f,-0.034652f},0.00950f,2},
    }};
    auto world=scene(1000000000ull);world->surfaces.clear();
    Resolver resolver;Frame f;f.hands=f.touchHands=true;f.epoch=1;f.time=1000000000;
    for(unsigned k=0;k<220;++k){
        const float press=std::clamp((k-10.f)/54.f,0.f,1.f)*(1.f-std::clamp((k-145.f)/52.f,0.f,1.f));
        const float slide=.042f*std::clamp((k-85.f)/20.f,0.f,1.f)*std::clamp((145.f-k)/20.f,0.f,1.f);
        for(int h=0;h<2;++h){
            auto &hand=f.hand[h];hand.valid=true;hand.palm=hand.wrist={(h?1.f:-1.f)*(.18f-.201f*press),h?slide:0.f,0};
            hand.radius=.11345f;hand.shape={};for(const auto &p:pads[h])hand.shape.addPad(p.offset,p.radius,p.parent);
        }
        ++f.tick;f.time+=11111111;world->time=f.time;auto out=resolver.step(f,world);
        check(out.valid[0]&&out.valid[1],"crossed asymmetric hand input keeps a valid displayed pose");
        const V l=add(f.hand[0].palm,out.translation[0]),r=add(f.hand[1].palm,out.translation[1]);
        for(const auto &a:pads[0])for(const auto &b:pads[1]){
            const auto &pa=a.parent<0?a:pads[0][a.parent], &pb=b.parent<0?b:pads[1][b.parent];
            float u,v;
            const V separation=contact_scene::closestLinks(add(l,a.offset),add(l,pa.offset),
                add(r,b.offset),add(r,pb.offset),u,v);
            check(length(separation)+.00005f>=std::min(a.radius,pa.radius)+std::min(b.radius,pb.radius),
                  "sliding and withdrawing never interpenetrate the two posed fingers");
        }
        if(k>204)check(length(out.translation[0])+length(out.translation[1])==0,"crossed hands return fully to their controllers");
    }
}
static void checkRapidHandAgainstScenery(){
    unsigned samples=0;
    for(uint64_t delta:{100000ull,1000000ull,7000000ull,14000000ull,34000000ull})
    for(float distance:{.12f,.38f,.65f})for(float direction:{-1.f,1.f}){
        Resolver solver;auto world=scene(1000000000ull);Frame f;f.epoch=1;f.time=world->time;
        f.hands=true;auto &h=f.hand[0];h.valid=true;h.radius=.014f;
        const float entry=-.045f*direction,target=entry+direction*distance;
        const auto place=[&](float x){
            ++f.tick;if(f.tick!=1)f.time+=delta;world->time=f.time;
            h.palm=h.wrist={x,0,0};h.reach={{-.12f*direction-x,0,0},.75f};
            auto out=solver.step(f,world);check(out.valid[0],"continuously reachable hand resolves");
            return out;
        };
        place(entry);place(entry);const auto hit=place(target);
        check((target+hit.translation[0].x)*direction<-.013f,"fast palm stays on entry side");
        check(hit.contact[0].count==1,"wall touch recorded");
        if(distance>contact_constraints::continuousTravel(delta))
            check(!hit.contact[0].contacts[0].motionKnown,"compressed pose clock cannot create a maximum-strength impact");
        const auto hold=place(target);check((target+hold.translation[0].x)*direction<-.013f,"held palm cannot phase");
        const auto left=place(entry);check(length(left.translation[0])<.0001f,"free hand releases immediately");
        ++samples;
    }
    std::printf("swept, held and released reachable palms across %u short/normal pose intervals\n",samples);
}
static void checkCurvedPalmOrbit(bool scenery){

    for(float map:{0.f,-2550.f}){
        V previous{};float maximum=0;unsigned moving=0,contacted=0;
        auto empty=scene(1);empty->surfaces.clear();empty->origin={map,map,0};
        if(scenery){
            auto trunk=std::make_shared<contact_scene::Surface>();
            trunk->id=1246;trunk->kind=Kind::World;trunk->form=contact_scene::Form::Mesh;
            std::vector<contact_scene::Triangle> triangles;
            const auto vertex=[](unsigned index,float z){
                const float a=index*6.283185307f/12;return V{.064f*std::cos(a),.064f*std::sin(a),z};
            };
            for(unsigned k=0;k<12;++k){
                const auto a=vertex(k,-.3f),b=vertex(k+1,-.3f),c=vertex(k+1,.3f),d=vertex(k,.3f);
                triangles.push_back({a,b,c});triangles.push_back({a,c,d});
            }
            check(trunk->mesh.build(triangles.data(),triangles.size()),"faceted scenery built");
            empty->surfaces.push_back(trunk);
        }
        Resolver solver;
        for(unsigned tick=0;tick<263;++tick){
            contact_runtime::Frame f;f.time=1000000000ull+tick*11000000ull;f.tick=tick+1;f.epoch=1;f.hands=true;f.sheathedHilt=!scenery;
            const V center={map,map,0};f.hilt={add(center,{0,0,-.09f}),add(center,{0,0,.09f}),.014f};
            const float angle=std::max(0,int(tick)-18)*.025f;
            const float radius=(scenery?.060f:.019f)+.080f*std::clamp(1.f-tick/18.f,0.f,1.f);
            auto &p=f.hand[0];p.valid=p.palmTracked=true;p.radius=.024f;
            p.wrist=p.palm=add(center,{radius*std::cos(angle),radius*std::sin(angle),0});
            p.shape.addPad({-.004f,0,0},.013f);p.shape.addPad({.003f,-.004f,0},.012f);
            p.shape.addPad({.002f,.007f,0},.010f,0);
            f.gripTaken[0]=!scenery&&tick>=254;
            empty->time=f.time;const auto out=solver.step(f,empty);
            if(tick<254)check(out.valid[0],"actual orbit fit stays available");
            const V current=add(p.palm,out.translation[0]);
            if(tick>24&&tick<254){
                const float step=length(sub(current,previous));maximum=std::max(maximum,step);
                if(step>.00010f)++moving;
                if(out.contact[0].count)++contacted;
            }
            if(!scenery&&tick>=254)check(length(out.translation[0])<.00001f,"claiming the hilt immediately releases visual collision");
            previous=current;
        }
        check(maximum<(scenery?.0035f:.0015f) && moving>180 && contacted>200,
              "millimetre palm movement follows the contacted surface without freezing or stepping");
        printf("%s orbit at %.0f m: %.4f cm maximum step; %u moving frames, %u contacts\n",scenery?"Trunk":"Hilt",map,100*maximum,moving,contacted);
    }
}
static void rotatingGripAtFiniteCorners(){
    const auto blade=[](float angle,uint64_t t){
        Frame f;f.epoch=1;f.tick=t;f.time=1000000000ull+11000000*t;f.weapons=f.playerBlade=true;
        auto &h=f.hand[1];h.valid=true;h.item=51;h.weapons=1;h.wrist={};
        h.weapon[0]={{},{float(.78*std::cos(angle)),float(.78*std::sin(angle)),0},.003f,.78001f,false,{0,0,.013f}};
        return f;
    };
    auto a=blade(-.56f,1),b=blade(.56f,2);
    auto world=scene(b.time);auto post=std::make_shared<contact_scene::Surface>();post->id=122;post->kind=Kind::World;
    const auto checkPaths=[&](){
        auto startA=a,endA=a;startA.time=b.time-1;endA.time=b.time;
        auto startB=b;startB.time=b.time-1;
        const auto clear=[&](const Frame &start,const Frame &end){
            return clearGripPath(start,end,*world,nullptr,true,true,0,false,0,0,nullptr,nullptr,false,post->id,.00025f);
        };
        check(clear(startA,endA)&&clear(startB,b),"both real rounded sword endpoints are outside the finite obstruction");
        check(!clear(a,b),"a claimed former contact cannot waive a different face struck only by the rotation");
    };
    const float x=.757f,y=.012f,z=.1f;
    const contact_scene::Triangle sides[]={{{x,-y,-z},{x,y,-z},{x,y,z}},{{x,-y,-z},{x,y,z},{x,-y,z}},
        {{x,y,-z},{x+.015f,y,-z},{x+.015f,y,z}},{{x,y,-z},{x+.015f,y,z},{x,y,z}}};
    check(post->mesh.build(sides,4),"prepare corner for an angular sweep");world->surfaces={post};
    checkPaths();
    post=std::make_shared<contact_scene::Surface>();post->id=123;post->kind=Kind::World;
    post->form=contact_scene::Form::Ellipsoid;
    const V axes[3]={{.009f,0,0},{0,.012f,0},{0,0,.12f}};
    check(post->ellipsoid.prepare({x,0,0},axes),"prepare the native rounded obstruction");
    world->surfaces={post};checkPaths();
    auto outside=blade(0,1),away=blade(0,2),enter=blade(0,2);
    const auto translate=[](Frame &f,float dx){
        auto &hand=f.hand[1];hand.wrist.x+=dx;hand.weapon[0].a.x+=dx;hand.weapon[0].b.x+=dx;
    };
    translate(outside,.771f);translate(away,.81f);translate(enter,.745f);
    check(clearGripPath(outside,away,*world,nullptr,true,true,0,false,0,0,nullptr,nullptr,false,post->id,.00025f),
          "withdrawing from a native ellipsoid stays clear");
    check(!clearGripPath(outside,enter,*world,nullptr,true,true,0,false,0,0,nullptr,nullptr,false,post->id,.00025f),
          "a previously observed native ellipsoid still stops inward motion");
}

int main(){
    rotatingGripAtFiniteCorners();
    checkQuietPalmWhenUnrelatedFingerCurls();
    checkCurvedPalmOrbit(false);checkCurvedPalmOrbit(true);
    checkRapidHandAgainstScenery();
    checkAsymmetricGrasp();
    checkTwoHandSkin();
    checkPosedWorldHand();checkFingerLinks();
    {
        // The incoming wrist lies on the contact plane and 0.03 mm past the
        // stretched reach limit. The final IK accepts only the fitted target.
        const contact_constraints::ArmReach arms[]={{V{},.53f},{}};
        const contact_constraints::Plane face{{0,1,0},0.f};
        V wrist{.53003f,0,0};
        check(contact_constraints::fitReach(wrist,&face,1,arms)&&length(wrist)<=.530001f&&wrist.y>=0,
              "a sub-millimetre reach error is resolved before publishing the arm");
    }
    checkFastWallAndArc();checkQuietHiltPressure();
    checkRoundHiltScenery();
    checkReachAtMovingHilt();
    checkKnownWallInsideAnUnresolvedNeighbour();
    checkCrossingPalms();
    checkPosedPalms();
    checkStationaryTrunk();
    checkWorldArrivingAtWallEdge();
    checkWorldArrivingAbovePalm();
    checkPosedHandAgainstBlade();
    checkHoldingPalm();
    checkScrapingAcrossBladeSections();
    Group g;check(g.capsule({{0,0,0},{0,0,1},.025f}),"blade fits bounded group");
    for(unsigned i=0;i<1001;++i){const V p{.025f,0,float(i)/1000};bool covered=false;
        for(unsigned j=0;j<g.count;++j)covered|=length(sub(p,g.points[j].position))<=g.points[j].radius+1e-6f;
        check(covered,"continuous blade skin is covered between samples");}
    check(!g.capsule({{0,0,0},{0,0,3},.001f}),"over-budget shape refused, never silently truncated");
    Resolver r;auto f=frame(1);f.support=true;f.hand[1].item=10;f.hand[1].weapons=1;
    f.hand[1].weapon[0]={{-.2f,0,0},{-.2f,0,.6f},.03f};
    auto out=r.step(f,scene(f.time));check(out.valid[0]&&out.valid[1],"prime complete two-hand group");
    f.tick++;f.time+=20000000;f.hand[0].palm.x=f.hand[0].wrist.x=-.02f;
    // Support palm alone hits the wall; it must move the entire held group.
    out=r.step(f,scene(f.time));check(out.valid[0]&&out.valid[1]&&out.translation[0].x<-.025f,"support contact constrains holder too");
    check(out.translation[0].x==out.translation[1].x,"hilt relationship stays exact");
    check(out.contact[1].count==1,"holder receives accepted support contact");
    auto repeat=r.step(f,scene(f.time));check(repeat.repeated&&repeat.translation[1].x==out.translation[1].x,"second eye reuses same body solve");
    auto lost=f;lost.hand[0].valid=false;
    check(!r.step(lost,scene(lost.time)).valid[1],"tracking loss cannot reuse a joined grip even within one tick");
    f.support=false;f.tick++;f.time+=20000000;f.hand[0].palm.x=f.hand[0].wrist.x=-.2f;
    f.hand[0].elbow={-.45f,0,0};f.hand[0].elbowTracked=true;
    out=r.step(f,scene(f.time));check(out.valid[0]&&out.valid[1]&&out.translation[1].x==0,"support release ends shared group");
    f.hand[1].item=11;f.tick++;f.time+=20000000;out=r.step(f,scene(f.time));
    check(out.valid[1]&&!out.contact[1].count,"same-sized new weapon does not inherit contact episode");
    check(!r.step(f,{}).valid[1],"missing scene cannot keep a stale correction");
    auto old=scene(f.time-100000001);check(!r.step(f,old).valid[1],"stale acquisition is refused");
    auto future=scene(f.time+1);check(!r.step(f,future).valid[1],"prediction clock cannot masquerade as acquisition clock");
    f=frame(1);f.hands=false;f.hand[1].item=10;f.hand[1].weapons=1;
    f.hand[1].weapon[0]={{-.1f,0,0},{-.1f,0,.6f},.03f};r.reset();
    check(r.step(f,scene(f.time,Kind::Living)).valid[1],"weapon-only group primes");
    f.tick++;f.time+=20000000;f.hand[1].weapon[0].a.x=f.hand[1].weapon[0].b.x=.05f;
    out=r.step(f,scene(f.time,Kind::Living));check(out.valid[1]&&out.translation[1].x==0&&!out.contact[1].count,"living target never constrains weapon or creates impact");
    r.reset();f=frame(1);f.hand[1].item=10;f.hand[1].weapons=1;
    f.hand[1].weapon[0]={{-.2f,0,0},{-.2f,0,.6f},.03f};
    f.playerBlade=true;f.hand[0].palm.y=f.hand[0].wrist.y=.35f; // cross the enemy weapon clear of our own cutting edge
    check(r.step(f,scene(f.time,Kind::ActorAttachment)).valid[1],"enemy-weapon exclusion primes hands and weapon together");
    ++f.tick;f.time+=20000000;
    for(auto &hand:f.hand)hand.palm.x=hand.wrist.x=.05f;
    f.hand[1].weapon[0].a.x=f.hand[1].weapon[0].b.x=.05f;
    out=r.step(f,scene(f.time,Kind::ActorAttachment));
    for(unsigned side=0;side<2;++side)
        check(out.valid[side]&&length(out.translation[side])==0&&!out.contact[side].count,"enemy weapon creates neither physical block nor new collision rumble");
    // Cross the actual blade with a free hand while the gripping hand stays still.
    for(bool bladeWorld : {false,true}){
        r.reset();f=frame(1);f.playerBlade=true;f.weapons=bladeWorld;f.hand[1].item=44;f.hand[1].weapons=1;
        f.hand[1].weapon[0]={{-.2f,0,0},{-.2f,0,.6f},.025f};
        f.hand[0].palm=f.hand[0].wrist={-.2f,-.16f,.28f};
        f.hand[0].elbow={-.2f,-.4f,.28f};f.hand[0].elbowTracked=true;
        check(r.step(f,scene(f.time,Kind::ActorAttachment)).valid[0],"free hand beside own sword");
        f.tick++;f.time+=20000000;f.hand[0].palm.y=f.hand[0].wrist.y=.04f;
        out=r.step(f,scene(f.time,Kind::ActorAttachment));
        check(out.valid[0]&&f.hand[0].palm.y+out.translation[0].y<=-.069f,"free palm stops on near side of own blade");
        check(out.valid[1]&&length(out.translation[1])==0,"offhand cannot push the holding fist");
    }
    // The game reads grip from raw tracked hands. Contact can prevent visual
    // penetration, but the corrected wrist must never disqualify the raw grab.
    {
        Resolver resolver;auto f=frame(1);f.sheathedHilt=true;
        f.hilt={{-.2f,0,.06f},{-.2f,.2f,.06f},.014f};
        f.sheathedGuardCount=1;
        f.sheathedGuard[0]={{-.24f,0,.06f},{-.16f,0,.06f},.0044f,0,true,{0,.035f,0}};
        f.hand[1].palm=f.hand[1].wrist={.6f,.6f,.6f};
        const auto move=[&](float z,bool grab){
            ++f.tick;f.time+=10000000;f.gripTaken[0]=grab;
            f.hand[0].radius=.009f;f.hand[0].palm=f.hand[0].wrist={-.233f,.015f,z};
            return resolver.step(f,scene(f.time,Kind::Living));
        };
        for(float z:{.15f,.14f,.12f,.10f,.08f})move(z,false);
        auto closed=move(.06f,false);
        check(closed.valid[0]&&closed.translation[0].z>.008f,"measured guard stops a palm outside the thin handle");
        auto grasp=move(.06f,true);
        check(grasp.valid[0]&&length(grasp.translation[0])<.002f,"a real grab immediately owns the hilt");
    }
    for(bool onSheath:{false,true}){
        r.reset();f=frame(1);f.weapons=false;f.touchHands=true;
        f.sheathedHilt=onSheath;f.hilt={{-.2f,-.10f,.06f},{-.2f,.10f,.06f},.014f};
        f.hand[1].palm=f.hand[1].wrist={-.2f,0,onSheath?.6f:.06f};
        f.hand[0].palm=f.hand[0].wrist={-.2f,0,.24f};
        const auto advance=[&](float z,bool grip){
            ++f.tick;f.time+=14000000;f.gripTaken[0]=grip;
            f.hand[0].palm.z=f.hand[0].wrist.z=z;
            return r.step(f,scene(f.time,Kind::Living));
        };
        check(r.step(f,scene(f.time,Kind::Living)).valid[0],"outside contact primes");
        const auto touching=advance(.067f,false);
        check(touching.valid[0]&&touching.translation[0].z>.035f,"closed physical contact blocks palm at actual hilt or other hand");
        for(unsigned i=0;i<30;++i){
            const auto pressed=advance(.067f,false);
            check(pressed.valid[0]&&pressed.translation[0].z>.035f,"sustained pressure cannot leak through");
        }
        const auto grabbed=advance(.067f,true);
        check(grabbed.valid[0]&&length(grabbed.translation[0])<.001f,"first grip frame can acquire directly from obstruction");
        advance(.25f,false);advance(.24f,false);
        const auto retouch=advance(.067f,false);
        check(retouch.valid[0]&&retouch.translation[0].z>.035f,"release and reapproach reacquire surface");
        check(length(advance(.067f,true).translation[0])<.001f,"regrab uses raw path");
    }
    r.reset();f=frame(1);f.support=true;f.holder=0;
    f.hand[0].item=100;f.hand[0].weapons=1; // bow held in LEFT hand
    f.hand[0].weapon[0]={{-.2f,0,-.6f},{-.2f,0,.6f},.04f};
    f.hand[1].item=101;f.hand[1].weapons=1; // explicitly nocked arrow, not just the right palm
    f.hand[1].weapon[0]={{-.2f,.05f,0},{-.2f,.95f,0},.02f};
    Group bowGroup;check(bowGroup.append(f.hand[0],true,true)&&bowGroup.append(f.hand[1],true,true)&&bowGroup.count>32,
        "complete bow-arrow group fits bounded budget without truncation");
    out=r.step(f,scene(f.time));check(out.valid[0]&&out.valid[1],"left-held bow and attached arrow prime");
    ++f.tick;f.time+=20000000;f.hand[1].weapon[0].a.x=f.hand[1].weapon[0].b.x=.01f;
    out=r.step(f,scene(f.time));
    check(out.valid[0]&&out.valid[1]&&out.translation[0].x<-.025f&&out.translation[0].x==out.translation[1].x,
        "arrow contact moves bow and both hands as one connected group");
    check(out.contact[0].count==1&&out.contact[1].count==1,"connected contact reaches both holders");
    f.support=false;++f.tick;f.time+=20000000;
    f.hand[1].weapon[0].a.x=f.hand[1].weapon[0].b.x=-.2f;
    out=r.step(f,scene(f.time));check(out.valid[0]&&out.valid[1]&&length(out.translation[0])==0,
        "unnocking releases group and resets constraint episode");
    f.support=true;f.holder=2;++f.tick;f.time+=20000000;
    check(!r.step(f,scene(f.time)).valid[0],"invalid holder is refused");
    Exchange exchange;auto s=scene(1000000000);
    check(exchange.publish(1,s->time,s)&&exchange.read(1,s->time)==s,"publish owned completed scene");
    check(!exchange.publish(1,s->time-1,scene(s->time-1))&&exchange.read(1,s->time)==s,"late worker result cannot rewind geometry");
    check(!exchange.publish(1,s->time+1,{})&&!exchange.read(1,s->time+1),"failed acquisition removes prior scene");
    auto newer=scene(s->time+2);newer->epoch=2;check(exchange.publish(2,newer->time,newer),"new load generation publishes");
    check(!exchange.publish(1,newer->time+1,scene(newer->time+1))&&exchange.read(2,newer->time)==newer,"late old-load worker cannot replace the new world");
    check(s->surfaces.size()==1,"old readers retain their owned scene after invalidation");
    std::puts("contact runtime: owned publication, capsule coverage, two-hand coherence, epochs, clocks and living exclusion PASS");
}
