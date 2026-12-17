// Exercise the production equipment machines without an XR session or game.
#include "../mod/src/first_steps_props.h"
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <string>

namespace {
int checks=0,hz=0;
void check(bool ok,const char* why){
    ++checks;
    if(!ok){std::fprintf(stderr,"FAIL at %d Hz: %s\n",hz,why);std::exit(1);}
}
bool near(float a,float b){return std::fabs(a-b)<.0001f;}

void settings(){
    for(const wchar_t* name:{L"katana",L"bow",L"arrow",L"hip",L"pouch"}){
        const auto prefix=std::wstring(L"grab_")+name+L"_";
        const wchar_t *values[4]={L"-100",L"-150",L"100",L"2"};
        auto read=[&](const wchar_t* key,wchar_t* text,int cap){
            int i=0;
            for(const auto* suffix:{L"x_cm",L"y_cm",L"z_cm",L"radius_cm"}){
                if(prefix+suffix==key)return std::swprintf(text,cap,L"%ls",values[i]);
                ++i;
            }
            return 0;
        };
        auto get=[&](){return grab_zone::load(name,read);};
        const auto z=get();
        check(z.enabled()&&z.xCm==-100&&z.yCm==-150&&z.zCm==100&&near(z.radiusM(),.02f),"lower bounds, axis names and units");
        values[0]=L"100";values[1]=L"75";values[2]=L"-100";values[3]=L"60";
        check(get().enabled(),"inclusive upper bounds");
        for(int i=0;i<4;++i){
            const auto good=values[i];
            for(const auto* bad:{L"",L"bad",L"2cm",L"nan",L"inf",L"-160",L"101"}){
                values[i]=bad;check(!get().enabled(),"one invalid axis disables the override");
            }
            values[i]=good;
        }
        for(const auto* bad:{L"0",L"1.99",L"60.01"}){
            values[3]=bad;check(!get().enabled(),"reset and out-of-range radii use legacy settings");
        }
    }
    const float eye[]={1,1.67f,-.5f},identity[]={0,0,0,1};
    const grab_zone::Zone z{20,-45,30,10};
    float f[3],p[3];
    grab_zone::bodyForward(identity,0,f);z.centerM(eye,f,p);
    check(near(p[0],1.2f)&&near(p[1],1.22f)&&near(p[2],-.8f),"positive Z is forward, Y up");
    grab_zone::bodyForward(identity,1.57079633f,f);z.centerM(eye,f,p);
    check(near(p[0],.7f)&&near(p[1],1.22f)&&near(p[2],-.7f),"torso yaw rotates offsets about the eyes");
    const float tilt[]={.5f,0,0,.8660254f};grab_zone::bodyForward(tilt,0,f);
    check(near(f[0],0)&&near(f[1],0)&&near(f[2],-1),"looking down does not tilt a body zone");
}

void rawInput(){
    struct Hand {unsigned poseValid=21;float squeeze=1;} hands[2];
    grab_zone::Pad pad;
    std::uint64_t t=1000;
    auto read=[&](bool live=true,bool fresh=true){return pad.read(hands,live,fresh,t,.6f,.35f);};
    check(!read(),"a held grip on startup is not a new press");
    for(unsigned validity:{0u,1u,5u,17u,21u}){
        t+=10;hands[0].squeeze=0;hands[0].poseValid=validity;check(!read(),"zero never takes an item");
        t+=10;hands[0].squeeze=1;hands[0].poseValid=21;
        check(read()==(validity==21u?1u:0u),"only a valid tracked active grip rearms");
        check(!read(true,false),"a repeat poll cannot replay a press");
    }
    hands[0].squeeze=hands[1].squeeze=0;read();
    hands[0].squeeze=hands[1].squeeze=1;check(read()==3,"independent simultaneous presses");
    hands[0].squeeze=hands[1].squeeze=0;read(false);
    hands[0].squeeze=hands[1].squeeze=1;check(!read(),"focus recovery is not a press");
    hands[1].squeeze=0;read();t+=251;hands[1].squeeze=1;check(!read(),"age gap blocks a stale squeeze");
    hands[0].squeeze=.1f;read();hands[0].squeeze=std::numeric_limits<float>::quiet_NaN();read();
    hands[0].squeeze=1;check(!read(),"invalid pressure cannot create a press");
}

void katana(){
    sword::Sys sys;sword::In in{};sword::Out out{};sword::Cfg c;
    in.dt=1.f/hz;in.unitsPerCm=1;in.valid[0]=in.valid[1]=true;in.axis[2]=1;
    in.hand[1][2]=sword::Sys::rightT(c);in.hand[0][2]=c.leftAx;
    auto tick=[&](){sys.step(in,c,out);};
    auto both=[&](float squeeze){in.grip[0]=in.grip[1]=squeeze;tick();};
    auto empty=[&](){return !sys.onHilt&&!sys.onSheath;};
    in.hand[0][0]=in.hand[1][0]=45;both(0);both(1);
    in.hand[0][0]=in.hand[1][0]=0;
    for(int n=0;n<hz;++n)tick();
    check(empty(),"closed hands entering the two belt targets do not grab");
    both(.4f);both(.9f);check(empty(),"squeeze bounce above the release threshold cannot rearm");
    both(.1f);both(.8f);check(sys.onSheath&&sys.onHilt,"fresh independent presses take both handles");
    both(.1f);check(empty(),"real release frees both hands");
    in.leftBusy=in.noGrab=true;both(.8f);in.leftBusy=in.noGrab=false;tick();
    check(empty(),"freeing an occupied hand cannot spend the old press");
    both(0);in.hand[1][0]=15;in.grip[1]=1;tick();c.hiltGrabCm=30;tick();
    check(empty(),"running or combat radius cannot swallow a held grip");
    in.valid[0]=in.valid[1]=false;both(0);in.valid[0]=in.valid[1]=true;both(1);both(1);
    check(empty(),"tracking recovery blocks held hands even after rebasing");
    both(0);both(1);check(sys.onHilt&&sys.onSheath,"fresh grab after tracking recovery");
    sys.reset();tick();check(empty(),"reset cannot synthesize a press");
    sys.sampleSupport(true,0);sys.sampleSupport(true,1);check(sys.supportPressed,"support edge");
    sys.sampleSupport(true,1);check(!sys.supportPressed,"support edge expires even outside its socket");
    sys.sampleSupport(false,0);sys.sampleSupport(true,1);check(!sys.supportPressed,"support reconnect cannot grab");
    sys.sampleSupport(true,.3f);sys.sampleSupport(true,.7f);check(sys.supportPressed,"support rearms after opening");
}

void practice(){
    using namespace first_steps;
    State room;room.active=true;room.page(Lesson::Draw);auto& g=room.gear;
    g.katana.hiltZone={45,-20,35,8};
    Sample sample{};for(auto& hand:sample.h)hand.valid=true;
    auto& r=sample.h[1];auto& l=sample.h[0];std::uint64_t now=1000;
    auto tick=[&](){now+=(1000+hz/2)/hz;room.tick(true,true,true,sample,now);};
    const auto socket=g.alongRail(.1f),pick=g.hiltPickup();
    const auto scene=first_steps_props::build(room,sample,now);
    int cues=0;for(unsigned i=0;i<scene.count;i++)if(scene.items[i].material==first_steps_props::Finish::Cue){
        ++cues;check(distance(mul(add(scene.items[i].a,scene.items[i].b),.5f),pick)<.00001f,"cue at the actual pickup");
    }
    check(cues==3,"custom pickup uses a cross");
    tick();r.p=socket;r.grip=true;tick();check(!g.blade.onHilt,"custom zone replaces the seated grab");
    r.p=pick;tick();check(!g.blade.onHilt,"held grip entering a relocated katana zone cannot grab");
    r.grip=false;tick();r.p.x+=.085f;r.grip=true;tick();check(!g.blade.onHilt,"custom radius respected");
    r.p=pick;r.grip=false;tick();r.grip=true;tick();for(int i=0;i<hz;++i)tick();
    check(g.blade.onHilt&&distance(socket,g.alongRail(.1f))<.0001f,"distant custom grab stays attached without moving the belt");
    r.p=add(pick,mul(g.rail(),.45f));tick();check(room.success,"custom grab draws along the unchanged sliding rail");
    room.page(Lesson::Scabbard);r.grip=false;tick();
    l.p=g.alongRail(g.metres(g.katana.leftAx-g.katana.guardCm));l.grip=true;tick();
    for(bool t:{true,false,true}){l.trigger=t;tick();}
    check(g.sheath.carried,"the original left sheath remains detachable");
    l.p.x+=.10f;r.p=pick;r.grip=true;tick();check(!g.blade.onHilt,"detaching retires the custom hilt");
    r.p=g.alongRail(.1f);tick();check(!g.blade.onHilt,"closed grip cannot take the carried hilt");
    r.grip=false;tick();r.grip=true;tick();check(g.blade.onHilt,"fresh press on carried hilt works");
    room.page(Lesson::Heavenly);l={};l.valid=true;r.p=pick;r.grip=false;tick();
    r.grip=true;tick();r.trigger=true;tick();check(!g.blade.onHilt,"late modifier cannot reuse grip");
    r.grip=false;tick();r.grip=true;tick();check(g.blade.onHilt,"fresh modified draw");
}

void ranged(bool custom){
    bow::Cfg c;bow::In in{};bow::Sys sys;bow::Out out;
    in.valid[0]=in.valid[1]=in.haveBow=in.allowed=true;
    in.headQ[3]=1;in.head[1]=1.5f;in.bodyYawOffset=1.57079633f;
    in.dt=1.f/hz;in.arrows=4;
    if(custom){c.zone[0]={35,-22,23,6};c.zone[1]={-32,-41,15,7};}
    auto tick=[&](){sys.step(in,c,out);};
    auto at=[&](int h){bow::shoulder(in,c,h,in.hand[h]);};
    tick();in.grip[0]=1;tick();at(0);tick();
    check(sys.bowSt==bow::B_AWAY,"bow requires an in-range press");
    if(custom)check(near(in.hand[0][0],-.23f)&&near(in.hand[0][1],1.28f)&&near(in.hand[0][2],-.35f),"custom bow uses body yaw");
    in.valid[0]=false;in.grip[0]=0;tick();in.valid[0]=true;in.grip[0]=1;tick();
    check(sys.bowSt==bow::B_AWAY,"bow does not reacquire upon tracking return");
    in.grip[0]=0;tick();in.grip[0]=1;tick();check(sys.bowSt==bow::B_HELD,"bow comes off its pickup");
    in.grip[1]=1;tick();at(1);tick();check(sys.arrow==bow::A_NONE,"held grip entering quiver cannot take arrow");
    in.valid[1]=false;in.grip[1]=0;tick();in.valid[1]=true;in.grip[1]=1;tick();
    check(sys.arrow==bow::A_NONE,"quiver does not acquire on reconnect");
    in.grip[1]=0;tick();in.permitPress[1]=false;in.grip[1]=1;tick();in.permitPress[1]=true;tick();
    check(sys.arrow==bow::A_NONE,"an already consumed press cannot take an arrow");
    in.grip[1]=0;tick();in.grip[1]=1;tick();check(sys.arrow==bow::A_HAND,"fresh press takes arrow");
    in.grip[0]=0;tick();check(sys.bowSt==bow::B_AWAY&&sys.arrow==bow::A_NONE,"left release returns bow and arrow");
}

void overlappingPouches() {
    for(int pick=0;pick<4;++pick) {
        thr::Cfg c;thr::In in{};thr::Sys sys;thr::Out out;
        in.headQ[3]=1;in.head[1]=1.7f;in.allowed=in.valid[1]=in.handFree[1]=true;
        in.kunai=2;in.gadgetKind=1;in.gadgetCount=2;
        if(pick==0)c.hipZone={0,-55,-20,7}; // inside the original pouch box
        if(pick==1)c.pouchZone={24,-65,-8,7}; // inside the original hip capsule
        if(pick>=2){c.hipZone={0,-45,30,10};c.pouchZone={4,-45,30,10};}
        if(pick%2)thr::pouchPoint(in,c,in.hand[1]);else thr::hipPoint(in,c,in.hand[1]);
        sys.step(in,c,nullptr,0,out);
        in.grip[1]=1;in.t=.02f;sys.step(in,c,nullptr,0,out);
        check(out.took==(pick%2?thr::GADGET:thr::KUNAI),"moved pouch beats default, nearest of two moved pouches wins");
    }
}

void throwable(bool custom,bool back,int h){
    thr::Cfg c;thr::In in{};thr::Sys sys;thr::Out out;
    in.headQ[3]=1;in.head[1]=1.7f;in.allowed=in.valid[h]=in.handFree[h]=true;
    in.kunai=5;in.gadgetKind=3;in.gadgetCount=2;
    if(custom){
        c.hipZone={-30,-25,37,6};c.pouchZone={28,-35,28,7};
        in.bodyFwd[0]=-1;
    }
    auto tick=[&](){in.t+=1.f/hz;sys.step(in,c,nullptr,0,out);};
    auto squeeze=[&](float g){in.grip[h]=g;tick();};
    auto free=[&](){return sys.h[h].held==thr::NONE&&out.took==thr::NONE;};
    squeeze(0);squeeze(1);
    if(back)thr::pouchPoint(in,c,in.hand[h]);else thr::hipPoint(in,c,in.hand[h]);
    if(custom)check(near(in.hand[h][0],back?-.28f:-.37f)&&near(in.hand[h][2],back?-.28f:.30f),"custom throwables follow body yaw");
    tick();check(free(),"moving into the pouch cannot spend a held grip");
    in.valid[h]=false;squeeze(0);in.valid[h]=true;squeeze(1);check(free(),"no pouch grab after a tracking gap");
    squeeze(0);in.handFree[h]=false;squeeze(1);in.handFree[h]=true;tick();check(free(),"a released item does not summon another");
    if(custom){
        squeeze(0);in.hand[h][0]+=.08f;squeeze(1);check(free(),"custom throw radius");
        in.hand[h][0]-=.08f;
    }
    squeeze(0);squeeze(1);
    check(out.took==(back?thr::GADGET:thr::KUNAI)&&out.tookHand==h,"fresh squeeze takes selected item with either hand");
    for(int i=0;i<=hz/4;++i)tick(); // settle the sampled throw velocity before easing
    squeeze(.7f);check(out.dropped&&sys.h[h].held==thr::NONE,"analog easing still drops");
    squeeze(1);check(free(),"easing a throw cannot rearm a second grab");
    squeeze(.2f);squeeze(.9f);check(!free(),"fully released hand can take another");
}
}
int main(){
    settings();rawInput();overlappingPouches();
    check(bow::selfTest()&&bow::selfTestGates()&&thr::selfTest()&&flm::selfTest(),"existing item self-tests");
    for(int rate:{20,30,36,40,45,50,60,72,75,80,90,100,120,144,165}){
        hz=rate;katana();practice();
        for(bool custom:{false,true}){
            ranged(custom);
            for(int h:{0,1})for(bool back:{false,true})throwable(custom,back,h);
        }
    }
    std::printf("PASS %d grab checks, 15 rates, both hands, original and custom zones, tracking and context gaps\n",checks);
}
