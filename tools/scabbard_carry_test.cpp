#include <atomic>
#include <cstdio>
#include <cstring>
#include "../mod/src/scabbard_pickup.h"
#include "../mod/src/sheath_own_hip.h"
#include "../mod/src/throw.h"
#include "../mod/src/scabbard_haptics.h"
#include "../mod/src/scabbard_mount.h"
#include "../mod/src/scabbard_tracking.h"
#include "../mod/src/katana_gadget.h"
#include "../mod/src/scabbard_contact_game.h"
#include "../mod/src/avatar_rig.h"
#include "../mod/src/sword.h"
#include "../mod/src/draw_visual.h"
namespace cbt {static atk::Cfg acfg;}

// Real carry state, physical slide, input classifier and game draw machine;
// the fixture supplies only the hardware clock, scene and native socket.
using u64=uint64_t;
static u64 clockMs=100;
static u64 GetTickCount64(){return clockMs;}
static void logf(const char*,...){}
struct GvPose {float q[4]={0,0,0,1},p[3]{};};
struct GvHand {GvPose grip{};unsigned poseValid=21;};
namespace render_tracking {struct Sample{GvPose head{};GvHand hand[2]{};
    bool valid=true,active=true,inputsValid=true;int64_t inputTime=0,time=0;uint32_t localOrigin=1;};}
static void relativeHand(GvHand&,int){}
static bool g_playFlat=false,scripted=false;
static std::atomic<int> g_flatRender{0},g_ghOn{0},g_jinMode{1},g_mythStandoff{0},g_katanaOnHip{1};
static std::atomic<u64> g_simTicks{1};
static bool activityBody(){return scripted;}
static int g_sheathOwnHip=1;
static float g_sheathHipBackCm=8.f;
namespace vrin {static sheath_own_hip::MovingOffer movingSheath;
static std::atomic<int> thrLeftFree{1};static std::atomic<bool> sheathTriggerReserved;static std::atomic<int> bowHeld,thrHeld[2];
static std::atomic<u64> turnSeq;static bool manualThird(){return false;}static bool trainingCinematic(){return false;}
static void pulseGrab(int,float,int){}
static int clicks=0,rasps=0;
static void pulseHeld(int,float,unsigned){++clicks;}
static void pulse(int,float,unsigned){++rasps;}}
namespace fp {static std::atomic<float> speedMs{0};static bool visiblePop=true;static float shownPopCm=11.5f;static float placedPopCm(uint32_t,u64){return visiblePop?shownPopCm:-1.f;}
static unsigned retired=0;
static void retireCarriedSword(){++retired;}
static int node=1,nJ=655;static std::atomic<int> ridingNow,homeOk{1},gameDrawn{1};
static avatar_rig::Owner rigOwner(int n,int c){return {uintptr_t(n),7,c};}
static katana_gadget::Shared katanaShared;}
static void observeBlade(int joint){
    katana_gadget::Seen observation;
    observation.why=joint>=0?katana_gadget::Found:katana_gadget::NoKatana;
    observation.entity=joint>=0?1:0;observation.joint=joint;
    fp::katanaShared.publish(observation,joint,false,false,g_simTicks.load());
}
namespace shade {static bool gameplayNow(){return true;}}
namespace mth {static bool heroPos(float *p){p[0]=p[1]=p[2]=0;return true;}}
namespace contact_sound {static void publish(int,const contact_feedback::ImpactSound&,u64){}}
namespace sceneFixture {
using scabbard_slide::Pose;
using scabbard_contact_game::request;
static float wall=2;
static bool measured=true,replay=false;
static auto &held=scabbard_contact_game::held;
static void resetHeld(){if(replay)scabbard_contact_game::resetHeld();}
static bool resolveHeld(const avatar_rig::Owner& owner,bool drawing,bool rail,const Pose& native,const Pose& want,
                        float blade,float hilt,float s,Pose& actual,float* limit,u64 serial=0,contact_feedback::ImpactSound* sound=nullptr,
                        u64 now=contact_control::nowNs(),const scabbard_slide::V* root=nullptr,bool secondary=false,
                        float degrees=0,const scabbard_slide::V* anchor=nullptr){
    if(replay)return scabbard_contact_game::resolveHeld(owner,drawing,rail,native,want,blade,hilt,s,actual,limit,serial,sound,now,root,secondary,degrees,anchor);
    actual=want;*limit=std::min(wall,s);return measured;
}
static bool resolveExposure(const avatar_rig::Owner& owner,bool drawing,const Pose& native,const Pose& rail,
                            float blade,float hilt,float& exposed,const scabbard_slide::V* root,u64 serial){
    if(replay)return scabbard_contact_game::resolveExposure(owner,drawing,native,rail,blade,hilt,exposed,root,serial);
    exposed=std::min(wall,exposed);return measured;
}
static bool sweepLoose(const avatar_rig::Owner& owner,const Pose& a,const Pose& b,float blade,float hilt,scabbard_slide::Contact& hit){
    if(replay)return scabbard_contact_game::sweepLoose(owner,a,b,blade,hilt,hit);
    hit.fraction=1;return true;
}
}
static struct {int kind=655;}physicalBank;
static struct {float unitsPerM=100;}g_cfg;
static sword::Sys sys;static sword::Cfg cfg;
static int on=1,joint=591,useGameBlade=1,noGameDraw=0,gameBladeJ=637;
static bool pubMLok=true,railOk=true,lockOn[2]{},twoHand=false,drawLockOk=false,capOk[2]{};
static float lw[2]{},railMouth[3]{},railAxis[3]{0,0,1},gripM[2][16]{},grip[2][3]{},
    trigger[2]{},squeeze[2]{},bladeAxF[3]{};
static int gripOk[2]{1,1};
static fing::Aff drawLock{},lockL[2]{};
static float pubML[3]{};
static fing::Aff identity(){return {{1,0,0,0,1,0,0,0,1},{0,0,0}};}
static fing::Aff leftFit=identity();
static fing::Aff capShifted(int h){return h==0?leftFit:identity();}
static float guardOffset=3;
static float guardNow(){return guardOffset;}
#define scabbard_contact_game sceneFixture
#include "../mod/src/scabbard_carry.inc"
#undef scabbard_contact_game

static int fails=0;
static void expect(bool value,const char* what){if(!value){++fails;std::printf("FAIL %s\n",what);}}
static bool closePose(const fing::Aff& a,const fing::Aff& b,float distance=.10f){
    for(int i=0;i<9;++i)if(std::fabs(a.R[i]-b.R[i])>.003f)return false;
    for(int i=0;i<3;++i)if(std::fabs(a.t[i]-b.t[i])>distance)return false;
    return true;
}
static void replayCopiedWrist(){
    fbik::Arm arm{};arm.clav=0;arm.sh=1;arm.el=2;arm.hand=3;arm.frame=true;arm.fl[0]=1;arm.tl[1]=1;
    arm.upper=arm.lower=28.f;
    for(int j=0;j<4;++j)for(int child=j;child<4;++child)arm.sub[j][arm.nSub[j]++]=child;
    float node[16]{};auto basis=identity();basis.t[0]=-390025.f;basis.t[1]=8250.f;fing::toPose(basis,node);
    for(unsigned hz:{72u,90u,120u}){
        float skin[64]{};float points[][3]={{0,0,0},{0,4,0},{8,25,-16},{30,31,-19}};
        for(int j=0;j<4;++j){auto bone=identity();std::memcpy(bone.t,points[j],12);fing::toPose(bone,skin+j*16);}
        scabbard_mount::WristMount mount;auto rail=identity();
        const float wrist[]={basis.t[0]+30.f+430.f/hz,basis.t[1]+31.f,-19.f},f[]={1,0,0},t[]={0,1,0},mouth[]={0,0,0};
        std::memcpy(rail.t,wrist,12);rail.t[2]-=5.f;mount.bind(rail,mouth,wrist,f,t);mount.remember(wrist,f,t);
        auto target=mount.tracked;fbik::Params params;params.stretch=.5f;
        fing::Aff before,after;
        expect(mount.inPose(skin,4,arm,before),"copy starts with a valid old wrist");
        expect(std::fabs(node[12]+before.t[0]-rail.t[0])>3.f,"walking leaves the copied wrist over a frame behind");
        expect(mount.retarget(skin,4,arm,node,target,params,100.f),"copied carry wrist retargeted");
        expect(mount.inPose(skin,4,arm,after)&&std::fabs(node[12]+after.t[0]-rail.t[0])<.08f,"case presented at the current tracked hand");
        expect(!mount.retarget(skin,4,arm,node,target,params,100.f),"second eye does not solve the same target twice");
    }
}
static void replayLostLeftGrip(){
    const avatar_rig::Owner who=fp::rigOwner(fp::node,fp::nJ);
    for(int hz:{38,55,72,90,120}){
        sceneFixture::replay=false;sceneFixture::measured=true;scripted=false;
        carry::reset();sys.reset();sys.onSheath=true;squeeze[0]=1;gripOk[0]=1;
        capOk[0]=true;leftFit=identity();physicalBank.kind=655;
        scabbard_tracking::Grip<GvPose> visual;
        GvPose raw{},display{};raw.p[0]=.1f;
        int64_t time=1000000000ll;const int64_t step=1000000000ll/hz;
        auto tick=[&](float tap,const GvPose* measured,float x,float z){
            time+=step;
            carry::visualReady=visual.step(carry::held,who,8,2,3,time,measured,display);
            const auto root=identity();auto hand=root;
            hand.t[0]=x+display.p[0]*100;hand.t[2]=z;
            fing::toPose(hand,gripM[0]);gripOk[0]=visual.tracked;
            trigger[0]=tap;clockMs+=unsigned(1000/hz);
            auto sf=root;railAxis[0]=railAxis[1]=0;railAxis[2]=1;
            pubMLok=railOk=true;carry::begin(sf,1.f/hz,true);
            return sf;
        };
        tick(0,&raw,0,0);tick(1,&raw,0,0);tick(0,&raw,0,0);auto rail=tick(1,&raw,0,0);
        expect(carry::held,"left grip owns the case before loss");
        const auto id=carry::serial;
        squeeze[0]=0; // inactive squeeze action during loss
        float x=0,z=0;
        for(int i=0;i<hz/2;++i){
            x+=430.f/hz;z=3.f*std::sin(i*.3f);
            rail=tick(0,nullptr,x,z);
            expect(carry::held&&carry::serial==id&&!gripOk[0]&&carry::bodyMount&&
                   std::fabs(rail.t[0]-x-10)<.02f&&std::fabs(rail.t[2]-z)<.02f,
                   "tracked room wrist and case move together over steps without fabricating a grip");
        }
        squeeze[0]=1;raw.p[0]=.44f;raw.q[1]=std::sin(.5f);raw.q[3]=std::cos(.5f);
        float prior=.1f;
        for(int i=0;i<hz/2;++i){
            tick(0,&raw,x,z);
            expect(display.p[0]>=prior && display.p[0]-prior<=3.51f/hz,"returning grip has bounded room-space displacement");
            GvPose duplicate{};
            expect(visual.step(true,who,8,2,3,time,&raw,duplicate)&&duplicate.p[0]==display.p[0]&&
                   std::fabs(stab::qangle(duplicate.q,display.q))<.001f,"other eye cannot advance recovery");
            prior=display.p[0];
        }
        expect(std::fabs(display.p[0]-.44f)<.001f&&!visual.recovering,"restored left grip catches up");
        expect(!visual.step(true,who,8,3,3,time+step,nullptr,display),"reference-space change discards missing grip");
        carry::visualReady=false;carry::reset();gripOk[0]=1;capOk[0]=false;
    }
}
static void replayLeftGrip(){
    sceneFixture::replay=false;sceneFixture::measured=true;sceneFixture::wall=2;
    carry::reset();sys.reset();physicalBank.kind=655;scripted=false;capOk[0]=true;lockOn[0]=false;
    auto source=identity();source.t[0]=-22898.6f;source.t[1]=-393046.2f;source.t[2]=6370.f;
    leftFit={{.08218f,.97900f,.18657f,.36796f,.14417f,-.91860f,-.92620f,.14414f,-.34839f},
             {-2.34375f,-3.58203f,-12.95215f}};
    const fing::Aff incidental{{0,0,1,0,1,0,-1,0,0},{12,-3,2}};
    const auto tracked=fing::mul(fing::mul(source,leftFit),incidental);
    fing::toPose(tracked,gripM[0]);sys.onSheath=true;squeeze[0]=1;
    auto tick=[&](int pressed,bool valid=true){
        clockMs+=20;railAxis[0]=0;railAxis[1]=0;railAxis[2]=1;railOk=valid;pubMLok=valid;
        trigger[0]=float(pressed);auto sf=source;carry::begin(sf,.02f,valid);return sf;
    };
    tick(0);tick(1);tick(0);const auto socket=tick(1);
    expect(carry::held&&carry::serial!=0,"adult hand acquires at an offset and a ninety-degree angle");
    expect(closePose(fing::mul(socket,leftFit),tracked),"carried grip follows the actual controller despite off-axis pickup");
    float wrist[]={tracked.t[0]+4,tracked.t[1]-7,tracked.t[2]+2};
    float finger[]={1,0,0},thumb[]={0,1,0},palm[]={0,0,1};
    carry::followLeftHand(wrist,finger,thumb,palm);
    expect(carry::freeCarry,"a clear physical sweep allows same-palette wrist placement");
    scabbard_mount::WristMount mount;
    mount.bind(socket,carry::socketMouth,wrist,finger,thumb);
    fbik::Arm left{};left.hand=0;left.frame=true;left.fl[0]=1;left.tl[1]=1;
    float paletteWrist[16]{};
    fing::Aff fresh{},copied{},hand=identity();
    fing::toPose(hand,paletteWrist);
    expect(mount.inPose(paletteWrist,1,left,fresh),"free sheath uses the rendered wrist");
    const fing::Aff stride{{0,-1,0,1,0,0,0,0,1},{2,-3,4}};
    fing::toPose(fing::mul(stride,hand),paletteWrist);
    expect(mount.inPose(paletteWrist,1,left,copied)&&closePose(copied,fing::mul(stride,fresh)),
           "an independently copied eye preserves the wrist-to-sheath grip in translation and rotation");
    std::memset(paletteWrist,0,sizeof paletteWrist);
    expect(!mount.inPose(paletteWrist,1,left,copied),"a collapsed copied wrist cannot carry the mesh");
    expect(std::fabs(wrist[0]-tracked.t[0]-4)<.08f&&std::fabs(wrist[1]-tracked.t[1]+7)<.08f&&
           std::fabs(wrist[2]-tracked.t[2]-2)<.08f&&finger[0]>.999f&&thumb[1]>.999f&&palm[2]>.999f,
           "free wrist offset and all three anatomical axes stay on the calibrated controller");
    // A wall slides the case 8 cm and redirects it through a quarter turn.
    // The hand should experience that same rigid change about the real guard.
    const auto clear=carry::resolved;
    const float gx=100*clear.guard.x,gy=100*clear.guard.y;
    float expectedX=gx+8-(wrist[1]-gy),expectedY=gy+(wrist[0]-gx);
    auto turn=[](scabbard_slide::V v){return scabbard_slide::V{-v.y,v.x,v.z};};
    carry::resolved.out=turn(clear.out);carry::resolved.side=turn(clear.side);
    carry::resolved.guard.x+=.08f;
    carry::followLeftHand(wrist,finger,thumb,palm);
    expect(std::fabs(wrist[0]-expectedX)<.12f&&std::fabs(wrist[1]-expectedY)<.12f&&
           finger[1]>.999f&&thumb[0]<-.999f&&palm[2]>.999f,"wall redirects the wrapped hand with the shown case");
    carry::resolved=clear;
    const auto last=carry::railTarget;const auto session=carry::serial;
    gripM[0][12]+=6;
    tick(0,false);expect(carry::held&&carry::serial==session&&std::fabs(carry::railTarget.t[0]-last.t[0]-6.f)<.12f&&carry::bodyMount,
                         "a missing hip animation sample cannot hold back the tracked hand or its detached case");
    sceneFixture::measured=false;tick(0);
    expect(!carry::bodyMount,"missing physics cannot hand ownership to an unchecked wrist");
    sceneFixture::measured=true;
    pubMLok=true;railOk=true;squeeze[0]=0;tick(0);expect(!carry::held,"release returns ownership to hip");
    sys.onSheath=true;squeeze[0]=1;tick(0);tick(1);tick(0);tick(1);
    expect(carry::held&&carry::serial!=session,"release and regrab reset sheath contact identity");
    carry::reset();capOk[0]=false;leftFit=identity();
}
static void replayOwnerDraw(){
    // Real owner position, grip and published physics paths. The scene is
    // open at hand height; a ground surface exercises native acquisition.
    physicalBank.kind=655;sceneFixture::replay=true;scripted=false;carry::reset();
    contact_control::enabled=true;contact_control::weapons=true;sys.reset();cfg=sword::Cfg{};
    cfg.guardCm=guardOffset=17.5f;cfg.bladeCm=72;cfg.drawCm=45;
    const auto who=fp::rigOwner(fp::node,655);
    auto source=identity();source.t[0]=-22898.6f;source.t[1]=-393046.2f;source.t[2]=6370.f;
    auto wrist=source;fing::toPose(wrist,gripM[0]);auto pickAxis=scabbard_slide::V{.56f,.8f,.2f};
    scabbard_slide::normal(pickAxis,pickAxis);
    for(unsigned i=0;i<3;++i)grip[0][i]=source.t[i];
    sys.onSheath=true;squeeze[0]=1;
    auto sample=[&](float triggerValue){
        clockMs+=12;for(unsigned i=0;i<3;++i)railAxis[i]=pickAxis[i];
        auto raw=source;trigger[0]=triggerValue;carry::begin(raw,.012f,true);return raw;
    };
    sample(0);sample(1);sample(0);sample(1);expect(carry::held,"owner picks up sheathed katana beside castle");
    const auto now=contact_control::nowNs();
    const auto base=scabbard_slide::V{source.t[0],source.t[1],source.t[2]-100};
    const auto extent=scabbard_slide::V{260,260,260};
    contact_service::Request request{33,now,0,7,who.model,100,base,scabbard_slide::sub(base,extent),scabbard_slide::add(base,extent)},claimed;
    auto &service=contact_control::service;expect(service.submit(request)&&service.begin(now,claimed),"native capture requested");
    auto batch=std::make_shared<contact_capture::Batch>();batch->complete=true;batch->status=contact_capture::Status::Ok;
    batch->originNative=request.origin;batch->minimumNative=request.minimum;batch->maximumNative=request.maximum;batch->units=100;
    contact_capture::Shape floor;floor.id=1;floor.type=3;floor.kind=contact_constraints::Kind::World;
    floor.terrain={{{-2,-2,0},{2,-2,0},{2,2,0}},{{-2,-2,0},{2,2,0},{-2,2,0}}};batch->shapes.push_back(floor);
    expect(service.finish(claimed,now,batch)&&service.prepare(),"native floor fully prepared");
    contact_service::Service::Snapshot snapshot;expect(service.acquire(request,snapshot)==contact_service::Service::Access::Ready,"world available to input");
    scabbard_scene_link::link.publish(who,request,snapshot,snapshot.scene);
    wrist.t[0]+=18;wrist.t[1]-=8;wrist.t[2]+=15;fing::toPose(wrist,gripM[0]);
    const auto rail=sample(0);
    expect(std::fabs(rail.t[0]-source.t[0]-18)<.1f&&std::fabs(rail.t[1]-source.t[1]+8)<.1f&&
           std::fabs(rail.t[2]-source.t[2]-15)<.1f,"acquired render socket tracks the grip at world coordinates");
    sword::In in{};in.carrySheath=true;in.valid[0]=in.valid[1]=true;in.unitsPerCm=1;in.dt=.012f;
    in.grip[0]=in.grip[1]=1;in.axis[0]=pickAxis.x;in.axis[1]=pickAxis.y;in.axis[2]=pickAxis.z;
    for(unsigned k=0;k<3;++k){in.mouth[k]=rail.t[k];in.hand[0][k]=wrist.t[k];in.hand[1][k]=rail.t[k]+pickAxis[k]*(cfg.guardCm+7);}
    sword::Out o{};in.grip[1]=0;sys.step(in,cfg,o);in.grip[1]=1;
    sys.step(in,cfg,o);expect(sys.onHilt,"right grip acquires the moving rendered hilt");
    squeeze[1]=1;
    // Lose the immutable publication during the pull. The player is already
    // holding their extended hand still by the time a fresh scene arrives.
    service.submit({});
    for(int i=0;i<10;++i){
        for(unsigned k=0;k<3;++k)in.hand[1][k]+=pickAxis[k]*5;
        const int before=sys.state;const float beforeCm=sys.s;
        sample(0);sys.step(in,cfg,o);carry::physics(in,source,.012f);carry::limitExposure(before,beforeCm,o);
    }
    expect(sys.onSheath&&sys.onHilt&&sys.s<.1f,"no unverified draw or dropped grip during a world publication gap");
    request.time=contact_control::nowNs();++request.epoch;
    expect(service.submit(request)&&service.begin(request.time,claimed)&&service.finish(claimed,request.time,batch)&&service.prepare(),"replacement native floor available");
    expect(service.acquire(request,snapshot)==contact_service::Service::Access::Ready,"new floor materialized");
    scabbard_scene_link::link.publish(who,request,snapshot,snapshot.scene);
    const int before=sys.state;const float beforeCm=sys.s;
    sample(0);sys.step(in,cfg,o);carry::physics(in,source,.012f);carry::limitExposure(before,beforeCm,o);
    expect(sys.onSheath&&sys.onHilt&&sys.state==sword::S_DRAWN&&sys.s>60,"same two held grips and stationary extended hand finish the missing 45 cm draw");
}
static void flickWithHiddenRightHand(int hz,int inputHz) {
    sceneFixture::replay=false;sceneFixture::measured=true;sceneFixture::wall=2;observeBlade(637);
    auto home=identity();carry::reset();sys.reset();scripted=false;physicalBank.kind=655;
    cfg.guardCm=3;cfg.hiltCm=20;cfg.bladeCm=72;sys.onSheath=true;
    squeeze[0]=1;squeeze[1]=0;capOk[0]=false;gripOk[0]=1;gripOk[1]=0;
    fing::toPose(home,gripM[0]);const float dt=1.f/hz;
    sword::In in{};in.valid[0]=true;in.carrySheath=true;in.dt=dt;in.unitsPerCm=1;in.grip[0]=1;
    render_tracking::Sample frame;frame.hand[1].poseValid=0;
    bool heldPartial=false,grabbed=false,blinkKeptGrip=false;float shown=0;
    const auto startClock=clockMs;
    for(int i=0;i<3*hz;++i){
        const float t=i*dt;
        const int packet=i*inputHz/hz;
        const float inputT=float(packet)/inputHz;
        frame.inputTime=1000000000ull+uint64_t(packet)*1000000000ull/inputHz;
        vrin::turnSeq=0;squeeze[0]=1;frame.head.p[0]=inputT*.4f;
        frame.hand[0].grip.p[0]=frame.head.p[0];frame.hand[0].grip.p[1]=.06f*std::sin(3.14159f*std::clamp((inputT-.38f)/.09f,0.f,1.f));
        clockMs=startClock+(uint64_t(i+1)*1000+hz/2)/hz;carry::sampleMotion(frame);
        railAxis[0]=0;railAxis[1]=0;railAxis[2]=1;pubMLok=railOk=true;
        const int catchTick=int(1.80f*hz);
        const bool rightVisible=(t<1.18f || t>=1.70f) && i!=catchTick+2;
        in.valid[1]=gripOk[1]=rightVisible;
        if(i>=catchTick)squeeze[1]=in.grip[1]=1;
        trigger[0]=(i==1||i==3)?1.f:0.f;auto sf=home;carry::begin(sf,dt,true);
        if(i==catchTick)expect(sys.s>11.f,"a half-second right-hand tracking gap cannot spend the visible catch window");
        if(i>=catchTick){
            for(int k=0;k<3;++k)in.hand[1][k]=sf.t[k]+railAxis[k]*(sys.s+cfg.guardCm+6);
        }
        for(unsigned k=0;k<3;++k){in.axis[k]=railAxis[k];in.mouth[k]=sf.t[k];}
        const int before=sys.state;const float beforeCm=sys.s;
        sword::Out out{};carry::stepSword(in,out);carry::physics(in,home,dt);carry::limitExposure(before,beforeCm,out);
        if(!grabbed)shown=std::max(shown,sys.s);
        if(t>.68f&&t<.85f && sys.s>9.f)heldPartial=true;
        if(sys.onHilt && i>=catchTick)grabbed=true;
        if(i==catchTick+2)blinkKeptGrip=sys.onHilt;
        if(i==catchTick+4)break;
    }
    std::printf("%d/%d Hz, visible %.2f cm, grabbed %d, tracking blink kept grip %d\n",hz,inputHz,shown,grabbed,blinkKeptGrip);
    expect(heldPartial&&shown>10.f&&grabbed&&blinkKeptGrip&&sys.onHilt,
           "fresh grip catches the hilt and one missing sample cannot release it");
    gripOk[1]=1;
}
static void pendingHiltOwnership(){
    constexpr float waiting=11.5f;
    for(int attachment:{592,637,-1})for(bool reachedSeat:{false,true}){
        carry::reset();sys.reset();carry::held=true;sys.onSheath=true;observeBlade(attachment);
        fp::gameDrawn=1;sys.state=sword::S_DRAWING;sys.s=waiting;
        carry::DrawIntent intent;
        expect(!intent.wantsNativeDraw(100),"presenting the hilt does not spend the native toggle before the grab");
        sword::Cfg saved=cfg;cfg.guardCm=3;cfg.hiltCm=20;cfg.hiltGrabCm=3;
        sword::In input{};input.valid[0]=input.valid[1]=true;input.grip[0]=input.grip[1]=1;
        input.carrySheath=true;input.axis[0]=1;input.unitsPerCm=1;input.dt=.01f;
        input.hand[1][0]=reachedSeat?cfg.guardCm:waiting+cfg.guardCm+cfg.hiltCm;
        sword::Out effects{};input.grip[1]=0;carry::stepSword(input,effects);
        input.grip[1]=1;carry::stepSword(input,effects);
        const bool expected=attachment==(reachedSeat?592:637);
        expect(sys.onHilt==expected,"a fresh grab uses the actual native hilt while exposure is pending");
        expect(intent.wantsNativeDraw(120)==expected,"only a real grip can start a hidden draw on the carried hilt");
        expect(sys.s==(expected&&reachedSeat?0.f:waiting),"a seated grab starts its draw at the real seat; an ungrabbed request survives");
        expect(!input.noGrab,"native availability does not suppress subsequent input");
        cfg=saved;
    }
    const auto saved=cfg;
    cfg.guardCm=3;cfg.hiltCm=20;cfg.hiltGrabCm=2;
    for(float shown:{-1.f,3.f,11.5f})for(float reach:{3.f,11.5f}){
        carry::reset();sys.reset();carry::held=true;sys.onSheath=true;observeBlade(637);
        carry::bladeM=.72f;carry::hiltM=.2f;
        carry::native=carry::requested=carry::resolved={{0,0,1.f},{1,0,0},{0,1,0}};
        sword::In input{};input.valid[0]=input.valid[1]=input.carrySheath=true;input.grip[0]=1;
        input.axis[0]=1;input.unitsPerCm=1;input.dt=.01f;
        input.hand[1][0]=120;
        const auto seat=identity();fp::visiblePop=shown>=0;fp::shownPopCm=shown;
        for(int i=0;i<80;++i){
            clockMs+=10;if(i==30)carry::flickUntil=clockMs+180;
            sword::Out effects{};carry::stepSword(input,effects);carry::physics(input,seat,input.dt);
        }
        input.grip[1]=1;input.hand[1][0]=cfg.guardCm+cfg.hiltCm+reach;
        sword::Out effects{};carry::stepSword(input,effects);
        const bool intersects=shown>=0 && reach<=shown;
        expect(sys.onHilt==intersects,"an exposed hilt can be taken only where the active native blade was placed");
        if(intersects)expect(std::fabs(sys.s-shown)<.01f,"manual control starts at the visible extraction distance");
        if(shown==3.f && reach==11.5f){
            input.grip[1]=0;fp::shownPopCm=9.1f;
            for(int i=0;i<650;++i){clockMs+=10;carry::physics(input,seat,input.dt);}
            expect(carry::slide.presenting() && sys.s>11.4f,"a partly placed hilt waits through a long render delay");
            fp::shownPopCm=11.5f;
            for(int i=0;i<105;++i){clockMs+=10;carry::physics(input,seat,input.dt);}
            expect(sys.s>11.4f,"a fully placed hilt grants its entire usable grab window");
        }
    }
    cfg=saved;fp::shownPopCm=11.5f;fp::visiblePop=true;
}
static void interruptedBladeOwnership(int hz){
    const auto home=identity();const float dt=1.f/hz;
    auto prepare=[&](scabbard_slide::Pose rail){
        carry::reset();sys.reset();carry::held=true;carry::returningGrip=false;
        carry::bladeM=.72f;carry::hiltM=.2f;carry::requested=carry::resolved=rail;
        sys.onSheath=true;observeBlade(637);
    };
    prepare({{0,0,1.4f},{0,0,-1},{1,0,0}});
    sword::In in{};in.valid[0]=in.valid[1]=true;in.unitsPerCm=1;in.dt=dt;in.grip[0]=1;in.carrySheath=true;
    render_tracking::Sample packet;
    for(int i=0;i<2*hz;++i){
        packet.localOrigin=1+i/(hz/5);packet.inputTime=1000000000ull+uint64_t(i)*1000000000ull/hz;
        clockMs+=1000/hz;carry::sampleMotion(packet);carry::physics(in,home,dt);
        expect(sys.s==0,"inversion cannot accumulate across different reference spaces");
    }
    prepare({{0,0,0},{1,0,0},{0,0,1}});
    in.axis[0]=1;const auto saved=cfg;cfg.autoHome=0;cfg.hiltGrabCm=4;cfg.guardCm=3;cfg.hiltCm=20;
    float heldExtension=0;
    for(int i=0;i<2*hz;++i){
        const float t=i*dt;clockMs+=1000/hz;
        if(i==hz/3)carry::flickUntil=clockMs+180;
        in.valid[0]=t<.75f || t>=1.25f;
        in.grip[1]=t>.84f && t<1.14f?1.f:0.f;
        in.hand[1][0]=t<.84f?80.f:22.f+12.f*std::clamp((t-.94f)/.15f,0.f,1.f);
        sword::Out effects{};carry::stepSword(in,effects);carry::physics(in,home,dt);
        if(sys.onHilt)heldExtension=sys.s;
    }
    expect(heldExtension>25.f && std::fabs(heldExtension-sys.s)<.01f,
           "a real right draw during left-hand loss supersedes the previous passive presentation");
    cfg=saved;
}
static void invertedAfterReturning(int hz){
    carry::reset();sys.reset();carry::held=true;carry::slide.loose=true;carry::slide.touchedFloor=true;
    carry::bladeM=.72f;carry::hiltM=.20f;carry::requested=carry::resolved={{0,0,1.4f},{0,0,-1},{1,0,0}};
    sys.state=sword::S_DRAWING;sys.s=72;fp::gameDrawn=1;observeBlade(637);
    sword::In in{};in.valid[0]=true;in.valid[1]=false;
    const auto home=identity();const auto start=clockMs;
    const float dt=1.f/hz;carry::physics(in,home,dt);
    expect(carry::returnedThisFrame && !carry::slide.loose,"unheld floor impact returns sword to inverted case");
    for(int i=1;i<=2*hz && !carry::slide.loose;++i){
        clockMs=start+uint64_t(1000.f*i/hz);carry::physics(in,home,dt);
        if(clockMs<start+860)expect(sys.s==0,"returned hilt stays available during landing grace");
    }
    expect(carry::slide.loose && !sys.onHilt,"steady downward gravity resumes after the landing grace");
}
static void replayReturningFlick(int hz) {
    carry::reset(); carry::held=true; carry::pickupRest.armed=true;
    carry::returningGrip=false;carry::lastTurn=vrin::turnSeq.load();
    scabbard_slide::Pose p{};
    const float dt=1.f/hz;
    auto &s=carry::slide;
    for(int n=0;n<6;n++)s.railStep(p,{},dt,.72f,.2f,n==4);
    expect(s.presenting(),"first pop opens");
    for(int n=0;n<hz*2 && !s.returningHilt();n++)
        s.railStep(p,{},dt,.72f,.2f,false,true,true,false);
    expect(s.returningHilt(),"return begins");
    render_tracking::Sample f{};
    bool again=false;
    for(int n=0;n<hz/3;++n) {
        const float t=n*dt;
        f.inputTime=1000000000ll+int64_t(n)*1000000000ll/hz;
        f.hand[0].grip.p[1]=-.085f*std::sin(3.14159265f*std::clamp((t-.09f)/.13f,0.f,1.f));
        clockMs+=uint64_t(dt*1000);
        carry::sampleMotion(f);
        s.railStep(p,{},dt,.72f,.2f,carry::flickUntil>clockMs,true,true,false);
        if(s.acceptedFlick){again=true;break;}
    }
    expect(again && s.presenting() && !s.returningHilt(),"new gesture while reseating restores grab window");
    carry::reset();
}
static void bothGripsAgainstStop(int hz){
    auto save=cfg;cfg=sword::Cfg{};
    carry::reset();sys.reset();sys.onSheath=true;carry::held=true;
    carry::returningGrip=carry::freeCarry=false;carry::socketAtGuard=carry::gripInGuard=identity();
    carry::requested.guard={};carry::requested.out={0,0,1};carry::requested.side={1,0,0};
    carry::resolved=carry::requested;
    sword::In in{};sword::Out out{};
    in.carrySheath=true;in.valid[0]=in.valid[1]=true;in.grip[0]=in.grip[1]=1;
    in.dt=1.f/hz;in.unitsPerCm=1;in.axis[2]=1;in.hand[1][2]=6;
    in.grip[1]=0;carry::stepSword(in,out);
    in.grip[1]=1;carry::stepSword(in,out);
    expect(sys.onHilt,"grab uses the physically visible hilt");
    bool quiet=true,pivotOk=true;
    for(int i=1;i<=2*hz;++i){
        const float phase=6.2831853f*i/hz,angle=.45f*std::sin(phase);
        const float common=6*(1-std::cos(phase));
        carry::requested.guard={0,0,.01f*common};
        carry::requested.out={std::sin(angle),0,std::cos(angle)};
        carry::requested.side={std::cos(angle),0,-std::sin(angle)};
        in.hand[0][2]=common;in.hand[1][0]=6*std::sin(angle);in.hand[1][2]=common+6*std::cos(angle);
        carry::stepSword(in,out);
        memcpy(grip[1],in.hand[1],sizeof grip[1]);
        float delta[3];carry::insertionVector(delta);
        pivotOk=pivotOk && std::fabs(delta[0])<.001f && std::fabs(delta[2]-6)<.001f;
        quiet=quiet && sys.state==sword::S_SHEATHED && sys.s<.001f && !out.rumble && !out.pulseHand[1];
    }
    expect(quiet,"common hand travel past a blocked case never draws, slides or pulses");
    expect(pivotOk,"the return pivot stays local to the real grip separation");
    in.hand[1][2]+=12;carry::stepSword(in,out);
    expect(std::fabs(sys.s-12*cfg.gain())<.001f && out.rumble>0,"an intentional relative pull still slides");
    const float partial=sys.s;
    in.valid[0]=false;in.hand[1][2]+=10;carry::stepSword(in,out);
    in.valid[0]=true;carry::stepSword(in,out);
    expect(sys.s==partial && !out.rumble && sys.onHilt,"left tracking recovery rebases a held partial draw");
    carry::release();in.carrySheath=false;in.mouth[2]=45;carry::stepSword(in,out);
    expect(sys.s==partial && !out.rumble,"reattaching to the hip cannot appear as a return stroke");
    const auto retired=fp::retired;
    carry::held=true;carry::reset();carry::reset();
    expect(fp::retired==retired+1,"a scripted handoff retires a carry publication once");
    carry::reset();sys.reset();cfg=save;
}
static void detachedWeight(){
    using namespace scabbard_slide;
    for(int hz:{36,45,60,72,80,90,120,144}){
        const int64_t step=1000000000ll/hz;
        atk::Cfg config;config.weight=1.f;
        draw_visual::Sample clock{1000000000ll,1,2,3,4,5,{.1f,.2f,.3f},0};
        carry::caseWeight.clear();
        auto drive=[&](V pivot,float azimuth,bool loaded=true,bool support=false) {
            const V axis{std::cos(azimuth),std::sin(azimuth),0};
            const Pose raw{add(pivot,mul(axis,.14f)),axis,{0,0,1}};
            const auto target=carry::weightedPose(raw,pivot,&clock,loaded,support,config);
            expect(length(sub(sub(target.guard,mul(target.out,.14f)),pivot))<.00001f,
                   "rotation always uses the live calibrated grip as pivot");
            expect(validPose(target),"weight preserves the orthogonal authored axes");
            return target;
        };
        const auto start=drive({},0);
        expect(start.out.z>.05f && start.out.z<.054f,"gravity lowers the far end of a level, occupied case");
        for(int i=1;i<=hz;++i){
            clock.ns+=step;
            clock.yaw=i>hz/2?1.7f:.9f*i/hz;
            const auto p=drive({4.3f*i/hz,1,-1},clock.yaw);
            expect(std::fabs(p.out.z-start.out.z)<.00001f&&
                   std::fabs(p.out.y*std::cos(clock.yaw)-p.out.x*std::sin(clock.yaw))<.00001f,
                   "smooth and snap turns move the spring, walking cannot trail the case");
        }
        clock.ns+=step;
        const auto swing=drive({},clock.yaw+.6f);
        const float lag=carry::caseWeight.spring.lastLagDeg;
        expect(lag>5.f&&lag<=config.lagMaxDeg,"fresh rotation has weight and obeys the sword's soft limit");
        const auto copy=drive({1,0,0},clock.yaw+.6f);
        expect(length(sub(copy.out,swing.out))<.000001f,"duplicate eye cannot integrate a second spring step");
        clock.center++;clock.ns+=step;
        const auto afterCenter=drive({},0);
        expect(length(sub(afterCenter.out,start.out))<.00001f,"recenter discards old angular memory");
        clock.ns+=step;drive({},.6f);
        clock.origin++;clock.ns+=step;
        const auto empty=drive({},0,false);
        expect(empty.out.z>.02f&&empty.out.z<.03f,"empty casing is lighter after changing reference space");
        clock.ns+=step*hz;
        const auto tandem=drive({},0,true,true);
        expect(tandem.out.z>0&&tandem.out.z<.013f,"a second grip on the rail adds stability");
        config.weight=0;
        expect(drive({},0).out.z==0&&!carry::caseWeight.spring.have,"weight zero is rigid and clears motion history");
        config.weight=1;drive({},0);
        carry::pause();expect(!carry::caseWeight.spring.have,"pause clears weight");
        drive({},0);carry::reset();expect(!carry::caseWeight.spring.have,"scene change clears weight");
    }
    // Exercise the same input tick as gameplay. Collision gets the weighted
    // target while gesture/draw math keeps the calibrated controller rail.
    const auto prior=cbt::acfg;
    cbt::acfg.weight=1;carry::reset();sys.reset();sys.onSheath=true;
    squeeze[0]=1;gripOk[0]=1;scripted=false;physicalBank.kind=655;
    capOk[0]=false;lockOn[0]=false;sceneFixture::replay=false;sceneFixture::measured=true;
    draw_visual::Sample clock{1000000000ll,1,2,3,4,5,{.1f,.2f,.3f},0};
    const auto home=identity();fing::toPose(home,gripM[0]);
    auto tick=[&](int tap){
        trigger[0]=float(tap);clockMs+=15;clock.ns+=15000000;
        auto sf=home;railAxis[0]=railAxis[1]=0;railAxis[2]=1;
        pubMLok=railOk=true;
        carry::begin(sf,.015f,true,nullptr,0,nullptr,&clock);
    };
    tick(0);tick(1);tick(0);tick(1);
    auto tilted=home;tilted.R[0]=0;tilted.R[2]=1;tilted.R[6]=-1;tilted.R[8]=0;
    fing::toPose(tilted,gripM[0]);tick(0);
    expect(carry::held&&carry::requested.out.x>.999f&&carry::resolved.out.z>.10f&&
           carry::bodyMount&&!carry::freeCarry,"real detached carry weighs before contact while keeping a raw draw rail");
    const auto grip=fing::mul(scabbard_mount::frame(carry::resolved,100),carry::gripInGuard);
    expect(fbik::len3f(grip.t)<.001f,"the game-side grip remains on the controller");
    carry::visualReady=true;gripOk[0]=0;squeeze[0]=0;tick(0);
    expect(carry::held&&carry::resolved.out.z>.10f&&!gripOk[0],
           "retained wrist during tracking blink still has angular weight without a fake grip");
    carry::visualReady=false;gripOk[0]=1;
    squeeze[0]=0;tick(0);
    expect(!carry::held&&!carry::caseWeight.spring.have,"release forgets detached angular motion");
    cbt::acfg=prior;carry::reset();sys.reset();squeeze[0]=1;
}
static void replayMovingHip(){
    const auto saved=cfg;
    cfg.grabCm=12;cfg.leftAx=11.5f;cfg.leaveMul=1.75f;
    for(int hz:{30,72,90,144})for(bool drawn:{false,true}){
        carry::reset();sys.reset();fp::speedMs=6.1f;
        sword::In in{};sword::Out out{};in.dt=1.f/hz;in.unitsPerCm=1;
        in.valid[0]=in.valid[1]=true;
        if(drawn){in.grip[1]=1;sys.state=sword::S_DRAWN;sys.onHilt=true;}
        render_tracking::Sample f;f.time=f.inputTime=1000000000;
        f.head.p[1]=1.65f;auto& hand=f.hand[0];auto& p=hand.grip.p;
        // The game can lag far behind a real hand. Even the old alternate
        // point is almost 30 cm away from this reach on a running pose.
        p[0]=-.24f;p[1]=1.10f;p[2]=.16f;
        in.hand[0][0]=-16;in.hand[0][1]=24;in.hand[0][2]=110;
        const float head[]={0,0,165},forward[]={1,0,0},hips[]={-56,-11,95},side[]={0,1,0};
        in.mouth[0]=-50;in.mouth[1]=3;in.mouth[2]=98;in.axis[0]=1;
        const auto alt=sheath_own_hip::place(head,forward,hips,side,8,in.mouth,in.axis,1);
        in.alt=alt.ok;memcpy(in.mouth2,alt.mouth,12);memcpy(in.axis2,alt.axis,12);
        auto step=[&]{
            clockMs+=1000/hz;f.time+=1000000000/hz;f.inputTime=f.time;
            carry::sampleMotion(f);vrin::thrLeftFree=!sys.onSheath && !twoHand;
            carry::stepSword(in,out);
        };
        auto poll=[&]{
            thr::Sys pouch{};thr::In ti{};thr::Out to{};
            ti.headQ[3]=1;memcpy(ti.head,f.head.p,12);memcpy(ti.hand[0],p,12);
            ti.valid[0]=ti.allowed=true;ti.gadgetCount=ti.gadgetKind=1;ti.grip[0]=1;
            ti.handFree[0]=vrin::thrLeftFree && !vrin::movingSheath.reserves(clockMs,f.time,f.inputTime,f.head,hand);
            pouch.step(ti,thr::Cfg{},nullptr,0,to);return to.took;
        };
        in.grip[0]=1;fp::speedMs=0;step();
        expect(!sys.onSheath && sys.dSheath>29 && poll()==thr::GADGET,"stationary calibrated targets and original pouch");
        fp::speedMs=6.1f;in.grip[0]=0;step();
        expect(sys.hoverSheath && !sys.onSheath && out.pulseHand[0],"running hover");
        expect(poll()==thr::NONE,"pouch polled before this grip cannot take the physical hip");
        p[0]=0;expect(poll()==thr::GADGET,"center back still takes pouch");
        p[0]=-.24f;p[2]=.28f;expect(poll()==thr::GADGET,"deep left back still takes pouch");
        p[2]=.16f;
        expect(!vrin::movingSheath.reserves(clockMs+110,f.time,f.inputTime,f.head,hand) &&
               !vrin::movingSheath.reserves(clockMs,f.time+1,f.inputTime,f.head,hand),"expired or mixed-time offer refused");
        in.grip[0]=1;step();
        expect(sys.onSheath && out.pulseHand[0] && !vrin::thrLeftFree && poll()==thr::NONE &&
               sys.onHilt==drawn && sys.dSheath<7,"physical hip wins the overlapping running grip without a second hilt");
        in.alt=false;
        for(int n=0;n<hz;++n){
            const float a=6.283185f*n/hz,c=cosf(a),s=sinf(a);
            // Real yaw plus a 50 degree look down, simultaneous room translation,
            // animated model moving vertically, and no usable secondary bones.
            f.head.q[0]=-.422618f*cosf(a/2);f.head.q[1]=.906308f*sinf(a/2);
            f.head.q[2]=.422618f*sinf(a/2);f.head.q[3]=.906308f*cosf(a/2);
            f.head.p[0]=1+c;f.head.p[2]=1+s;
            p[0]=f.head.p[0]-.24f*c+.16f*s;p[2]=f.head.p[2]+.24f*s+.16f*c;
            in.mouth[2]=98+22*s;step();
            expect(sys.onSheath && sys.onHilt==drawn && !out.pulseHand[0],"no slip or repeat through running cycle");
        }
        fp::speedMs=0;step();expect(sys.onSheath,"stopping does not break a live grip");
        in.grip[0]=0;step();expect(!sys.onSheath,"real release after stopping");
        in.grip[0]=1;fp::speedMs=4.6f;step();expect(sys.onSheath,"extra bones unavailable, new moving grab");
        p[1]=1.55f;step();expect(!sys.onSheath,"high reach releases");
        p[1]=1.10f;
        auto refuse=[&]{step();expect(!sys.onSheath,"blocked physical reach");};
        hand.poseValid=17;refuse();hand.poseValid=21;
        f.valid=false;refuse();f.valid=true;
        f.inputTime=f.time+1;carry::sampleMotion(f);carry::stepSword(in,out);
        expect(!sys.onSheath,"mixed sample cannot grab");
        g_sheathOwnHip=0;refuse();g_sheathOwnHip=1;
        in.leftBusy=true;refuse();in.leftBusy=false;
        in.noSword=true;refuse();in.noSword=false;
        g_jinMode=21;refuse();g_jinMode=1;
        g_mythStandoff=1;refuse();g_mythStandoff=0;
        twoHand=true;refuse();twoHand=false;
        vrin::thrHeld[0]=1;refuse();vrin::thrHeld[0]=0;
        physicalBank.kind=634;refuse();physicalBank.kind=655;
        fp::ridingNow=1;refuse();fp::ridingNow=0;
    }
    fp::speedMs=0;carry::reset();sys.reset();cfg=saved;
}
static void replayHipGrab(){
    const auto save=cfg;
    cfg.leftAx=13;cfg.grabCm=12;cfg.leaveMul=1.75f;
    for(int hz:{30,45,72,80,90,120,144})for(float u:{1.f,2.f}){
        carry::reset();sys.reset();
        sword::In in{};sword::Out out{};in.valid[0]=in.valid[1]=true;
        in.dt=1.f/hz;in.unitsPerCm=u;
        const float head[]={0,0,170*u},forward[]={1,0,0},hips[]={-58*u,26*u,95*u},left[]={.66913f,.743145f,0};
        in.mouth[0]=-48*u;in.mouth[1]=35*u;in.mouth[2]=98*u;
        in.axis[0]=.743145f;in.axis[1]=-.66913f;
        const auto hip=sheath_own_hip::place(head,forward,hips,left,8*u,in.mouth,in.axis,u);
        expect(hip.ok && hip.movedCm>40,"turned model has two separate locations");
        in.alt=hip.ok;
        memcpy(in.mouth2,hip.mouth,sizeof in.mouth2);memcpy(in.axis2,hip.axis,sizeof in.axis2);
        auto place=[&](float w,float error=0){
            for(int k=0;k<3;++k){
                const float m=in.mouth[k]+in.axis[k]*cfg.leftAx*u;
                const float h=hip.mouth[k]+hip.axis[k]*cfg.leftAx*u;
                in.hand[0][k]=m+w*(h-m);
                in.hand[1][k]=h;
            }
            in.hand[0][2]+=error*u;
        };
        auto sample=[&]{carry::stepSword(in,out);};
        place(.5f);in.grip[0]=in.grip[1]=1;sample();
        expect(!sys.onSheath&&!sys.hoverSheath,"no bridge across empty space");
        place(1);in.grip[0]=0;sample();
        expect(!sys.onSheath && sys.hoverSheath && out.pulseHand[0] && !sys.onHilt,"hip hover only, no extra hilt");
        in.grip[0]=1;sample();
        expect(sys.onSheath && out.pulseHand[0] && !sys.onHilt && sys.dSheath<.01f,"left calibrated point grabs on rotated hip");
        place(1,16);sample();expect(sys.onSheath,"retains within ordinary leave band");
        place(1,22);sample();expect(!sys.onSheath,"release outside both locations");
        place(1);in.alt=false;sample();expect(!sys.onSheath,"missing secondary geometry is never guessed");
        place(0);sample();expect(!sys.onSheath,"returning closed cannot reacquire the visible socket");
        in.grip[0]=0;sample();in.grip[0]=1;sample();
        expect(sys.onSheath,"original visible socket still available");
        in.grip[0]=0;sample();in.grip[0]=1;in.alt=true;place(1);
        auto refuse=[&]{in.grip[0]=0;sample();in.grip[0]=1;sample();expect(!sys.onSheath,"blocked hip grab");sys.reset();};
        in.leftBusy=true;refuse();in.leftBusy=false;
        in.noSword=true;refuse();in.noSword=false;
        in.valid[0]=false;refuse();in.valid[0]=true;
        g_mythStandoff=1;refuse();g_mythStandoff=0;
        g_jinMode=21;refuse();g_jinMode=1;
        physicalBank.kind=634;refuse();physicalBank.kind=655;
        twoHand=true;refuse();twoHand=false;
        fp::ridingNow=1;refuse();fp::ridingNow=0;
        in.grip[1]=1;sys.onHilt=true;sys.state=sword::S_DRAWN;
        sample();expect(!sys.onSheath,"an unavailable grip must not be replayed");
        in.grip[0]=0;sample();in.grip[0]=1;
        sample();expect(sys.onSheath && sys.onHilt && sys.state==sword::S_DRAWN,"available with sword in right hand");
        if(u==1.f){
            // Use the real trigger classifier with a rotated body and both the
            // sheathed state and the already drawn state.
            for(bool drawn:{false,true}){
                carry::reset();sys.reset();place(1);
                in.grip[1]=squeeze[1]=drawn?1.f:0.f;
                if(drawn){sys.state=sword::S_DRAWN;sys.onHilt=true;}
                squeeze[0]=1;capOk[0]=true;
                auto controller=identity();memcpy(controller.t,in.hand[0],12);
                fing::toPose(controller,gripM[0]);fing::toPose(identity(),gripM[1]);
                memcpy(grip[0],in.hand[0],12);memcpy(grip[1],in.hand[1],12);
                auto tick=[&](bool pressed){
                    clockMs+=1000/hz;trigger[0]=pressed?1.f:0.f;
                    memcpy(railAxis,in.axis,12);memcpy(railMouth,in.mouth,12);
                    auto socket=identity();memcpy(socket.t,in.mouth,12);
                    carry::begin(socket,in.dt,true);
                    in.carrySheath=carry::held;
                    sample();
                };
                in.grip[0]=squeeze[0]=0;tick(false);in.grip[0]=squeeze[0]=1;
                tick(false);tick(false);tick(true);tick(false);
                expect(sys.onSheath&&!carry::held&&carry::pickup.pending,"one press at the real hip cannot detach");
                tick(true);
                expect(carry::held && sys.onSheath && !in.ownHipGrab && sys.onHilt==drawn,
                       "two presses detach with the same hilt ownership and retire the alternative hip");
                trigger[0]=0;in.carrySheath=false;
            }
            squeeze[0]=squeeze[1]=0;capOk[0]=false;
            memset(railMouth,0,sizeof railMouth);memset(railAxis,0,sizeof railAxis);railAxis[2]=1;
            memset(grip,0,sizeof grip);
        }
    }
    carry::reset();sys.reset();cfg=save;
}
int main(){
    replayMovingHip();
    replayHipGrab();
    sys.reset();carry::reset();carry::held=true;sys.onHilt=false;
    auto finish=[](float cm,bool flick){clockMs+=11;sys.s=cm;carry::passiveSample=true;carry::passiveFlick=flick;carry::finishSlideHaptics(.011f);};
    finish(2,false);finish(2,false);expect(!vrin::rasps&&!vrin::clicks,"blocked extension has no rasp");
    finish(3,true);expect(vrin::clicks==1&&!vrin::rasps,"flick has priority");
    sys.onHilt=true;finish(0,false);sys.onHilt=false;finish(0,false);
    expect(vrin::clicks==1&&!vrin::rasps,"manual takeover disarms seat");
    carry::reset();sys.reset();
    detachedWeight();
    replayLostLeftGrip();
    replayCopiedWrist();
    const auto home=identity();for(auto& hand:gripM)fing::toPose(home,hand);
    auto tick=[&](float lt){trigger[0]=lt;clockMs+=20;memset(railAxis,0,sizeof railAxis);railAxis[2]=1;auto sf=home;carry::begin(sf,.02f,true);return sf;};
    // A queued second trigger arrives on the native entry tick before mth::tick.
    sys.reset();carry::reset();sys.onSheath=sys.onHilt=true;squeeze[0]=1;
    tick(0);tick(1);tick(0);expect(carry::pickup.pending,"first tap queued before standoff");
    g_jinMode=21;tick(1);
    expect(!carry::held&&!carry::pickup.pending&&!vrin::sheathTriggerReserved&&sys.onHilt&&sys.onSheath,
           "native standoff entry cancels detachment, preserving both physical grips");
    tick(0);tick(1);tick(0);tick(1);expect(!carry::held,"story standoff cannot detach a sheath");
    g_mythStandoff=1;g_jinMode=16;tick(0);tick(1);tick(0);tick(1);
    expect(!carry::held&&!carry::pickup.pending&&!vrin::sheathTriggerReserved&&sys.onHilt,
           "the active standoff continues protecting the sheath during the duel");
    g_mythStandoff=0;tick(1);tick(1);tick(0);tick(1);
    expect(!carry::held&&carry::pickup.pending,"held trigger on exit cannot count as a fresh press");
    tick(0);tick(1);expect(carry::held,"ordinary mode 16 accepts two fresh taps");
    g_jinMode=21;tick(0);
    expect(!carry::held&&!vrin::sheathTriggerReserved&&sys.onHilt,"entering while carried returns the case and keeps the hilt");
    g_jinMode=1;sys.reset();carry::reset();
    sys.onSheath=true;squeeze[0]=1;tick(1);tick(1);
    expect(!carry::held,"held trigger cannot pick up sheath");
    tick(0);tick(1);tick(0);tick(1);
    expect(carry::held&&std::fabs(carry::railTarget.t[0])<.001f,"double tap preserves original grip offset");
    gripM[0][12]=25;auto sf=tick(0);
    expect(std::fabs(sf.t[0]-25)<.001f,"new rail follows left hand");
    // Native Z turns toward world X; roll is kept on both the rendered joint and rail.
    auto turned=identity();turned.R[0]=0;turned.R[2]=1;turned.R[6]=-1;turned.R[8]=0;turned.t[0]=25;
    fing::toPose(turned,gripM[0]);sf=tick(0);
    expect(std::fabs(railAxis[0]-1)<.001f&&std::fabs(sf.R[6]+1)<.001f,"left rotation and edge roll drive scabbard");
    sword::In in{};in.valid[0]=in.valid[1]=true;in.unitsPerCm=1;in.dt=.02f;in.axis[2]=1;in.grip[0]=1;in.carrySheath=true;
    in.hand[0][0]=100;sword::Out out{};sys.step(in,cfg,out);
    expect(sys.onSheath,"collision offset cannot tear held scabbard from left grip");
    sys.state=sword::S_SHEATHING;sys.onHilt=true;sys.s=23;cfg.releaseHome=0;
    sys.step(in,cfg,out);
    expect(!sys.onHilt&&sys.state==sword::S_DRAWING,"right release while inserting frees partially seated blade");
    sys.state=sword::S_DRAWN;sys.s=55;sys.onHilt=true;sceneFixture::wall=.24f;
    carry::limitExposure(sword::S_DRAWING,22,out);
    expect(sys.state==sword::S_DRAWING&&std::fabs(sys.s-24)<.001f,"hilt stopped before native draw completion at a wall");
    sys.state=sword::S_DRAWING;sys.onHilt=true;sys.s=50;sys.s0=0;sys.a0=8;sys.hAxLast=38;
    sceneFixture::measured=false;carry::limitExposure(sword::S_DRAWING,24,out);
    expect(sys.s==24 && sys.a0==8 && sys.s0==0,"a worker gap preserves the right hand's physical draw stroke");
    sceneFixture::measured=true;
    sceneFixture::wall=2;
    sys.onHilt=false;carry::manual=false;carry::resolved={{0,0,1},{0,0,-1},{1,0,0}};carry::slide.seed(carry::bladeM-.003f);
    fp::gameDrawn=1;observeBlade(592); // the broad draw flag can precede the actual mount
    for(int i=0;i<24;++i)carry::physics(in,home,.02f);
    expect(!carry::slide.loose && !carry::looseTargetOk && sys.s>45,"combined seated model never emits invisible loose blade");
    fp::gameDrawn=0;observeBlade(637);for(int i=0;i<24&&!carry::slide.loose;++i)carry::physics(in,home,.02f);
    expect(carry::slide.loose&&carry::looseTargetOk,"independent native blade can leave a carried sheath");
    squeeze[0]=0;tick(0);expect(!carry::held&&carry::slide.loose,"releasing sheath leaves independent blade loose");
    const auto blade=carry::slide.blade;const auto hilt=scabbard_slide::add(blade.guard,scabbard_slide::mul(blade.out,.05f));
    for(int c=0;c<3;++c)grip[1][c]=hilt[c]*100;
    observeBlade(592);carry::rightHeld=true;carry::rightPressed=true;carry::physics(in,home,.02f);
    expect(carry::slide.loose&&!sys.onHilt,"a fresh squeeze cannot catch a loose pose while the native sword is back on the hip");
    observeBlade(637);carry::rightPressed=false;carry::physics(in,home,.02f);
    expect(carry::slide.loose&&!sys.onHilt,"a closed hand cannot reuse the hidden sword's squeeze after it remounts");
    carry::rightHeld=false;carry::physics(in,home,.02f);
    carry::rightHeld=true;carry::rightPressed=true;carry::physics(in,home,.02f);
    expect(!carry::slide.loose&&carry::caughtThisFrame&&sys.state==sword::S_DRAWN&&sys.onHilt&&drawLockOk,"loose hilt catch returns single calibrated drawn owner without mythical draw");
    carry::reset();sys.onSheath=true;squeeze[0]=1;tick(0);tick(1);carry::pause();tick(1);expect(!carry::held,"tracking loss cancels incomplete double tap");
    physicalBank.kind=634;tick(0);tick(1);tick(0);tick(1);expect(!carry::held,"young Jin cannot detach the adult scabbard");
    physicalBank.kind=655;scripted=true;tick(0);tick(1);tick(0);tick(1);expect(!carry::held,"scripted camera owns gear");
    carry::held=true;carry::slide.loose=true;sys.state=sword::S_DRAWING;sys.s=70;tick(0);
    expect(!carry::slide.loose&&sys.state==sword::S_SHEATHED&&sys.requireGripRelease,"lost scripted ownership recovers a loose sword with fresh grip required");
    for(bool carryCase:{false,true}){
        carry::reset();sys.reset();scripted=false;carry::held=carryCase;
        carry::rightHeld=carry::rightPressed=false;sys.state=sword::S_DRAWING;
        sys.s=72;sys.onHilt=false;carry::slide.loose=carry::slide.touchedFloor=true;
        const auto previous=carry::floorReturn;
        carry::physics(in,home,.02f);sceneFixture::measured=false;
        carry::limitExposure(sword::S_DRAWING,72,out);sceneFixture::measured=true;
        expect(carry::returnedThisFrame && carry::floorReturn==previous+1 && sys.state==sword::S_SHEATHED && sys.s==0 && sys.onSheath==carryCase && !carry::slide.loose && !sys.onHilt,
               "unsupported scene after a real loose-blade landing cannot undo its return to the current socket");
        sys.state=sword::S_DRAWN;sys.onHilt=true;sys.s=72;
        carry::physics(in,home,.02f);
        expect(carry::floorReturn==previous+1 && sys.state==sword::S_DRAWN && sys.onHilt,
               "a right-held sword stays in hand regardless of floor or case");
    }
    carry::reset();sys.reset();
    sys.state=sword::S_DRAWING;carry::slide.loose=true;
    carry::DrawIntent intent;
    expect(!intent.wantsNativeDraw(100),"a loose blade cannot own a draw after its case was dropped");
    carry::slide={};carry::held=true;observeBlade(592);
    intent={};
    expect(!intent.wantsNativeDraw(101) && !intent.fromPop,"abandoning an ordinary partial draw cannot enable flick recovery");
    sys.onHilt=true;
    expect(intent.wantsNativeDraw(125) && !intent.fromPop,"regripping an ordinary partial draw keeps ordinary parry behavior");
    sys.onHilt=false;intent={};
    for(int n=0;n<6;n++)carry::slide.railStep({}, {},1.f/90,.72f,.2f,n==4);
    expect(carry::slide.presenting(),"passive case begins with a physical pop");
    // 12:36 capture. The game's native state remained AWAY. The mod mounted
    // the presented prop at the hand before a real grip 766 ms after the pop.
    using Policy=katana_gadget::Policy;
    Policy mount;
    Policy::In p{true,592,nullptr,true,true,false,2757593,10};
    expect(!intent.wantsNativeDraw(p.nowMs) && mount.step(p)==Policy::Arm,"passive pop arms the visual joint without a native toggle");
    ++p.tick;p.nowMs=2757625;
    expect(mount.step(p)==Policy::ToHand && mount.forced,"the mod can put the blade on hand without a native draw");
    observeBlade(637);
    expect(!intent.wantsNativeDraw(2758300),"visible passive hilt stays out without consuming the request");
    sys.onHilt=true;
    expect(intent.wantsNativeDraw(2758359) && intent.fromPop,"real right grip now requests native draw even after a successful visual mount");
    sys.onHilt=false;observeBlade(592);intent={};
    expect(!intent.wantsNativeDraw(100)&&!intent.wantsNativeDraw(279)&&intent.wantsNativeDraw(280),"absent visual mount retains bounded native fallback");
    carry::held=false;
    carry::slide={};sys.state=sword::S_DRAWN;sys.onHilt=true;
    expect(intent.wantsNativeDraw(300),"catch hands off to normal drawn ownership");
    sys.state=sword::S_SHEATHING;
    expect(!intent.wantsNativeDraw(310),"inserting an already drawn blade is not a draw");
    sys.state=sword::S_SHEATHED;
    expect(!intent.wantsNativeDraw(315),"finishing insertion with the grip held cannot issue a draw");
    sys.onHilt=false;expect(!intent.wantsNativeDraw(320),"releasing the seated grip rearms without drawing");
    sys.onHilt=true;expect(intent.wantsNativeDraw(340)&&!intent.fromPop,"ordinary hilt grab still requests a draw at the seat");
    sys.reset();
    replayLeftGrip();replayOwnerDraw();
    pendingHiltOwnership();
    for(int hz:{30,36,45,60,72,75,80,90,100,120,144,165}){
        replayReturningFlick(hz);
        interruptedBladeOwnership(hz);
        for(int input:{30,36,45,60,72,75,80,90,100,120,144,165})flickWithHiddenRightHand(hz,input);
        invertedAfterReturning(hz);
    }
    for(int hz:{30,36,45,60,72,75,80,90,100,120,144,165})bothGripsAgainstStop(hz);
    std::printf("adult scabbard game adaptation: %d failures\n",fails);return fails?1:0;
}
