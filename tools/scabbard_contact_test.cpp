#include "../mod/src/scabbard_contact_game.h"
#include <cassert>
#include <cstdio>
using namespace scabbard_contact;
static contact_scene::Scene empty(){
    contact_scene::Scene s;s.epoch=1;s.time=1;s.complete=true;s.minimum={-4,-4,-4};s.maximum={4,4,4};return s;
}
static auto obstacle(V a,V b,float radius,Kind kind=Kind::World,unsigned arm=0){
    auto s=std::make_shared<contact_scene::Surface>();s->id=20+arm;s->form=contact_scene::Form::Capsule;
    s->a=a;s->b=b;s->radius=radius;s->kind=kind;s->attachedHandMask=arm;return s;
}
static Hit cast(contact_scene::Scene& s,Pose from,Pose to,Shape type=Shape::Case,float fromExt=0,float toExt=0,unsigned mask=1){
    contact_scene::SweptBounds inspected;Hit h;
    assert(sweep(s,Path(from,to),type,.7625f,.275f,fromExt,toExt,mask,1,inspected,h));return h;
}
static void testCarriedWalking(){
    for(unsigned hz:{72u,90u,120u}){
        auto scene=empty();
        scene.surfaces.push_back(obstacle({.10f,0,-.7f},{.10f,0,.2f},.05f,Kind::Player));
        const auto wall=obstacle({.14f,0,-.7f},{.14f,0,.2f},.025f);
        Pose from{},to=from;V root{};
        bool oldHit=false,wallHit=false;float wallX=0;
        for(unsigned i=1;i<=hz/12;++i){
            to.guard.x=2.f*float(i)/hz;
            V shifts[]={root,to.guard};
            contact_scene::SweptBounds area;Hit hit{};
            oldHit|=cast(scene,from,to).touching;
            assert(sweep(scene,Path(from,to),Shape::Case,.7625f,.275f,0,0,1,1,area,hit,false,nullptr,shifts)&&!hit.touching);
            scene.surfaces.push_back(wall);
            assert(sweep(scene,Path(from,to),Shape::Case,.7625f,.275f,0,0,1,1,area,hit,false,nullptr,shifts));
            if(hit.touching&&!wallHit){assert(hit.kind==Kind::World);wallX=from.guard.x+hit.fraction*(to.guard.x-from.guard.x);wallHit=true;}
            scene.surfaces.pop_back();root=to.guard;from=to;
        }
        assert(oldHit&&wallHit&&std::fabs(wallX-.101f)<.003f);
        // Move the hand toward the torso independently while Jin walks.
        Pose target=to;target.guard.x+=.10f;
        V shifts[]={root,add(root,{.02f,0,0})};
        contact_scene::SweptBounds area;Hit h{};
        assert(sweep(scene,Path(to,target),Shape::Case,.7625f,.275f,0,0,1,1,area,h,false,nullptr,shifts));
        assert(h.touching&&h.kind==Kind::Player&&h.point.x>root.x+.049f);
        std::printf("%u Hz: same grip travels with Jin, real wall stops at %.1f cm, hand moving into torso stops.\n",hz,100*wallX);
    }
}
static void testMovingCoverage(){
    // The worker can still be using the capture from two input ticks ago.
    // Move toward the trailing tip (and then the exposed hilt), at the pace
    // measured in the owner's run. Derive the test bounds from production.
    const avatar_rig::Owner owner{0x40000,1,655};
    for(unsigned hz:{38u,55u,72u,90u,120u})for(bool hilt:{false,true}){
        const float exposed=hilt?.72f:0.f;
        const int sign=hilt?1:-1;
        Pose from{{0,0,0},{0,float(sign),0},{1,0,0}};
        const uint64_t step=1000000000ull/hz,now=contact_control::nowNs();
        scabbard_scene_link::Snapshot snap;
        scabbard_contact_game::request(owner,now,Path(from,from),.7625f,.275f,exposed,snap);
        auto scene=empty();scene.time=now;
        assert(scabbard_scene_link::link.bounds(owner,now,scene.minimum,scene.maximum,false));
        Pose to=from;contact_scene::SweptBounds tested;Hit hit{};
        for(int i=1;i<=2;++i){
            to.guard.y+=4.3f/hz;
            assert(sweep(scene,Path(from,to),Shape::Seated,.7625f,.275f,exposed,exposed,1,
                         now+i*step,tested,hit)&&!hit.touching);
            from=to;
        }
        scene.surfaces.push_back(obstacle({0,to.guard.y+.04f,-2},{0,to.guard.y+.04f,2},.02f));
        to.guard.y+=.05f;
        assert(sweep(scene,Path(from,to),Shape::Seated,.7625f,.275f,exposed,exposed,1,now+2*step,tested,hit)&&hit.touching);
    }
}
static void testIndependentItems(){
    const auto rigBase=V{-228.986f,-3930.462f,62.7f};
    auto s=empty();s.origin=rigBase;
    Pose held{rigBase,{0,0,1},{1,0,0}};
    const float len=.72f;
    scabbard_pair::addCasing(s,held,len,5,100);
    assert(s.surfaces.size()==12);
    Pose blade=held;blade.guard=add(rigBase,{-.25f,0,-.3f});blade.out={0,1,0};
    Pose beyond=blade;beyond.guard.x+=.5f;
    contact_scene::SweptBounds area;
    for(unsigned hz:{72u,90u,120u}){
        float entry=-1;
        const Path motion(blade,beyond);
        for(unsigned i=0;i<hz;++i){
            Hit stop{};
            assert(sweep(s,Path(motion.at(float(i)/hz),motion.at(float(i+1)/hz)),Shape::Loose,len,.275f,0,0,0,100,area,stop,true));
            if(stop.touching){entry=(i+stop.fraction)/hz;break;}
        }
        assert(entry>.39f&&entry<.5f);
    }
    // Incoming independent steel in a different visual/physical basis.
    contact_runtime::Hand right{};right.weapons=1;
    right.weapon[0]={add(rigBase,{0,-.15f,-.35f}),add(rigBase,{0,.15f,-.35f}),.003f};
    right.weapon[0].halfWidth={0,0,.013f};
    auto reverse=empty();reverse.origin=rigBase;
    Pose input=held;input.guard.x+=.2f;
    scabbard_pair::addSteel(reverse,right,held,input,5,100);
    Pose target=input;target.guard.x+=.3f;Pose start=input;start.guard.x-=.3f;
    const auto hit=cast(reverse,start,target);
    assert(hit.touching&&hit.fraction>.43f&&hit.fraction<.5f);
    assert(!cast(s,blade,beyond,Shape::Loose).touching); // ordinary loose-blade query still excludes body parts
    auto after=empty();after.origin=rigBase;
    scabbard_pair::addCasing(after,held,len,6,200,&s);
    assert(!after.surfaces[0]->bodyHistory);
    after=empty();after.origin=rigBase;
    scabbard_pair::addCasing(after,held,len,5,200,&s);
    assert(after.surfaces[0]->bodyHistory&&after.surfaces[0]->bodyPreviousTime==100);
}
static void testCasingContactAudio(){
    scabbard_contact_game::CasingSound audio;
    contact_feedback::ImpactSound event{};
    Pose p{},moved=p;moved.guard.x+=.035f;
    Hit h{};h.surface=55;h.kind=Kind::World;h.sound=contact_material::Kind::Stone;
    h.normal={-1,0,0};h.point={1.2f,.5f,-.3f};h.touching=true;
    audio.sample(9,10000000,p,p,{},false,event);
    audio.sample(9,20000000,moved,p,h,true,event);
    assert(event.scabbard&&event.surface==55&&event.material==h.sound);
    assert(std::fabs(event.speed-3.5f)<.001f&&length(sub(event.position,h.point))<.00001f);
    audio.sample(9,30000000,moved,p,h,true,event);
    assert(!event.surface); // Keeping pressure on a blocked case cannot retrigger.
    audio.sample(10,40000000,moved,p,h,true,event);
    assert(!event.surface); // A fresh grip cannot inherit the last grip's speed.
}
static void testPairedContactAudio(){
    // Production native snapshots have a motion entry for every obstacle. A
    // geometry-only scene silently treats every collider as stationary.
    const uint64_t startTime=1000000000ull,interval=10000000ull,serial=44;
    auto mixed=[](){
        auto s=empty();s.surfaces.push_back(obstacle({3,0,0},{3,0,.1f},.02f));
        s.motion.push_back(contact_motion::Sample::stationary());return s;
    };
    Pose rail{};Pose start=rail,end=rail;start.guard.x=-.085f;end.guard.x=.02f;
    contact_runtime::Hand hand{};hand.valid=hand.palmTracked=true;
    hand.palm={0,0,-.35f};hand.shape.count=1;hand.shape.pads[0]={{},.025f,-1};
    contact_runtime::Hand sword{};sword.weapons=1;
    sword.weapon[0]={{0,-.04f,-.35f},{0,.04f,-.35f},.003f};
    for(bool palm:{false,true}){
        auto old=mixed(),scene=mixed();
        if(palm){
            scabbard_pair::addFreeHand(old,hand,rail,rail,serial,startTime);
            scabbard_pair::addFreeHand(scene,hand,rail,rail,serial,startTime+interval,&old);
        }else{
            scabbard_pair::addSteel(old,sword,rail,rail,serial,startTime);
            scabbard_pair::addSteel(scene,sword,rail,rail,serial,startTime+interval,&old);
        }
        const auto h=cast(scene,start,end);
        assert(h.touching && h.motionKnown && length(h.surfaceVelocity)<.0001f);
        scabbard_contact_game::CasingSound audio;contact_feedback::ImpactSound out;
        audio.sample(serial,startTime,start,start,{},false,out);
        audio.sample(serial,startTime+interval,end,end,h,true,out);
        assert(out.surface && out.hand==palm && out.scabbard==!palm &&
            out.material==(palm?contact_material::Kind::Wood:contact_material::Kind::Metal));
        assert(out.speed>9.f && out.position.x>-.04f && out.position.x<.04f);
    }
    auto old=mixed(),scene=mixed();
    contact_scene::QueryContext ctx{&scene,scene.epoch,scene.time,true,false};
    ctx.handMask=2;
    V p{0,0,-.35f}; Sweep incoming{add(p,{-.09f,0,0}),add(p,{.04f,0,0}),.018f,Part::Hand};
    Hit result;
    // Case publication includes the independent free palm and blade in its query mask.
    scabbard_pair::addCasing(old,rail,.7625f,serial,startTime,nullptr,3);
    scabbard_pair::addCasing(scene,rail,.7625f,serial,startTime+interval,&old,3);
    assert(contact_scene::query(&ctx,&incoming,1,&result) && result.touching && result.motionKnown);
    assert(result.sound==contact_material::Kind::Wood);
    // Translating both surfaces at the same speed is a quiet contact.
    const auto translated=scabbard_pair::stripMotion({.035f,0,0},{.035f,.1f,0},{},{0,.1f,0},interval);
    V moving{};assert(translated.velocity({.035f,.07f,.01f},moving));
    assert(length(sub(moving,{3.5f,0,0}))<.001f && contact_feedback::approachSpeed({3.5f,0,0},moving,{-1,0,0})<.001f);
}
int main(){
    testMovingCoverage();
    testCarriedWalking();
    testCasingContactAudio();
    testPairedContactAudio();
    testIndependentItems();
    auto s=empty();const Pose start{{-.4f,0,0},{0,0,1},{1,0,0}},end{{.4f,0,0},{0,0,1},{1,0,0}};
    s.surfaces={obstacle({0,-.2f,-.73f},{0,.2f,-.73f},.015f)};
    const auto mid=cast(s,start,end);assert(mid.touching&&mid.fraction>.40f&&mid.fraction<.55f);
    // Trace the swept curve of the tip across a thin post that is clear of
    // both endpoint orientations and the straight chord between them.
    Pose a{{0,0,0},{1,0,0},{0,0,1}},b=a;b.out={0,1,0};
    const Pose m=Path(a,b).at(.5f);const V tip=add(sub(m.guard,mul(m.out,.765f)),mul(cross(m.side,m.out),.041f));
    s.surfaces={obstacle(add(tip,{0,0,-.015f}),add(tip,{0,0,.015f}),.009f)};
    assert(!cast(s,a,a).touching&&!cast(s,b,b).touching);
    const auto arc=cast(s,a,b);assert(arc.touching&&arc.fraction>.35f&&arc.fraction<.65f);
    const Pose up{};
    s.surfaces={obstacle({-.2f,0,.56f},{.2f,0,.56f},.015f)};
    assert(!cast(s,up,up).touching);
    const auto rail=cast(s,up,up,Shape::Seated,0,.55f);assert(rail.touching&&rail.fraction>.4f&&rail.fraction<.65f);
    // Grabbing the mouth must stay possible while the opposite end still
    // contacts that same arm. A living NPC preserves normal combat.
    s.surfaces={obstacle({0,-.08f,-.06f},{0,.08f,-.06f},.025f,Kind::Player,1)};
    assert(!cast(s,start,end).touching);
    assert(!cast(s,start,end,Shape::Seated,0,0,3).touching); // steel encased behind the lip
    s.surfaces[0]=obstacle({0,-.08f,-.65f},{0,.08f,-.65f},.025f,Kind::Player,1);
    assert(cast(s,start,end).touching);assert(!cast(s,start,end,Shape::Loose).touching);
    s.surfaces[0]=obstacle({0,-.08f,-.65f},{0,.08f,-.65f},.025f,Kind::Living);
    assert(!cast(s,start,end).touching);
    for(V root:{V{-228.986f,-3930.462f,62.7f},V{-3986.2f,4306.3f,120.11f}}){
        auto measured=empty();measured.origin=root;
        for(int yaw=0;yaw<360;yaw+=3)for(int pitch=-60;pitch<=60;pitch+=15)for(int roll=0;roll<360;roll+=90){
            const float y=yaw*.0174532925f,p=pitch*.0174532925f;
            Pose old{add(root,{-.20f,.20f,.9f}),{cosf(y)*cosf(p),sinf(y)*cosf(p),sinf(p)},{-sinf(y),cosf(y),0}};
            old.side=scabbard_slide::rotate(old.side,old.out,roll*.0174532925f);
            Pose moved=old;moved.guard=add(old.guard,{.18f,-.08f,.15f});
            for(auto shape:{Shape::Case,Shape::Seated,Shape::Loose})
                assert(!cast(measured,old,moved,shape,0,.22f,3).touching);
        }
    }
    for(unsigned rate:{72,80,90,120}){
        s.surfaces[0]=obstacle({0,-.2f,-.73f},{0,.2f,-.73f},.015f);float first=2;
        const Path tracked(start,end);
        for(unsigned i=0;i<rate;++i){
            auto h=cast(s,tracked.at(float(i)/rate),tracked.at(float(i+1)/rate));
            if(h.touching){first=(float(i)+h.fraction)/rate;break;}
        }
        assert(std::fabs(first-mid.fraction)<.001f);
    }
    // Exercise production front door, native scene publication, real
    // resolution and stale owner. This geometry is distinct from the torso.
    const avatar_rig::Owner owner{0x20000,5,655};
    using namespace scabbard_contact_game;
    contact_control::enabled=true;contact_control::weapons=true;
    Pose shown{};float accepted=0;
    assert(!resolveHeld(owner,false,false,start,end,.7625f,.275f,0,shown,&accepted)&&shown.guard.x==start.guard.x);
    uint64_t now=contact_control::nowNs();
    contact_service::Request req{4,now,0,0x10000,owner.model,100,{}, {-200,-200,-200},{200,200,200}},claimed;
    auto &service=contact_control::service;assert(service.submit(req)&&service.begin(now,claimed));
    auto batch=std::make_shared<contact_capture::Batch>();batch->units=100;batch->originNative={};
    batch->minimumNative=req.minimum;batch->maximumNative=req.maximum;batch->complete=true;batch->status=contact_capture::Status::Ok;
    contact_capture::Shape wall;wall.id=1;wall.type=3;wall.kind=Kind::World;
    wall.terrain={{{-.04f,-2,-2},{-.04f,2,-2},{-.04f,2,2}},{{-.04f,-2,-2},{-.04f,2,2},{-.04f,-2,2}}};
    batch->shapes.push_back(wall);
    assert(service.finish(claimed,now,batch)&&service.prepare());contact_service::Service::Snapshot snapshot;
    assert(service.acquire(req,snapshot)==contact_service::Service::Access::Ready);
    auto scene=std::make_shared<contact_scene::Scene>(*snapshot.scene);scabbard_scene_link::link.publish(owner,req,snapshot,scene);
    assert(resolveHeld(owner,false,false,start,end,.7625f,.275f,0,shown));
    assert(shown.guard.x<-.019f && shown.guard.x>-.15f);
    const float atWall=shown.guard.x;Pose dragged=end;dragged.guard.z=.008f;
    assert(resolveHeld(owner,false,false,start,dragged,.7625f,.275f,0,shown));
    assert(shown.guard.x<=-.019f && std::fabs(shown.guard.z-.008f)<.002f);
    scabbard_slide::Contact loose;
    assert(sweepLoose(owner,start,end,.7625f,.275f,loose)&&loose.fraction<1);
    {
        auto withBlade=std::make_shared<contact_scene::Scene>(*scene);
        Pose rail{};contact_runtime::Hand sword{};sword.weapons=1;
        sword.weapon[0]={{-.25f,-.2f,-.35f},{-.25f,.2f,-.35f},.003f};
        sword.weapon[0].halfWidth={0,0,.012f};
        scabbard_pair::addSteel(*withBlade,sword,rail,rail,9,req.time);
        scabbard_scene_link::link.publish(owner,req,snapshot,scene,withBlade,9);
        resetHeld();
        assert(resolveHeld(owner,false,false,start,end,.7625f,.275f,0,shown,nullptr,9));
        assert(shown.guard.x>-.30f&&shown.guard.x<-.25f); // stops first at the blade, before the native wall
        resetHeld();
        assert(resolveHeld(owner,false,false,start,end,.7625f,.275f,0,shown,nullptr,10));
        assert(std::fabs(shown.guard.x-atWall)<.003f); // regrab cannot see prior grip's sword snapshot
        resetHeld();
    }
    {
        auto combined=std::make_shared<contact_scene::Scene>(*scene);
        contact_runtime::Hand palm{};palm.valid=true;palm.palm={-.25f,0,-.35f};
        palm.shape.count=2;palm.shape.pads[0]={{},.017f,-1};palm.shape.pads[1]={{0,.015f,0},.01f,0};
        Pose rail{};
        scabbard_pair::addFreeHand(*combined,palm,rail,rail,11,req.time);
        scabbard_scene_link::link.publish(owner,req,snapshot,scene,combined,11,true);
        resetHeld();
        assert(resolveHeld(owner,false,true,start,end,.7625f,.275f,0,shown,nullptr,11));
        assert(shown.guard.x<-.25f&&shown.guard.x>-.31f);
        resetHeld();
        assert(resolveHeld(owner,true,true,start,end,.7625f,.275f,0,shown,nullptr,11));
        const float whileGripping=shown.guard.x;
        resetHeld();
        assert(resolveHeld(owner,true,true,start,end,.7625f,.275f,0,shown,nullptr,12));
        assert(whileGripping>-.20f&&std::fabs(whileGripping-shown.guard.x)<.003f); // same as the unobstructed grip against this wall
        resetHeld();
    }
    // A stationary casing with a sliding hilt is a second solve in the
    // same input tick. Only the current free palm may obstruct that hilt.
    for(unsigned mode:{0u,1u,2u}){
        resetHeld();
        auto combined=std::make_shared<contact_scene::Scene>(*scene);
        contact_runtime::Hand palm{};palm.valid=palm.palmTracked=true;
        palm.palm=add(start.guard,V{0,0,.34f});palm.shape.count=1;palm.shape.pads[0]={{},.019f,-1};
        scabbard_pair::addFreeHand(*combined,palm,start,start,31,req.time);
        scabbard_scene_link::link.publish(owner,req,snapshot,scene,combined,31,true);
        const bool drawing=mode==1;
        const uint64_t serial=mode==2?32:31;
        contact_feedback::ImpactSound sound{};
        assert(resolveHeld(owner,drawing,true,start,start,.7625f,.275f,0,shown,nullptr,serial,&sound));
        const auto before=held;
        const auto audioAt=casingSound.time;
        float exposed=.145f;
        assert(resolveExposure(owner,drawing,start,shown,.7625f,.275f,exposed,nullptr,serial));
        if(!mode){
            std::printf("passive travel toward free palm: %.2f cm\n",100*exposed);std::fflush(stdout);
            assert(exposed>.02f&&exposed<.065f);
        }else assert(std::fabs(exposed-.145f)<.0001f);
        assert(held.exposed==exposed&&held.lastAttempt==before.lastAttempt&&
               held.releasing==before.releasing&&held.worldBlocked==before.worldBlocked&&
               held.playerBlocked==before.playerBlocked&&casingSound.time==audioAt);
    }
    contact_control::enabled=false;contact_control::weapons=false;
    assert(resolveHeld(owner,false,true,start,end,.7625f,.275f,0,shown)&&shown.guard.x==end.guard.x);
    assert(sweepLoose(owner,start,end,.7625f,.275f,loose)&&loose.fraction<1);
    auto nextOwner=owner;++nextOwner.epoch;
    assert(!sweepLoose(nextOwner,start,end,.7625f,.275f,loose));
    contact_control::enabled=true;contact_control::weapons=true;
    // Walking through a missing contact publication can leave a large gap to
    // the tracked grip. Recover gradually through real sweeps at each rate.
    for(unsigned hz:{36u,45u,60u,72u,80u,90u,120u,144u}){
        resetHeld();const uint64_t step=1000000000ull/hz;
        uint64_t time=std::max(now+step,contact_control::nowNs());
        auto capture=[&]{
            req.time=time;assert(service.submit(req)&&service.begin(time,claimed));
            assert(service.finish(claimed,time,batch)&&service.prepare());
            assert(service.acquire(req,snapshot)==contact_service::Service::Access::Ready);
            scabbard_scene_link::link.publish(owner,req,snapshot,snapshot.scene);
        };
        auto solve=[&](const Pose& target){return resolveHeld(owner,false,false,start,target,.7625f,.275f,0,shown,nullptr,0,nullptr,time);};
        // Move alongside the wall, then into it for the blocked control.
        service.submit({});++req.epoch;solve(start);capture();assert(solve(start));
        service.submit({});++req.epoch;
        Pose walk=start;
        for(unsigned i=0;i<hz/12;++i){
            time+=step;walk.guard.y+=3.f/hz;assert(!solve(walk));assert(shown.guard.y==start.guard.y);
        }
        time+=step;capture();assert(solve(walk));
        assert(shown.guard.y>start.guard.y && shown.guard.y<walk.guard.y-.05f);
        for(unsigned i=0;i<hz/2;++i){time+=step;capture();assert(solve(walk));}
        assert(std::fabs(shown.guard.y-walk.guard.y)<.001f);
        walk.guard.x=end.guard.x;time+=step;capture();assert(solve(walk));
        const float touched=shown.guard.x;assert(touched<-.019f && touched>-.15f);
        service.submit({});++req.epoch;time+=step;
        assert(!solve(walk)&&shown.guard.x==touched);
        time+=step;capture();assert(solve(walk)&&shown.guard.x<-.019f);
        // Real stick locomotion moves both the case and the player root.
        // The hand can catch its root as soon as real coverage returns.
        resetHeld();service.submit({});++req.epoch;time+=step;
        V root{};walk=start;solve(start);capture();
        auto carried=[&]{return resolveHeld(owner,false,false,start,walk,.7625f,.275f,0,shown,nullptr,0,nullptr,time,&root);};
        assert(carried());service.submit({});++req.epoch;
        for(int i=0;i<3;++i){time+=step;root.y+=4.3f/hz;walk.guard.y=start.guard.y+root.y;assert(!carried());}
        time+=step;capture();assert(carried());
        const float recovered=std::fabs(shown.guard.y-walk.guard.y);
        std::printf("%u Hz: rooted recovery lag %.3f cm\n",hz,100.f*recovered);
        assert(recovered<.001f);
        // Replace the native world more than one revision ahead of the skin
        // job. Keep a recently measured independent right palm in the sweep.
        auto mixed=std::make_shared<contact_scene::Scene>(*snapshot.scene);
        auto palmFixture=obstacle({-.24f,walk.guard.y,-.6f},{-.24f,walk.guard.y,.3f},.025f,Kind::Player);
        mixed->surfaces.push_back(palmFixture);
        if(!mixed->motion.empty())mixed->motion.push_back(contact_motion::Sample::stationary());
        scabbard_scene_link::link.publish(owner,req,snapshot,mixed);
        for(int i=0;i<3;++i){time+=step;req.time=time;assert(service.submit(req)&&service.begin(time,claimed));
            assert(service.finish(claimed,time,batch)&&service.prepare());}
        walk.guard.x=end.guard.x;assert(carried());assert(shown.guard.x<-.24f&&shown.guard.x>-.33f);
        // Reproduce the metre-scale grip lag during a protracted loss of
        // collision captures. Only continuously measured player movement
        // can catch up immediately, and all of it still sweeps the world.
        for(int scenario=0;scenario<4;++scenario){
            const bool wallAhead=scenario==1,teleport=scenario==2,missingInput=scenario==3;
            resetHeld();service.submit({});++req.epoch;time+=step;
            root={};walk=start;
            req.minimum={-450,-450,-450};req.maximum={450,450,450};
            batch->minimumNative=req.minimum;batch->maximumNative=req.maximum;
            auto publishRoot=[&]{
                capture();
                auto measured=std::make_shared<contact_scene::Scene>(*snapshot.scene);
                auto addShape=[&](V bottom,V top,Kind kind){
                    measured->surfaces.push_back(obstacle(bottom,top,.04f,kind));
                    if(!measured->motion.empty())measured->motion.push_back(contact_motion::Sample::stationary());
                };
                const float y=root.y-.13f;
                addShape({start.guard.x,y,-.7f},{start.guard.x,y,.1f},Kind::Player);
                if(wallAhead)addShape({start.guard.x,.9f,-.7f},{start.guard.x,.9f,.1f},Kind::World);
                scabbard_scene_link::link.publish(owner,req,snapshot,measured,{},0,false,&root);
            };
            carried();publishRoot();assert(carried());
            service.submit({});++req.epoch;
            if(missingInput)time+=500000000ull;
            const unsigned ticks=teleport||missingInput?1:hz/2;
            for(unsigned i=0;i<ticks;++i){
                time+=step;root.y+=2.15f/ticks;walk.guard.y=root.y;
                assert(!carried());
            }
            time+=step;publishRoot();assert(carried());
            if(wallAhead)assert(shown.guard.y>.80f && shown.guard.y<.88f);
            else if(teleport||missingInput)assert(shown.guard.y<=std::min(.20001f,8.01f/hz)); // 25 ms recovery cap at <=40 Hz
            else assert(std::fabs(shown.guard.y-root.y)<.001f);
        }
        for(int drawing=0;drawing<2;++drawing)for(int release=0;release<2;++release){
            resetHeld(); service.submit({});++req.epoch;time+=step;
            V traveler{};Pose grip=start;
            auto carriedWall=[&]{return resolveHeld(owner,drawing,drawing,start,grip,.7625f,.275f,0,shown,nullptr,0,nullptr,time,&traveler);};
            auto publish=[&]{
                capture();
                auto measured=std::make_shared<contact_scene::Scene>(*snapshot.scene);
                // Torso behind the case, moving with the wearer; wall stays fixed at x=-4cm.
                auto torso=obstacle({traveler.x-.58f,traveler.y,-.68f},{traveler.x-.58f,traveler.y,.15f},.09f,Kind::Player);
                measured->surfaces.push_back(torso);
                if(!measured->motion.empty())measured->motion.push_back(contact_motion::Sample::stationary());
                scabbard_scene_link::link.publish(owner,req,snapshot,measured,{},0,false,&traveler);
            };
            carriedWall();publish();assert(carriedWall());
            grip.guard.x=.18f;time+=step;publish();assert(carriedWall());
            const float contact=shown.guard.x;assert(contact<-.04f&&held.worldBlocked);
            service.submit({});++req.epoch;
            const float tangentSpeed=2.f;const unsigned blackout=hz/2;
            for(unsigned i=0;i<blackout;++i){
                traveler.y+=tangentSpeed/hz;grip.guard.y=traveler.y;
                // In the second variant the wearer moves the hand away while capture is absent.
                if(release && i>=blackout/2)grip.guard.x=std::max(-.24f,grip.guard.x-2.f/hz);
                time+=step;assert(!carriedWall());assert(shown.guard.x==contact&&shown.guard.y==0);
            }
            for(unsigned i=0;i<hz;++i){
                const Pose prev=shown;time+=step;publish();assert(carriedWall());
                assert(shown.guard.x<=contact+.004f);
                assert(length(sub(shown.guard,prev.guard))<=8.01f/hz);
            }
            assert(std::fabs(shown.guard.y-grip.guard.y)<.003f && !held.recovering);
            if(release)assert(std::fabs(shown.guard.x-grip.guard.x)<.003f);
            else {
                // A standing normal push must stop without keeping recovery armed.
                // Current measured motion parallel to that wall must then follow the grip.
                for(unsigned j=0;j<hz/3;++j){
                    traveler.y-=1.f/hz;grip.guard.y=traveler.y;
                    time+=step;publish();assert(carriedWall());
                    assert(shown.guard.x<=contact+.004f && std::fabs(shown.guard.y-grip.guard.y)<.003f);
                    assert(!held.recovering);
                }
            }
            resetHeld();grip=start;traveler={};time+=step;publish();assert(carriedWall());
            assert(length(sub(shown.guard,start.guard))<.001f&&!held.recovering);
        }
        // A blocked palm, forearm, or object can move clear in a single
        // publication even when both tracked grips stay still on the rail.
        // Keep all new tangent travel, but never pay the stored error at once.
        for (int variant=0;variant<6;++variant){
            resetHeld();service.submit({});++req.epoch;time+=step;
            V travel{};Pose desired=start;
            const bool tandem=(variant&1)!=0,world=variant>=4;
            auto update=[&]{return resolveHeld(owner,tandem,tandem,start,desired,.7625f,.275f,0,shown,nullptr,0,nullptr,time,&travel);};
            auto publishTouch=[&](bool obstructed){
                capture();
                auto measured=std::make_shared<contact_scene::Scene>(*snapshot.scene);
                if(obstructed){
                    const float y=world?0:travel.y;
                    auto pad=obstacle({-.30f,y,-.65f},{-.30f,y,-.18f},.044f,world?Kind::World:Kind::Player,variant<2?2:0);
                    measured->surfaces.push_back(pad);
                    if(!measured->motion.empty())measured->motion.push_back(contact_motion::Sample::stationary());
                }
                scabbard_scene_link::link.publish(owner,req,snapshot,measured,{},0,false,&travel);
            };
            update();publishTouch(true);assert(update());
            desired.guard.x=-.18f;
            time+=step;publishTouch(true);assert(update());
            const float gap=desired.guard.x-shown.guard.x;
            assert(gap>.16f && gap<.20f);
            float peak=0;
            for(unsigned i=0;i<hz/3;++i){
                const auto prior=shown;
                travel.y+=1.45f/hz;desired.guard.y=travel.y;
                time+=step;publishTouch(false);assert(update());
                peak=std::max(peak,shown.guard.x-prior.guard.x);
                assert(shown.guard.x>=prior.guard.x-.00001f&&shown.guard.x<=desired.guard.x+.00001f);
                assert(std::fabs(shown.guard.y-travel.y)<.001f);
            }
            std::printf("%u Hz held release %d: stored %.1f cm, max correction %.1f cm\n",hz,variant,gap*100,peak*100);
            std::fflush(stdout);
            assert(peak<3.1f/hz && length(sub(shown.guard,desired.guard))<.001f);
        }
        // Contact close to the mouth should constrain rotation, rather than
        // moving the tracked wrist sideways. The same applies at the far tip.
        for(bool tandem:{false,true})for(bool player:{false,true})for(float lever:{.12f,.56f}){
            resetHeld();service.submit({});++req.epoch;time+=step;
            V travel{};Pose desired=start;
            auto update=[&]{return resolveHeld(owner,tandem,tandem,start,desired,.7625f,.275f,0,shown,nullptr,0,nullptr,time,&travel);};
            auto publishContact=[&](bool blocked){
                capture();
                auto measured=std::make_shared<contact_scene::Scene>(*snapshot.scene);
                if(blocked){
                    measured->surfaces.push_back(obstacle({-.482f,-.25f,-lever},{-.482f,.25f,-lever},.035f,player?Kind::Player:Kind::World));
                    if(!measured->motion.empty())measured->motion.push_back(contact_motion::Sample::stationary());
                }
                scabbard_scene_link::link.publish(owner,req,snapshot,measured,{},0,false,&travel);
            };
            update();publishContact(true);assert(update());
            desired.out={.62f,0,std::sqrt(1.f-.62f*.62f)};desired.side={desired.out.z,0,-.62f};
            time+=step;publishContact(true);assert(update());
            const auto deviation=length(sub(shown.guard,start.guard));
            if(deviation>.005f)std::fprintf(stderr,"case pivot %.2f m on %s: grip deviation %.1f cm\n",lever,player?"body":"world",100*deviation);
            assert(deviation<.005f&&Path(shown,desired).angle>.1f);
            for(unsigned i=0;i<hz/3;++i){
                const auto prior=shown;
                travel.y+=.6f/hz;desired.guard.y=travel.y;
                time+=step;publishContact(false);assert(update());
                assert(Path(prior,shown).angle<8.1f/hz);
                assert(length(sub(shown.guard,desired.guard))<.005f);
            }
            assert(Path(shown,desired).angle<.003f);
        }
        // A hand or torso can form a corner around the case. Walking must not
        // lose the root translation when both local slide projections stop.
        for(int variant=0;variant<6;++variant){
            resetHeld();service.submit({});++req.epoch;time+=step;
            V travel{};Pose desired=start;
            auto stepHeld=[&]{return resolveHeld(owner,false,true,start,desired,.7625f,.275f,0,shown,nullptr,0,nullptr,time,&travel);};
            auto publishBlock=[&]{
                capture();
                auto measured=std::make_shared<contact_scene::Scene>(*snapshot.scene);
                for(int k:{-1,1}){
                    auto pad=obstacle({travel.x-.30f,travel.y+.04f*k,-.66f},{travel.x-.30f,travel.y+.04f*k,-.12f},.046f,Kind::Player,2);
                    pad->id+=k;
                    measured->surfaces.push_back(pad);
                    if(!measured->motion.empty())measured->motion.push_back(contact_motion::Sample::stationary());
                }
                scabbard_scene_link::link.publish(owner,req,snapshot,measured,{},0,false,&travel);
            };
            stepHeld();publishBlock();assert(stepHeld());
            time+=step;desired.guard.x=-.225f;publishBlock();assert(stepHeld());
            auto contact=shown;
            float worst=0.f, maxstep=0.f,wallX=-100.f;int bodyN=0;
            for(int j=0;j<int(hz/2);++j){
                time+=step;float speed=1.3f/hz;
                if(variant<2)travel.y+=speed;else if(variant<4) travel.x-=speed;else travel.x+=speed;
                desired.guard=add(V{-.225f,0,0},travel);
                if(variant&1){float a=.22f*sinf(.06f*j);desired.out={sinf(a),0,cosf(a)};desired.side={cosf(a),0,-sinf(a)};}
                auto prior=shown;publishBlock();assert(stepHeld());
                const auto rel=sub(shown.guard,travel);
                const float diff=length(sub(rel,contact.guard));
                worst=std::max(worst,diff);maxstep=std::max(maxstep,length(sub(shown.guard,prior.guard)));
                wallX=std::max(wallX,shown.guard.x);bodyN+=int(held.playerBlocked);
            }
            if(variant<4){
                assert(bodyN>=int(hz/2)-1);
                assert(worst<((variant&1)?.025f:.008f));
                assert(maxstep<1.3f/hz+.005f);
            }else{
                assert(bodyN>0 && held.worldBlocked);
                assert(wallX<-.04f && wallX>-.12f);
            }
        }
        // Two opposing finger pads. Hold 14 cm past contact, then walk,
        // roll, rotate both hands together, move the palm along/out, or
        // slide along the casing. Repeat with the skin at 1/3 input rate.
        for (unsigned variant=0; variant<8; ++variant) {
            const bool turning=variant==2||variant==6;
            resetHeld();service.submit({});++req.epoch;time+=step;
            V travel{}; Pose desired=start;float degrees=0;V pivot{-.7f,0,0};
            auto update=[&]{return resolveHeld(owner,false,variant!=5,start,desired,.7625f,.275f,0,shown,nullptr,333,nullptr,time,&travel,false,degrees,&pivot);};
            auto publish=[&](float theta){
                capture();
                auto measured=std::make_shared<contact_scene::Scene>(*snapshot.scene);
                contact_runtime::Hand palm{};palm.valid=palm.palmTracked=true;
                palm.palm=add(travel,V{-.30f,0,-.37f});
                if(variant==3)palm.palm.y+=.017f*std::sin(theta);
                if(variant==4)palm.palm.x+=.025f*std::sin(theta);
                palm.shape.count=2;palm.shape.pads[0]={{0,-.018f,0},.033f,-1};palm.shape.pads[1]={{0,.018f,0},.033f,-1};
                if(turning){
                    palm.palm.x=-.7f+cosf(theta)*.40f;palm.palm.y=travel.y+sinf(theta)*.40f;
                    for(int k=0;k<2;++k){
                        float o=(k?1:-1)*.018f;
                        palm.shape.pads[k].offset={-sinf(theta)*o,cosf(theta)*o,0};
                    }
                }
                scabbard_pair::addFreeHand(*measured,palm,start,start,333,time);
                scabbard_scene_link::link.publish(owner,req,snapshot,snapshot.scene,measured,333,true,&travel,degrees);
            };
            update();publish(0);assert(update());
            desired.guard.x=-.206f;time+=step;publish(0);assert(update());
            const V ref=shown.guard;V old=ref;
            float peak=0,along=0,drift=0,rollLag=0;int miss=0,free=0;
            for(unsigned i=1;i<=hz;++i){
                time+=step;travel.y+=.45f/hz;travel.z+=.15f/hz;
                float theta=3.14f*i/hz;
                desired.guard=add(V{-.206f,0,0},travel);
                const float roll=turning?theta:(variant==1||variant==5?.50f*std::sin(2.f*theta):0.f);
                desired.side={cosf(roll),sinf(roll),0};
                if(variant==7)desired.guard.z+=.05f*sinf(theta*2);
                if(turning)desired.guard=add(V{-.7f+.494f*cosf(theta),.494f*sinf(theta),0},travel);
                degrees=turning?theta*57.29578f:0.f;
                pivot=add(travel,V{-.7f,0,0});if(i%3==0||variant<3)publish(theta);
                if(!update())++miss;
                if(!held.playerBlocked)++free;
                auto relative=sub(shown.guard,travel);
                if(turning){
                    float x=relative.x+.7f,y=relative.y;
                    relative.x=-.7f+x*cosf(theta)+y*sinf(theta);
                    relative.y=-x*sinf(theta)+y*cosf(theta);
                }
                peak=std::max(peak,length(sub(relative,old)));
                drift=std::max(drift,length(sub(relative,ref)));
                along=std::max(along,std::fabs(relative.z-(variant==7?.05f*sinf(theta*2):0)));
                rollLag=std::max(rollLag,Path(shown,desired).angle);
                old=relative;
            }
            assert(!miss&&!free&&along<.0015f&&rollLag<.003f);
            if(turning||variant==0)assert(drift<.001f);
            if(variant==1||variant==5)assert(peak<.14f/hz+.0002f&&drift<.008f);
            if(variant==4)assert(peak<.26f/hz+.0002f&&drift>.018f&&drift<.028f);
            if(variant==7)assert(drift>.048f&&drift<.052f);
        }
        // The hand follows the carrier and the wall does not. Walk along
        // the wall in both directions with an empty and a loaded casing.
        for(unsigned variant=0;variant<4;variant++){
            resetHeld();service.submit({});++req.epoch;time+=step;
            V travel{};Pose desired=start;
            auto update=[&]{return resolveHeld(owner,false,variant%2,start,desired,.7625f,.275f,0,shown,nullptr,333,nullptr,time,&travel);};
            auto publish=[&]{
                capture();auto measured=std::make_shared<contact_scene::Scene>(*snapshot.scene);
                auto pad=obstacle({-.6f,travel.y+.125f,travel.z-.35f},{.3f,travel.y+.125f,travel.z-.35f},.040f,Kind::Player,2);
                pad->id=scabbard_pair::casingId(333)+128;
                measured->surfaces.push_back(pad);
                if(!measured->motion.empty())measured->motion.push_back(contact_motion::Sample::stationary());
                scabbard_scene_link::link.publish(owner,req,snapshot,snapshot.scene,measured,333,true,&travel);
            };
            update();publish();assert(update());desired.guard={.108f,.18f,0};time+=step;publish();assert(update());
            for(int i=0;i<4;++i){time+=step;publish();assert(update());}
            V ref=shown.guard;V peak{};int miss=0;
            for(unsigned i=1;i<hz/2;++i){
                time+=step;travel.y+=(variant<2?1.f:-1.f)/hz;travel.z+=.3f/hz;
                desired.guard=add(V{.108f,.18f,0},travel);
                publish();if(!update())++miss;
                V d=sub(sub(shown.guard,travel),ref);
                for(int j=0;j<3;++j)peak[j]=std::max(peak[j],fabsf(d[j]));
            }
            assert(!miss&&ref.x<-.04f&&ref.y<.09f);
            assert(peak.x<.001f&&peak.y<.001f&&peak.z<.001f);
        }
        // Real 31-47 ms pose spacing. Terrain acquired before the skin job
        // can expire with a new world already ready. The other grip and the
        // measured forearm must survive the swap without freezing a frame.
        for(bool grip:{false,true}){
            resetHeld();service.submit({});++req.epoch;time+=step;
            root={};walk=start;
            auto checkHeld=[&]{return resolveHeld(owner,grip,true,start,walk,.7625f,.275f,0,shown,nullptr,7,nullptr,time,&root);};
            checkHeld();capture();assert(checkHeld());
            time+=75000000ull;req.time=time;assert(checkHeld());
            auto body=std::make_shared<contact_scene::Scene>(*snapshot.scene);
            body->surfaces.push_back(obstacle({-.28f,.0f,-.56f},{-.28f,.0f,-.38f},.045f,Kind::Player));
            if(!body->motion.empty())body->motion.push_back(contact_motion::Sample::stationary());
            scabbard_scene_link::link.publish(owner,req,snapshot,body,{},0,false,&root);
            time+=31000000ull;
            req.time=time;assert(service.submit(req)&&service.begin(time,claimed));
            assert(service.finish(claimed,time,batch)&&service.prepare());
            root.y=.137f;walk.guard.y=root.y;
            assert(checkHeld()&&std::fabs(shown.guard.y-root.y)<.001f);
            time+=31000000ull;
            walk.out={-.48f,0,std::sqrt(1.f-.48f*.48f)};
            walk.side={walk.out.z,0,.48f};
            assert(checkHeld()&&held.playerBlocked);
            const float offset=length(sub(shown.guard,walk.guard));
            std::printf("seated hilt %d: offset at forearm %.2f cm, limited rotation %.3f rad\n",grip,offset*100,Path(start,shown).angle);
            assert(offset<.025f&&Path(start,shown).angle<.30f);
            // Stale player geometry is not granted a fresh timestamp by the merge.
            time+=40000000ull;assert(!checkHeld());
        }
        // An engine stall can skip all solver calls. No failed query occurs
        // between the two fresh worlds to mark the missing 531 ms.
        resetHeld();time+=step;walk=start;root={};carried();capture();assert(carried());
        time+=531000000ull;walk.guard.y+=.344f;
        carried(); // renew demand on a worker that also stopped during the stall
        capture();assert(carried());
        assert(shown.guard.y<walk.guard.y-.10f);
        for(unsigned i=0;i<hz/2;++i){time+=step;capture();assert(carried());}
        assert(std::fabs(shown.guard.y-walk.guard.y)<.001f);
        // Keep native pose jobs running through a stalled input tick as the
        // second control. The first returning solve has a fresh scene already.
        resetHeld();time+=step;walk=start;root={};carried();capture();assert(carried());
        const uint64_t resume=time+531000000ull;
        while(time+step<resume){
            time+=step;
            scabbard_scene_link::Snapshot unused;
            request(owner,time,Path(walk,walk),.7625f,.275f,0,unused);
            capture();
        }
        time=resume;walk.guard.y+=.344f;capture();assert(carried());
        assert(shown.guard.y>start.guard.y && shown.guard.y<walk.guard.y-.10f);
        // Each rate gets a monotonically increasing native request clock.
        now=time;
    }
    contact_control::enabled=false;contact_control::weapons=false;
    std::printf("PASS: native case/steel contact, arcs, hilt emergence, forearm grip exemption, free sword, rates, scene ownership and wall drag (%.3f m)\n",atWall);
}
