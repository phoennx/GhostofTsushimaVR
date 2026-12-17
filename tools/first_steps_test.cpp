#include "../mod/src/first_steps.h"
#include <cstdio>
#include <initializer_list>
#include <cstdlib>
using namespace first_steps;
static int checks=0;
static void require(bool good,const char* msg){++checks;if(!good){std::fprintf(stderr,"FAIL: %s\n",msg);std::exit(1);}}
struct Test {
    State state;Sample s{};std::uint64_t ms=100;bool title=true,focus=true,ready=true;
    Intercept frame(int step=16){ms+=step;return state.tick(title,focus,ready,s,ms);}
    void wait(int count){while(count-->0)frame();}
    void enter(){s={};frame();s.h[0].upper=true;for(int i=0;i<62;i++)require(frame()==Intercept::EntryButton,"entry hold must suppress only Y");
        wait(3);require(state.active,"one second accepted");s.h[0].upper=false;frame();}
    void go(Lesson page){state.page(page);s={};for(auto& h:s.h)h.valid=true;frame();}
    void draw(bool left=false,bool right=false){
        auto& h=s.h[1];auto& g=state.gear;
        h.p=g.alongRail(g.metres(g.katana.hiltCm*.5f));h.grip=true;
        s.h[0].trigger=left;h.trigger=right;frame();
        require(g.blade.onHilt&&!state.success,"taking actual hilt does not complete draw");
        h.p=add(h.p,mul(g.rail(),g.metres(g.katana.drawCm)+.001f));frame();
    }
    void takeBow(){
        auto &l=s.h[0];
        l.p=state.gear.shoulder(0);l.grip=false;frame();l.grip=true;frame();
        require(state.gear.archery.bowSt==bow::B_HELD,"left shoulder grip takes the bow");
        l.p={0,0,-.5f};
    }
    void throwProp(bool back,int hand){
        auto &h=s.h[hand];h.p=state.gear.pouchLocation(back);
        for(int f=0;f<5;f++)frame();
        h.grip=true;frame();
        require(state.gear.pouch.h[hand].held==(back?thr::GADGET:thr::KUNAI),"pouch holds correct prop in physical hand");
        for(int f=0;f<7;f++){h.p.z-=.045f;frame();}
        h.grip=false;frame();
    }

};
int main(){
 Test duplicate;duplicate.frame();duplicate.s.h[0].upper=true;for(int i=0;i<65;i++){duplicate.frame(16);duplicate.frame(0);}
 require(duplicate.state.active,"90/120 Hz repeated uptime ticks must not cancel a hold");
 for(int hz:{36,45,60,72,80,90,120,144}){
    Test leave;leave.frame();leave.s.h[0].upper=true;leave.s.h[1].stickX=.4f;
    const int step=1000/hz;
    for(int ms=0;ms<2300;ms+=step)leave.frame(step);
    require(leave.state.active&&!leave.state.fresh,"entry hold cannot dismiss a room waiting for neutral");
    leave.s.h[0].upper=false;leave.frame(step);
    leave.s.h[0].upper=true;
    for(int ms=0;ms<1060&&leave.state.active;ms+=step)leave.frame(step);
    require(!leave.state.active&&leave.state.draining,"leave while another controller drifts");
 }
 Test recenter;recenter.enter();recenter.go(Lesson::Move);
 recenter.s.h[0].upper=true;recenter.wait(45);recenter.state.page(recenter.state.lesson);recenter.wait(85);
 require(recenter.state.active,"recenter cannot carry a partial leave or back press");
 recenter.s.h[0].upper=false;recenter.frame();
 require(recenter.state.lesson==Lesson::Move,"releasing after recenter does not navigate");
 Test remap;remap.enter();remap.go(Lesson::Wheel);remap.state.wheelMs=1500;
 remap.s.leftNavExercise=remap.s.h[0].upper=remap.s.wheel=true;remap.wait(100);
 require(remap.state.active&&remap.state.wheelOpen,"remapped long wheel hold must still open");
 remap.wait(65);require(!remap.state.active,"leave remains available with remapped exercise");
 Test finish;finish.enter();finish.state.page(Lesson::Finish);finish.s.h[0].trigger=true;finish.frame();
 require(!finish.state.fresh,"finish test waits on unrelated trigger");
 finish.s.h[1].upper=true;finish.frame();
 require(!finish.state.active&&finish.state.draining,"finish exits despite another held control");
 Test t;
 t.title=false;t.s.h[0].upper=true;t.wait(95);require(!t.state.active,"never enter during play");
 t.title=true;t.wait(85);require(!t.state.active,"entering game title while holding Y ignored");
 t.enter();
 t.go(Lesson::Controllers);t.s.h[0].grip=t.s.h[1].grip=true;t.frame();require(t.state.success,"controllers");
 t.go(Lesson::Move);t.s.h[0].stickY=.78f;t.frame();require(t.state.success,"walk");
 t.go(Lesson::Turn);t.s.h[1].stickY=.8f;t.frame();require(!t.state.success,"vertical is not turn");t.s.h[1].stickY=0;t.s.h[1].stickX=.78f;t.frame();require(t.state.success,"turn");
 t.go(Lesson::Wheel);t.s.wheel=true;t.frame();t.wait(22);t.s.h[1].stickX=.9f;t.frame();require(!t.state.success,"wheel needs release");require(t.state.wheelOpen&&t.state.wheelSelected==1,"real clockwise wheel selection");
 t.s.h[1].stickX=0;t.frame();require(t.state.success&&t.state.wheelChoice==1&&!t.state.wheelOpen,"centre commits while wheel button is still held");
 Test menuPractice;menuPractice.enter();menuPractice.go(Lesson::Wheel);menuPractice.s.wheel=true;menuPractice.frame();menuPractice.wait(22);
 menuPractice.s.h[1].stickY=-.95f;menuPractice.frame();require(menuPractice.state.wheelSelected==2,"bottom game menu sector");
 menuPractice.s.h[1].stickY=0;menuPractice.frame();require(menuPractice.state.success&&menuPractice.state.wheelChoice==2,"game menu completes the practice wheel");
 t.go(Lesson::Hud);t.s.hud=true;t.frame();require(t.state.success,"mapped HUD");
 t.s.hud=false;t.wait(60);
 require(t.state.lesson==Lesson::CombatHud&&!t.state.success,"combat HUD follows the objectives lesson");
 t.s.hud=true;t.wait(100);t.s.hud=false;t.frame();
 require(t.state.lesson==Lesson::CombatHud&&!t.state.success,"combat HUD waits for explicit Next");
 t.s.h[1].upper=true;t.wait(10);require(t.state.lesson==Lesson::Draw,"Next advances once to draw");
 t.s.h[1].upper=false;t.frame();t.s.h[0].upper=true;t.frame();t.s.h[0].upper=false;t.frame();
 require(t.state.lesson==Lesson::CombatHud,"Back from draw returns to combat HUD");
 for(int hz:{72,90,120}){
     Test sc;sc.state.active=true;sc.go(Lesson::Scabbard);
     auto& g=sc.state.gear;auto& l=sc.s.h[0];auto& h=sc.s.h[1];
     const int dt=1000/hz;
     l.p=g.alongRail(g.metres(g.katana.leftAx-g.katana.guardCm));
     l.grip=true;l.trigger=true;sc.frame(dt);sc.wait(3);
     require(sc.state.phase==1&&!g.sheath.carried,"entering with trigger held cannot detach the scabbard");
     l.trigger=false;sc.frame(dt);l.trigger=true;sc.frame(dt);sc.wait(3);
     require(!g.sheath.carried,"one press held for several frames counts once");
     l.trigger=false;sc.frame(dt);l.trigger=true;sc.frame(dt);
     require(sc.state.phase==2&&g.sheath.carried&&!sc.state.success,"two distinct left trigger presses detach the scabbard");
     const Point prior=g.guard(),axis=g.rail();const Point oldHand=l.p;
     l.trigger=false;l.p=add(l.p,{.24f,.18f,-.12f});l.rotation={0,.70710678f,0,.70710678f};sc.frame(dt);
     require(distance(g.guard(),add(l.p,rotate(l.rotation,subtract(prior,oldHand))))<.0001f&&
             distance(g.rail(),rotate(l.rotation,axis))<.0001f,"the carried sheath and blade rotate and translate together");
     h.p=g.alongRail(.10f);h.grip=true;sc.frame(dt);
     require(g.blade.onHilt&&!sc.state.success,"right grip locates hilt at moving sheath");
     h.p=add(h.p,mul(g.rail(),g.metres(g.katana.drawCm)+.015f));sc.frame(dt);
     require(sc.state.success,"drawing clear from the carried sheath completes the lesson");
     sc.wait(100);
     require(sc.state.lesson==Lesson::BloodWipe&&g.blade.state==sword::S_DRAWN,"wipe tip directly follows sheath draw and stays on screen");
     sc.s.h[1].upper=true;sc.frame(dt);
     require(sc.state.lesson==Lesson::Bow,"one Next tap leaves the wipe tip");
     sc.s.h[1].upper=false;sc.frame(dt);sc.s.h[0].upper=true;sc.frame(dt);sc.s.h[0].upper=false;sc.frame(dt);
     require(sc.state.lesson==Lesson::BloodWipe,"back from bow returns to the wipe tip");
     sc.go(Lesson::Scabbard);require(!g.sheath.carried,"returning to a lesson starts with the scabbard at the belt");
 }
 {
     scabbard_pickup::DoubleTap tap;tap.step(true,false,0);tap.step(true,true,20);tap.step(true,false,36);
     require(!tap.step(true,true,400),"slow presses do not detach the scabbard");
     tap.step(false,false,420);tap.step(true,false,430);
     require(!tap.step(true,true,440),"grip or tracking loss discards a partial pair");
 }
 t.go(Lesson::Draw);t.draw();require(t.state.success,"draw");
 t.go(Lesson::Swing);t.s.h[1].grip=true;t.frame();t.s.h[1].p={.3f,-.1f,-.1f};t.frame();require(t.state.success,"cut");
 for(auto lesson:{Lesson::Heavy,Lesson::Thrust})for(bool rightMotion:{false,true}){
    t.go(lesson);auto& h=t.s.h[1];h.grip=h.trigger=true;t.frame();t.wait(30);require(t.state.phase==2&&!t.state.success,"charge required");
    const bool stab=(lesson==Lesson::Thrust)==rightMotion;
    for(int i=0;i<5;++i){h.p=add(h.p,stab?Point{0,0,-.05f}:Point{.05f,0,0});t.frame();}
    require(t.state.success==rightMotion,"a charged slash and a tip-first thrust are distinct");
    if(!rightMotion)require(t.state.gear.strike.heavies==1&&t.state.gear.strike.charge==0,"the other charged stroke still spends the charge");
 }
 t.go(Lesson::Bow);auto& l=t.s.h[0];l.p={-.17f,-.08f,-.23f};l.grip=true;t.frame();require(!t.state.success,"reaching in front is not grabbing the bow");
 l.grip=false;t.frame();l.p.z=.1f;l.grip=true;t.frame();require(t.state.success,"bow");
 t.go(Lesson::Arrow);t.takeBow();auto& r=t.s.h[1];r.p=t.state.gear.shoulder(1);r.grip=true;t.frame();
 require(t.state.gear.archery.arrow==bow::A_HAND,"arrow physically held");
 r.p=t.state.gear.stringRest(l);t.frame();require(t.state.gear.archery.arrow==bow::A_NOCKED,"native string physically nocked");
 r.p.z+=.28f;t.wait(12);require(t.state.gear.archery.latched,"native draw accepted");r.grip=false;t.frame();
 require(t.state.success&&t.state.gear.flight.item==Item::Arrow,"nock draw release creates a flying arrow");
 t.go(Lesson::Ammo);t.takeBow();r.stickY=-1;t.frame();require(t.state.success,"ammo");
 for(auto lesson:{Lesson::SidePouch,Lesson::BackPouch})for(int hand:{0,1}){
     t.go(lesson);t.throwProp(lesson==Lesson::BackPouch,hand);require(t.state.success,"native pouch grab and throw");}
 t.go(Lesson::Heavenly);t.draw(false,true);require(t.state.success,"heavenly strike");
 t.go(Lesson::Dance);t.draw(true,true);require(t.state.success,"dance");
 t.go(Lesson::Flame);r.grip=true;auto &fl=t.state.gear;auto stem=fl.heldHandle(r);
 l.p=subtract(fl.heldGuard(r),mul(stem,.14f));l.grip=true;t.frame();
 require(fl.oil.st==1,"left grip engages actual flame rail");l.p=subtract(l.p,mul(stem,.26f));t.frame();
 require(t.state.success&&fl.lit,"native oil drag lights drawn blade");
 t.go(Lesson::GhostStance);l.stickClick=r.stickClick=true;t.frame();require(t.state.success,"ghost stance");
 t.go(Lesson::Controllers);t.state.lessonEnabled=false;l.grip=r.grip=true;t.frame();require(!t.state.success,"disabled lesson cannot silently succeed");
 r.upper=true;t.frame();require(t.state.lesson==Lesson::Move,"disabled lesson can be skipped");t.state.lessonEnabled=true;
 t.go(Lesson::Heavy);t.state.twoHandHeavy=true;r.grip=r.trigger=true;t.frame();t.wait(33);require(t.state.phase==0,"one hand cannot charge two-hand profile");
 l.grip=true;l.p=r.p;t.frame();t.wait(30);require(t.state.phase==0,"squeezing at the right wrist cannot take the support hilt");
 l.p=add(r.p,mul(t.state.gear.unsteeredHandle(r),.10f));t.frame();t.wait(36);
 require(t.state.phase==0&&!t.state.gear.supportHeld,"a held grip moving onto the hilt cannot take support");
 l.grip=false;t.frame();l.grip=true;t.frame();t.wait(36);require(t.state.phase==2,"two-hand profile charges with the offhand on the real hilt");t.state.twoHandHeavy=false;
 t.go(Lesson::Finish);r.upper=true;t.frame();require(!t.state.active&&t.state.draining,"finish returns to menu");require(t.frame()==Intercept::All,"held next cannot reach game");
 t.s={};require(t.frame()==Intercept::All,"consume neutral release");require(t.frame()==Intercept::Pass,"menu restored");
 t.enter();t.go(Lesson::Draw);l.upper=true;t.wait(66);require(!t.state.active,"immediate exit anywhere");
 t.s={};t.frame();t.enter();t.focus=false;t.frame();require(!t.state.active,"focus loss closes");t.focus=true;t.s.h[0].upper=true;require(t.frame()==Intercept::All,"focus regain quarantines held input");
 t.s={};t.frame();t.enter();t.title=false;r.primary=true;require(t.frame()==Intercept::All&&!t.state.active,"external load immediately revokes lesson");t.s={};t.frame();require(t.frame()==Intercept::Pass,"restore gameplay after neutral");
 Test blocked;blocked.ready=false;blocked.frame();blocked.s.h[0].upper=true;blocked.wait(80);require(!blocked.state.active,"unavailable image cannot eat input");
 std::printf("First Steps: %d checks; all practice actions, false triggers, focus loss, departure and release PASS\n",checks);
}

