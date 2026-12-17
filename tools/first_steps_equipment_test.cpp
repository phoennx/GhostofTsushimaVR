#include "../mod/src/first_steps_props.h"
#include <cstdio>
#include <cstdlib>
using namespace first_steps;
static unsigned checks=0;
static void test(bool ok,const char* message){++checks;if(!ok){std::fprintf(stderr,"FAIL %s\n",message);std::exit(1);}}
struct Replay {
    State room;Sample input{};std::uint64_t now=1000;
    Replay(){room.active=true;for(auto &h:input.h)h.valid=true;}
    void page(Lesson l){room.page(l);advance();}
    void advance(unsigned ms=11){now+=ms;room.tick(true,true,true,input,now);}
    void wait(unsigned count){while(count--)advance();}
    Point hilt() const {return room.gear.alongRail(.11f);}
    Point out(Point from,float cm)const{return add(from,mul(room.gear.rail(),.01f*cm));}
};
// Run the same poses through the normal adult gameplay classifiers independently.
// The calibrated fixture's guard-to-tip axis is +Y in OpenXR, regardless of gaze.
static void verifyGameplaySwordStrokes(){
    enum class Path {WristCut,SlowCut,TipFirst,TowardsPanel,ReleasedTrigger,MoveHeadAndHands};
    for(int hz:{72,90,120})for(auto path:{Path::WristCut,Path::SlowCut,Path::TipFirst,Path::TowardsPanel,Path::ReleasedTrigger,Path::MoveHeadAndHands}){
        const bool light=path==Path::WristCut||path==Path::MoveHeadAndHands;
        const auto lesson=light?Lesson::Swing:path==Path::SlowCut?Lesson::Heavy:Lesson::Thrust;
        const int expectedKind=light?0:lesson==Lesson::Heavy?1:2;
        const bool shouldPass=path==Path::WristCut||path==Path::TipFirst||path==Path::ReleasedTrigger;
        State room;Sample s{};room.active=true;room.page(lesson);room.gear.capturedSword=true;
        for(auto& h:s.h)h.valid=true;
        atk::Cfg config;config.minSpeed=1.8f;config.minTravelCm=14.f;
        atk::Intent attack;heavy_thrust::Detector stab;std::uint64_t nativeAt=0,practiceAt=0;
        for(int tick=0;tick<1.18f*hz;++tick){
            const float seconds=float(tick)/hz;
            const auto now=1000u+unsigned(std::lround(1000.*tick/hz));
            auto& h=s.h[1];s.h[0].p={-.2f,-.2f,0};h.p={.1f,-.2f,-.2f};h.grip=tick>0;
            h.trigger=!light&&tick>1&&(path!=Path::ReleasedTrigger||seconds<.6f);
            const float travel=std::clamp((seconds-.68f)/(path==Path::SlowCut?.36f:.08f),0.f,1.f);
            if(path==Path::WristCut){
                const float angle=1.9f*travel;
                h.rotation={0,std::sin(angle*.5f),0,std::cos(angle*.5f)};
            }else if(path==Path::SlowCut)h.p.x+=.23f*travel;
            else if(path==Path::TowardsPanel)h.p.z-=.27f*travel;
            else if(path==Path::MoveHeadAndHands)s.head={.4f*travel,0,-.2f*travel};
            else h.p.y+=.27f*travel;
            const Point hmd=s.head;
            const Point absoluteLeft=add(hmd,s.h[0].p),absoluteRight=add(hmd,h.p);
            float head[3],left[3],right[3],rotation[]={h.rotation.x,h.rotation.y,h.rotation.z,h.rotation.w};
            copy(head,hmd);copy(left,absoluteLeft);copy(right,absoluteRight);
            const atk::V3 hands[]={atk::relativeGrip(left,head),atk::relativeGrip(right,head)};
            // In gameplay the blade comes from the rendered guard and tip in world
            // space, then is projected into right/forward/up around the player.
            const auto nativeStab=stab.step(now,hands[1],{0,0,1},true,attack.charge==2);
            const auto native=attack.step(now,atk::relativeTip(right,rotation,head,33),hands,false,h.trigger?1.f:0.f,config,true,nativeStab.thrust);
            if(!nativeAt&&(native&atk::E_SWING)&&attack.strikeKind()==expectedKind)nativeAt=now;
            room.tick(true,true,true,s,now);
            if(!practiceAt&&room.success)practiceAt=now;
        }
        const bool agrees=practiceAt==nativeAt&&(nativeAt!=0)==shouldPass;
        if(!agrees)std::fprintf(stderr,"sword replay %u at %d Hz, native %llu practice %llu expected success %d\n",
                                unsigned(path),hz,(unsigned long long)nativeAt,(unsigned long long)practiceAt,int(shouldPass));
        test(agrees,"practice agrees with the gameplay recognizer on the exact stroke frame");
    }
}

int main(){
    verifyGameplaySwordStrokes();
    {
        Replay r;r.page(Lesson::Arrow);auto &g=r.room.gear;auto &left=r.input.h[0],&right=r.input.h[1];
        const bowprop::Ax axes{{0,1,0},{1,0,0},{-7.1f,3.5f,-3.9f},1,true};
        g.bowAxes(axes,-65,-10,-30);g.archery.bowSt=bow::B_HELD;
        left.aimValid=true;left.aimRotation={0,.38268343f,0,.92387953f};
        left.rotation={.5f,-.5f,.5f,.5f};left.p={-.24f,-.13f,-.41f};
        left.grip=right.grip=true;
        // Construct Jin's 639 pose in centimetres, using the native projection axes
        // and a turn about its captured socket. Compare the final mesh vertices.
        float f[3],u[3],p[3];copy(f,rotate(left.aim(),{0,0,-1}));copy(u,rotate(left.aim(),{0,1,0}));
        copy(p,mul(left.p,100));bowprop::A base{},trim{};
        test(bowprop::aimPose(axes,f,u,p,base),"native bow has a valid attachment");
        bowprop::rotXYZ(-65,-10,-30,trim.R);
        for(int i=0;i<3;++i)trim.t[i]=axes.grip[i]-bowprop::dot(trim.R+3*i,axes.grip);
        const bowprop::A native=bowprop::mul(base,trim);
        const auto nativePoint=[&](Point cm){
            bowprop::A local{};copy(local.t,cm);return mul(point(bowprop::mul(native,local).t),.01f);
        };
        auto scene=first_steps_props::build(r.room,r.input,r.now);
        const Point negativeTip=scene.items[3].a,positiveTip=scene.items[7].a;
        test(distance(negativeTip,nativePoint({-22.27f,-.04f,-73.42f}))<.0001f&&
             distance(positiveTip,nativePoint({-22.28f,-.04f,73.42f}))<.0001f,
             "both displayed string tips match the game's measured rest skeleton in the calibrated bow frame");
        test(std::fabs(dot(unit(subtract(positiveTip,negativeTip)),rotate(left.aim(),g.bowUp)))<.001f,
             "visual limb and native nocking-height axis remain distinct");
        test(distance(scene.items[8].a,nativePoint({.57f,0,-8}))<.0001f,"bow handle follows measured left-hand socket offset");
        const Point face=rotate(left.aim(),g.bowForward);
        g.archery.arrow=bow::A_NOCKED;g.archery.restD=.16f;g.archery.gripWas[0]=g.archery.gripWas[1]=true;
        for(float front:{.2f,-.02f}){
            right.p=add(left.p,mul(face,front));r.advance();
            test(dot(point(g.bowAim.direction),face)>.9999f,"nocked hands too close or crossed in front cannot flip the bow");
        }
        const Point draw=unit(add(face,mul(rotate(left.aim(),g.bowUp),.6f)));
        right.p=subtract(left.p,mul(draw,.50f));r.advance();
        test(dot(point(g.bowAim.direction),draw)<.999f&&dot(point(g.bowAim.direction),face)>.9f,
             "first nocked turn uses the game's weighted aim");
        r.wait(55);scene=first_steps_props::build(r.room,r.input,r.now);
        test(dot(unit(subtract(scene.items[9].b,scene.items[9].a)),draw)>.9999f,
             "shaft follows weighted draw after settling");
        test(distance(scene.items[3].b,scene.items[7].b)<.00001f&&distance(scene.items[3].b,scene.items[9].a)<.00001f,
             "both strings and the nocked arrow share the native seat");
        const Point beforeRelease=point(g.bowAim.direction);
        right.p=add(right.p,{.35f,0,0});right.grip=false;r.advance();
        test(g.flight.item==Item::Arrow&&dot(unit(g.flight.velocity),beforeRelease)>.9999f,
             "release keeps the last visible weighted arrow heading");
    }
    for(float world:{.5f,1.f,2.f})for(float height:{-.13f,0.f,.18f})for(bool help:{false,true}){
        Replay r;r.room.gear.worldScale=world;r.room.gear.eyeOffset=height;r.room.gear.katana.needSheathHand=help;
        r.page(Lesson::Draw);auto &h=r.input.h[1];auto &left=r.input.h[0];auto &g=r.room.gear;
        h.p={.3f,-.1f,-.3f};h.squeeze=.55f;r.advance();test(!g.blade.onHilt,"held outside cannot grab");
        left.squeeze=1;left.p=g.alongRail(.11f);r.advance();
        test(!g.blade.onHilt&&!r.room.success,"left hand cannot take blade");
        h.p=r.hilt();r.advance();test(!g.blade.onHilt,"held grip cannot take the hilt on entry");
        h.squeeze=.25f;r.advance();h.squeeze=.55f;r.advance();
        test(g.blade.onHilt,"fresh in-range squeeze takes the hilt");
        test(g.motor[1].ms>=120&&g.motor[1].amp==1.f,"native gameplay hilt-grab envelope");
        h.squeeze=.40f;auto base=h.p;
        if(help){h.p=r.out(base,42.f);r.advance();test(!r.room.success,"two-hand setting requires left hand at sheath");
            h.p=base;left.p=g.alongRail(g.metres(g.katana.leftAx-g.katana.guardCm));r.advance();
            test(!g.blade.onSheath,"held left grip cannot take the sheath on entry");
            left.squeeze=0;r.advance();left.squeeze=1;r.advance();test(g.blade.onSheath,"fresh sheath grab");}
        h.p=r.out(base,10.f);r.advance();test(!r.room.success,"short travel and an intermediate grip do not release the blade");
        h.valid=false;h.p=r.out(base,115);r.advance();test(!r.room.success&&g.blade.onHilt,"invalid right pose freezes progress");
        h.valid=true;r.advance();test(!r.room.success,"regaining tracking cannot finish a pull on its own");
        h.p=r.out(h.p,41);r.advance();test(r.room.success&&g.blade.state==sword::S_DRAWN,"continuing physical pull finishes");
    }
    {
        Replay r;r.page(Lesson::Draw);auto &h=r.input.h[1];h.p=r.hilt();h.squeeze=.48f;r.advance();test(!r.room.gear.blade.onHilt,"below game grab threshold");
        h.squeeze=.51f;r.advance();test(r.room.gear.blade.onHilt,"above threshold");
        h.squeeze=.29f;r.advance();test(!r.room.gear.blade.onHilt,"below game release threshold"); 
    }
    {
        Replay r;r.page(Lesson::Standoff);r.wait(40);auto &l=r.input.h[0];
        r.room.headRadius=.35f;l.trigger=true;l.p={.27f,0,0};r.advance();
        test(r.room.phase==0,"a custom head radius still owns a nearby trigger press");
        l.trigger=false;r.advance();l.trigger=true;l.p={.35f,0,0};r.advance();
        test(r.room.phase==1,"the native outside-head boundary admits the challenge");
    }
    {
        Replay r;r.page(Lesson::Standoff);auto &l=r.input.h[0],&right=r.input.h[1];
        l.p={-.3f,-.3f,-.2f};l.trigger=true;r.advance();r.wait(40);test(!r.room.phase&&r.room.challengeVisible,"holding trigger before prompt never challenges");
        l.trigger=false;r.advance();
        l.trigger=true;l.p={0,0,0};r.advance();test(r.room.phase==0,"head gesture cannot start a standoff");
        l.trigger=false;r.advance();l.p={-.2f,-.4f,-.2f};l.trigger=true;r.advance();test(r.room.phase==1,"left trigger calls the practice challenge");
        l.trigger=false;right.p=r.hilt();right.grip=true;r.advance();test(r.room.phase==2,"take and hold the standoff hilt");
        auto base=right.p;right.p=r.out(base,43);r.advance();test(r.room.phase==1&&!r.room.success,"early draw fails harmlessly and re-arms");
        right.p=base;r.advance();test(r.room.phase==1&&!r.room.gear.blade.onHilt,"an early draw requires a fresh grip");
        right.grip=false;r.advance();right.grip=true;r.advance();r.wait(111);test(r.room.phase==3&&!r.room.success,"hold through the feint, receive strike cue");
        right.p=r.out(base,43);r.advance();test(r.room.success&&r.room.gear.motor[1].amp>=.6f,"pulling strike releases hold during attack and completes the encounter");
    }
    {
        Replay r;r.page(Lesson::Arrow);auto &g=r.room.gear;auto &l=r.input.h[0],&h=r.input.h[1];
        h.p=g.shoulder(1);h.grip=true;r.advance();test(g.archery.arrow==bow::A_NONE,"no arrow without holding bow");
        h.grip=false;r.advance();l.p=g.shoulder(0);l.grip=true;r.advance();l.p={0,0,-.52f};
        h.p=g.shoulder(1);h.grip=true;r.advance();test(g.archery.arrow==bow::A_HAND,"arrow held");
        h.p=l.p;r.advance();test(g.archery.arrow!=bow::A_NOCKED,"bow hand center is not string");
        h.p=g.stringRest(l);r.advance();test(g.archery.arrow==bow::A_NOCKED,"actual brace point nocks");
        h.valid=false;h.grip=false;r.advance();test(!r.room.success&&g.archery.arrow==bow::A_NOCKED,"missing controller is not release");
        h.valid=true;h.grip=true;h.p.z+=.24f;r.wait(14);test(g.archery.latched,"draw charges native bow");
        r.input.head={1,0,0};h.grip=false;r.advance();test(r.room.success&&g.flight.item==Item::Arrow,"released arrow visibly travels");
        auto a=first_steps_props::build(r.room,r.input,r.now+22);
        r.input.head.x+=.10f;auto b=first_steps_props::build(r.room,r.input,r.now+22);
        const auto &lastA=a.items[a.count-1],&lastB=b.items[b.count-1];
        test(std::fabs(lastA.a.x-lastB.a.x-.10f)<.0005f,"released arrow stays in room space when head translates");
    }
    {
        for(const bool back:{false,true})for(int hand:{0,1}){
            Replay r;r.page(back?Lesson::BackPouch:Lesson::SidePouch);auto &g=r.room.gear;
            auto &h=r.input.h[hand];h.p=g.pouchLocation(back);r.wait(6);h.grip=true;r.advance();
            test(g.pouch.h[hand].held==(back?thr::GADGET:thr::KUNAI),"station supplies the prop to correct hand");
            h.p.z-=.05f;r.advance();h.grip=false;r.advance();test(!r.room.success&&!g.flight.time,"putting down does not count as throwing");
            h.p=g.pouchLocation(back);r.wait(6);h.grip=true;r.advance();
            for(int phase=0;phase<8;phase++){h.p.z-=.045f;r.advance();}
            h.grip=false;r.advance();test(r.room.success&&g.flight.item==(back?Item::Bomb:Item::Kunai),"moving release throws practice equipment");
        }
    }
    {
        Replay r;r.page(Lesson::Flame);auto &l=r.input.h[0],&h=r.input.h[1];auto &g=r.room.gear;
        h.rotation={0,0,.38268343f,.92387953f};h.grip=true;
        const auto stem=g.heldHandle(h);l.p=subtract(g.heldGuard(h),mul(stem,.15f));l.p.x+=.2f;
        l.grip=true;r.advance();test(!g.oil.st&&!g.lit,"wrong side of blade cannot light it");l.grip=false;r.advance();
        l.p=subtract(g.heldGuard(h),mul(stem,.15f));l.grip=true;r.advance();
        test(g.oil.st==1&&g.motor[0].ms==20,"oil takes on rotating blade with hand pulse");
        l.valid=false;r.advance();l.valid=true;l.p=subtract(l.p,mul(stem,.31f));r.advance();
        test(!g.lit,"dropout with held hand does not ignite");
        l.grip=false;r.advance();l.grip=true;r.advance();l.p=add(l.p,mul(stem,.26f));r.advance();
        test(r.room.success&&g.lit&&g.motor[0].ms==60&&g.motor[1].ms==40,"native return stroke ignites once and pulses each grip");
        const auto scene=first_steps_props::build(r.room,r.input,r.now);bool fire=false;
        for(unsigned i=0;i<scene.count;++i)fire|=scene.items[i].material==first_steps_props::Finish::Fire;
        test(fire,"ignited katana is visible");
    }
    {
        Replay r;r.page(Lesson::Defense);auto &h=r.input.h[1];auto &g=r.room.gear;
        h.p={.8f,-.1f,-.48f};h.grip=true;r.wait(26);test(!r.room.phase,"distant guard cannot block the marker");
        h.p={.2f,-.1f,-.48f};h.rotation={0,-.70710678f,0,.70710678f};
        test(!g.crossesMarker(h),"katana pointing away from the marker cannot block");
        h.rotation={0,.70710678f,0,.70710678f};
        test(g.crossesMarker(h),"held katana crosses practice attack");h.valid=false;r.wait(24);
        test(!r.room.phase,"invalid hand cannot defend");h.valid=true;r.wait(24);
        test(!r.room.phase,"a guard held for only 253 ms still needs to be maintained");r.wait(7);
        test(r.room.phase==1&&!r.room.success,"contact leads to ordinary parry explanation");
        r.wait(100);test(r.room.phase==1&&!r.room.success,"parry explanation waits for deliberate advance");
        h.upper=true;r.advance();r.wait(100);test(r.room.phase==2&&!r.room.success,"held Next cannot skip perfect parry");
        h.upper=false;r.advance();h.upper=true;r.advance();test(r.room.success,"read perfect parry and unblockable guidance");
    }
    {
        Equipment g;Hand h{};h.valid=true;h.p={-.4f,.15f,-.25f};h.rotation={0,.70710678f,0,.70710678f};
        float M[9]={-.12613f,-.00622f,.99199f,.99201f,.00232f,.12615f,-.00309f,.99998f,.00587f};
        std::copy(M,M+9,g.drawnRotation);g.capturedSword=true;
        const auto actual=g.heldHandle(h),expected=unit(rotate(h.rotation,{.12615f,-.00587f,.99199f}));
        test(distance(actual,expected)<.0001f,"saved adult drawn rotation maps the same local sheath axis into tracked grip space");
        const auto guard=g.heldGuard(h);test(distance(add(guard,mul(actual,g.metres(sword::Sys::rightT(g.katana)-g.katana.guardCm))),h.p)<.00001f,"calibrated fist stays at gameplay's grip point");
        bowprop::Ax axes{};axes.limb[1]=1;axes.shoot[0]=1;g.bowAxes(axes,-65,-10,-30);h.aimValid=true;h.aimRotation={};
        Sample s{};s.h[0]=h;bow::In input{};g.bowInput(s,.011f,input);
        test(distance(point(input.bowFwd),g.bowForward)<.00001f&&distance(point(input.bowUp),g.bowUp)<.00001f,"separate aim pose and local bow grip reach the gameplay recognizer");
        test(distance(unit(subtract(h.p,g.stringRest(h))),point(input.bowFwd))<.00001f,"visible bow normal matches recognizer"); 
        Point p[2],blade[2],face[2];
        for(int side=0;side<2;side++)g.thrownPose(h,side,false,p[side],blade[side],face[side]);
        test(distance(p[0],p[1])>.035f&&std::fabs(dot(blade[0],face[0]))<.001f,"six-axis native kunai calibration mirrors hand offset with orthogonal faces");
    }
    {
        Replay r;r.page(Lesson::Heavy);auto& g=r.room.gear;auto& a=r.input.h[0];auto& b=r.input.h[1];
        r.room.twoHandHeavy=true;
        b.p={.16f,-.12f,-.25f};b.grip=b.trigger=true;a.p=add(b.p,{.13f,0,.10f});a.squeeze=1;
        r.wait(55);test(!g.supportHeld&&!g.strike.charge,"strong squeeze outside the actual hilt rail cannot charge");
        a.p=add(b.p,{0,0,.12f});a.squeeze=.4f;r.advance();
        test(!g.supportHeld&&g.motor[0].amp==.12f&&g.motor[0].ms==10,"entering the unsteered hilt produces the normal hover tap");
        a.squeeze=.7f;r.advance();test(!g.supportHeld,"partial easing cannot rearm outside support grip");
        a.squeeze=.1f;r.advance();a.squeeze=.7f;r.advance();test(g.supportHeld&&g.motor[0].amp==.5f&&g.motor[0].ms==25,"qualified support grip uses the normal hilt tap");
        a.p=add(b.p,{.13f,0,.12f});r.wait(60);
        const Point aimed=g.heldHandle(b),single=g.unsteeredHandle(b);
        test(g.strike.charge==2&&aimed.x>.15f&&dot(aimed,single)<.99f,"captured support steers the visible blade and can charge the native swing");
        a.squeeze=.1f;r.advance();r.wait(18);
        test(!g.supportHeld&&distance(g.heldHandle(b),single)<.0001f,"unclasp returns smoothly to the calibrated primary grip");
        g.katana.releaseHome=1;b.grip=false;b.squeeze=.52f;r.advance();
        test(g.strike.n>0,"a partially closed primary grip keeps tracking until the same configured release threshold");
        b.squeeze=.1f;r.advance();test(!g.strike.n&&!g.strike.charge,"opening the optional release-to-sheathe grip cannot leave a charged practice swing");
    }
    {
        Replay r;r.page(Lesson::Heavy);auto& h=r.input.h[1];h.grip=h.trigger=true;r.advance();
        test(r.room.gear.motor[1].ms==25,"gameplay charge onset reaches the right hand");
        bool ramp=false,big=false;for(int i=0;i<50;i++){r.advance();const auto& m=r.room.gear.motor;
            ramp|=m[0].ms==25&&m[0].amp>.3f;big|=m[0].ms==90&&m[1].ms==90;}
        test(ramp&&big&&r.room.gear.motor[1].ms==0,"two-hand ramp, fully charged cue, then silence");
        h.p.x=.25f;r.advance();test(r.room.success&&r.room.gear.motor[0].amp==1&&r.room.gear.motor[1].ms==220,"charged strike uses gameplay haptic envelope");
    }
    {
        Replay r;r.page(Lesson::Flame);auto& g=r.room.gear;auto& h=r.input.h[1];auto& l=r.input.h[0];
        h.grip=false;h.p={.13f,-.25f,-.52f};auto blade=g.heldHandle(h);
        l.p=add(subtract(g.heldGuard(h),mul(blade,.17f)),{.035f,0,0});l.grip=true;r.advance();
        test(g.flameOnRail&&distance(g.flamePoint,l.p)>.02f,"pre-equipped sword accepts the left grip and visibly seats the glove on the blade");
        l.p=subtract(l.p,mul(blade,.28f));r.advance();test(r.room.success&&!g.flameOnRail,"single captured rail stroke ignites and releases the glove");
    }
    {
        MotorEnvelope mix;
        test(mix.step(1000,{1,120}).ms==120,"strong equipment vibration starts immediately");
        test(!mix.step(1020,{.3f,40}).ms&&!mix.step(1025,{.4f,150}).ms,"weak cues cannot truncate a strong grab");
        test(!mix.step(1119,{}).ms,"holding an event never restarts it");
        auto tail=mix.step(1120,{});test(tail.ms==55&&tail.amp==.4f&&!mix.step(1175,{}).ms,"only the unexpired weaker tail is played");
        test(mix.step(1300,{.3f,100}).ms==100&&mix.step(1301,{1,50}).ms==50,"stronger strike takes precedence immediately");
    }
    for(auto l:{Lesson::Draw,Lesson::Bow,Lesson::Arrow,Lesson::SidePouch,Lesson::BackPouch}){
        Replay r;r.page(l);const auto s=first_steps_props::build(r.room,r.input,r.now);
        test(s.count>=2&&s.count<=s.items.size(),"distinct closed equipment geometry in each practice lesson");
    }
    std::printf("%u equipment tests passed for native grip, scale, tracking, arrows, both pouch hands and standoff\n",checks);
}
